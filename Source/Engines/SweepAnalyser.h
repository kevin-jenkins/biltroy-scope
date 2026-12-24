/*
  ==============================================================================
    SweepAnalyser.h - analyses each new sweep capture off the message
    thread and keeps the latest distortion result for a reader.

    An analysis is a few large FFTs (about a second and 50 MB for the 4 s
    sweep at 192 kHz), too slow for a host's message thread. With start(),
    a worker thread looks for a new capture every kPollMs (one atomic load)
    and runs analysePending(); a reader copies what it published when
    generation() moves. Without it (tests), analysePending() runs where it
    is called. Beside the THD it publishes the capture's Hammerstein
    kernels (Hammerstein.h), at an order a reader chooses. A capture that gives nothing (Pre or Post silent) moves the
    generation but leaves the last good result published, so a reader that
    comes later (an editor reopened) still finds it. A capture whose sound is
    out of the analysis's reach (the plugin's delay changed under the sweep,
    SweepStray.h) publishes nothing; once two running agree, takeFoundDelay()
    gives the delay to line up by, and the next capture reads right.

    Threads: start(), stop(), read() and analysePending() from any thread but
    the audio thread. The engine's own lock guards the capture; ours guards
    the published result only, so a reader never waits on an FFT.
  ==============================================================================
*/
#pragma once

#include <JuceHeader.h>
#include "Sweep.h"
#include "SweepDistortion.h"
#include "DriveFamily.h"
#include "Hammerstein.h"
#include "Dsp/AlignRing.h"

#include <atomic>
#include <memory>
#include <utility>

namespace scope
{
class SweepAnalyser
{
public:
    explicit SweepAnalyser (SweepEngine& engine) : m_engine (engine) {}
    ~SweepAnalyser() { stop(); }

    void start()
    {
        const juce::ScopedLock sl (m_workerLock);
        if (m_worker != nullptr) return;
        m_worker = std::make_unique<Worker> (*this);
        m_worker->startThread (juce::Thread::Priority::normal);   // low can starve on a busy host, and stop() waits for it
    }
    void stop()
    {
        const juce::ScopedLock sl (m_workerLock);
        if (m_worker == nullptr) return;
        m_worker->stopThread (-1);   // let the analysis in hand finish: killing it could leave the heap locked
        m_worker.reset();
    }
    bool running() const
    {
        const juce::ScopedLock sl (m_workerLock);
        return m_worker != nullptr;
    }

    // Analyses the engine's latest capture if it is new and publishes it
    // (an unreadable one moves the generation only). True if it published.
    bool analysePending()
    {
        const juce::ScopedLock busy (m_analyseLock);   // one analysis at a time
        const uint32_t latest = m_engine.captures();
        if (latest == m_analysed) return false;
        SweepResult r;
        const bool ok = m_engine.analyse (r);
        // The capture analysed, which a newer one may have replaced since
        // `latest` was read; none at all (forgotten by prepare): `latest`.
        m_analysed = r.capture != 0 ? r.capture : latest;
        if (keepFoundDelay (r)) return true;
        auto d = distortionFrom (r);
        if (! ok) d.status = SweepStatus::PreSilent;
        const juce::ScopedLock sl (m_resultLock);
        if (m_familyOn)
        {
            // The sweep is stepping through the drive levels: the THD result
            // and its status stay what the user's own level gave. A cycle
            // begun before the family started over is not filed.
            if (ok && r.epoch >= m_familyEpoch && m_family.add (r, d.status == SweepStatus::Read))
                m_familyGen.fetch_add (1);
        }
        else if (r.epoch >= m_thdEpoch)   // not a cycle begun at a family level
        {
            m_status.store ((int) d.status);
            if (d.valid) m_result = std::move (d);
            if (d.valid) publishKernels (std::move (r));   // a capture THD can't read keeps the last kernels
        }
        m_gen.fetch_add (1);
        return true;
    }

