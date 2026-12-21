// Bypass and Match in Scope's title bar, on every tab. Bypass is lit while you
// hear the audio before everything between the Scopes. Match works on its own:
// it turns the plugin down when it is the louder. The match's dB is beside it,
// "measuring..." until there is one. The calm Compare frame and the question
// line show whenever either changes what you hear, never the amber warning.
// Match is saved with the project and marks it changed; Bypass isn't, and
// closing the window stops both changing the audio.

#include "doctest.h"
#include "helpers.h"
#include "Post/PostProcessor.h"
#include "post_ui.h"

#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <vector>

namespace
{
using P = PostProcessor;
using E = PostUi;
using scope::text::Frame;

// `match`: Match turned on, as most of these tests are about it; false
// leaves it as a new Scope starts.
std::unique_ptr<P> prepared (bool match = true)
{
    auto p = std::make_unique<P>();
    p->setRateAndBufferSizeDetails (scopetest::kSR, scopetest::kBlk);
    p->prepareToPlay (scopetest::kSR, scopetest::kBlk);
    p->setTestPreActive (true);
    if (match) p->setLoudnessMatchOn (true);
    return p;
}
juce::MemoryBlock stateOf (P& p) { juce::MemoryBlock mb; p.getStateInformation (mb); return mb; }

// A click as the user makes it.
void click (juce::Button& b) { if (b.onClick) b.onClick(); }

// Music-like noise through Pre, and through the plugin at `gain` to Post:
// `seconds` of it, long enough for the 3 s match. Returns the gain you hear
// over Pre, from the last block.
float play (P& p, float gain, double seconds = 4.0)
{
    constexpr int blk = 512;
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    const float a = std::exp (-juce::MathConstants<float>::twoPi * 1000.0f / (float) scopetest::kSR);
    float y = 0.0f, heard = 0.0f;
    const int blocks = (int) (seconds * scopetest::kSR / blk);
    for (int k = 0; k < blocks; ++k)
    {
        juce::AudioBuffer<float> pre (2, blk), post (2, blk);
        for (int i = 0; i < blk; ++i)
        {
            y = a * y + (1.0f - a) * d (rng);
            for (int c = 0; c < 2; ++c) { pre.setSample (c, i, 2.0f * y); post.setSample (c, i, 2.0f * y * gain); }
        }
        const float in = pre.getRMSLevel (0, 0, blk);
        p.injectProgramBlock (pre, post);
        heard = post.getRMSLevel (0, 0, blk) / in;
    }
    return heard;
}

// The gain heard now, once a switch has faded (kGainMs is 50 ms).
float playedGain (P& p, float gain) { return play (p, gain, 1.0); }

bool lit (juce::Button& b) { return b.getToggleState(); }

// Bypass or Match changes what you hear: the Compare frame, never amber.
bool compareFrame (E& e) { return e.frameKind() == scope::text::Frame::compare; }
} // namespace

TEST_CASE ("Bypass UI: Bypass lights, frames and names itself; again, it is off; on any tab")
{
    auto p = prepared (false);
    auto e = openPostUi (*p);
    for (const int tab : { (int) E::TabSpectrum, (int) E::TabLinear })
    {
        CAPTURE (tab);
        e->selectTabForTest (tab);
        const auto tabLine = e->headlineText().question;
        CHECK_FALSE (p->isBypassOn());
        CHECK_FALSE (lit (e->bypassButtonForTest()));
        CHECK (e->frameKind() == Frame::none);

        click (e->bypassButtonForTest());
        CHECK (p->isBypassOn());
        CHECK (lit (e->bypassButtonForTest()));
        CHECK (compareFrame (*e));
        CHECK_FALSE (e->replacingAudio());   // not the amber warning
        CHECK (e->headlineText().compare);
        CHECK_FALSE (e->headlineText().warn);
        CHECK (e->headlineText().question.startsWith (scope::text::bullet() + "Bypass on"));

        click (e->bypassButtonForTest());
        CHECK_FALSE (p->isBypassOn());
        CHECK_FALSE (lit (e->bypassButtonForTest()));
        CHECK (e->frameKind() == Frame::none);
        CHECK (e->headlineText().question == tabLine);
    }
}

