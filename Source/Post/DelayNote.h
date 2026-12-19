/*
  ==============================================================================
    DelayNote.h  -  the status line's words for the plugin delay Post has
    lined up, and the hint a large delay gets.

    A delay of kLargeDelayMs or more is told apart: it is normal for a
    hardware loop through the host's external-FX insert (the interface's
    converters and the host's input and output buffers) and for a lookahead
    plugin, and the hint says so, so a large number doesn't read as a fault.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Names.h"

#include <cmath>

namespace scope
{
    // From this delay on, the note adds the hint. Ordinary plugins stay well
    // under it: zero-latency processing, and oversampling filters, which
    // delay a millisecond or two. Past it a delayed copy no longer fuses
    // with the dry sound, so it is a delay a listener notices, and only
    // lookahead, linear-phase filtering or a round trip through hardware
    // (a 256-sample buffer each way at 48 kHz is 10.7 ms before the
    // converters) reaches it.
    inline constexpr double kLargeDelayMs = 10.0;

    namespace delay_note
    {
        // To the tenth of a ms the note shows, so a delay that reads 10.0 ms
        // always gets the hint.
        inline double shownMs (double v) { return std::round (v * 10.0) / 10.0; }
        inline bool isLarge (double v) { return shownMs (v) >= kLargeDelayMs; }

        inline juce::String ms (double v) { return juce::String (shownMs (v), 1) + " ms"; }

        // The tabs that line Pre up sample by sample: the delay in force,
        // and, when kept from before the window opened, that it was not
        // measured again yet. A large one, measured, gives its hint in place
        // of the sample count, so the note keeps to the status line's width.
        inline juce::String linedUp (int samples, double sampleRate, bool measured)
        {
            const double v = 1000.0 * samples / sampleRate;
            if (measured && isLarge (v))
                return "lined up for " + ms (v) + ", " + Names::kLargeDelayHint;
            return "lined up for " + juce::String (samples) + " samples (" + ms (v) + ") of plugin delay"
                 + (measured ? "" : ", as last measured");
        }

        // The EQ curve, which reads its delay over the plot: the hint only,
        // for a large one.
        inline juce::String eqCurve (double delayMs)
        {
            return isLarge (delayMs) ? "plugin delay " + ms (delayMs) + ", " + Names::kLargeDelayHint
                                     : juce::String();
        }
    }
}
