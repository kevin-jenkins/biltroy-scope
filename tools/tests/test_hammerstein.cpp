// The Hammerstein kernels (Hammerstein.h), solved from the sweep engine's
// harmonic responses: the weights of sin^m against closed forms, then
// synthetic Hammerstein systems through the real sweep analysis, whose
// kernels must come back within 0.5 dB.

#include "doctest.h"
#include "helpers.h"
#include "Engines/Hammerstein.h"

#include <array>
#include <cmath>
#include <complex>
#include <functional>
#include <random>
#include <vector>

namespace sw = scope::sweep;
namespace hs = scope::hammerstein;

namespace
{
constexpr double kKernelTolDb = 0.5;   // a recovered kernel against its filter
// A kernel the system doesn't have reads the sweep's own floor, which the
// top order's small weight (1/64 for G7 at full scale) lifts by up to 36 dB.
// Where the harmonics are read from low input frequencies (the bottom few
// hundred Hz of the output) that floor is highest.
constexpr double kAbsentDb = -60.0, kAbsentLowDb = -40.0, kLowHz = 500.0;
const double kPi = 3.14159265358979323846;

using scopetest::Biquad;

// One branch of a Hammerstein system: x^m through `filter`, times `gain`.
struct Branch
{
    int order = 1;
    double gain = 1.0;
    Biquad filter;
    std::complex<double> response (double f, double sr) const { return gain * filter.response (f, sr); }
};

// x^m for x = A w sin phi, as its harmonics (sinPowerWeight, checked against
// sin^m itself below), each muted as it nears Nyquist: an oversampled power,
// whose harmonics don't fold back. Its DC is left out: the sweep can't read
// it, and its step where the sweep starts would ring through the filters.
double bandLimitedPower (const sw::Plan& p, int i, double A, int m)
{
    const double w = sw::envelope (p, i);
    if (w == 0.0) return 0.0;
    const double ph = sw::phase (p, i);
    const double f  = p.f1 * std::exp (i / p.sampleRate / p.L);
    const double ny = 0.5 * p.sampleRate, from = 0.95 * ny;
    double sum = 0.0;
    for (int k = m; k >= 1; k -= 2)
    {
        const double fk = k * f;
        const double mute = fk <= from ? 1.0 : fk >= ny ? 0.0 : 0.5 * (1.0 + std::cos (kPi * (fk - from) / (ny - from)));
        sum += mute * std::imag (hs::sinPowerWeight (m, k) * std::polar (1.0, k * ph));
    }
    return std::pow (A * w, m) * sum;
}

// One cycle of the sweep at A (Pre) through the branches (Post), analysed.
scope::SweepResult analyse (const sw::Plan& p, double A, std::vector<Branch> branches)
{
    std::vector<float> pre ((size_t) p.cycleSamples), post ((size_t) p.cycleSamples);
    for (int i = 0; i < p.cycleSamples; ++i)
    {
        pre[(size_t) i] = (float) (A * sw::sample (p, i));
        double y = 0.0;
        for (auto& b : branches)
            y += b.gain * b.filter.process (bandLimitedPower (p, i, A, b.order));
        post[(size_t) i] = (float) y;
    }
    scope::SweepResult r;
    scope::SweepEngine::analyseCycle (p, pre, post, r);
    return r;
}

// Seven branches, each with its own shape, at this rate.
std::vector<Branch> sevenBranches (double sr)
{
    return { { 1, 1.0,  Biquad::peak (sr, 1000.0, 1.0, 6.0) },
             { 2, 0.5,  Biquad::lowPass (sr, 3000.0, 0.707) },
             { 3, 0.3,  Biquad::highPass (sr, 500.0, 0.707) },
             { 4, 0.2,  Biquad::peak (sr, 2000.0, 1.0, -6.0) },
             { 5, 0.2,  Biquad::lowPass (sr, 5000.0, 0.707) },
             { 6, 0.1,  Biquad::highShelf (sr, 4000.0, 6.0) },
             { 7, 0.1,  Biquad::lowPass (sr, 8000.0, 0.707) } };
}

// How far kernel m sits from its branch, worst case where read, and how
// many points were read between loHz and hiHz.
struct Fit { double worstDb = 0.0; int read = 0, inBand = 0; };
Fit fitOf (const scope::HammersteinKernels& k, const Branch& b, double loHz, double hiHz)
{
    Fit fit;
    for (int i = 0; i < k.size(); ++i)
    {
        const double f = k.freqHz[(size_t) i];
        if (f < loHz || f > hiHz) continue;
        ++fit.inBand;
        if (! k.ok (b.order, i)) continue;
        ++fit.read;
        const double want = 20.0 * std::log10 (std::abs (b.response (f, k.sampleRate)));
        fit.worstDb = std::max (fit.worstDb, std::abs (k.db (b.order, i) - want));
    }
    return fit;
}

void checkRecovered (const scope::HammersteinKernels& k, const std::vector<Branch>& branches,
                     double loHz, double hiHz)
{
    for (const auto& b : branches)
    {
        CAPTURE (b.order);
        const auto fit = fitOf (k, b, loHz, hiHz);
        CHECK (fit.inBand > 0);
        CHECK (fit.read == fit.inBand);   // every point in the band is read
        CHECK (fit.worstDb < kKernelTolDb);
    }
}
} // namespace

