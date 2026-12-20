/*
  ==============================================================================
    StepShape.h
    The Attack/Release step's settings, as Pre plays them. Pre and Post both
    keep the command's step fields to this, so they agree on what plays.
    Pre and Post both include this one copy.
  ==============================================================================
*/

#ifndef SCOPE_STEP_SHAPE_H
#define SCOPE_STEP_SHAPE_H

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include "StepMark.h"

namespace scope
{

// Where the step's timing marks are in its cycle (StepMark.h), in seconds:
// one burst of inverted tone before each rise that is marked.
struct StepMarks
{
    struct Burst { double begin = 0.0, end = 0.0; };
    std::array<Burst, 3> burst {};
    int    n = 0;
    double periodS = 0.0;   // the tone's period

    // Pre inverts the tone from the first zero crossing at or past a
    // burst's begin to the first at or past its end.
    bool inside (double t) const
    {
        for (int i = 0; i < n; ++i)
            if (t >= burst[(size_t) i].begin && t < burst[(size_t) i].end) return true;
        return false;
    }
    // Inside a burst, in the period after it, where its last zero crossing
    // may fall, or in the kRingMs after that, where a filter rings on.
    bool around (double t) const
    {
        const double after = periodS + stepmark::kRingMs * 1.0e-3;
        for (int i = 0; i < n; ++i)
            if (t >= burst[(size_t) i].begin && t < burst[(size_t) i].end + after) return true;
        return false;
    }
};

// The Attack/Release step as Pre plays the command's: levels kept to
// -100..0 dBFS, the first two lengths to 0.05..10 s and the third to 0 (two
// levels) or 0.05..10 s, the tone to 100 Hz..10 kHz and below Nyquist;
// anything not a number takes its default. Pre plays it; Post times the
// steps with it.
struct StepShape
{
    double levelDb[3] { -10.0, -40.0, -40.0 };
    double seconds[3] { 0.5, 0.5, 0.0 };
    double toneHz = 1000.0;

    int segments() const { return seconds[2] > 0.0 ? 3 : 2; }
    // Plays the same: a two-level step's third level is not played.
    bool operator== (const StepShape& o) const
    {
        for (int i = 0; i < 3; ++i)
            if (seconds[i] != o.seconds[i]) return false;
        for (int i = 0; i < segments(); ++i)
            if (levelDb[i] != o.levelDb[i]) return false;
        return toneHz == o.toneHz;
    }
    bool operator!= (const StepShape& o) const { return ! (*this == o); }

    // The marks: one before each rise of stepmark::kMinRiseDb or more,
    // in a level long enough to hold it.
    StepMarks marks() const
    {
        StepMarks m;
        m.periodS = 1.0 / toneHz;
        double end = 0.0;
        for (int i = 0; i < segments(); ++i)
        {
            end += seconds[i];
            const int next = (i + 1) % segments();
            if (levelDb[next] - levelDb[i] < stepmark::kMinRiseDb) continue;
            if (seconds[i] < stepmark::footprint (m.periodS)) continue;
            m.burst[(size_t) m.n++] = { end - stepmark::burstStart (m.periodS), end - stepmark::burstEnd (m.periodS) };
        }
        return m;
    }

    // What of() keeps each setting to.
    static constexpr double kMinDb      = -100.0, kMaxDb      = 0.0;
    static constexpr double kMinSeconds = 0.05,   kMaxSeconds = 10.0;
    static constexpr double kMinToneHz  = 100.0,  kMaxToneHz  = 10000.0;
    static constexpr double kMaxToneShare = 0.45;   // of the sample rate

    static StepShape of (const double (&levelDb)[3], const double (&seconds)[3], double toneHz, double sampleRate)
    {
        const StepShape d;
        StepShape s;
        for (int i = 0; i < 3; ++i)
        {
            s.levelDb[i] = std::isfinite (levelDb[i]) ? juce::jlimit (kMinDb, kMaxDb, levelDb[i]) : d.levelDb[i];
            const double t = seconds[i];
            if (i == 2 && ! (std::isfinite (t) && t > 0.0)) s.seconds[i] = 0.0;
            else s.seconds[i] = std::isfinite (t) ? juce::jlimit (kMinSeconds, kMaxSeconds, t) : d.seconds[i];
        }
        const double maxTone = juce::jmin (kMaxToneHz, kMaxToneShare * sampleRate);
        s.toneHz = std::isfinite (toneHz) ? juce::jlimit (juce::jmin (kMinToneHz, maxTone), maxTone, toneHz) : d.toneHz;
        return s;
    }
};

} // namespace scope

#endif // SCOPE_STEP_SHAPE_H
