/*
  ==============================================================================
    Biltroy Scope  -  Views/EqCurveVerdict.h

    The EQ curve tab's verdict edges, with hysteresis (VerdictEdge.h): for
    each curve, whether it boosts or cuts by kEdgeDb or more (under both it
    is "flat"); and whether the biggest change, the hero, is a boost or a
    cut, kept until the other is clearly bigger.
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"
#include <algorithm>
#include <array>

namespace scope
{
struct EqCurveVerdict
{
    static constexpr float kEdgeDb        = 0.5f;   // a boost or cut under it: flat
    static constexpr float kEdgeMarginDb  = 0.15f;
    static constexpr float kBiggestMarginDb = 0.5f; // the other side bigger by this takes the hero

    struct Reading
    {
        std::array<float, 2> boostDb {};   // each curve's biggest boost (its highest point), dB
        std::array<float, 2> cutDb {};     // and its biggest cut (its lowest point), dB, negative
        std::array<bool, 2>  measured {};  // the curve was judged
    };

    std::array<bool, 2> boosts {}, cuts {};
    bool biggestIsBoost = true;
    bool primed = false;

    static EqCurveVerdict next (const EqCurveVerdict& was, const Reading& r)
    {
        using namespace verdict;
        const bool p = was.primed;
        EqCurveVerdict v;
        float boost = 0.0f, cut = 0.0f;
        for (size_t i = 0; i < 2; ++i)
        {
            v.boosts[i] = past (p, was.boosts[i],  r.boostDb[i], kEdgeDb, kEdgeMarginDb);
            v.cuts[i]   = past (p, was.cuts[i],   -r.cutDb[i],   kEdgeDb, kEdgeMarginDb);
            if (! r.measured[i]) continue;
            boost = std::max (boost, r.boostDb[i]);
            cut   = std::max (cut, -r.cutDb[i]);
        }
        const int shown = p ? (was.biggestIsBoost ? 0 : 1) : -1;
        v.biggestIsBoost = largest (shown, std::array<float, 2> { boost, cut }, { true, true },
                                    p ? kBiggestMarginDb : 0.0f) == 0;
        v.primed = true;
        return v;
    }
};
} // namespace scope
