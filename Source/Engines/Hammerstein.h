/*
  ==============================================================================
    Hammerstein.h - the Hammerstein model of a plugin, solved from one
    analysed sweep (Sweep.h): the kernels G1 .. GN, N up to 7.

    A Hammerstein model is a sum of branches, each a power of the input
    through its own linear filter:

        y = G1 * x  +  G2 * x²  +  ...  +  GN * x^N

    For a sine of amplitude A, sin^m phi is a sum of harmonics k = m, m-2,
    ..., each with a known complex weight c(m, k) (sinPowerWeight). So the
    k-th harmonic response the sweep reads at output frequency F (input F/k,
    divided by A, as SweepResult holds it) is

        H_k (F) = sum over m = k, k+2, .. <= N of  c(m, k) A^(m-1) G_m (F)

    an upper triangular system at each F, solved from the top order down
    (Novák et al., "Nonlinear system identification using exponential
    swept-sine signal", 2010). A is the sweep's peak in Pre's capture.

    A kernel is read at F only where every harmonic it is solved from was
    read there: a higher order needs higher harmonics, which the sweep
    resolves only higher up (sweep::kMinWindowCycles), so a lower order
    reaches lower frequencies. And it counts only where it stands clear of
    its own noise floor: each harmonic's floor, carried through the same
    solve. Dividing by A^(m-1) magnifies a quiet sweep's noise most in the
    top orders, so a linear plugin's G7 is noise, never a curve. Plain C++ on the analysed result: no JUCE,
    no threads; the sweep analyser runs it beside the THD.
  ==============================================================================
*/
#pragma once

#include "Sweep.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <vector>

namespace scope
{
namespace hammerstein
{
    inline constexpr int    kMinOrder     = 1;
    inline constexpr int    kMaxOrder     = sweep::kMaxHarmonic;   // H2 .. H7 solve G1 .. G7
    inline constexpr int    kDefaultOrder = kMaxOrder;
    inline constexpr double kSilentPreDb  = -150.0;   // a sweep peak under this: nothing to scale by
    inline constexpr double kFloorDb      = -300.0;   // what a zero kernel reads
    // A harmonic is used only from this ratio above the lowest input
    // frequency the sweep read it at: its first readings, from a window
    // only just long enough (sweep::kMinWindowCycles), are a little off,
    // and the top order's small weight (1/64 for G7) magnifies that into
    // every kernel solved from it.
    inline constexpr double kLowEdgeMargin = 1.5;
    // The least floor a harmonic response is given, relative to the
    // sweep: a bit-exact capture reads no noise at all, yet its float
    // rounding still leaves a residue this far under the sweep.
    inline constexpr double kMinFloor = 1.0e-6;   // -120 dB

    inline int clampOrder (int order) { return std::clamp (order, kMinOrder, kMaxOrder); }

    // n choose k, small n.
    inline double choose (int n, int k)
    {
        double c = 1.0;
        for (int i = 1; i <= k; ++i) c = c * (n - k + i) / i;
        return c;
    }

    // The k-th harmonic of sin^m phi, as a complex gain on sin (k phi), the
    // basis SweepResult's harmonic phases use: sin^m phi holds
    // Im (c e^(j k phi)) of it. Zero unless 1 <= k <= m with m - k even.
    // From sin = (e^(j phi) - e^(-j phi)) / 2j: c = 2j (2j)^-m C(m, p) (-1)^(m-p), p = (m+k)/2.
    inline std::complex<double> sinPowerWeight (int m, int k)
    {
        if (k < 1 || k > m || (m - k) % 2 != 0) return {};
        const int p = (m + k) / 2;
        const std::complex<double> twoJ (0.0, 2.0);
        const double sign = ((m - p) % 2 == 0) ? 1.0 : -1.0;
        return twoJ * std::pow (twoJ, -m) * choose (m, p) * sign;
    }
}

//==============================================================================
// The kernels' frequency responses, on the sweep's grid of output
// frequencies: kernel[m - 1][i] is G_m at freqHz[i], read where ok.
struct HammersteinKernels
{
    bool     valid = false;          // false: no sweep, or Pre silent
    uint32_t capture = 0;            // the sweep capture it is from
    int      order = 0;              // N: the kernels solved, G1 .. GN
    double   sampleRate = 0.0;
    double   inputPeak = 0.0;        // A: the sweep's peak in Pre's capture (linear)
    std::vector<double> freqHz;
    std::array<std::vector<std::complex<double>>, hammerstein::kMaxOrder> kernel;
    std::array<std::vector<uint8_t>, hammerstein::kMaxOrder> kernelOk;     // solved: its harmonics were read
    std::array<std::vector<double>,  hammerstein::kMaxOrder> kernelFloor;  // |G_m| the noise alone would read
    std::array<std::vector<uint8_t>, hammerstein::kMaxOrder> kernelClear;  // solved, and clear of that floor

    int  size() const { return (int) freqHz.size(); }
    bool solved (int m, int i) const
    {
        return m >= 1 && m <= order && kernelOk[(size_t) (m - 1)][(size_t) i] != 0;
    }
    // A kernel worth showing at i: solved, and clear of its noise floor.
    bool ok (int m, int i) const
    {
        return solved (m, i) && kernelClear[(size_t) (m - 1)][(size_t) i] != 0;
    }
    double db (int m, int i) const
    {
        const double a = std::abs (kernel[(size_t) (m - 1)][(size_t) i]);
        return a > 0.0 && std::isfinite (a) ? 20.0 * std::log10 (a) : hammerstein::kFloorDb;
    }
};

namespace hammerstein
{
    // One harmonic response read at an output frequency, its noise floor
    // there, and whether it was read.
    struct Reading { std::complex<double> h; double floor = 0.0; bool ok = false; };

