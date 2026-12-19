// The hidden "edits" parameter: how Scope, loaded as an AU, has the host mark
// the project changed when only a setting saved with it changed, beside
// 2.0.2's program change, which alone hasn't been shown to. Only AU gets it,
// it can't be automated, nothing reads it, and the saved state doesn't hold it.

#include "doctest.h"
#include "Plugin/ScopeProcessor.h"
#include "helpers.h"
#include "loaded_as.h"

#include <cstring>
#include <memory>

using Setting = BiltroyScopeProcessor::RoleSetting;
using P = juce::AudioProcessor;
using scopetest::HostWatch;
using scopetest::LoadedAs;

namespace
{
constexpr int kBlk = 512;

// A Scope as the host makes it for format `w`, on its own role segment.
struct LoadedScope
{
    scope::RoleShared shared;
    std::unique_ptr<BiltroyScopeProcessor> p;
    explicit LoadedScope (P::WrapperType w)
    {
        std::memset ((void*) &shared, 0, sizeof (shared));
        {
            const LoadedAs as (w);   // read as the processor is made
            p = std::make_unique<BiltroyScopeProcessor>();
        }
        p->attachRoleForTest (&shared);
        p->prepareToPlay (scopetest::kSR, kBlk);
    }
};

int editsValue (const BiltroyScopeProcessor& p) { return p.editsParameter()->get(); }

juce::AudioBuffer<float> toneBlock (int block)
{
    juce::AudioBuffer<float> b (2, kBlk);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < kBlk; ++i)
            b.setSample (c, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (1000.0 + 250.0 * c)
                                                         * (double) (block * kBlk + i) / scopetest::kSR));
    return b;
}

// What a Post-role Scope puts out and reads over `blocks` blocks; with
// `editEvery` > 0, a setting changes every that many blocks.
struct PostRun
{
    std::vector<float> out;
    float postDb = 0.0f;
};

PostRun runPost (BiltroyScopeProcessor& p, int blocks, int editEvery)
{
    p.setRoleSetting (Setting::Post);
    p.postProcessor().setTestPreActive (true);
    PostRun run;
    juce::MidiBuffer midi;
    for (int k = 0; k < blocks; ++k)
    {
        if (editEvery > 0 && k % editEvery == 0) p.tellProjectChanged();
        p.setBlockClockForTest (5000u + (uint32_t) k * 11u, 0);
        auto b = toneBlock (k);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c)
            run.out.insert (run.out.end(), b.getReadPointer (c), b.getReadPointer (c) + kBlk);
    }
    run.postDb = p.postProcessor().getRms().postDb;
    return run;
}

// A state as 2.0.2 saved it: <BiltroyScopeState version="1"> with the role
// and the wrapped Post state, nothing else.
juce::MemoryBlock stateAs202 (const char* role, int channelMode)
{
    auto post = std::make_unique<PostProcessor>();   // too big for the stack
    post->setChannelMode (channelMode);
    juce::MemoryBlock postState;
    post->getStateInformation (postState);
    juce::XmlElement root ("BiltroyScopeState");
    root.setAttribute ("version", 1);
    root.setAttribute ("role", role);
    root.createNewChildElement ("Post")->addTextElement (postState.toBase64Encoding());
    juce::MemoryBlock mb;
    P::copyXmlToBinary (root, mb);
    return mb;
}
} // namespace

TEST_CASE ("Project edits: only an AU gets the edits parameter, and no host can automate it")
{
    for (const auto w : { P::wrapperType_VST3, P::wrapperType_AAX, P::wrapperType_Standalone, P::wrapperType_Undefined })
    {
        CAPTURE ((int) w);
        LoadedScope s (w);
        CHECK (s.p->getParameters().isEmpty());   // a host's generic list stays empty, as before
        CHECK (s.p->editsParameter() == nullptr);
    }
    LoadedScope au (P::wrapperType_AudioUnit);
    REQUIRE (au.p->getParameters().size() == 1);
    const auto* edits = au.p->editsParameter();
    REQUIRE (edits != nullptr);
    CHECK (au.p->getParameters()[0] == edits);
    CHECK (edits->getParameterID() == scope::ProjectEdits::kParamId);
    CHECK (edits->getName (64) == scope::ProjectEdits::kParamName);
    CHECK_FALSE (edits->isAutomatable());   // the AU wrapper flags it NonRealTime
    CHECK_FALSE (edits->isMetaParameter());
}

TEST_CASE ("Project edits: on AU a project change bumps the edits parameter as one gesture, beside a program change")
{
    LoadedScope au (P::wrapperType_AudioUnit);
    HostWatch watch;
    au.p->addListener (&watch);
    const int before = editsValue (*au.p);
    au.p->tellProjectChanged();
    CHECK (editsValue (*au.p) == before + 1);
    CHECK (watch.params == 1);
    CHECK (watch.lastIndex == au.p->editsParameter()->getParameterIndex());
    CHECK (watch.changes == 1);
    CHECK (watch.programs == 1);   // 2.0.2's program change stays beside it
    CHECK (watch.gestures == 1);   // one edit, begun and ended
    CHECK (au.p->getProgramName (au.p->getCurrentProgram()) == BiltroyScopeProcessor::kProgramName);
    au.p->removeListener (&watch);
}