TEST_CASE ("Hammerstein: the weights rebuild sin^m from its harmonics")
{
    for (int m = 1; m <= hs::kMaxOrder; ++m)
    {
        CAPTURE (m);
        const double dc = (m % 2 == 0) ? hs::choose (m, m / 2) / std::pow (2.0, m) : 0.0;
        double worst = 0.0;
        for (double ph = 0.0; ph < 2.0 * kPi; ph += 0.1)
        {
            double sum = dc;
            for (int k = 1; k <= m; ++k)
                sum += std::imag (hs::sinPowerWeight (m, k) * std::polar (1.0, k * ph));
            worst = std::max (worst, std::abs (sum - std::pow (std::sin (ph), m)));
        }
        CHECK (worst < 1.0e-12);
        CHECK (std::abs (hs::sinPowerWeight (m, m + 1)) == 0.0);   // no harmonic past m
        if (m >= 2) CHECK (std::abs (hs::sinPowerWeight (m, m - 1)) == 0.0);   // nor of the other parity
    }
}

TEST_CASE ("Hammerstein: seven filtered branches come back within 0.5 dB, at every rate")
{
    for (const double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        CAPTURE (sr);
        const auto p = sw::planFor (sr, sw::kLengths[0].seconds);
        const auto branches = sevenBranches (sr);
        const auto k = scope::hammersteinFrom (analyse (p, 1.0, branches), hs::kMaxOrder);
        REQUIRE (k.valid);
        CHECK (k.order == 7);
        CHECK (k.sampleRate == sr);
        CHECK (k.inputPeak == doctest::Approx (1.0).epsilon (1.0e-4));
        checkRecovered (k, branches, 600.0, 18000.0);
    }
}

TEST_CASE ("Hammerstein: a longer sweep reads the kernels lower down")
{
    const auto branches = sevenBranches (scopetest::kSR);
    int lowest[sw::kNumLengths] {};
    for (int len = 0; len < sw::kNumLengths; ++len)
    {
        CAPTURE (len);
        const auto p = sw::planFor (scopetest::kSR, sw::kLengths[len].seconds);
        const auto k = scope::hammersteinFrom (analyse (p, 1.0, branches), hs::kMaxOrder);
        REQUIRE (k.valid);
        checkRecovered (k, branches, 600.0, 18000.0);
        lowest[len] = k.size();
        for (int i = 0; i < k.size(); ++i)
            if (k.ok (1, i)) { lowest[len] = i; break; }
    }
    CHECK (lowest[1] < lowest[0]);
    CHECK (lowest[2] < lowest[1]);
}

