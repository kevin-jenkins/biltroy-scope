// The headline verdicts' hysteresis (Views/VerdictEdge.h and each tab's
// *Verdict.h): a reading driven back and forth across an edge, inside its
// band, keeps the verdict it had; one that crosses clearly past changes it.
// Each "keeps" check fails with its tab's margin set to 0.

#include "doctest.h"
#include "Views/VerdictEdge.h"
#include "Views/StereoVerdict.h"
#include "Views/DynamicsVerdict.h"
#include "Views/WaveformVerdict.h"
#include "Views/NullHeadline.h"
#include "Views/HarmonicsVerdict.h"
#include "Views/EqCurveVerdict.h"
#include "Views/ToneVerdict.h"
#include "Views/TransferVerdict.h"
#include "Views/ViewTheme.h"

#include <cmath>
#include <initializer_list>

namespace
{
// Feeds each reading in turn to `next`, from `v`, and returns where it ends.
template <typename V, typename R>
V drive (V v, std::initializer_list<R> readings)
{
    for (const auto& r : readings) v = V::next (v, r);
    return v;
}
} // namespace

TEST_CASE ("Verdict edges: past() needs the margin to cross and to come back; the first reading takes the edge")
{
    using scope::verdict::past;
    CHECK (past (false, false, 1.0f, 1.0f, 0.25f));          // nothing shown yet: the plain edge
    CHECK_FALSE (past (true, false, 1.2f, 1.0f, 0.25f));     // inside the band: stays below
    CHECK (past (true, false, 1.25f, 1.0f, 0.25f));
    CHECK (past (true, true, 0.8f, 1.0f, 0.25f));            // inside the band: stays past
    CHECK_FALSE (past (true, true, 0.75f, 1.0f, 0.25f));
}

TEST_CASE ("Verdict edges: a claim goes as soon as its number is back over the edge, and comes again only past the margin")
{
    using scope::verdict::claimFrom;
    using scope::verdict::claimUnder;
    CHECK (claimFrom (false, false, 6.0f, 6.0f, 0.5f));          // nothing shown yet: the plain edge
    CHECK_FALSE (claimFrom (false, false, 5.9f, 6.0f, 0.5f));
    CHECK_FALSE (claimFrom (true, true, 5.9f, 6.0f, 0.5f));      // shown: goes at once under the edge
    CHECK_FALSE (claimFrom (true, false, 6.4f, 6.0f, 0.5f));     // not shown: needs the margin past it
    CHECK (claimFrom (true, false, 6.5f, 6.0f, 0.5f));
    CHECK (claimFrom (true, true, 6.0f, 6.0f, 0.5f));

    CHECK (claimUnder (false, false, 0.99f, 1.0f, 0.1f));
    CHECK_FALSE (claimUnder (false, false, 1.0f, 1.0f, 0.1f));
    CHECK_FALSE (claimUnder (true, true, 1.0f, 1.0f, 0.1f));
    CHECK_FALSE (claimUnder (true, false, 0.95f, 1.0f, 0.1f));
    CHECK (claimUnder (true, false, 0.9f, 1.0f, 0.1f));
    CHECK (claimUnder (true, true, 0.99f, 1.0f, 0.1f));
}

TEST_CASE ("Verdict edges: largest() keeps the winner until another beats it by the margin")
{
    using scope::verdict::largest;
    const std::array<bool, 3> all { true, true, true };
    CHECK (largest<3> (-1, { 1.0f, 3.0f, 2.0f }, all, 1.0f) == 1);
    CHECK (largest<3> (2, { 1.0f, 2.9f, 2.0f }, all, 1.0f) == 2);     // 0.9 louder: kept
    CHECK (largest<3> (2, { 1.0f, 3.1f, 2.0f }, all, 1.0f) == 1);     // 1.1 louder: taken
    CHECK (largest<3> (1, { 1.0f, 3.0f, 2.0f }, { true, false, true }, 1.0f) == 2);   // the winner gone
    CHECK (largest<3> (0, { 1.0f, 3.0f, 2.0f }, { false, false, false }, 1.0f) == -1);
}

