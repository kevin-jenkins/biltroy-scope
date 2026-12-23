/*
  ==============================================================================
    Biltroy Scope  -  Views/DynamicsVerdict.h

    The Dynamics tab's verdict edges, with hysteresis (VerdictEdge.h):
    whether the plugin turns the level down, whether its output ends up
    louder or quieter than its input, and what a cut means for a mix (firm
    on the peaks, gentle on average).
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"

namespace scope
{
struct DynamicsVerdict
{
    // A cut of either counts as turning down: under both, "no drop".
    static constexpr float kAverageCutEdgeDb = 0.5f;   // the average cut, dB
    static constexpr float kPeakCutEdgeDb    = 1.0f;   // the peak hold, dB
    static constexpr float kCutMarginDb      = 0.2f;
    static constexpr float kLevelEdgeDb      = 0.5f;   // output louder or quieter than input
    static constexpr float kLevelMarginDb    = 0.2f;
    // A cut's meaning: firm from kFirmPeakCutDb on peaks, gentle under
    // kGentleAverageCutDb on average, judged as the sentence shows them:
    // the peak cut to twice kMeaningMarginDb (ViewTheme), the average to twice
    // kAverageRoundingDb. So each edge sits where the shown number reaches it;
    // a claim comes back only kMeaningMarginDb past it (verdict::claimFrom).
    static constexpr float kFirmPeakCutDb      = 6.0f;
    static constexpr float kGentleAverageCutDb = 3.0f;
    static constexpr float kMeaningMarginDb    = 0.25f;
    static constexpr float kAverageRoundingDb  = 0.05f;

    struct Reading
    {
        float averageCutDb = 0.0f;   // dB turned down on average (positive: a cut)
        float peakCutDb    = 0.0f;   // dB at the peak hold
        float levelDb      = 0.0f;   // output level minus input level
    };

    bool averageCut = false, peakCut = false;
    bool firm = false;            // firm on the peaks
    bool gentleAverage = false;   // little enough on average to be gentle leveling
    int  level  = 0;        // +1 louder, -1 quieter, 0 about the same
    bool primed = false;

    bool cuts() const { return averageCut || peakCut; }
    bool gentle() const { return ! firm && gentleAverage; }

    static DynamicsVerdict next (const DynamicsVerdict& was, const Reading& r)
    {
        using namespace verdict;
        const bool p = was.primed;
        DynamicsVerdict v;
        v.averageCut = past (p, was.averageCut, r.averageCutDb, kAverageCutEdgeDb, kCutMarginDb);
        v.peakCut    = past (p, was.peakCut,    r.peakCutDb,    kPeakCutEdgeDb,    kCutMarginDb);
        v.level      = side (p, was.level, r.levelDb, kLevelEdgeDb, kLevelMarginDb);
        v.firm          = claimFrom  (p, was.firm, r.peakCutDb, kFirmPeakCutDb - kMeaningMarginDb, kMeaningMarginDb);
        v.gentleAverage = claimUnder (p, was.gentleAverage, r.averageCutDb,
                                      kGentleAverageCutDb - kAverageRoundingDb, kMeaningMarginDb);
        v.primed     = true;
        return v;
    }
};
} // namespace scope
