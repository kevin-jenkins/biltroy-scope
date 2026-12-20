/*
  ==============================================================================
    Biltroy Scope  -  Views/VerdictEdge.h

    Hysteresis for the headline's verdicts. A reading that sits near one of a
    verdict's edges wobbles across it; with a band either side of the edge it
    must cross clearly past to change the verdict, and come clearly back to
    undo it. The readings themselves are untouched: only which words they
    get. The first reading (nothing shown yet) is judged against the edge
    itself.
  ==============================================================================
*/

#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace scope::verdict
{
// Past `edge` (value >= edge), with a band of `margin` either side: it takes
// edge + margin to get past and edge - margin to come back. `primed`: a
// verdict was shown, so `was` counts; else the plain edge decides.
inline bool past (bool primed, bool was, float value, float edge, float margin)
{
    if (! primed)               return value >= edge;
    if (value >= edge + margin) return true;
    if (value <= edge - margin) return false;
    return was;
}

// As past(), for an edge the old verdict passed only strictly (value >
// edge): the first reading, exactly on the edge, isn't past it.
inline bool beyond (bool primed, bool was, float value, float edge, float margin)
{
    return primed ? past (true, was, value, edge, margin) : value > edge;
}

// A claim the sentence makes about a number it shows, from `edge` up
// ("firm" from 6 dB): it goes as soon as the value is back under the edge,
// so it never contradicts the number, and comes again only `margin` past it.
inline bool claimFrom (bool primed, bool was, float value, float edge, float margin)
{
    return primed && ! was ? value >= edge + margin : value >= edge;
}

// As claimFrom(), for a claim under `edge` ("subtle under 1%").
inline bool claimUnder (bool primed, bool was, float value, float edge, float margin)
{
    return primed && ! was ? value <= edge - margin : value < edge;
}

// Which way a signed reading leans past ±edge: -1 under -edge, +1 over
// +edge, 0 between, each side with its band.
inline int side (bool primed, int was, float value, float edge, float margin)
{
    if (past (primed, was > 0,  value, edge, margin)) return  1;
    if (past (primed, was < 0, -value, edge, margin)) return -1;
    return 0;
}

// The largest of `values` where `valid`, keeping `was` (the winner shown)
// until another beats it by `margin`. -1 when none is valid.
template <std::size_t N>
int largest (int was, const std::array<float, N>& values, const std::array<bool, N>& valid, float margin)
{
    int best = -1;
    for (std::size_t i = 0; i < N; ++i)
        if (valid[i] && (best < 0 || values[i] > values[(std::size_t) best])) best = (int) i;
    const bool keep = best >= 0 && was >= 0 && was < (int) N && valid[(std::size_t) was]
                   && values[(std::size_t) best] - values[(std::size_t) was] < margin;
    return keep ? was : best;
}
} // namespace scope::verdict