    // The delay (Post behind Pre, at the captures' rate) two captures running
    // found the plugin's sound at, when that is out of reach of the one they
    // were aligned by; samples < 0: none since it was last taken.
    struct FoundDelay { int samples = -1; double sampleRate = 0.0; };
    FoundDelay takeFoundDelay()
    {
        const juce::ScopedLock sl (m_resultLock);
        return std::exchange (m_foundDelay, {});
    }

    // Moves whenever a capture is analysed.
    uint32_t generation() const { return m_gen.load(); }
    // What the last capture analysed gave (a reading, or why none); None
    // again after clearStatus() (a new measurement, a new rate).
    SweepStatus status() const { return (SweepStatus) m_status.load(); }
    void clearStatus()
    {
        m_status.store ((int) SweepStatus::None);
        m_liningUp = false;
        m_forgetStray = true;
    }
    // The last captures were left out because the plugin's delay changed:
    // true until one is read by the new delay.
    bool liningUp() const { return m_liningUp.load(); }
    void read (SweepDistortion& out) const
    {
        const juce::ScopedLock sl (m_resultLock);
        out = m_result;
    }

    // The Hammerstein kernels of the last capture read at the user's
    // level, solved to the order set (1 .. 7, hammerstein::kDefaultOrder
    // until set). A new order solves the same capture again, at once.
    void setKernelOrder (int order)
    {
        const juce::ScopedLock sl (m_resultLock);
        const int o = hammerstein::clampOrder (order);
        if (o == m_kernelOrder) return;
        m_kernelOrder = o;
        m_kernels = hammersteinFrom (m_kernelSweep, o);
        m_kernelGen.fetch_add (1);
    }
    int kernelOrder() const
    {
        const juce::ScopedLock sl (m_resultLock);
        return m_kernelOrder;
    }
    // Moves whenever the kernels are solved again.
    uint32_t kernelGeneration() const { return m_kernelGen.load(); }
    void readKernels (HammersteinKernels& out) const
    {
        const juce::ScopedLock sl (m_resultLock);
        out = m_kernels;
    }

    // The response at several drive levels. While on, every
    // capture is filed under the level Pre played it at (DriveFamily.h)
    // and the THD result is left alone. Turning it on, clearing it or a new
    // set of levels starts the curves over, and a cycle begun before that
    // (still recording, recorded, or being analysed) isn't filed. Turned
    // off, a cycle begun while it was on isn't published as THD either.
    void setDriveFamilyOn (bool on)
    {
        const juce::ScopedLock sl (m_resultLock);
        if (on == m_familyOn) return;
        m_familyOn = on;
        m_liningUp = false;   // said of the other's captures
        if (on) startFamilyOver();
        else    m_thdEpoch = m_engine.newEpoch();
    }
    bool driveFamilyOn() const
    {
        const juce::ScopedLock sl (m_resultLock);
        return m_familyOn;
    }
    // False, nothing changed, for a set DriveFamily refuses.
    bool setDriveLevels (const std::vector<float>& levels)
    {
        const juce::ScopedLock sl (m_resultLock);
        if (! m_family.setLevels (levels)) return false;
        startFamilyOver();
        return true;
    }
    std::vector<float> driveLevels() const
    {
        const juce::ScopedLock sl (m_resultLock);
        return m_family.levels();
    }
    float nextDriveLevelDb() const
    {
        const juce::ScopedLock sl (m_resultLock);
        return m_family.nextLevelDb();
    }
    void clearDriveFamily()
    {
        const juce::ScopedLock sl (m_resultLock);
        startFamilyOver();
    }
    // Moves whenever a curve is filed or the curves are forgotten.
    uint32_t driveGeneration() const { return m_familyGen.load(); }
    void readDriveFamily (DriveFamilyResult& out) const
    {
        const juce::ScopedLock sl (m_resultLock);
        out = m_family.result();
    }

private:
    // The capture's sound is out of reach, at a delay that can be lined up
    // by: the capture is left out, and the second running to find the same
    // gives it to takeFoundDelay(). Counted from the alignment each was
    // recorded with, so one recorded before the first is acted on agrees.
    // Two running that disagree aren't a delay (Post on another track, say):
    // the second is read as it stands, and tells what it hears.
    bool keepFoundDelay (const SweepResult& r)   // m_analyseLock
    {
        const FoundDelay found { r.alignLag + r.strayDelay, r.plan.sampleRate };
        const bool usable = r.strayDelay != 0 && found.samples >= 0
                         && found.samples <= std::min (sweepstray::maxStraySamples (found.sampleRate), AlignRing::kMaxLag);
        const FoundDelay last = std::exchange (m_strayLast, usable ? found : FoundDelay {});
        const bool newMeasurement = m_forgetStray.exchange (false);
        if (! usable) { m_liningUp = false; return false; }
        if (last.samples >= 0 && ! newMeasurement)
        {
            if (! sameDelay (last, found)) { m_liningUp = false; return false; }
            const juce::ScopedLock sl (m_resultLock);
            m_foundDelay = found;
            m_liningUp = true;
        }
        m_gen.fetch_add (1);
        return true;
    }
    static bool sameDelay (const FoundDelay& a, const FoundDelay& b)
    {
        return a.sampleRate == b.sampleRate && std::abs (a.samples - b.samples) <= kSameDelaySeconds * a.sampleRate;
    }