TEST_CASE ("Verdict edges: a reading exactly on an edge the old verdict passed only strictly isn't past it")
{
    using S = scope::StereoVerdict;
    S::Reading onEdge; onEdge.corrPost = 0.0f; onEdge.monoLossPostDb = -3.0f; onEdge.monoDropDb = 2.0f;
    CHECK_FALSE (S::next ({}, onEdge).warns());   // correlation 0, a 3 dB loss: as before, safe

    using W = scope::WaveformVerdict;
    W::Reading w; w.pre.crestDb = 0.4f; w.post.crestDb = 0.0f; w.post.peak = 0.997f;   // exactly -0.4f apart
    const auto wv = W::next ({}, w);
    CHECK (wv.shape == scope::analysis::ShapeChange::Unchanged);   // a crest exactly 0.4 dB lower
    CHECK_FALSE (wv.clipping);                                      // under 0.999: not clipping, first reading or not
    w.post.peak = 0.999f;
    CHECK (W::next ({}, w).clipping);

    using H = scope::HarmonicsVerdict;
    H::Reading h; h.amp[0] = 1.0; h.thdPostPct = h.addedPct = 1.0f;
    h.alias.level = scope::analysis::audibilityOf (-60.0); h.alias.dbUnderTone = -60.0;
    CHECK (H::next ({}, h).alias == scope::analysis::AliasAudibility::MayBeAudible);
}

TEST_CASE ("Stereo verdict: the width change near 1 dB keeps its words")
{
    using V = scope::StereoVerdict;
    auto r = [] (float d) { V::Reading x; x.widthChangeDb = d; return x; };
    auto v = drive<V, V::Reading> ({}, { r (0.0f), r (1.3f) });
    CHECK (v.width == 1);
    v = drive (v, { r (0.9f), r (1.1f), r (0.8f), r (1.0f) });
    CHECK (v.width == 1);                                   // "Wider", not back to "unchanged"
    v = drive (v, { r (0.7f) });
    CHECK (v.width == 0);
    v = drive (v, { r (1.1f), r (0.9f), r (1.2f) });
    CHECK (v.width == 0);                                   // "unchanged" holds as well
    v = drive (v, { r (-0.9f), r (-1.2f), r (-0.8f) });
    CHECK (v.width == 0);
}

TEST_CASE ("Stereo verdict: the mono warning near its edges doesn't blink")
{
    using V = scope::StereoVerdict;
    auto r = [] (float corr, float loss, float drop) { V::Reading x; x.corrPost = corr; x.monoLossPostDb = loss; x.monoDropDb = drop; return x; };
    auto v = drive<V, V::Reading> ({}, { r (-0.1f, 0.0f, 0.0f) });
    CHECK (v.warns());
    v = drive (v, { r (0.03f, 0.0f, 0.0f), r (-0.02f, 0.0f, 0.0f), r (0.04f, 0.0f, 0.0f) });
    CHECK (v.warns());
    v = drive (v, { r (0.06f, 0.0f, 0.0f) });
    CHECK_FALSE (v.warns());
    // Lost in mono: -3 dB, more than a dB worse than going in.
    v = drive (v, { r (0.5f, -4.0f, 2.0f) });
    CHECK (v.warns());
    v = drive (v, { r (0.5f, -2.7f, 2.0f), r (0.5f, -3.2f, 0.9f), r (0.5f, -2.6f, 0.8f) });
    CHECK (v.warns());
    v = drive (v, { r (0.5f, -2.4f, 2.0f) });
    CHECK_FALSE (v.warns());
}

TEST_CASE ("Dynamics verdict: the peak hold decaying past -1 dB doesn't flip 'No drop' back and forth")
{
    using V = scope::DynamicsVerdict;
    auto r = [] (float avg, float peak, float level = 0.0f) { return V::Reading { avg, peak, level }; };
    auto v = drive<V, V::Reading> ({}, { r (0.1f, 1.5f) });
    CHECK (v.cuts());
    v = drive (v, { r (0.1f, 0.9f), r (0.1f, 1.1f), r (0.1f, 0.85f) });
    CHECK (v.cuts());
    v = drive (v, { r (0.1f, 0.7f) });
    CHECK_FALSE (v.cuts());
    v = drive (v, { r (0.6f, 0.7f), r (0.4f, 0.7f), r (0.65f, 0.7f) });   // the average near 0.5
    CHECK_FALSE (v.cuts());
}