TEST_CASE ("Match UI: with Bypass off, Match turns a louder plugin down, framed, and says by how much; off, plain again")
{
    auto p = prepared (false);
    auto e = openPostUi (*p);
    play (*p, 2.0f);
    e->tickForTest();
    CHECK (e->matchTextForTest() == "+6.0 dB");   // measured whether or not it is applied
    CHECK (e->frameKind() == Frame::none);
    CHECK (playedGain (*p, 2.0f) == doctest::Approx (2.0f).epsilon (0.01));

    click (e->matchButtonForTest());
    CHECK (lit (e->matchButtonForTest()));
    CHECK (compareFrame (*e));
    CHECK (e->headlineText().question.contains ("Match on: playing 6.0 dB quieter than your plugin"));
    CHECK (e->headlineText().compare);
    CHECK_FALSE (e->headlineText().warn);
    CHECK (playedGain (*p, 2.0f) == doctest::Approx (1.0f).epsilon (0.01));   // heard, with nothing else clicked

    click (e->matchButtonForTest());
    CHECK (e->frameKind() == Frame::none);
    CHECK_FALSE (e->headlineText().compare);
    CHECK (playedGain (*p, 2.0f) == doctest::Approx (2.0f).epsilon (0.01));
}

TEST_CASE ("Match UI: a quieter plugin is left alone, and Bypass is turned down to it instead")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    play (*p, 0.5f);
    e->tickForTest();
    CHECK (e->matchTextForTest() == "-6.0 dB");
    CHECK (e->frameKind() == Frame::none);
    CHECK_FALSE (e->headlineText().compare);
    CHECK (playedGain (*p, 0.5f) == doctest::Approx (0.5f).epsilon (0.01));
    click (e->bypassButtonForTest());
    CHECK (compareFrame (*e));
    CHECK (e->headlineText().question.contains ("turned down 6.0 dB to match it"));
    CHECK (playedGain (*p, 0.5f) == doctest::Approx (0.5f).epsilon (0.01));   // Pre, down 6 dB
    click (e->matchButtonForTest());
    CHECK (e->headlineText().question.contains ("not matched"));
    CHECK (playedGain (*p, 0.5f) == doctest::Approx (1.0f).epsilon (0.01));
}

TEST_CASE ("Match UI: until there is a match, the readout says measuring, and matched Bypass says it is silent")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    e->tickForTest();
    CHECK (e->matchTextForTest() == juce::String::fromUTF8 ("measuring\xe2\x80\xa6"));
    CHECK (e->frameKind() == Frame::none);   // Match with nothing measured changes nothing
    click (e->bypassButtonForTest());
    e->tickForTest();
    CHECK (e->shownQuestionForTest().contains ("until the loudness is measured"));
    play (*p, 0.5f);   // the line follows the match as it arrives
    e->tickForTest();
    CHECK (e->shownQuestionForTest().contains ("turned down 6.0 dB"));
}

TEST_CASE ("Match UI: Match is saved with the project and marks it changed; Bypass is not")
{
    auto p = prepared (false);   // as a new Scope starts
    auto e = openPostUi (*p);
    int changed = 0;
    e->onProjectChanged = [&] { ++changed; };
    CHECK_FALSE (lit (e->matchButtonForTest()));   // off by default: the mix plays as it is

    click (e->bypassButtonForTest());
    CHECK (changed == 0);   // for now, not the project
    click (e->matchButtonForTest());
    CHECK (p->isLoudnessMatchOn());
    CHECK (changed == 1);

    const auto saved = stateOf (*p);
    auto q = prepared (false);
    q->setStateInformation (saved.getData(), (int) saved.getSize());
    auto reopened = openPostUi (*q);
    CHECK (q->isLoudnessMatchOn());
    CHECK (lit (reopened->matchButtonForTest()));
    CHECK_FALSE (q->isBypassOn());
    CHECK_FALSE (lit (reopened->bypassButtonForTest()));

    // A project loaded into an open window shows its Match at the next tick.
    q->setLoudnessMatchOn (false);
    const auto off = stateOf (*q);
    click (reopened->matchButtonForTest());
    REQUIRE (q->isLoudnessMatchOn());
    q->setStateInformation (off.getData(), (int) off.getSize());
    reopened->tickForTest();
    CHECK_FALSE (lit (reopened->matchButtonForTest()));
}

