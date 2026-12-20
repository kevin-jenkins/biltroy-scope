/*
  ==============================================================================
    Biltroy Scope  -  Views/WaveformVerdict.h

    The Waveform tab's verdict edges, with hysteresis (VerdictEdge.h): the
    shape change (analysis::classifyShape's edges), the level change, and
    clipping. Each new loudest moment (every LoudestMoment::kRefreshMs) is a
    fresh few milliseconds of music, so a reading near an edge would change
    the verdict with every one.
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"
#include "Engines/Analysis.h"
#include <cmath>

namespace scope
{
struct WaveformVerdict
{
    using ShapeChange = analysis::ShapeChange;
    static constexpr float kFlatMargin     = 0.05f;    // of the cycle held at the peak
    static constexpr float kCrestMarginDb  = 0.15f;
    static constexpr float kLevelEdgeDb    = 0.5f;     // "just N dB quieter / louder"
    static constexpr float kLevelMarginDb  = 0.2f;
    static constexpr float kClipOnPeak     = 0.999f;   // Post's peak, full scale 1: clipping from here,
    static constexpr float kClipOffPeak    = 0.991f;   // until it falls to here

    struct Reading
    {
        analysis::Shape pre, post;
        float levelDb = 0.0f;   // Post's RMS over Pre's
    };

    ShapeChange shape = ShapeChange::Unchanged;
    int  level = 0;           // +1 louder, -1 quieter, 0 about the same
    bool clipping = false;
    bool primed = false;

    static WaveformVerdict next (const WaveformVerdict& was, const Reading& r)
    {
        using namespace verdict;
        const bool p = was.primed;
        WaveformVerdict v;
        v.shape    = nextShape (was, r);
        v.level    = side (p, was.level, r.levelDb, kLevelEdgeDb, kLevelMarginDb);
        v.clipping = p && was.clipping ? r.post.peak > kClipOffPeak : r.post.peak >= kClipOnPeak;
        v.primed   = true;
        return v;
    }

private:
    // classifyShape's order and edges, each with its band: the shape shown
    // stays while its reading is within the band of its edge.
    static ShapeChange nextShape (const WaveformVerdict& was, const Reading& r)
    {
        using verdict::beyond;
        const bool p = was.primed;
        const float flatRise   = r.post.flat - r.pre.flat;
        const float crestDelta = r.post.crestDb - r.pre.crestDb;
        auto shown = [&] (ShapeChange c) { return was.shape == c; };
        if (beyond (p, shown (ShapeChange::HardClip), flatRise, analysis::kHardClipFlatRise, kFlatMargin))
            return ShapeChange::HardClip;
        if (beyond (p, shown (ShapeChange::Rounded), -crestDelta, analysis::kRoundedCrestDb, kCrestMarginDb))
            return ShapeChange::Rounded;
        if (beyond (p, shown (ShapeChange::Sharper), crestDelta, analysis::kSharperCrestDb, kCrestMarginDb))
            return ShapeChange::Sharper;
        return ShapeChange::Unchanged;
    }
};
} // namespace scope