TEST_CASE ("Dynamics verdict: 'louder' and 'quieter' near 0.5 dB come and go only past the band")
{
    using V = scope::DynamicsVerdict;
    auto r = [] (float level) { return V::Reading { 0.0f, 0.0f, level }; };
    auto v = drive<V, V::Reading> ({}, { r (0.8f) });
    CHECK (v.level == 1);
    v = drive (v, { r (0.4f), r (0.6f), r (0.35f) });
    CHECK (v.level == 1);
    v = drive (v, { r (0.25f) });
    CHECK (v.level == 0);
    v = drive (v, { r (-0.6f), r (-0.4f) });
    CHECK (v.level == 0);
}

TEST_CASE ("Dynamics verdict: 'firm' and 'gentle' near their edges never contradict the number shown, nor blink")
{
    using V = scope::DynamicsVerdict;
    auto r = [] (float avg, float peak) { return V::Reading { avg, peak, 0.0f }; };
    auto shown = [] (float db) { return ViewTheme::fmtSentenceDb (db).getFloatValue(); };

    // The peak cut back and forth across where the sentence shows 6.0: firm
    // only while it shows 6.0 or more; once gone, back only from 6.0 itself.
    auto v = drive<V, V::Reading> ({}, { r (4.0f, 6.1f) });
    REQUIRE (v.firm);
    bool flips = false, was = v.firm;
    for (float peak : { 5.7f, 5.8f, 5.7f, 5.8f, 5.7f, 5.8f })
    {
        v = drive (v, { r (4.0f, peak) });
        CHECK ((! v.firm || shown (peak) >= V::kFirmPeakCutDb));
        flips = flips || (v.firm != was && was == false);
        was = v.firm;
    }
    CHECK_FALSE (v.firm);
    CHECK_FALSE (flips);   // gone under 5.75, it stays gone at 5.8
    v = drive (v, { r (4.0f, 6.0f) });
    CHECK (v.firm);

    // The average back and forth across where it shows 3.0: gentle only
    // while it shows under 3; once gone, back only from 2.7.
    v = drive<V, V::Reading> ({}, { r (2.0f, 4.0f) });
    REQUIRE (v.gentle());
    for (float avg : { 2.94f, 2.96f, 2.9f, 2.8f, 2.72f })
    {
        v = drive (v, { r (avg, 4.0f) });
        CHECK ((! v.gentle() || juce::String (avg, 1).getFloatValue() < V::kGentleAverageCutDb));
    }
    CHECK_FALSE (v.gentle());   // 2.8 is under 3, but within the band it stays away
    v = drive (v, { r (2.69f, 4.0f) });
    CHECK (v.gentle());
    v = drive (v, { r (2.5f, 6.0f) });   // firm wins over gentle
    CHECK_FALSE (v.gentle());
}

TEST_CASE ("Waveform verdict: each new moment near an edge keeps the shape, the level and the clip warning")
{
    using V = scope::WaveformVerdict;
    using S = scope::analysis::ShapeChange;
    auto r = [] (float crestDelta, float flatRise = 0.0f, float peak = 0.5f, float levelDb = 0.0f)
    {
        V::Reading x;
        x.pre.crestDb = 3.0f;  x.post.crestDb = 3.0f + crestDelta;
        x.pre.flat = 0.0f;     x.post.flat = flatRise;
        x.post.peak = peak;
        x.levelDb = levelDb;
        return x;
    };
    auto v = drive<V, V::Reading> ({}, { r (-0.6f) });
    CHECK (v.shape == S::Rounded);
    v = drive (v, { r (-0.35f), r (-0.45f), r (-0.3f) });
    CHECK (v.shape == S::Rounded);
    v = drive (v, { r (-0.2f) });
    CHECK (v.shape == S::Unchanged);
    v = drive (v, { r (-0.5f), r (-0.3f) });
    CHECK (v.shape == S::Unchanged);

    v = drive (v, { r (0.0f, 0.25f) });
    CHECK (v.shape == S::HardClip);
    v = drive (v, { r (0.0f, 0.12f), r (-0.6f, 0.14f) });   // still clipped, though rounder
    CHECK (v.shape == S::HardClip);

    v = drive (v, { r (0.0f, 0.0f, 1.0f) });
    CHECK (v.clipping);
    v = drive (v, { r (0.0f, 0.0f, 0.996f), r (0.0f, 0.0f, 0.993f) });
    CHECK (v.clipping);
    v = drive (v, { r (0.0f, 0.0f, 0.98f) });
    CHECK_FALSE (v.clipping);

    v = drive (v, { r (0.0f, 0.0f, 0.5f, -0.8f) });
    CHECK (v.level == -1);
    v = drive (v, { r (0.0f, 0.0f, 0.5f, -0.4f), r (0.0f, 0.0f, 0.5f, -0.6f), r (0.0f, 0.0f, 0.5f, -0.35f) });
    CHECK (v.level == -1);
}