TEST_CASE ("Match UI: closing the window plays the plugin as it is; reopened, Match plays again and Bypass is off")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    play (*p, 2.0f);
    REQUIRE (playedGain (*p, 2.0f) == doctest::Approx (1.0f).epsilon (0.01));
    click (e->bypassButtonForTest());
    e.reset();   // nothing on screen would say why it is quieter
    CHECK_FALSE (p->isBypassOn());
    CHECK (p->isLoudnessMatchOn());   // still chosen
    CHECK (playedGain (*p, 2.0f) == doctest::Approx (2.0f).epsilon (0.01));
    e = openPostUi (*p);
    CHECK (compareFrame (*e));   // from the first paint
    CHECK (playedGain (*p, 2.0f) == doctest::Approx (1.0f).epsilon (0.01));
}

TEST_CASE ("Bypass UI: a project loaded into an open window turns Bypass off")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    p->setLoudnessMatchOn (false);
    const auto unmatched = stateOf (*p);
    p->setLoudnessMatchOn (true);
    click (e->bypassButtonForTest());
    p->setStateInformation (unmatched.getData(), (int) unmatched.getSize());
    e->tickForTest();
    CHECK_FALSE (p->isBypassOn());   // not unmatched, unasked
    CHECK_FALSE (lit (e->bypassButtonForTest()));
    CHECK_FALSE (lit (e->matchButtonForTest()));
    CHECK (e->frameKind() == Frame::none);
}

TEST_CASE ("Bypass UI: a click leaves the keyboard to the host, Tab still reaches the buttons")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    for (auto* b : { &e->bypassButtonForTest(), &e->matchButtonForTest() })
    {
        CHECK_FALSE (b->getMouseClickGrabsKeyboardFocus());
        CHECK (b->getWantsKeyboardFocus());
    }
}

TEST_CASE ("Bypass UI: with no Pre sending, Bypass says it is silent")
{
    auto p = prepared (false);   // even unmatched: there is nothing to play
    p->setTestPreActive (false);
    auto e = openPostUi (*p);
    click (e->bypassButtonForTest());
    CHECK (compareFrame (*e));
    CHECK (e->headlineText().question.contains ("silent"));
    CHECK (e->headlineText().question.contains ("the first Scope isn't sending"));
}

TEST_CASE ("Bypass UI: a bounce, the difference playing or the host bypassing Scope is not Bypass's or Match's frame")
{
    for (const bool bypass : { true, false })
    {
        CAPTURE (bypass);
        auto p = prepared();
        auto e = openPostUi (*p);
        play (*p, 2.0f);
        if (bypass) click (e->bypassButtonForTest());
        e->tickForTest();
        REQUIRE (compareFrame (*e));
        p->setNonRealtime (true);   // a bounce: the engine plays the track
        CHECK (e->frameKind() == Frame::none);
        p->setNonRealtime (false);
        CHECK (compareFrame (*e));
        p->setNullActive (true);
        p->setNullListen (true);   // the difference wins in the engine
        CHECK_FALSE (e->compareHeard());
        p->setNullListen (false);
        p->setNullActive (false);
        REQUIRE (e->compareHeard());
        bool host = true;
        e->hostBypassed = [&] { return host; };
        CHECK (e->frameKind() == Frame::none);
        host = false;
        CHECK (compareFrame (*e));
    }
}