    inline double floorPoint (const std::vector<double>& v, int j)
    {
        return j < (int) v.size() && std::isfinite (v[(size_t) j]) ? v[(size_t) j] : 0.0;
    }

    // The lowest input frequency the sweep read harmonic k at (k >= 2);
    // infinity if it read none.
    inline double lowestRead (const SweepResult& r, int k)
    {
        for (size_t i = 0; i < r.freqHz.size(); ++i)
            if (r.harmonicOk (k, (int) i)) return r.freqHz[i];
        return std::numeric_limits<double>::infinity();
    }

    // H_k at output frequency F: the k-th harmonic for an input at F / k,
    // linearly interpolated between the grid's points; read only if both
    // points were, kLowEdgeMargin above the lowest one read (`lowest`).
    // H1 is the linear response, read wherever the grid is.
    inline Reading harmonicAt (const SweepResult& r, int k, double outputHz, double lowest)
    {
        const int points = (int) r.freqHz.size();
        if (points < 2) return {};
        const double lo = r.freqHz.front(), hi = r.freqHz.back();
        const double f = outputHz / k;
        if (! (f >= lo && f <= hi)) return {};
        if (k > 1 && ! (f >= kLowEdgeMargin * lowest)) return {};
        const double u = std::log (f / lo) / std::log (hi / lo) * (points - 1);
        const int j = std::min ((int) std::floor (u), points - 2);
        const double a = u - j;
        const auto& h  = k == 1 ? r.linear : r.harmonic[(size_t) (k - 2)];
        const auto& fl = k == 1 ? r.linearFloor : r.harmonicFloor[(size_t) (k - 2)];
        if (k > 1 && ! (r.harmonicOk (k, j) && r.harmonicOk (k, j + 1))) return {};
        const double floor = floorPoint (fl, j) * (1.0 - a) + floorPoint (fl, j + 1) * a;
        return { h[(size_t) j] * (1.0 - a) + h[(size_t) j + 1] * a, std::max (floor, kMinFloor), true };
    }

    // The kernels at one output frequency, from the top order down. A
    // kernel is read only if its own harmonic and every higher kernel it
    // subtracts were. Its floor is its harmonic's floor and the floors of
    // the kernels it subtracts, added as powers and scaled like the kernel.
    using Lowest = std::array<double, kMaxOrder + 1>;   // lowestRead, by harmonic
    inline void solvePoint (const SweepResult& r, const Lowest& lowest, double outputHz, int order, double A,
                            HammersteinKernels& out, size_t i)
    {
        for (int m = order; m >= 1; --m)
        {
            const auto hm = harmonicAt (r, m, outputHz, lowest[(size_t) m]);
            bool ok = hm.ok;
            std::complex<double> rest = hm.h;
            double power = hm.floor * hm.floor;
            for (int j = m + 2; j <= order; j += 2)
            {
                const auto w = sinPowerWeight (j, m) * std::pow (A, j - 1);
                const double fj = std::abs (w) * out.kernelFloor[(size_t) (j - 1)][i];
                ok = ok && out.kernelOk[(size_t) (j - 1)][i] != 0;
                rest -= w * out.kernel[(size_t) (j - 1)][i];
                power += fj * fj;
            }
            const auto scale = sinPowerWeight (m, m) * std::pow (A, m - 1);
            const auto g = ok ? rest / scale : std::complex<double>();
            const double floor = std::sqrt (power) / std::abs (scale);
            out.kernel     [(size_t) (m - 1)][i] = g;
            out.kernelOk   [(size_t) (m - 1)][i] = ok ? 1 : 0;
            out.kernelFloor[(size_t) (m - 1)][i] = floor;
            out.kernelClear[(size_t) (m - 1)][i] = ok && std::abs (g) >= analysis::kClearOfFloor * floor ? 1 : 0;   // NaN: no
        }
    }

    inline void sizeFor (HammersteinKernels& out, size_t points)
    {
        for (int m = 1; m <= kMaxOrder; ++m)
        {
            out.kernel  [(size_t) (m - 1)].assign (m <= out.order ? points : 0, {});
            out.kernelOk[(size_t) (m - 1)].assign (m <= out.order ? points : 0, 0);
            out.kernelFloor[(size_t) (m - 1)].assign (m <= out.order ? points : 0, 0.0);
            out.kernelClear[(size_t) (m - 1)].assign (m <= out.order ? points : 0, 0);
        }
    }
}

// The kernels G1 .. G`order` (clamped to 1 .. 7) of the sweep `r`. Not
// valid if `r` isn't, or its Pre was silent.
inline HammersteinKernels hammersteinFrom (const SweepResult& r, int order)
{
    HammersteinKernels out;
    out.order = hammerstein::clampOrder (order);
    if (! r.valid || ! (r.preLevelDb > hammerstein::kSilentPreDb)) return out;
    out.capture = r.capture;
    out.sampleRate = r.plan.sampleRate;
    out.inputPeak = std::pow (10.0, r.preLevelDb / 20.0);
    out.freqHz = r.freqHz;
    hammerstein::sizeFor (out, out.freqHz.size());
    hammerstein::Lowest lowest {};
    for (int k = 2; k <= out.order; ++k) lowest[(size_t) k] = hammerstein::lowestRead (r, k);
    for (size_t i = 0; i < out.freqHz.size(); ++i)
        hammerstein::solvePoint (r, lowest, out.freqHz[i], out.order, out.inputPeak, out, i);
    out.valid = true;
    return out;
}
} // namespace scope
