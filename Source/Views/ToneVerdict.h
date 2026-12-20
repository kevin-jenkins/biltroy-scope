/*
  ==============================================================================
    Biltroy Scope  -  Views/ToneVerdict.h

    The Tone tab's verdict edges, with hysteresis (VerdictEdge.h): which bands
    changed by kEdgeDb or more, and which band changed most (the hero), kept
    until another clearly changed more.
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"
#include "Engines/Analysis.h"
#include <array>
#include <cmath>

namespace scope
{
struct ToneVerdict
{
    static constexpr float kEdgeDb          = 1.0f;   // a band within it is unchanged
    static constexpr float kEdgeMarginDb    = 0.25f;
    static constexpr float kBiggestMarginDb = 0.5f;   // another band changed more by this takes the hero

    using Bands = std::array<analysis::ToneBand, 3>;

    std::array<int, 3> side {};   // per band: +1 louder, -1 quieter, 0 unchanged
    int  biggest = -1;            // the band changed most, -1: none valid
    bool primed = false;

    static ToneVerdict next (const ToneVerdict& was, const Bands& bands)
    {
        const bool p = was.primed;
        ToneVerdict v;
        std::array<float, 3> size {};
        std::array<bool, 3>  valid {};
        for (size_t i = 0; i < bands.size(); ++i)
        {
            valid[i] = comparable (bands[i]);
            size[i]  = std::abs (bands[i].changeDb);
            v.side[i] = valid[i] ? verdict::side (p, was.side[i], bands[i].changeDb, kEdgeDb, kEdgeMarginDb) : 0;
        }
        v.biggest = verdict::largest (p ? was.biggest : -1, size, valid, p ? kBiggestMarginDb : 0.0f);
        v.primed  = true;
        return v;
    }

    // A band whose change means something: neither content added nor too quiet to compare.
    static bool comparable (const analysis::ToneBand& b) { return b.valid && ! b.contentAdded && ! b.tooQuiet; }
};
} // namespace scope