TEST_CASE ("Match UI: near 0 dB the readout, the line and the frame agree: no -0.0, no frame for a turn too small to show")
{
    CHECK (E::shownDbForTest (-0.04f) == 0.0f);
    CHECK_FALSE (std::signbit (E::shownDbForTest (-0.04f)));
    CHECK (E::shownDbForTest (0.04f) == 0.0f);
    CHECK (E::shownDbForTest (0.06f) == doctest::Approx (0.1f));
    CHECK (E::shownDbForTest (-6.04f) == doctest::Approx (-6.0f));
    // Through the window: the same programme both sides reads 0.0 dB, untouched.
    auto p = prepared();
    auto e = openPostUi (*p);
    play (*p, 1.0f);
    e->tickForTest();
    CHECK (e->matchTextForTest() == "0.0 dB");
    CHECK (e->frameKind() == Frame::none);
    click (e->bypassButtonForTest());
    CHECK (e->headlineText().question.contains ("as loud as with it"));
}

TEST_CASE ("Match UI: a match the plugin leaves behind keeps it turned down, framed, while it measures again")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    play (*p, 2.0f);   // 6 dB louder: turned down 6 dB
    e->tickForTest();
    REQUIRE (compareFrame (*e));
    // The plugin's trim pulled 30 dB down: the match is dropped, the old one still applied.
    play (*p, 2.0f * 0.0316f, 1.0);
    float valid = 0.0f, inForce = 0.0f;
    p->getMatchReadout (valid, inForce);
    REQUIRE (std::isnan (valid));
    REQUIRE_FALSE (std::isnan (inForce));
    e->tickForTest();
    CHECK (compareFrame (*e));
    CHECK (e->matchTextForTest() == juce::String::fromUTF8 ("measuring\xe2\x80\xa6"));
    CHECK (e->shownQuestionForTest().contains ("playing 6.0 dB quieter than your plugin"));
    CHECK (e->shownQuestionForTest().contains ("the level changed: measuring again"));
    click (e->bypassButtonForTest());
    CHECK (e->headlineText().question.contains ("silent"));
    CHECK (e->headlineText().question.contains ("measuring again"));
}

TEST_CASE ("Bypass UI: every line fits the smallest window; Bypass and a plugin turned down are framed, never amber")
{
    namespace tk = biltroy::theme;
    const auto edge = [] (E& e) { return e.createComponentSnapshot (e.getLocalBounds()).getPixelAt (0, e.getHeight() / 2).getARGB(); };
    auto p = prepared();
    auto e = openPostUi (*p);
    e->setSize (tk::size::windowMinW, tk::size::windowMinH);
    const float none = std::numeric_limits<float>::quiet_NaN();

    struct Case { bool bypass, match; float valid, inForce; Frame frame; };
    const Case cases[] = {
        { false, false,  12.3f,  12.3f, Frame::none },
        { false, true,   12.3f,  12.3f, Frame::compare },
        { false, true,   none,   12.3f, Frame::compare },
        { false, true,  -12.3f, -12.3f, Frame::none },
        { true,  false,  12.3f,  12.3f, Frame::compare },
        { true,  true,   12.3f,  12.3f, Frame::compare },
        { true,  true,  -12.3f, -12.3f, Frame::compare },
        { true,  true,   none,   12.3f, Frame::compare },
    };
    for (const auto& c : cases)
    {
        CAPTURE (c.bypass); CAPTURE (c.match); CAPTURE (c.valid);
        p->setLoudnessMatchOn (c.match);
        p->setBypassOn (c.bypass);
        p->setMatchReadoutForTest (c.valid, c.inForce);
        e->tickForTest();
        const auto t = e->headlineText();
        CAPTURE (t.question);
        CHECK (scope::theme::textWidth (scope::theme::font (tk::font::question), t.question) <= e->layoutForTest().question.getWidth());
        CHECK (t.compare == (c.frame == Frame::compare));
        CHECK_FALSE (e->replacingAudio());
        CHECK (e->frameKind() == c.frame);
        const auto px = edge (*e);
        CHECK (px != tk::colour::accent::warning);
        CHECK ((px == tk::colour::accent::compare) == (c.frame == Frame::compare));
    }

    // A test signal over Bypass: amber, and its own line.
    e->selectTabForTest (E::TabLinear);
    e->armMeasureForTest();
    e->tickForTest();
    REQUIRE (e->isStimulusActiveForTest());
    CHECK (e->frameKind() == Frame::warning);
    CHECK (e->headlineText().question.contains ("Test signal playing"));
    CHECK (edge (*e) == tk::colour::accent::warning);

    CHECK (e->bypassButtonForTest().getTooltip().contains ("everything between the two Scopes"));
}