TEST_CASE ("Hammerstein: the order is chosen from 1 to 7, and a lower one reads lower down")
{
    const auto p = sw::planFor (scopetest::kSR, sw::kLengths[1].seconds);
    // A third-order system: three branches.
    auto branches = sevenBranches (scopetest::kSR);
    branches.resize (3);
    const auto r = analyse (p, 1.0, branches);

    SUBCASE ("its own order: its kernels, and none above")
    {
        const auto k = scope::hammersteinFrom (r, 3);
        REQUIRE (k.valid);
        CHECK (k.order == 3);
        checkRecovered (k, branches, 300.0, 18000.0);
        for (int m = 4; m <= hs::kMaxOrder; ++m)
        {
            CHECK (k.kernel[(size_t) (m - 1)].empty());
            CHECK_FALSE (k.ok (m, k.size() / 2));
        }
    }
    SUBCASE ("order 7 on it: the same kernels, and the ones above near nothing")
    {
        const auto k = scope::hammersteinFrom (r, 7);
        checkRecovered (k, branches, 600.0, 18000.0);
        for (int m = 4; m <= hs::kMaxOrder; ++m)
            for (int i = 0; i < k.size(); ++i)
                if (k.solved (m, i))
                {
                    CAPTURE (m);
                    CAPTURE (k.freqHz[(size_t) i]);
                    CHECK (k.db (m, i) < (k.freqHz[(size_t) i] >= kLowHz ? kAbsentDb : kAbsentLowDb));
                }
    }
    SUBCASE ("order 1 is the linear response")
    {
        const auto k = scope::hammersteinFrom (r, 1);
        CHECK (k.order == 1);
        for (int i = 0; i < k.size(); ++i)
        {
            REQUIRE (k.ok (1, i));
            CHECK (std::abs (k.kernel[0][(size_t) i] - r.linear[(size_t) i]) < 1.0e-12);
        }
    }
    SUBCASE ("out of range: clamped to 1 and to 7")
    {
        CHECK (scope::hammersteinFrom (r, 0).order == 1);
        CHECK (scope::hammersteinFrom (r, -3).order == 1);
        CHECK (scope::hammersteinFrom (r, 9).order == 7);
    }
    SUBCASE ("a lower order is read further down")
    {
        const auto first = [] (const scope::HammersteinKernels& k)
        {
            for (int i = 0; i < k.size(); ++i) if (k.ok (1, i)) return i;
            return k.size();
        };
        const int at3 = first (scope::hammersteinFrom (r, 3)), at7 = first (scope::hammersteinFrom (r, 7));
        CHECK (at3 < at7);
        CHECK (first (scope::hammersteinFrom (r, 1)) == 0);
    }
}

TEST_CASE ("Hammerstein: a static curve has flat kernels at its coefficients")
{
    // y = x - 0.3 x³ + 0.2 x⁵ - 0.1 x⁷, a soft symmetric curve with no
    // memory: every kernel a constant, the even ones zero (20 dB further
    // under than kAbsentDb: with no filters there is less for the sweep to
    // resolve). Its top orders are large enough to read: x⁷/5040, as in
    // sin x, would put H7 near -110 dB, in the sweep's own floor.
    const double a[] = { 1.0, 0.0, -0.3, 0.0, 0.2, 0.0, -0.1 };
    std::vector<Branch> branches;
    for (int m = 1; m <= 7; ++m)
        if (a[m - 1] != 0.0) branches.push_back ({ m, a[m - 1], Biquad() });
    const auto p = sw::planFor (scopetest::kSR, sw::kLengths[1].seconds);
    const auto k = scope::hammersteinFrom (analyse (p, 1.0, branches), 7);
    REQUIRE (k.valid);
    checkRecovered (k, branches, 300.0, 18000.0);
    for (int m : { 2, 4, 6 })
        for (int i = 0; i < k.size(); ++i)
            if (k.solved (m, i)) CHECK (k.db (m, i) < (k.freqHz[(size_t) i] >= kLowHz ? kAbsentDb - 20.0 : kAbsentLowDb - 20.0));
}

TEST_CASE ("Hammerstein: the sweep's level is divided out")
{
    // The same system at -20 dBFS reads the same kernels: only A changes.
    auto branches = sevenBranches (scopetest::kSR);
    branches.resize (3);
    const auto p = sw::planFor (scopetest::kSR, sw::kLengths[1].seconds);
    const auto k = scope::hammersteinFrom (analyse (p, 0.1, branches), 3);
    REQUIRE (k.valid);
    CHECK (k.inputPeak == doctest::Approx (0.1).epsilon (1.0e-3));
    checkRecovered (k, branches, 300.0, 18000.0);
}

TEST_CASE ("Hammerstein: silence and no sweep give no kernels, never NaN")
{
    const auto p = sw::planFor (scopetest::kSR, sw::kLengths[0].seconds);

    SUBCASE ("no sweep analysed")
    {
        const auto k = scope::hammersteinFrom (scope::SweepResult(), 7);
        CHECK_FALSE (k.valid);
        CHECK (k.size() == 0);
    }
    SUBCASE ("Pre silent: nothing to scale by")
    {
        std::vector<float> pre ((size_t) p.cycleSamples, 0.0f), post = pre;
        scope::SweepResult r;
        scope::SweepEngine::analyseCycle (p, pre, post, r);
        CHECK_FALSE (scope::hammersteinFrom (r, 7).valid);
    }
    SUBCASE ("Post silent: solved at the floor, and no kernel clear of the noise")
    {
        const auto k = scope::hammersteinFrom (analyse (p, 1.0, {}), 7);
        REQUIRE (k.valid);
        for (int m = 1; m <= 7; ++m)
            for (int i = 0; i < k.size(); ++i)
            {
                CHECK_FALSE (k.ok (m, i));
                if (k.solved (m, i)) CHECK (k.db (m, i) == hs::kFloorDb);
            }
    }
}

