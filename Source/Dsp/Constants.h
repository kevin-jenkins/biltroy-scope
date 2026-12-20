/*
  ==============================================================================
    Constants.h  -  numbers the engines share: pi, the sample rate assumed
    before the host gives one, the level a reading with no data shows, and
    the cap on a running frame count. Free of JUCE so the unit tests and the
    JUCE-free engines can include it.
  ==============================================================================
*/

#pragma once

namespace scope::math
{
    inline constexpr double kPi    = 3.14159265358979323846;
    inline constexpr double kTwoPi = 2.0 * kPi;
}

namespace scope
{
    // The rate a measurement assumes before the host has given one.
    inline constexpr double kFallbackSampleRate = 48000.0;

    inline double rateOrFallback (double sampleRate)
    {
        return sampleRate > 0.0 ? sampleRate : kFallbackSampleRate;
    }

    // dB: a curve bin or reading with nothing measured in it.
    inline constexpr float kNoDataDb = -120.0f;

    // A running frame count stops here, so it never overflows.
    inline constexpr int kFrameCountCap = 1 << 20;
}
