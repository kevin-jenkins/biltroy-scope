/*
  ==============================================================================
    Biltroy Scope  -  Views/StereoVerdict.h

    The Stereo tab's verdict edges, with hysteresis (VerdictEdge.h): whether
    the width changed, and whether the output is at risk in mono.
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"

namespace scope
{
struct StereoVerdict
{
    static constexpr float kWidthEdgeDb      = 1.0f;    // a width change under it is "unchanged"
    static constexpr float kWidthMarginDb    = 0.25f;
    static constexpr float kCorrEdge         = 0.0f;    // correlation under it: out of phase
    static constexpr float kCorrMargin       = 0.05f;
    static constexpr float kMonoLossEdgeDb   = 3.0f;    // dB lost when summed to mono
    static constexpr float kMonoLossMarginDb = 0.5f;
    static constexpr float kMonoDropEdgeDb   = 1.0f;    // more than Pre loses
    static constexpr float kMonoDropMarginDb = 0.25f;

    struct Reading
    {
        float widthChangeDb = 0.0f;   // Post's broadband width minus Pre's
        float corrPost      = 1.0f;   // Post's broadband correlation
        float monoLossPostDb = 0.0f;  // dB Post changes by when summed (negative: lost)
        float monoDropDb    = 0.0f;   // how much more Post loses than Pre
    };

    int  width = 0;              // +1 wider, -1 narrower, 0 unchanged
    bool outOfPhase = false, monoLoss = false, monoDrop = false;
    bool primed = false;         // judged once: the bands count

    bool warns() const { return outOfPhase || (monoLoss && monoDrop); }

    static StereoVerdict next (const StereoVerdict& was, const Reading& r)
    {
        using namespace verdict;
        const bool p = was.primed;
        StereoVerdict v;
        v.width      = side (p, was.width, r.widthChangeDb, kWidthEdgeDb, kWidthMarginDb);
        v.outOfPhase = beyond (p, was.outOfPhase, -r.corrPost, -kCorrEdge, kCorrMargin);
        v.monoLoss   = beyond (p, was.monoLoss, -r.monoLossPostDb, kMonoLossEdgeDb, kMonoLossMarginDb);
        v.monoDrop   = beyond (p, was.monoDrop, r.monoDropDb, kMonoDropEdgeDb, kMonoDropMarginDb);
        v.primed     = true;
        return v;
    }
};
} // namespace scope
