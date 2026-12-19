// Pre's white noise (the EQ curve's stimulus) and the distortions a plugin
// puts it through, for the delay tests: a distortion flattens the noise's
// already steady level, so nothing but its waveform says where it is.
#pragma once
#include "helpers.h"
#include "Pre/Noise.h"
#include "Transport/SharedMemoryBlock.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace scopetest
{
// `n` samples of Pre's noise at its default level.
inline std::vector<float> preNoise (int n)
{
    std::vector<float> x ((size_t) n);
    scope::NoiseGenerator gen;
    gen.render (x.data(), nullptr, n, (float) std::pow (10.0, scope::kNoiseLevelDefaultDb / 20.0));
    return x;
}

// `n` samples of white noise at Pre's level, the same for the same seed.
inline std::vector<float> seededNoise (int n, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-0.25f, 0.25f);
    std::vector<float> x ((size_t) n);
    for (auto& v : x) v = u (rng);
    return x;
}

// A hard clip, a soft clip (tanh), and a soft clip whose output comes
// back to its input a few milliseconds later (a feedback echo).
enum class Distortion { HardClip, SoftClip, SoftClipEcho };

// x through the distortion, `delay` samples late (zeros before).
inline std::vector<float> distorted (const std::vector<float>& x, Distortion d, int delay)
{
    constexpr float kDrive = 40.0f;   // 32 dB: the noise is clipped almost all the time
    constexpr int   kEcho  = 240;     // 5 ms at 48 kHz: a short feedback echo
    constexpr float kFeedback = 0.6f;
    std::vector<float> y (x.size(), 0.0f);
    for (size_t i = (size_t) delay; i < x.size(); ++i)
    {
        const float in = kDrive * x[i - (size_t) delay];
        switch (d)
        {
            case Distortion::HardClip: y[i] = 0.5f * std::clamp (in, -1.0f, 1.0f); break;
            case Distortion::SoftClip: y[i] = 0.5f * std::tanh (in); break;
            case Distortion::SoftClipEcho:
            {
                // Fed back at the input's level: Post's 0.5 peak to Pre's 0.25.
                const float back = i >= (size_t) (delay + kEcho) ? y[i - kEcho] : 0.0f;
                y[i] = 0.5f * std::tanh (in + kDrive * kFeedback * 0.5f * back);
                break;
            }
        }
    }
    return y;
}

// y plus `wet` times itself `echo` samples later (an echo after the distortion).
inline std::vector<float> withEcho (const std::vector<float>& y, int echo, float wet)
{
    auto out = y;
    for (size_t i = (size_t) echo; i < y.size(); ++i) out[i] += wet * y[i - (size_t) echo];
    return out;
}

// y through a 24 dB/oct low-pass at `hz`: a guitar cabinet after the distortion.
inline std::vector<float> cabinet (const std::vector<float>& y, double hz, double sr)
{
    auto lp1 = Biquad::lowPass (sr, hz, 0.7071), lp2 = lp1;
    auto out = y;
    for (auto& v : out) v = (float) lp2.process (lp1.process (v));
    return out;
}

inline const char* name (Distortion d)
{
    switch (d)
    {
        case Distortion::HardClip:     return "hard clip";
        case Distortion::SoftClip:     return "soft clip";
        case Distortion::SoftClipEcho: return "soft clip with a feedback echo";
    }
    return "";
}

constexpr Distortion kDistortions[] = { Distortion::HardClip, Distortion::SoftClip, Distortion::SoftClipEcho };
} // namespace scopetest