TEST_CASE ("Match UI: the tick repaints for the Compare frame when the match turns the plugin down, and when it stops, with nothing clicked")
{
    auto p = prepared();
    auto e = openPostUi (*p);   // Match on, nothing measured yet: the plain output
    e->tickForTest();
    REQUIRE (e->frameKind() == Frame::none);
    const int before = e->frameChangesForTest();
    play (*p, 2.0f);   // the match arrives
    e->tickForTest();
    REQUIRE (e->frameKind() == Frame::compare);
    CHECK (e->frameChangesForTest() == before + 1);   // the whole window, for the frame
    e->tickForTest();
    CHECK (e->frameChangesForTest() == before + 1);   // once
    p->setLoudnessMatchOn (false);   // a project's Match, off
    e->tickForTest();
    CHECK (e->frameKind() == Frame::none);
    CHECK (e->frameChangesForTest() == before + 2);
}

TEST_CASE ("Match UI: a match that wobbles around 0 dB doesn't make the frame or the line flicker")
{
    auto p = prepared();
    auto e = openPostUi (*p);
    auto set = [&] (float db) { p->setMatchReadoutForTest (db, db); e->tickForTest(); };
    // Shown, it crosses 0.0 and 0.2 both: about as loud, all the way.
    const float wobble[] = { 0.04f, 0.16f, -0.12f, 0.2f, 0.0f, 0.24f, 0.03f, 0.16f, -0.1f, 0.12f };
    SUBCASE ("Match alone")
    {
        set (wobble[0]);
        const auto line = e->shownQuestionForTest();
        const int changes = e->frameChangesForTest();
        for (const float db : wobble)
        {
            CAPTURE (db);
            set (db);
            CHECK (e->frameKind() == Frame::none);
            CHECK (e->shownQuestionForTest() == line);
        }
        CHECK (e->frameChangesForTest() == changes);   // not one repaint for a frame
        // A real turn down still shows, and holds through a wobble above 0.
        set (1.0f);
        CHECK (e->frameKind() == Frame::compare);
        const int held = e->frameChangesForTest();
        for (const float db : { 0.1f, 0.24f, 0.06f, 0.16f })
        {
            CAPTURE (db);
            set (db);
            CHECK (e->frameKind() == Frame::compare);
            CHECK (e->shownQuestionForTest().contains ("quieter than your plugin"));
        }
        CHECK (e->frameChangesForTest() == held);
        set (0.0f);   // level again: no frame
        CHECK (e->frameKind() == Frame::none);
    }
    SUBCASE ("Bypass")
    {
        click (e->bypassButtonForTest());
        set (-wobble[0]);
        const auto line = e->shownQuestionForTest();
        CHECK (line.contains ("as loud as with it"));
        for (const float db : wobble)
        {
            CAPTURE (db);
            set (-db);
            CHECK (e->frameKind() == Frame::compare);   // Bypass always
            CHECK (e->shownQuestionForTest() == line);
        }
    }
    SUBCASE ("the window reads the match from its last tick, not between ticks")
    {
        set (1.0f);
        p->setMatchReadoutForTest (0.0f, 0.0f);   // published, not yet ticked
        CHECK (e->frameKind() == Frame::compare);
        CHECK (e->headlineText().question.contains ("playing 1.0 dB quieter"));   // what a paint now shows
    }
}
