/*
  ==============================================================================
    Envelope.h
    The Attack/Release tab's engine: gain reduction against time.

    Pre steps a tone's level in a cycle (scope::StepShape) and publishes where
    each block falls in it and the cycle's length. A short-window RMS of the
    aligned Pre (input) and of Post (output) gives the gain reduction, binned
    by the cycle position in 4 ms bins, so the cycles average synchronously.
    Today's 1 s cycle is 250 bins; a longer one (up to 30 s) has more.

    The window is a whole number of the tone's periods (windowFor), so a
    plugin that only shifts the tone's phase reads no gain reduction. After
    a restart the first cycle is not averaged (the plugin under test comes
    to it from whatever it did before): nothing is, until a whole cycle of
    usable samples has gone by (and again when the stimulus starts again:
    restartCycle).

    The windows over the step's timing marks (StepShape::marks) are left
    out, and the bins between the clean windows either side take a straight
    line between their readings: the mark keeps every sample's size, but a
    plugin that filters the tone can still hear its turns, and the curve
    shows the plugin's gain, not that.

    Audio thread: push(). No allocation, and the bins are written under a
    try-lock that never waits (a window the reader holds the lock for is
    dropped from the average). read() and reset() take the lock.
  ==============================================================================
*/

#pragma once
#include <JuceHeader.h>
#include "Dsp/InvalidOutput.h"
#include "StepShape.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace scope
{

class EnvelopeEngine
{
public:
    static constexpr int kBinsPerSecond = 250;                    // 4 ms bins
    static constexpr int kBins    = kBinsPerSecond;               // today's 1 s cycle
    static constexpr int kMaxBins = 30 * kBinsPerSecond;          // the longest cycle, 30 s
    static constexpr int kWin     = 128;                          // level-follower window, about (samples)
    static constexpr int kMaxWin  = 4096;

    // The window for a tone of `toneHz`: the whole number of its periods
    // (at least one) nearest kWin samples.
    static int windowFor (double toneHz, double sampleRate)
    {
        if (! (toneHz > 0.0) || ! (sampleRate > 0.0)) return kWin;
        const double periodSmp = sampleRate / toneHz;
        const double periods   = juce::jmax (1.0, std::round (kWin / periodSmp));
        return juce::jlimit (16, kMaxWin, (int) std::lround (periods * periodSmp));
    }

    struct Curve
    {
        std::array<float, kMaxBins> grDb {};   // averaged gain reduction (dB, +) per bin
        std::array<bool,  kMaxBins> valid {};
        int      bins   = 0;                   // bins in use
        uint32_t period = 0;                   // the cycle they cover (samples)
        int      win    = kWin;                // the window (samples)
    };

    // The bins a cycle of `period` samples at `sampleRate` has.
    static int binsFor (uint32_t period, double sampleRate)
    {
        if (sampleRate <= 0.0) return kBins;
        return juce::jlimit (1, kMaxBins, (int) std::lround (period * (double) kBinsPerSecond / sampleRate));
    }

    // Audio thread: the stimulus (re)starts, from a plugin in whatever
    // state: its first cycle is not averaged.
    void restartCycle() { m_warming = true; m_warmed = 0; }
    // Audio thread: the next block doesn't follow on from the last, so the
    // window being filled is dropped.
    void dropWindow() { restartWindow(); }

    // Audio thread: `n` samples, the first at `posAtStart` in a cycle of
    // `period` samples, windows of `win` samples (windowFor). `usable`: all
    // of them may be averaged (only usable samples count towards the first
    // cycle; an unusable block just drops its windows). A new period or
    // window empties the bins. Windows over one of `marks` are bridged.
    void push (const float* pre, const float* post, int n, uint32_t posAtStart, uint32_t period, double sampleRate,
               bool usable, int win = kWin, const StepMarks& marks = {})
    {
        if (pre == nullptr || post == nullptr) return;
        if (sampleRate <= 0.0 || period == 0) return;
        win = juce::jlimit (16, kMaxWin, win);
        if (m_restart.exchange (false)) { restartWindow(); m_warming = true; m_warmed = 0; }
        if (period != m_period || sampleRate != m_sr || win != m_win)
        {
            m_period = period;
            m_sr     = sampleRate;
            m_win    = win;
            m_bins   = binsFor (period, sampleRate);
            m_newPeriod = true;                      // emptied with the next window stored
            m_warming   = true;
            m_warmed    = 0;
            restartWindow();
        }
        if (! usable) m_winUnusable = true;

        m_pos = posAtStart % period;
        for (int i = 0; i < n; ++i)
        {
            m_sumSqPre  += (double) pre [i] * pre [i];
            m_sumSqPost += (double) post[i] * post[i];
            // NaN, Inf or a runaway sample: its window is left out, however
            // little it moves the window's level.
            if (InvalidOutputWatch::invalid (pre[i]) || InvalidOutputWatch::invalid (post[i])) m_winUnusable = true;
            if (marks.around (m_pos / sampleRate)) m_winOverMark = true;
            if (++m_pos >= period) m_pos = 0;
            if (m_warming && usable && ++m_warmed >= m_period) m_warming = false;   // a cycle of usable samples

            if (++m_winCount < m_win) continue;
            double gr = 0.0;
            const auto w = closeWindow (usable, gr);
            if (w == Window::OverMark) { m_bridging = m_lastValid; continue; }
            if (w == Window::Dropped)  { m_lastValid = m_bridging = false; continue; }
            const int b = juce::jlimit (0, m_bins - 1, (int) ((uint64_t) m_pos * (uint64_t) m_bins / period));
            if (m_bridging) bridge (m_lastBin, m_lastGr, b, gr);
            store (b, gr);
            m_lastBin = b; m_lastGr = gr; m_lastValid = true; m_bridging = false;
        }
    }

    void read (Curve& out) const
    {
        const juce::SpinLock::ScopedLockType sl (m_lock);
        out = m_curve;
    }

    // The first kBins bins (today's whole 1 s cycle), as the view draws them.
    void read (std::array<float, kBins>& grDb, std::array<bool, kBins>& valid) const
    {
        const juce::SpinLock::ScopedLockType sl (m_lock);
        for (int b = 0; b < kBins; ++b)
        {
            grDb [(size_t) b] = m_curve.grDb [(size_t) b];
            valid[(size_t) b] = m_curve.valid[(size_t) b];
        }
    }

    // Empties the bins; the audio thread starts its window over on its next
    // block.
    void reset()
    {
        m_restart = true;   // first: a window the audio thread finishes from here on is not stored
        const juce::SpinLock::ScopedLockType sl (m_lock);
        m_curve.grDb.fill (0.0f);
        m_curve.valid.fill (false);
    }

private:
    void restartWindow()
    {
        m_sumSqPre = m_sumSqPost = 0.0;
        m_winCount = 0;
        m_winUnusable = m_winOverMark = m_lastValid = m_bridging = false;
    }

    enum class Window { Clean, OverMark, Dropped };

    // Audio thread: the window just filled, started over. Clean, with its
    // gain reduction (dB, +) in `gr`; over a mark; or dropped: unusable,
    // warming up, no stimulus, or NaN or runaway.
    Window closeWindow (bool usable, double& gr)
    {
        const double preRms  = std::sqrt (m_sumSqPre  / m_win);
        const double postRms = std::sqrt (m_sumSqPost / m_win);
        const bool   keep = ! m_winUnusable && ! m_warming, overMark = m_winOverMark;
        m_sumSqPre = m_sumSqPost = 0.0;
        m_winCount = 0;
        m_winUnusable = ! usable;
        m_winOverMark = false;
        if (! keep) return Window::Dropped;
        if (overMark) return Window::OverMark;

        const double inDb  = 20.0 * std::log10 (juce::jmax (preRms,  1.0e-7));
        const double outDb = 20.0 * std::log10 (juce::jmax (postRms, 1.0e-7));
        if (! std::isfinite (inDb) || InvalidOutputWatch::invalidDb (outDb)) return Window::Dropped;   // NaN or runaway
        if (inDb < -70.0) return Window::Dropped;   // no stimulus present
        gr = inDb - outDb;
        return Window::Clean;
    }

    // Audio thread: the bins strictly between b0 and b1 (on round the
    // cycle) take the line from g0 to g1, past a mark's windows, as the view
    // draws across a gap. No further than kMaxBridgeBins: past that,
    // something else broke the run.
    void bridge (int b0, double g0, int b1, double g1)
    {
        constexpr int kMaxBridgeBins = 8;
        const int span = ((b1 - b0) % m_bins + m_bins) % m_bins;
        if (span < 2 || span > kMaxBridgeBins) return;
        for (int j = 1; j < span; ++j) store ((b0 + j) % m_bins, g0 + (g1 - g0) * j / span);
    }

    // Audio thread: `gr` into bin b's average, unless the reader holds the
    // lock or a reset() is not yet taken up.
    void store (int b, double gr)
    {
        constexpr double kDecay = 0.85;
        const juce::SpinLock::ScopedTryLockType sl (m_lock);
        if (! sl.isLocked()) return;
        if (m_restart.load()) return;
        if (m_newPeriod)
        {
            m_curve.grDb.fill (0.0f);
            m_curve.valid.fill (false);
            m_curve.bins   = m_bins;
            m_curve.period = m_period;
            m_curve.win    = m_win;
            m_newPeriod = false;
        }
        auto& g = m_curve.grDb [(size_t) b];
        auto& v = m_curve.valid[(size_t) b];
        if (v) g = (float) (g * kDecay + gr * (1.0 - kDecay));
        else { g = (float) gr; v = true; }
    }

    // Audio thread.
    double   m_sumSqPre  = 0.0;
    double   m_sumSqPost = 0.0;
    int      m_winCount  = 0;
    bool     m_winUnusable = false, m_newPeriod = false;
    bool     m_winOverMark = false;           // the window has a sample over a mark
    int      m_lastBin = 0;                   // the last clean window's bin and reading
    double   m_lastGr  = 0.0;
    bool     m_lastValid = false;
    bool     m_bridging  = false;             // a mark's windows since it, to bridge
    bool     m_warming = true;                // until a cycle of usable samples has gone by
    uint32_t m_warmed  = 0;
    int      m_win = kWin;
    uint32_t m_pos = 0, m_period = 0;
    double   m_sr = 0.0;
    int      m_bins = kBins;

    std::atomic<bool>      m_restart { false };
    Curve                  m_curve;
    mutable juce::SpinLock m_lock;
};

} // namespace scope
