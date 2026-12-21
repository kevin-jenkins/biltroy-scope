/*
  ==============================================================================
    NullHeadline.h
    The Null view's headline in words, from the engine's reading
    (scope::NullEngine::Result): text belongs to the view side, not the DSP.
  ==============================================================================
*/
#pragma once

#include <JuceHeader.h>
#include "Engines/Null.h"
#include "Post/HelpText.h"
#include "VerdictEdge.h"

namespace scope
{

//==============================================================================
// The null view's headline, in words. `depthDb` is what it
// quotes; identical Pre and Post (a null below kNullIdenticalDb) say so.
struct NullHeadline
{
    juce::String text;
    bool   hasDepth = false;
    double depthDb  = 0.0;
    help::Topic topic = help::Topic::none;   // what "What does this mean?" explains
};

// A null's depth as every line about it writes it.
inline juce::String nullDepthText (double depthDb) { return juce::String (juce::roundToInt (depthDb)) + " dB"; }

static constexpr double kNullIdenticalDb = -90.0;
static constexpr double kNullTransparentDb = -60.0;
static constexpr double kNullSubtleDb = -NullEngine::kShallowNullDb;   // "a small change" or "clearly changes"

// The edges the headline's words turn on, with hysteresis (VerdictEdge.h):
// how deep the null is, against kNullIdenticalDb, kNullTransparentDb and
// kNullSubtleDb with the engine's own kDepthHysteresisDb; the band named as
// changed most, kept until another is clearly shallower; and whether a level
// match is worth naming.
struct NullVerdict
{
    enum Level { identical, transparent, subtle, clear };
    static constexpr double kEdgesDb[3]        = { kNullIdenticalDb, kNullTransparentDb, kNullSubtleDb };
    static constexpr float  kWorstMarginDb     = 3.0f;    // another band shallower by this takes over
    static constexpr float  kMatchEdgeDb       = 0.05f;   // a level match under it rounds to 0.0 dB: unnamed
    static constexpr float  kMatchMarginDb     = 0.02f;

    Level level = clear;
    int   worst = -1;          // the shallowest band (NullEngine::kBandNames), -1: none valid
    bool  matched = false;     // the level match is named
    bool  primed = false;

    static NullVerdict next (const NullVerdict& was, const NullEngine::Result& r)
    {
        NullVerdict v;
        v.level   = nextLevel (was, r.nullDepthDb);
        v.worst   = verdict::largest (was.primed ? was.worst : -1, bandDepths (r), r.bandValid,
                                      was.primed ? kWorstMarginDb : 0.0f);
        v.matched = verdict::past (was.primed, was.matched, (float) std::abs (r.gainDb), kMatchEdgeDb, kMatchMarginDb);
        v.primed  = true;
        return v;
    }

private:
    static Level nextLevel (const NullVerdict& was, double depthDb)
    {
        const auto margin = (float) NullEngine::kDepthHysteresisDb;
        for (int i = 0; i < 3; ++i)
            if (verdict::past (was.primed, was.level <= i, (float) -depthDb, (float) -kEdgesDb[i], margin))
                return (Level) i;
        return clear;
    }

    static std::array<float, 3> bandDepths (const NullEngine::Result& r)
    {
        return { (float) r.bandDepthDb[0], (float) r.bandDepthDb[1], (float) r.bandDepthDb[2] };
    }
};

// The headline for a reading, in the words `v` (NullVerdict::next of it) chose.
inline NullHeadline nullHeadline (const NullEngine::Result& r, const NullVerdict& v)
{
    NullHeadline h;
    if (r.frames == 0 || ! r.signalPresent)
    {
        h.text = "Play some audio  -  this shows what the plugin changes: Post minus Pre, matched in delay and level";
        return h;
    }
    h.hasDepth = true;
    h.depthDb  = r.nullDepthDb;
    const auto num = nullDepthText (r.nullDepthDb);

    juce::StringArray matched;
    if (v.matched)
        matched.add (juce::String (r.gainDb, 1) + " dB level match");
    if (r.polarityInverted)
        matched.add ("a polarity flip");
    const juce::String after = matched.isEmpty() ? juce::String()
                                                 : ", after a " + matched.joinIntoString (" and ");

    if (v.level == NullVerdict::identical)
    {
        h.text = "Nulls to " + num + "  -  Post is identical to Pre" + after;
        h.topic = help::Topic::nullDeep;
        return h;
    }
    // Where the plugin changes the sound most: the shallowest band.
    const int worst = v.worst;
    const juce::String where = worst >= 0 ? juce::String ("; most in the ") + NullEngine::kBandNames[worst]
                                            + " (" + juce::String (juce::roundToInt (r.bandDepthDb[(size_t) worst])) + " dB)"
                                          : juce::String();
    if (v.level == NullVerdict::transparent)
    {
        h.text = "Nulls to " + num + "  -  practically no change, unlikely to be heard on a mix" + after;
        h.topic = help::Topic::nullDeep;
    }
    else if (v.level == NullVerdict::subtle)
    {
        h.text = "Nulls to " + num + "  -  a small change" + after + where;
        h.topic = help::Topic::nullSmall;
    }
    else
    {
        h.text = "Nulls only to " + num + "  -  the plugin clearly changes the sound" + after + where;
        h.topic = help::Topic::nullClear;
    }
    return h;
}

// The headline for one reading on its own, with nothing shown before.
inline NullHeadline nullHeadline (const NullEngine::Result& r)
{
    return nullHeadline (r, NullVerdict::next ({}, r));
}

// What you'll hear in the difference, in plain words: nothing
// for a deep null, where it holds only what the plugin adds.
inline juce::String nullListenNote (NullEngine::Depth d)
{
    switch (d)
    {
        case NullEngine::Depth::Compressing:
            return "This plugin keeps changing the level, so most of the song is in the difference, not just what it adds.";
        case NullEngine::Depth::Shallow:
            return "The plugin changes a lot here, so most of the song comes through in the difference.";
        case NullEngine::Depth::Deep:
            break;
    }
    return {};
}

// Solo is playing next to nothing under this, whatever the null's average
// still says: well past the shallow edge, so a null near it doesn't flicker.
static constexpr float kSoloQuietDb = (float) -NullEngine::kShallowNullDb - 10.0f;

// The same while the difference plays: said in terms of what is heard, so a
// Solo that sounds like the whole song reads as a shallow null, not as a
// switch that did nothing. Ends with the depth, next to the buttons.
inline juce::String nullSoloCue (NullEngine::Depth d, double depthDb)
{
    const auto cue = [&] (const char* why)
    {
        return juce::String ("The difference holds most of the song: ") + why + ", so it nulls only to " + nullDepthText (depthDb) + ".";
    };
    switch (d)
    {
        case NullEngine::Depth::Compressing: return cue ("the plugin keeps changing the level");
        case NullEngine::Depth::Shallow:     return cue ("the plugin changes a lot");
        case NullEngine::Depth::Deep:        break;
    }
    return {};
}

} // namespace scope
