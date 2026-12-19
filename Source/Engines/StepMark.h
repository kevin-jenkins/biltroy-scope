/*
  ==============================================================================
    StepMark.h
    The timing mark in the Attack/Release step: Pre plays it, Post times the
    plugin's delay from it and leaves it out of the Attack/Release curve.
    Pre and Post both include this one copy. Free of JUCE, so the lag search
    (Lag.h) can use it.

    A rising edge of the step times the delay only while the plugin's gain
    holds still over the edge's first period: a compressor with a fast attack
    or a short-lookahead limiter moves it there, and the edge then gives no
    answer. So Pre marks the quiet tone before each rise, where the gain has
    settled: the tone inverted for kBurstPeriods periods, switched at zero
    crossings, so every sample's size, and every window of whole periods'
    RMS, is the plain tone's. A plugin's level detector doesn't see it. Post
    matches the stretch around it: a tone matches itself a period on and,
    inverted, half a period on; the marked stretch doesn't, so only the
    plugin's delay matches it. A plugin that filters the tone (or its
    sidechain) can hear the turn at each switch, so the Attack/Release curve
    leaves out the windows over the mark and its ringing (StepShape::marks,
    around()) and draws a straight line across them.

    Where it sits, before the rise:

        |- margin -|---- burst ----|- margin -|-- guard --| rise
        ^ footprint  ^ burstStart     ^ burstEnd

    The guard is plain tone between the matched stretch and the rise, time
    for a lookahead limiter to start reducing before the rise without
    reaching the stretch. Each margin holds kMarginPeriods periods of plain
    tone, plus one: the burst may end up to half a period late (its zero
    crossing), and Post finds the rise up to half a period late too.

    Only a rise of kMinRiseDb or more is marked: Post finds every such rise
    as an edge (Lag.h's kMinStepDb, under it), so no mark sits where Post
    doesn't know an edge is, and the edges' own spacing check covers the
    marks too. All times here are seconds, for a tone of `periodS` seconds:
    the same at every sample rate.
  ==============================================================================
*/

#pragma once

namespace scope::stepmark
{
    static constexpr double kGuardMs       = 20.0;   // plain tone between the matched stretch and the rise
    static constexpr int    kBurstPeriods  = 2;      // the tone inverted this many periods
    static constexpr int    kMarginPeriods = 1;      // plain tone matched either side of the burst
    static constexpr double kMinRiseDb     = 15.0;   // the smallest rise marked
    static constexpr double kRingMs        = 5.0;    // after the burst's last turn, a filter's ringing

    // Seconds before the rise.
    inline double margin (double periodS)   { return (kMarginPeriods + 1) * periodS; }
    inline double burstEnd (double periodS) { return kGuardMs * 1.0e-3 + margin (periodS); }
    inline double burstStart (double periodS) { return burstEnd (periodS) + kBurstPeriods * periodS; }
    // All the mark needs of the level before the rise: a shorter level has none.
    inline double footprint (double periodS) { return burstStart (periodS) + margin (periodS); }
}
