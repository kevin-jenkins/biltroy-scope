// Pre's level step as Pre renders it (scope::LevelStep), with its timing
// mark before each rise: for the tests that read the mark in Post.
#pragma once
#include "helpers.h"
#include "Pre/LevelStep.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace scopetest
{
// `n` samples of a step of `levelsDb` (two or three), each level
// `seconds[i]` long, at `toneHz`, rendered in blocks as Pre plays it.
inline std::vector<float> markedSteps (int n, double sr, std::vector<double> levelsDb,
                                       std::vector<double> seconds, double toneHz = 1000.0)
{
    double lv[3] = { -40.0, -40.0, -40.0 }, secs[3] = { 0.5, 0.5, 0.0 };
    for (size_t i = 0; i < std::min<size_t> (3, levelsDb.size()); ++i) { lv[i] = levelsDb[i]; secs[i] = seconds[i]; }
    const auto shape = scope::StepShape::of (lv, secs, toneHz, sr);
    scope::LevelStep step;
    std::vector<float> x ((size_t) n);
    double phase = 0.0;
    for (int at = 0; at < n; at += kBlk) step.render (x.data() + at, std::min (kBlk, n - at), sr, phase, shape);
    return x;
}

// The same, every level `seconds` long.
inline std::vector<float> markedSteps (int n, double sr, std::vector<double> levelsDb,
                                       double seconds = 0.5, double toneHz = 1000.0)
{
    return markedSteps (n, sr, levelsDb, std::vector<double> (levelsDb.size(), seconds), toneHz);
}

// The default step: 1 kHz, -10 and -40 dBFS, half a second each.
inline std::vector<float> markedStep (int n, double sr) { return markedSteps (n, sr, { -10.0, -40.0 }); }
// The same step without its mark: each sample at its level, with the tone's
// own sign (Pre's tone starts a sample in).
inline std::vector<float> withoutMark (const std::vector<float>& marked, double sr, double toneHz = 1000.0)
{
    std::vector<float> x (marked.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double sine = std::sin (2.0 * 3.14159265358979323846 * toneHz * (double) (i + 1) / sr);
        x[i] = sine < 0.0 ? -std::abs (marked[i]) : std::abs (marked[i]);
    }
    return x;
}
} // namespace scopetest