TEST_CASE ("Project edits: off AU a project change tells the host with the non-parameter flag alone, no parameter")
{
    for (const auto w : { P::wrapperType_VST3, P::wrapperType_AAX })
    {
        CAPTURE ((int) w);
        LoadedScope s (w);
        HostWatch watch;
        s.p->addListener (&watch);
        s.p->tellProjectChanged();
        CHECK (watch.changes == 1);   // VST3: setDirty; AAX: a change to the session
        CHECK (watch.params == 0);
        CHECK (watch.programs == 0);   // the program change is AU's alone
        s.p->removeListener (&watch);
    }
}

TEST_CASE ("Project edits: every change moves the count, which starts over after its last value")
{
    LoadedScope au (P::wrapperType_AudioUnit);
    HostWatch watch;
    au.p->addListener (&watch);
    int last = editsValue (*au.p);
    for (int i = 0; i < scope::ProjectEdits::kWrap + 3; ++i)
    {
        au.p->tellProjectChanged();
        const int now = editsValue (*au.p);
        CHECK (now != last);   // a host sees a new value each time
        CHECK (now == (last + 1) % scope::ProjectEdits::kWrap);
        last = now;
    }
    CHECK (watch.params == scope::ProjectEdits::kWrap + 3);
    au.p->removeListener (&watch);
}

TEST_CASE ("Project edits: on AU a stored curve bumps the edits parameter")
{
    LoadedScope au (P::wrapperType_AudioUnit);
    HostWatch watch;
    au.p->addListener (&watch);
    au.p->postProcessor().references().onChanged();   // as storing, renaming or clearing a curve calls it
    CHECK (editsValue (*au.p) == 1);
    CHECK (watch.params == 1);
    CHECK (watch.changes == 1);
    au.p->removeListener (&watch);
}

TEST_CASE ("Project edits: bumping the edits parameter changes no audio and no measurement")
{
    constexpr int kBlocks = 200;
    PostRun plain, edited;
    {
        LoadedScope vst3 (P::wrapperType_VST3);
        plain = runPost (*vst3.p, kBlocks, 0);
    }
    {
        LoadedScope au (P::wrapperType_AudioUnit);
        edited = runPost (*au.p, kBlocks, 7);
        CHECK (editsValue (*au.p) > 0);
    }
    REQUIRE (plain.out.size() == edited.out.size());
    CHECK (plain.out == edited.out);   // sample for sample
    CHECK (plain.postDb == edited.postDb);
    CHECK (plain.postDb > -20.0f);     // it measured the tones, not silence (-90)
}

TEST_CASE ("Project edits: a project saved by 2.0.2 loads into the AU, and loading bumps nothing")
{
    LoadedScope au (P::wrapperType_AudioUnit);
    au.p->tellProjectChanged();
    au.p->tellProjectChanged();
    const int before = editsValue (*au.p);
    HostWatch watch;
    au.p->addListener (&watch);
    const auto mb = stateAs202 ("post", PostProcessor::ChanSide);
    au.p->setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (au.p->roleSetting() == Setting::Post);
    CHECK (au.p->postProcessor().getChannelMode() == PostProcessor::ChanSide);
    // Opening a project isn't an edit: the host isn't told it changed.
    CHECK (editsValue (*au.p) == before);
    CHECK (watch.params == 0);
    au.p->removeListener (&watch);
}

TEST_CASE ("Project edits: the AU's saved state is 2.0.2's format, without the count, and loads in every format")
{
    LoadedScope au (P::wrapperType_AudioUnit);
    au.p->setRoleSetting (Setting::Pre);
    au.p->postProcessor().setChannelMode (PostProcessor::ChanSide);
    for (int i = 0; i < 5; ++i) au.p->tellProjectChanged();
    juce::MemoryBlock saved;
    au.p->getStateInformation (saved);

    const auto xml = P::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    REQUIRE (xml != nullptr);
    CHECK (xml->hasTagName ("BiltroyScopeState"));
    CHECK (xml->getIntAttribute ("version") == 1);   // what 2.0.2 writes and reads
    CHECK_FALSE (xml->toString().contains (scope::ProjectEdits::kParamId));
    for (auto* child : xml->getChildIterator())
        CHECK ((child->hasTagName ("Pre") || child->hasTagName ("Post")));

    for (const auto w : { P::wrapperType_VST3, P::wrapperType_AudioUnit })
    {
        CAPTURE ((int) w);
        LoadedScope back (w);
        back.p->setStateInformation (saved.getData(), (int) saved.getSize());
        CHECK (back.p->roleSetting() == Setting::Pre);
        CHECK (back.p->postProcessor().getChannelMode() == PostProcessor::ChanSide);
        if (back.p->editsParameter() != nullptr)
            CHECK (editsValue (*back.p) == 0);   // the count isn't carried: it means nothing
    }
}
