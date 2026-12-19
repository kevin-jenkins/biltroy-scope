/*
  ==============================================================================
    LevelStep.h
    Pre's level step for the Attack/Release tab: a sine stepping between two
    or three levels (scope::StepShape), over and over. Pre publishes where each
    block starts in the cycle and the cycle's length, so Post can average the
    gain reduction cycle by cycle.

    The default is the step Pre has always played: 1 kHz, -10 dBFS for 0.5 s
    (the step up: attack), then -40 dBFS for 0.5 s (the step down: release).
    Before each rise, the tone is inverted for a moment: the timing mark Post
    reads the plugin's delay from (scope::stepmark, StepMark.h).

    Audio thread: no allocation, no locks.
  ==============================================================================
*/

#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <cstdint>
#include "Engines/StepShape.h"   // one copy for both roles
#include "Engines/StepMark.h"

namespace scope
{

class LevelStep
{
public:
    // Back to the cycle's start, for the next time the step plays.
    void park() { m_pos = 0.0; m_sign = 1.0; }

    // Where the tone is inverted in a cycle (samples): one burst before
    // each rise whose level holds the mark's footprint (StepMark.h).
    struct Marks
    {
        struct Burst { double begin = 0.0, end = 0.0; };
        std::array<Burst, 3> burst {};
        int n = 0;

        bool inside (double pos) const
        {
            for (int i = 0; i < n; ++i)
                if (pos >= burst[(size_t) i].begin && pos < burst[(size_t) i].end) return true;
            return false;
        }
    };

    static Marks marksFor (const StepShape& s, double sampleRate)
    {
        Marks m;
        const double period = sampleRate / s.toneHz;
        double end = 0.0;
        for (int i = 0; i < s.segments(); ++i)
        {
            end += s.seconds[i] * sampleRate;
            const int next = (i + 1) % s.segments();
            if (! (s.levelDb[next] > s.levelDb[i])) continue;
            if (s.seconds[i] * sampleRate < stepmark::footprint (period, sampleRate)) continue;
            m.burst[(size_t) m.n++] = { end - stepmark::burstStart (period, sampleRate),
                                        end - stepmark::burstEnd (period, sampleRate) };
        }
        return m;
    }

    // For the block last rendered: where it started in the cycle, and the
    // cycle's length (samples).
    uint32_t blockStart()  const { return m_blockStart; }
    uint32_t cycleLength() const { return m_cycleLength; }

    // `n` samples of `shape` (already kept to what Pre plays, see
    // StepShape::of) into `out`; a new shape starts the cycle again. The
    // tone's phase is the caller's (shared with its other tones).
    void render (float* out, int n, double sampleRate, double& tonePhase, const StepShape& shape)
    {
        const double end0   = shape.seconds[0] * sampleRate;
        const double end1   = end0 + shape.seconds[1] * sampleRate;
        const double period = end1 + shape.seconds[2] * sampleRate;
        // A new shape, or a cycle shorter than where it was (a lower sample
        // rate), starts the cycle again.
        if (shape != m_playing || m_pos >= period) { m_playing = shape; m_pos = 0.0; m_sign = 1.0; }
        const StepShape& s = m_playing;
        const Marks marks = marksFor (s, sampleRate);

        const double phaseInc = (2.0 * juce::MathConstants<double>::pi * s.toneHz) / sampleRate;

        // m_pos counts whole samples: the cycle is the first whole sample at
        // or past its (fractional) end.
        m_blockStart  = (uint32_t) m_pos;
        m_cycleLength = (uint32_t) std::ceil (period);
        for (int i = 0; i < n; ++i)
        {
            tonePhase += phaseInc;
            if (tonePhase > juce::MathConstants<double>::twoPi) tonePhase -= juce::MathConstants<double>::twoPi;

            const double levelDb = m_pos < end0 ? s.levelDb[0] : m_pos < end1 ? s.levelDb[1] : s.levelDb[2];
            const double amp     = std::pow (10.0, levelDb / 20.0);
            const double sine    = std::sin (tonePhase);
            markSign (marks.inside (m_pos), sine);
            out[i] = (float) (m_sign * amp * sine);

            m_pos += 1.0;
            if (m_pos >= period) m_pos = 0.0;
        }
    }

private:
    // Into or out of a burst only where the tone crosses zero: the
    // waveform turns over instead of jumping, and keeps its level.
    void markSign (bool inBurst, double sine)
    {
        const double want = inBurst ? -1.0 : 1.0;
        if (want != m_sign && (sine < 0.0) != (m_lastSine < 0.0)) m_sign = want;
        m_lastSine = sine;
    }

    double    m_pos = 0.0;          // cycle position (samples)
    double    m_sign = 1.0;         // -1 inside a mark's burst
    double    m_lastSine = 0.0;     // the tone's last sample, for its zero crossings
    uint32_t  m_blockStart = 0, m_cycleLength = 0;
    StepShape m_playing;
};

} // namespace scope