TEST_CASE ("Null verdict: the depth near -60 dB, the worst band and the level match keep their words")
{
    using V = scope::NullVerdict;
    auto r = [] (double depth, std::array<double, 3> bands = { -50.0, -60.0, -70.0 }, double gain = 0.0)
    {
        scope::NullEngine::Result x;
        x.frames = 10; x.signalPresent = true;
        x.nullDepthDb = depth; x.bandDepthDb = bands; x.bandValid = { true, true, true };
        x.gainDb = gain;
        return x;
    };
    auto v = drive<V, scope::NullEngine::Result> ({}, { r (-62.0) });
    CHECK (v.level == V::transparent);
    v = drive (v, { r (-59.5), r (-60.5), r (-59.2) });
    CHECK (v.level == V::transparent);
    v = drive (v, { r (-58.8) });
    CHECK (v.level == V::subtle);
    v = drive (v, { r (-60.5), r (-59.5) });
    CHECK (v.level == V::subtle);
    CHECK (scope::nullHeadline (r (-60.5), v).text.contains ("a small change"));

    CHECK (v.worst == 0);   // Lows, at -50, the shallowest
    v = drive (v, { r (-40.0, { -49.0, -51.0, -70.0 }), r (-40.0, { -50.0, -48.0, -70.0 }) });
    CHECK (v.worst == 0);   // Mids 2 dB shallower at most: Lows still named
    v = drive (v, { r (-40.0, { -50.0, -46.0, -70.0 }) });
    CHECK (v.worst == 1);

    v = drive (v, { r (-40.0, {}, 0.08) });
    CHECK (v.matched);
    v = drive (v, { r (-40.0, {}, 0.04), r (-40.0, {}, 0.06), r (-40.0, {}, 0.035) });
    CHECK (v.matched);
    v = drive (v, { r (-40.0, {}, 0.02) });
    CHECK_FALSE (v.matched);
}

TEST_CASE ("Harmonics verdict: close 2nd and 3rd, the Clean edge and the alias warning keep their words")
{
    using V = scope::HarmonicsVerdict;
    using A = scope::analysis::AliasAudibility;
    auto r = [] (double h2Db, double h3Db, float thd = 1.0f, double aliasDb = -300.0)
    {
        V::Reading x;
        x.amp[0] = 1.0;
        x.amp[1] = std::pow (10.0, h2Db / 20.0);
        x.amp[2] = std::pow (10.0, h3Db / 20.0);
        x.thdPostPct = thd; x.addedPct = thd;
        if (aliasDb > -300.0) { x.alias.level = scope::analysis::audibilityOf (aliasDb); x.alias.dbUnderTone = aliasDb; }
        return x;
    };
    auto v = drive<V, V::Reading> ({}, { r (-60.0, -61.0) });
    CHECK (v.leadHarmonic() == 2);
    v = drive (v, { r (-60.0, -59.0), r (-60.0, -61.5), r (-61.0, -59.5) });
    CHECK (v.leadHarmonic() == 2);                          // "even, warm" holds
    v = drive (v, { r (-61.0, -58.5) });
    CHECK (v.leadHarmonic() == 3);

    v = drive (v, { r (-60.0, -70.0, 0.02f) });
    CHECK (v.distorts);
    v = drive (v, { r (-60.0, -70.0, 0.0095f), r (-60.0, -70.0, 0.0105f), r (-60.0, -70.0, 0.009f) });
    CHECK (v.distorts);                                     // not "Clean" yet
    v = drive (v, { r (-60.0, -70.0, 0.007f) });
    CHECK_FALSE (v.distorts);
    v = drive (v, { r (-60.0, -70.0, 0.0105f), r (-60.0, -70.0, 0.0095f) });
    CHECK_FALSE (v.distorts);

    v = drive (v, { r (-60.0, -70.0, 1.0f, -55.0) });
    CHECK (v.alias == A::LikelyAudible);
    v = drive (v, { r (-60.0, -70.0, 1.0f, -61.0), r (-60.0, -70.0, 1.0f, -59.0), r (-60.0, -70.0, 1.0f, -61.5) });
    CHECK (v.alias == A::LikelyAudible);
    v = drive (v, { r (-60.0, -70.0, 1.0f, -63.0) });
    CHECK (v.alias == A::MayBeAudible);
    v = drive (v, { r (-60.0, -70.0, 1.0f, -76.0), r (-60.0, -70.0, 1.0f, -74.0) });
    CHECK (v.alias == A::MayBeAudible);
    v = drive (v, { r (-60.0, -70.0, 1.0f, -78.0) });
    CHECK (v.alias == A::Inaudible);
}

