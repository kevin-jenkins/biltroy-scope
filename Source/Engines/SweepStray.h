/*
  ==============================================================================
    SweepStray.h - whether an analysed sweep's sound sits further from Pre's
    alignment than the analysis looks for it.

    While the sweep plays, the plugin delay found from music holds
    (LagTracker.h). If the chain's latency changes meanwhile (a linear-phase
    mode switched on), the linear response lands that far away from where
    alignment put it. The analysis follows it only half way to H2; past
    that, its windows would read something else as the response, and the
    curve would be wrong. strayDelay() finds the response there, so the delay
    can be corrected and the capture left out.

    Four things also stand away from the peak in reach, and are not the sound
    moved:
    - a harmonic of a device with no fundamental (a full-wave rectifier),
      told by its place, H2's or H3's;
    - an echo beside a direct sound: the stray peak must be kStrayOver times
      the one in reach, leaving out where the moved sound's own harmonics
      land (they move with it, and a hard clipper's are strong);
    - a pitch moved with nothing dry (an octave divider, a shifter), which
      the sweep can't tell from a delay but at its ends: a moved sound plays
      in the gap, where Pre is silent, and is silent where Pre's end or start
      would have been (playsInGap());
    - a loud moment of something else (Post on another track): one capture
      proves nothing, so SweepAnalyser waits for two that agree.
    What these rules miss reads as it did before: a delay that got shorter by
    just what H2's or H3's place is off, or a change through a plugin whose
    own noise covers the few Hz of the sweep that play in the gap.
  ==============================================================================
*/

#pragma once

#include "Lag.h"   // kMaxLagMs
#include "SweepPlan.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace scope::sweepstray
{
    constexpr double kStrayOver           = 4.0;     // 12 dB: over the peak in reach, and in the gap over the quiet beside it
    constexpr double kStartsWithPre       = 0.01;    // -40 dB of the level in the gap: more than a linear-phase filter's ring ahead of the sound
    constexpr double kHarmonicNearSeconds = 0.003;   // this close to a harmonic's place, a peak is that harmonic's
    constexpr int    kLoudestHarmonic     = 3;       // the highest that is a device's loudest with no fundamental

    // The longest delay looked for, either way: what the LagTracker can hold.
    inline int maxStraySamples (double sampleRate)
    {
        return (int) std::lround (analysis::kMaxLagMs * 1.0e-3 * sampleRate);
    }

    // `t` is where one of a response's harmonics H2 .. H(highest) lands, the
    // response itself being at `at`.
    inline bool nearHarmonic (const sweep::Plan& p, int t, int at, int highest)
    {
        for (int n = 2; n <= highest; ++n)
            if (std::abs (t - at - sweep::harmonicDelaySamples (p, n)) <= kHarmonicNearSeconds * p.sampleRate) return true;
        return false;
    }

    inline double rms (const std::vector<float>& x, int from, int to)
    {
        to = std::min (to, (int) x.size());
        double sum = 0.0;
        for (int i = from; i < to; ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
        return to > from ? std::sqrt (sum / (to - from)) : 0.0;
    }

    // Post plays in the gap as a sound moved by `delay` does. Later: on after
    // Pre's end, and not yet at its start. Earlier: before Pre's start (the
    // cycle's end), up from the quiet before that. Compared with each other,
    // not a set level: only the top or bottom few Hz play there, and a plugin
    // may pass little of them. Each window leaves room for a filter's ring.
    inline bool playsInGap (const sweep::Plan& p, const std::vector<float>& post, int delay)
    {
        const int end = p.sweepSamples, cycle = (int) post.size(), half = std::abs (delay) / 2;
        const double inGap = delay > 0 ? rms (post, end + half, end + delay) : rms (post, cycle - half, cycle);
        const double quiet = delay > 0 ? rms (post, 0, half) : rms (post, cycle - 3 * half, cycle - 2 * half);
        if (delay > 0)   // something that starts with Pre, however little of the bottom it passes, didn't move
        {
            const double before = rms (post, cycle - half, cycle);
            if (quiet > kStrayOver * before && quiet > kStartsWithPre * inGap) return false;
        }
        return inGap > kStrayOver * quiet;
    }

    // How far from alignment the linear response is, in samples (negative:
    // the delay got shorter), when it is out of the analysis's reach; 0 when
    // it is within it. `h`: the deconvolved sweep, circular; `post`: what it
    // is from. `reach`: how far either way the analysis looks.
    inline int strayDelay (const sweep::Plan& p, const std::vector<double>& h, const std::vector<float>& post, int reach)
    {
        const int M = (int) h.size();
        const auto size = [&] (int t) { return std::abs (h[(size_t) ((t + M) % M)]); };
        const int furthest = std::min (maxStraySamples (p.sampleRate), M / 2 - 1);
        int best = 0;
        for (int t = -furthest; t <= furthest; ++t)
            if (size (t) > size (best)) best = t;
        if (std::abs (best) <= reach || nearHarmonic (p, best, 0, kLoudestHarmonic)) return 0;

        double other = 0.0;   // the largest in reach but for best's own harmonics
        for (int t = -reach; t <= reach; ++t)
            if (! nearHarmonic (p, t, best, sweep::kMaxHarmonic)) other = std::max (other, size (t));
        return size (best) >= kStrayOver * other && playsInGap (p, post, best) ? best : 0;
    }
} // namespace scope::sweepstray