TEST_CASE ("Hammerstein: a hard clipper gives finite kernels, the odd ones leading")
{
    // Clipping at half the sweep's peak: not a polynomial, and computed at
    // the plain rate its harmonics fold, so the model is only approximate.
    // It must stay finite, read the fundamental near the clipper's average
    // gain, and keep the even kernels (a symmetric curve has none) under
    // the odd ones.
    const auto p = sw::planFor (scopetest::kSR, sw::kLengths[1].seconds);
    std::vector<float> pre ((size_t) p.cycleSamples), post ((size_t) p.cycleSamples);
    for (int i = 0; i < p.cycleSamples; ++i)
    {
        pre[(size_t) i]  = (float) sw::sample (p, i);
        post[(size_t) i] = std::clamp (pre[(size_t) i], -0.5f, 0.5f);
    }
    scope::SweepResult r;
    scope::SweepEngine::analyseCycle (p, pre, post, r);
    const auto k = scope::hammersteinFrom (r, 7);
    REQUIRE (k.valid);
    double odd = -300.0, even = -300.0;
    for (int m = 1; m <= 7; ++m)
        for (int i = 0; i < k.size(); ++i)
        {
            if (! k.ok (m, i)) continue;
            CHECK (std::isfinite (std::abs (k.kernel[(size_t) (m - 1)][(size_t) i])));
            if (k.freqHz[(size_t) i] < 1000.0 || k.freqHz[(size_t) i] > 2000.0) continue;
            (m % 2 ? odd : even) = std::max (m % 2 ? odd : even, k.db (m, i));
        }
    CHECK (even < odd - 20.0);
}

TEST_CASE ("Hammerstein: a linear plugin's noise is never read as a kernel")
{
    // Dividing H_m by A^(m-1) lifts a quiet sweep's noise most in the top
    // orders: at -30 dBFS, noise 115 dB down would read G7 far over 0 dB.
    // Each kernel's own floor, carried through the solve, keeps every one
    // past G1 from counting, while G1 reads the plugin's unity gain.
    struct Case { const char* name; double peakDb, noiseDb; };
    const Case cases[] = { { "-12 dBFS, noise at -115 dBFS", -12.0, -115.0 },
                           { "-30 dBFS, noise at -115 dBFS", -30.0, -115.0 },
                           { "-40 dBFS, bit-exact",           -40.0, -400.0 } };
    const auto p = sw::planFor (scopetest::kSR, sw::kLengths[0].seconds);
    for (const auto& c : cases)
    {
        CAPTURE (c.name);
        const double A = std::pow (10.0, c.peakDb / 20.0), noise = std::pow (10.0, c.noiseDb / 20.0);
        std::mt19937 rng (71);
        std::normal_distribution<double> gauss (0.0, noise);
        std::vector<float> pre ((size_t) p.cycleSamples), post ((size_t) p.cycleSamples);
        for (int i = 0; i < p.cycleSamples; ++i)
        {
            pre[(size_t) i]  = (float) (A * sw::sample (p, i));
            post[(size_t) i] = (float) (pre[(size_t) i] + (c.noiseDb > -300.0 ? gauss (rng) : 0.0));
        }
        scope::SweepResult r;
        scope::SweepEngine::analyseCycle (p, pre, post, r);
        const auto k = scope::hammersteinFrom (r, 7);
        REQUIRE (k.valid);
        int linear = 0, band = 0;
        for (int i = 0; i < k.size(); ++i)
        {
            for (int m = 2; m <= hs::kMaxOrder; ++m)
            {
                CAPTURE (m);
                CAPTURE (k.freqHz[(size_t) i]);
                CHECK_FALSE (k.ok (m, i));
            }
            if (k.freqHz[(size_t) i] < 100.0 || k.freqHz[(size_t) i] > 10000.0 || ! k.solved (1, i)) continue;
            ++band;
            if (k.ok (1, i) && std::abs (k.db (1, i)) < 0.1) ++linear;
        }
        CHECK (band > 100);
        CHECK (linear == band);
    }
}