TEST_CASE ("Harmonics verdict: 'usually subtle under 1%' near the edge never shows beside 1% or more, nor blinks")
{
    using V = scope::HarmonicsVerdict;
    auto r = [] (float heroPct)
    {
        V::Reading x;
        x.amp[1] = 0.01;
        x.thdPostPct = x.addedPct = heroPct;
        x.heroPct = heroPct;
        return x;
    };
    auto v = drive<V, V::Reading> ({}, { r (0.5f) });
    REQUIRE (v.subtle);
    v = drive (v, { r (1.0f) });
    CHECK_FALSE (v.subtle);   // gone at 1% itself
    for (float pct : { 0.98f, 1.01f, 0.95f, 1.02f, 0.92f })
    {
        v = drive (v, { r (pct) });
        CHECK_FALSE (v.subtle);   // within the band under 1%, it stays away
    }
    v = drive (v, { r (0.9f) });
    CHECK (v.subtle);
    CHECK (drive<V, V::Reading> ({}, { r (0.99f) }).subtle);   // a first reading: the plain edge
    CHECK (drive<V, V::Reading> ({}, { r (0.0f) }).subtle);    // a hero in dB: far under 1%
}

TEST_CASE ("EQ curve verdict: a boost near 0.5 dB and the biggest change near a tie keep their words")
{
    using V = scope::EqCurveVerdict;
    auto r = [] (float boost, float cut) { V::Reading x; x.boostDb = { boost, 0.0f }; x.cutDb = { cut, 0.0f }; x.measured = { true, false }; return x; };
    auto v = drive<V, V::Reading> ({}, { r (0.7f, 0.0f) });
    CHECK (v.boosts[0]);
    v = drive (v, { r (0.45f, 0.0f), r (0.55f, 0.0f), r (0.4f, 0.0f) });
    CHECK (v.boosts[0]);                                    // not "flat" yet
    v = drive (v, { r (0.3f, 0.0f) });
    CHECK_FALSE (v.boosts[0]);
    v = drive (v, { r (0.6f, -0.55f), r (0.45f, -0.6f) });
    CHECK_FALSE (v.boosts[0]);
    CHECK_FALSE (v.cuts[0]);

    v = drive (v, { r (3.0f, -2.0f) });
    CHECK (v.biggestIsBoost);
    v = drive (v, { r (3.0f, -3.3f), r (2.9f, -3.2f) });
    CHECK (v.biggestIsBoost);                               // the cut bigger by under 0.5 dB
    v = drive (v, { r (3.0f, -3.6f) });
    CHECK_FALSE (v.biggestIsBoost);
}

