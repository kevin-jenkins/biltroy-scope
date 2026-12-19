/*
  ==============================================================================
    StimulusRequests.h  —  what Post has asked Pre to play: the EQ Curve's
    noise level, the Dynamics ramp and the Attack/Release step, and the
    stimulus id Pre echoes back so Post knows when Pre plays them.

    Each ask* says whether the request is new; the processor then empties
    the curves that measured the old one. Asked on the message thread; the
    audio thread reads the atomics.
  ==============================================================================
*/

#pragma once

#include "Transport/SharedMemoryBlock.h"
#include "Engines/StepShape.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace scope
{
    class StimulusRequests
    {
    public:
        // The EQ Curve's noise level, as Pre will play it (clamped the same
        // way). True if it is new: blocks at another level are then not
        // averaged (scope::NoiseLevelMatch).
        bool askNoiseLevel (double db)
        {
            db = clampNoiseLevelDb (db);
            if (m_noiseLevelDb.exchange (db) == db) return false;
            ++m_noiseLevelGen;   // the audio thread waits again, whatever Pre reports next
            return true;
        }

        // The ramp (the command's ramp fields). New settings get a new
        // stimulus id, which Pre echoes. True if they are new.
        bool askRamp (const CmdBlock& c)
        {
            const bool same = c.rampStartDb == m_rampAsked.rampStartDb && c.rampEndDb == m_rampAsked.rampEndDb
                           && c.rampToneHz  == m_rampAsked.rampToneHz  && c.rampSeconds == m_rampAsked.rampSeconds
                           && c.rampBack    == m_rampAsked.rampBack;
            if (same) return false;
            m_rampAsked = c;
            m_rampBack  = c.rampBack != 0;
            ++m_stimulusId;
            return true;
        }

        // The same for the Attack/Release step (the command's step fields), as
        // Pre will play them at `sr`, so settings that play the same (a NaN, or
        // two values past a limit) are no change.
        bool askStep (const CmdBlock& c, double sr)
        {
            const auto asked = StepShape::of (c.stepLevelDb, c.stepSeconds, c.stepToneHz, sr);
            const auto now   = StepShape::of (m_stepAsked.stepLevelDb, m_stepAsked.stepSeconds, m_stepAsked.stepToneHz, sr);
            if (asked == now) return false;
            m_stepAsked = c;
            m_stepToneHz = asked.toneHz;
            storeMarks (asked.marks());
            ++m_stimulusId;
            return true;
        }

        // Message thread.
        const CmdBlock& rampAsked() const { return m_rampAsked; }
        const CmdBlock& stepAsked() const { return m_stepAsked; }

        // Any thread.
        uint32_t stimulusId() const    { return m_stimulusId.load(); }
        double   stepToneHz() const    { return m_stepToneHz.load(); }
        // The asked step's timing marks. Read across a change, they may mix
        // the two steps' for a block: a window more or fewer is left out of a
        // curve the change empties anyway.
        StepMarks stepMarks() const
        {
            StepMarks m;
            m.periodS = 1.0 / m_stepToneHz.load();
            for (size_t i = 0; i < m_markBegin.size(); ++i)
            {
                const double b = m_markBegin[i].load(), e = m_markEnd[i].load();
                if (e > b) m.burst[(size_t) m.n++] = { b, e };
            }
            return m;
        }
        bool     rampBack() const      { return m_rampBack.load(); }
        double   noiseLevelDb() const  { return m_noiseLevelDb.load(); }
        uint32_t noiseLevelGen() const { return m_noiseLevelGen.load(); }

        StimulusRequests() { storeMarks (StepShape {}.marks()); }

    private:
        void storeMarks (const StepMarks& m)
        {
            for (size_t i = 0; i < m_markBegin.size(); ++i)
            {
                const bool used = (int) i < m.n;
                m_markBegin[i] = used ? m.burst[i].begin : 0.0;
                m_markEnd[i]   = used ? m.burst[i].end   : 0.0;
            }
        }

        CmdBlock          m_rampAsked;   // message thread
        CmdBlock          m_stepAsked;   // message thread
        std::atomic<uint32_t> m_stimulusId { 0 };   // bumped on new ramp or step settings
        std::atomic<double>   m_stepToneHz { StepShape {}.toneHz };   // the step's tone, for the audio thread
        std::array<std::atomic<double>, 3> m_markBegin {}, m_markEnd {};   // its marks (seconds into the cycle), the same
        std::atomic<bool>     m_rampBack { false };   // the ramp comes back down (else it holds at the bottom)
        std::atomic<double>   m_noiseLevelDb { kNoiseLevelDefaultDb };   // asked for
        std::atomic<uint32_t> m_noiseLevelGen { 0 };   // bumped on a new level
    };
}
