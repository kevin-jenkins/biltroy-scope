/*
  ==============================================================================
    Biltroy Scope  -  Views/TransferVerdict.h

    The Compression tab's verdict edge, with hysteresis (VerdictEdge.h): what
    the ratio means for a mix (gentle, firm, like a limiter). The curve keeps
    averaging over each ramp, so its ratio moves a little; each meaning is a
    claim about the ratio the sentence shows beside it, so it goes as soon as
    the ratio leaves its range and comes back only a margin inside it.
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"
#include <cmath>

namespace scope
{
struct TransferVerdict
{
    // Gentle under kFirmRatio, firm under kLimiterRatio, like a limiter from there (x:1).
    static constexpr double kFirmRatio          = 3.0;
    static constexpr double kLimiterRatio       = 8.0;
    static constexpr float  kFirmRatioMargin    = 0.2f;
    static constexpr float  kLimiterRatioMargin = 0.5f;

    enum class Meaning { none, gentle, firm, limiter };

    bool gentle = false, firm = false, limiter = false;
    bool primed = false;

    // The ratio as the sentence shows it, to a tenth.
    static double shown (double ratio) { return std::round (ratio * 10.0) / 10.0; }

    Meaning meaning() const
    {
        return gentle ? Meaning::gentle : firm ? Meaning::firm : limiter ? Meaning::limiter : Meaning::none;
    }

    static TransferVerdict next (const TransferVerdict& was, double ratio)
    {
        using namespace verdict;
        const bool  p = was.primed;
        const float r = (float) shown (ratio);
        const float firmAt = (float) kFirmRatio, limiterAt = (float) kLimiterRatio;
        TransferVerdict v;
        v.gentle  = claimUnder (p, was.gentle, r, firmAt, kFirmRatioMargin);
        v.firm    = claimFrom  (p, was.firm, r, firmAt, kFirmRatioMargin)
                 && claimUnder (p, was.firm, r, limiterAt, kLimiterRatioMargin);
        v.limiter = claimFrom  (p, was.limiter, r, limiterAt, kLimiterRatioMargin);
        v.primed  = true;
        return v;
    }
};
} // namespace scope
