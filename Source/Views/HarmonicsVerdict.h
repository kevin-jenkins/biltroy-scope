/*
  ==============================================================================
    Biltroy Scope  -  Views/HarmonicsVerdict.h

    The Harmonics tab's verdict edges, with hysteresis (VerdictEdge.h): which
    harmonic leads (even or odd), kept until another is clearly louder;
    whether any harmonics are added at all (the 0.01% "Clean" edge); and how
    audible the aliasing is (analysis::audibilityOf's -75 and -60 dB edges).
  ==============================================================================
*/

#pragma once

#include "VerdictEdge.h"
#include "Engines/Analysis.h"
#include <array>
#include <cmath>

namespace scope
{
struct HarmonicsVerdict
{
    using Audibility = analysis::AliasAudibility;
    static constexpr int   kNum = analysis::Harmonics::kNum;   // H1..H8
    static constexpr float kLeadMarginDb    = 2.0f;     // another harmonic louder by this leads
    static constexpr float kCleanThdPct     = 0.01f;    // under it: clean
    static constexpr float kCleanThdMargin  = 0.002f;
    static constexpr float kAddedThdPct     = 0.005f;   // or added under it: clean
    static constexpr float kAddedThdMargin  = 0.001f;
    static constexpr float kAliasMarginDb   = 2.0f;
    // Under it, as the hero shows the THD, the sentence calls the harmonics
    // usually subtle; the claim comes back only the margin under it.
    static constexpr float kSubtleThdPct    = 1.0f;
    static constexpr float kSubtleMarginPct = 0.1f;

    struct Reading
    {
        std::array<double, kNum> amp {};   // the output's harmonics, linear; 0: not measurable
        float thdPostPct  = 0.0f;
        float addedPct    = 0.0f;          // the output's THD over the input's
        analysis::AudibleAlias alias;      // the engine's verdict on the plugin's aliasing
        float heroPct     = 0.0f;          // the THD as the hero shows it, %; 0 when it shows dB
    };

    int  lead = -1;                  // index into amp of the loudest of H2..H8, -1: none
    bool distorts = false;           // harmonics are added: not "Clean"
    bool overThd = false, overAdded = false;
    Audibility alias = Audibility::None;
    bool subtle = false;             // "usually subtle under 1%"
    bool primed = false;

    // The harmonic number that leads (2 for the 2nd), 0 for none.
    int leadHarmonic() const { return lead + 1; }

    static HarmonicsVerdict next (const HarmonicsVerdict& was, const Reading& r)
    {
        using namespace verdict;
        const bool p = was.primed;
        HarmonicsVerdict v;
        v.lead      = nextLead (was, r.amp);
        v.overThd   = past (p, was.overThd,   r.thdPostPct, kCleanThdPct, kCleanThdMargin);
        v.overAdded = past (p, was.overAdded, r.addedPct,   kAddedThdPct, kAddedThdMargin);
        v.distorts  = v.overThd && v.overAdded;
        v.alias     = nextAlias (was, r.alias);
        v.subtle    = claimUnder (p, was.subtle, r.heroPct, kSubtleThdPct, kSubtleMarginPct);
        v.primed    = true;
        return v;
    }

private:
    // Of H2..H8 (amp[1..]): the loudest, the one shown kept while within the margin.
    static int nextLead (const HarmonicsVerdict& was, const std::array<double, kNum>& amp)
    {
        std::array<float, kNum - 1> db {};
        std::array<bool,  kNum - 1> valid {};
        for (int h = 1; h < kNum; ++h)
        {
            valid[(size_t) h - 1] = amp[(size_t) h] > 0.0;
            db[(size_t) h - 1] = valid[(size_t) h - 1] ? (float) (20.0 * std::log10 (amp[(size_t) h])) : 0.0f;
        }
        const int shown = was.primed && was.lead >= 1 ? was.lead - 1 : -1;
        const int best = verdict::largest (shown, db, valid, was.primed ? kLeadMarginDb : 0.0f);
        return best < 0 ? 1 : best + 1;   // none measurable: the 2nd, as the tab always named
    }

    // The engine's edges on the fold's level, each with its band. Verdicts
    // not made from a level (none, above hearing) pass as they are.
    static Audibility nextAlias (const HarmonicsVerdict& was, const analysis::AudibleAlias& a)
    {
        using verdict::past;
        using verdict::beyond;
        const bool fromLevel = a.level == Audibility::Inaudible || a.level == Audibility::MayBeAudible
                            || a.level == Audibility::LikelyAudible;
        if (! fromLevel) return a.level;
        const bool p = was.primed;
        const auto db = (float) a.dbUnderTone;
        if (beyond (p, was.alias == Audibility::LikelyAudible, db, (float) analysis::kAliasLikelyAudibleDb, kAliasMarginDb))
            return Audibility::LikelyAudible;
        const bool wasAtLeastMay = was.alias == Audibility::MayBeAudible || was.alias == Audibility::LikelyAudible;
        if (past (p, wasAtLeastMay, db, (float) analysis::kAliasMayBeAudibleDb, kAliasMarginDb))
            return Audibility::MayBeAudible;
        return Audibility::Inaudible;
    }
};
} // namespace scope