    void publishKernels (SweepResult&& r)   // m_resultLock
    {
        m_kernels = hammersteinFrom (r, m_kernelOrder);
        m_kernelSweep = std::move (r);
        m_kernelGen.fetch_add (1);
    }

    void startFamilyOver()   // m_resultLock
    {
        m_family.clear();
        if (m_familyOn) m_familyEpoch = m_engine.newEpoch();   // off, nothing is filed; on again starts over
        m_familyGen.fetch_add (1);
    }

    class Worker : public juce::Thread
    {
    public:
        explicit Worker (SweepAnalyser& a) : juce::Thread ("Sweep"), m_analyser (a) {}
        void run() override
        {
            while (! threadShouldExit())
            {
                m_analyser.analysePending();
                wait (kPollMs);
            }
        }
    private:
        static constexpr int kPollMs = 100;
        SweepAnalyser& m_analyser;
    };

    SweepEngine&                  m_engine;
    juce::CriticalSection         m_analyseLock;
    uint32_t                      m_analysed = 0;    // m_analyseLock: the capture last analysed
    mutable juce::CriticalSection m_resultLock;
    SweepDistortion               m_result;          // m_resultLock
    DriveFamily                   m_family;          // m_resultLock
    bool                          m_familyOn = false;   // m_resultLock
    uint32_t                      m_familyEpoch = 0; // m_resultLock: cycles begun before it are not filed
    uint32_t                      m_thdEpoch = 0;    // m_resultLock: nor published as THD (begun with the family on)
    SweepResult                   m_kernelSweep;     // m_resultLock: the capture the kernels are from
    HammersteinKernels            m_kernels;         // m_resultLock
    int                           m_kernelOrder = hammerstein::kDefaultOrder;   // m_resultLock
    std::atomic<uint32_t>         m_kernelGen { 0 };
    std::atomic<uint32_t>         m_familyGen { 0 };
    std::atomic<uint32_t>         m_gen { 0 };
    static constexpr double       kSameDelaySeconds = 0.001;
    std::atomic<bool>             m_liningUp { false }, m_forgetStray { false };   // liningUp(); a stray capture before clearStatus() doesn't count
    FoundDelay                    m_strayLast;       // m_analyseLock: what the last capture found, if out of reach
    FoundDelay                    m_foundDelay;      // m_resultLock: takeFoundDelay()
    std::atomic<int>              m_status { (int) SweepStatus::None };
    std::unique_ptr<Worker>       m_worker;
    mutable juce::CriticalSection m_workerLock;
};
} // namespace scope
