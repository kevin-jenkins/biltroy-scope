/*
  ==============================================================================
    StepMark.h
    The timing mark in the Attack/Release step: Pre plays it, Post times the
    plugin's delay from it. Pre and Post both include this one copy. Free of
    JUCE, so the lag search (Lag.h) can use it.

    A rising edge of the step times the delay only while the plugin's gain
    holds still over the edge's first period: a compressor with a fast attack
    or a short-lookahead limiter moves it there, and the edge then gives no
    answer. So Pre marks the quiet tone before each rise, where the gain has
    settled: the tone inverted for kBurstPeriods periods, switched at zero
    crossings, so its level, and every window of whole periods' RMS, is the
    same as the tone's. A plugin's gain doesn't move for it, and the
    Attack/Release curve doesn't show it. Post matches the stretch around it:
    a tone matches itself a period on and, inverted, half a period on; the
    marked stretch doesn't, so only the plugin's delay matches it.

    Where it sits, in samples before the rise:

        |- margin -|---- burst ----|- margin -|-- guard --| rise
        ^ footprint  ^ burstStart     ^ burstEnd

    The guard is plain tone between the matched stretch and the rise, time
    for a lookahead limiter to start reducing before the rise without
    reaching the stretch. Each margin holds kMarginPeriods periods of plain
    tone, plus one: the burst may end up to half a period late (its zero
    crossing), and Post finds the rise up to half a period late too.
  ==============================================================================
*/

#pragma once

namespace scope::stepmark
{
    static constexpr double kGuardMs       = 10.0;   // plain tone between the matched stretch and the rise
    static constexpr int    kBurstPeriods  = 2;      // the tone inverted this many periods
    static constexpr int    kMarginPeriods = 1;      // plain tone matched either side of the burst

    // Samples, before the rise, for a tone of `period` samples at `sampleRate`.
    inline double margin (double period)                      { return (kMarginPeriods + 1) * period; }
    inline double burstEnd (double period, double sampleRate) { return kGuardMs * 1.0e-3 * sampleRate + margin (period); }
    inline double burstStart (double period, double sampleRate)
    {
        return burstEnd (period, sampleRate) + kBurstPeriods * period;
    }
    // All the mark needs of the level before the rise: a shorter level has none.
    inline double footprint (double period, double sampleRate)
    {
        return burstStart (period, sampleRate) + margin (period);
    }
}