TEST_CASE ("Tone verdict: a band near 1 dB and the biggest band near a tie keep their words")
{
    using V = scope::ToneVerdict;
    auto bands = [] (float lows, float mids, float highs)
    {
        V::Bands b {{ { "Lows", 20.0, 250.0 }, { "Mids", 250.0, 4000.0 }, { "Highs", 4000.0, 20000.0 } }};
        const float c[3] = { lows, mids, highs };
        for (int i = 0; i < 3; ++i) { b[(size_t) i].valid = true; b[(size_t) i].changeDb = c[i]; }
        return b;
    };
    auto v = drive<V, V::Bands> ({}, { bands (1.4f, 0.0f, 0.0f) });
    CHECK (v.side[0] == 1);
    v = drive (v, { bands (0.9f, 0.0f, 0.0f), bands (1.1f, 0.0f, 0.0f), bands (0.8f, 0.0f, 0.0f) });
    CHECK (v.side[0] == 1);
    v = drive (v, { bands (0.7f, 0.0f, 0.0f) });
    CHECK (v.side[0] == 0);
    v = drive (v, { bands (1.1f, 0.0f, 0.0f), bands (0.9f, 0.0f, 0.0f) });
    CHECK (v.side[0] == 0);

    v = drive (v, { bands (2.0f, 1.5f, 0.0f) });
    CHECK (v.biggest == 0);
    v = drive (v, { bands (2.0f, -2.3f, 0.0f), bands (1.9f, 2.2f, 0.0f) });
    CHECK (v.biggest == 0);                                 // Mids bigger by under 0.5 dB
    v = drive (v, { bands (2.0f, -2.6f, 0.0f) });
    CHECK (v.biggest == 1);
}

TEST_CASE ("Sentence levels: to 0.5 dB from 1 dB up, to the tenth under it, never -0.0")
{
    CHECK (ViewTheme::fmtSentenceDb (3.4f) == "3.5");
    CHECK (ViewTheme::fmtSentenceDb (3.2f) == "3.0");
    CHECK (ViewTheme::fmtSentenceDb (1.1f) == "1.0");
    CHECK (ViewTheme::fmtSentenceDb (0.2f) == "0.2");   // not "about 0.0 dB" of a cut that is there
    CHECK (ViewTheme::fmtSentenceDb (0.74f) == "0.7");
    CHECK (ViewTheme::fmtSentenceDb (-0.02f) == "0.0");
}

TEST_CASE ("Compression verdict: the ratio's meaning near 3:1 and 8:1 never contradicts the ratio shown, nor blinks")
{
    using V = scope::TransferVerdict;
    using M = V::Meaning;
    auto agrees = [] (const V& v, double ratio)
    {
        const double r = V::shown (ratio);
        switch (v.meaning())
        {
            case M::gentle:  return r < V::kFirmRatio;
            case M::firm:    return r >= V::kFirmRatio && r < V::kLimiterRatio;
            case M::limiter: return r >= V::kLimiterRatio;
            case M::none:    return true;
        }
        return false;
    };
    CHECK (V::next ({}, 2.94).meaning() == M::gentle);    // a first reading: the plain edges, as shown
    CHECK (V::next ({}, 2.96).meaning() == M::firm);
    CHECK (V::next ({}, 7.96).meaning() == M::limiter);

    // Back and forth across 3:1: firm goes at once under it, and gentle
    // comes back only 0.2 under it, so near the edge no meaning is named.
    auto v = V::next ({}, 3.5);
    REQUIRE (v.meaning() == M::firm);
    int changes = 0;
    auto was = v.meaning();
    for (double r : { 2.9, 3.05, 2.9, 3.1, 2.85, 3.05 })
    {
        v = V::next (v, r);
        CHECK (agrees (v, r));
        changes += v.meaning() != was ? 1 : 0;
        was = v.meaning();
    }
    CHECK (changes == 1);   // firm to none, once
    CHECK (v.meaning() == M::none);
    CHECK (V::next (v, 2.7).meaning() == M::gentle);
    CHECK (V::next (v, 3.3).meaning() == M::firm);

    // And across 8:1, from a limiter.
    v = V::next ({}, 9.0);
    REQUIRE (v.meaning() == M::limiter);
    for (double r : { 7.9, 8.1, 7.8, 8.2, 7.6 })
    {
        v = V::next (v, r);
        CHECK (agrees (v, r));
    }
    CHECK (v.meaning() == M::none);
    CHECK (V::next (v, 7.5).meaning() == M::firm);
    CHECK (V::next (v, 8.5).meaning() == M::limiter);
}
