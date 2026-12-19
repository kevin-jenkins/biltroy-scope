// Outboard hardware through a host's external-FX insert: Pre before the
// insert, Post after it, and between them the host's output buffer, the
// interface's converters, the hardware and the host's input buffer. Rendered
// here as a delay of a few buffers, a mild EQ and a noise floor, played
// through the real editor, which finds the delay from the audio (LagTracker)
// and lines the EQ curve up with it. A large delay gets the status line's
// hint (DelayNote.h).
#include "doctest.h"
#include "helpers.h"
#include "Post/PostProcessor.h"
#include "Post/DelayNote.h"
#include "Theme/ScopeTheme.h"
#include "BiltroyThemeTokens.h"
#include "post_ui.h"
#include "view_rig.h"

#include <cmath>
#include <memory>
#include <random>
#include <vector>

using P = PostProcessor;
using E = PostUi;

namespace
{
// A hardware loop: the round trip's delay, then a mild EQ (a broad cut in
// the low mids, a lift in the air band, as an outboard EQ or a transformer
// colours), then the interface's own noise floor.
struct HardwareLoop
{
    int    delaySamples;
    double sampleRate;
    static constexpr double kNoiseFloorDb = -90.0;   // a good interface's input, unweighted

    scopetest::Biquad bell  = scopetest::Biquad::peak (sampleRate, 250.0, 0.7, -2.0);
    scopetest::Biquad shelf = scopetest::Biquad::highShelf (sampleRate, 8000.0, 1.5);

    // The level the loop's EQ gives at f, in dB.
    double magDb (double f) const { return bell.magDb (f, sampleRate) + shelf.magDb (f, sampleRate); }

    // Post for the whole of Pre.
    std::vector<float> render (const std::vector<float>& pre)
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        const float floorAmp = (float) (std::pow (10.0, kNoiseFloorDb / 20.0) * std::sqrt (3.0));   // uniform: RMS amp/sqrt3
        std::vector<float> out (pre.size(), 0.0f);
        for (size_t i = 0; i < pre.size(); ++i)
        {
            const float x = i >= (size_t) delaySamples ? pre[i - (size_t) delaySamples] : 0.0f;
            out[i] = shelf.process (bell.process (x)) + floorAmp * u (rng);
        }
        return out;
    }
};

// A round trip: the host's buffer each way, and each converter's filter.
constexpr int kConverterSamples = 40;   // a delta-sigma converter's filter, about 0.8 ms at 48 kHz
int roundTrip (int bufferSamples) { return 2 * bufferSamples + 2 * kConverterSamples; }

// Pre's EQ-curve noise, white at -12 dBFS RMS (its default level).
std::vector<float> preNoise (size_t n)
{
    std::mt19937 rng (74);
    std::normal_distribution<float> g (0.0f, 0.25f);
    std::vector<float> x (n);
    for (auto& v : x) v = g (rng);
    return x;
}

// Post with the EQ curve measuring, through the real editor.
struct Rig
{
    double sr;
    P p;
    std::unique_ptr<E> e;

    explicit Rig (double sampleRate) : sr (sampleRate)
    {
        p.setRateAndBufferSizeDetails (sr, scopetest::kBlk);
        p.prepareToPlay (sr, scopetest::kBlk);
        p.setTestPreActive (true);
        p.lagTracker().setWaitForEstimateForTest (true);   // audio runs far faster than real time here
        e = openPostUi (p);
        e->selectTabForTest (E::TabLinear);
        e->armMeasureForTest();
    }

    // One 60 Hz editor tick per 1/60 s of audio, as a host playing in real
    // time; the EQ worker given each frame's time, as real time gives it.
    void play (const std::vector<float>& pre, const std::vector<float>& post)
    {
        const int kTick = (int) (sr / 60.0);
        for (size_t i = 0; i + (size_t) kTick <= pre.size(); i += (size_t) kTick)
        {
            juce::AudioBuffer<float> a (2, kTick), b (2, kTick);
            for (int c = 0; c < 2; ++c)
            {
                a.copyFrom (c, 0, pre.data()  + i, kTick);
                b.copyFrom (c, 0, post.data() + i, kTick);
            }
            p.injectProgramBlock (a, b);
            REQUIRE (p.waitForEqWorkerForTest (scopetest::kWorkerWaitMs));
            e->tickForTest();
        }
        e->tickForTest();   // the views read the last frame
        e->tickForTest();
    }

    P::MeasResult curve() const { P::MeasResult r; p.getMeasurement (r); return r; }
    size_t seconds (double s) const { return (size_t) (s * sr); }
};

struct Loop { double sr; int buffer; };
} // namespace

TEST_CASE ("External hardware: a hardware loop's delay is found from the audio and its EQ curve reads true")
{
    // The host's buffer each way: 256 at 48 kHz (a tracking setting), 512 at
    // 96 kHz, 1024 at 192 kHz, and 2048 at 44.1 kHz, a mixing setting and
    // about the longest a host's external-FX insert runs at (94 ms).
    Loop loop { 48000.0, 256 };
    SUBCASE ("48 kHz, 256-sample buffers")   { loop = { 48000.0, 256 }; }
    SUBCASE ("96 kHz, 512-sample buffers")   { loop = { 96000.0, 512 }; }
    SUBCASE ("192 kHz, 1024-sample buffers") { loop = { 192000.0, 1024 }; }
    SUBCASE ("44.1 kHz, 2048-sample buffers") { loop = { 44100.0, 2048 }; }
    CAPTURE (loop.sr);
    CAPTURE (loop.buffer);

    Rig rig (loop.sr);
    HardwareLoop hw { roundTrip (loop.buffer), loop.sr };
    // Long enough for the curve to settle after the delay is found: frames
    // averaged before it was lined up fade from the curve's average.
    const auto pre = preNoise (rig.seconds (20.0));
    rig.play (pre, hw.render (pre));

    // The delay: found from the noise, and the EQ curve lined up with it.
    CHECK (rig.p.lagTracker().locked());
    CHECK (rig.p.getAlignLag() == hw.delaySamples);
    const auto r = rig.curve();
    REQUIRE (r.frames > 0);
    CHECK (r.latencySamples + r.alignSamples == hw.delaySamples);

    // The curve: the loop's EQ at every band, to a twentieth of a dB, and
    // trusted (coherent) throughout.
    const int N = rig.p.getEqFftSize();
    for (double f : { 50.0, 250.0, 1000.0, 4000.0, 12000.0, 18000.0 })
    {
        const auto k = (size_t) std::lround (f * N / loop.sr);
        CAPTURE (f);
        CHECK (std::abs (r.magDb[k] - hw.magDb (f)) < 0.05);
        CHECK (r.coh[k] > 0.999f);
    }

    // Every loop here is a large delay: the status line says it is expected.
    const auto note = rig.e->delayNoteForTest();
    INFO ("note: " << note);
    CHECK (note.contains (Names::kLargeDelayHint));
}

// The hint, through the real editor, on the EQ curve and on a tab that
// lines Pre up sample by sample, and only from kLargeDelayMs on.
TEST_CASE ("External hardware: a large delay's hint shows in the status line, a small one's doesn't")
{
    constexpr double sr = scopetest::kSR;
    const int large = roundTrip (256);   // 592 samples, 12.3 ms
    const int small = roundTrip (64);    // 4.3 ms: a short buffer, or an ordinary plugin
    REQUIRE (scope::delay_note::isLarge (1000.0 * large / sr));
    REQUIRE (! scope::delay_note::isLarge (1000.0 * small / sr));

    auto noteFor = [&] (int delay, int tab)
    {
        Rig rig (sr);
        HardwareLoop hw { delay, sr };
        const auto pre = preNoise (rig.seconds (6.0));
        rig.play (pre, hw.render (pre));
        REQUIRE (rig.p.getAlignLag() == delay);
        rig.e->selectTabForTest (tab);
        rig.e->tickForTest();
        return rig.e->delayNoteForTest();
    };

    SUBCASE ("the EQ curve")
    {
        CHECK (noteFor (large, E::TabLinear) == "plugin delay 12.3 ms, " + juce::String (Names::kLargeDelayHint));
        CHECK (noteFor (small, E::TabLinear).isEmpty());   // the curve's own note gives a small delay
    }
    SUBCASE ("a tab that lines Pre up")
    {
        CHECK (noteFor (large, E::TabTransfer) == "lined up for 12.3 ms, " + juce::String (Names::kLargeDelayHint));
        CHECK (noteFor (small, E::TabTransfer) == "lined up for 208 samples (4.3 ms) of plugin delay");
    }
}

// The threshold is where the hint starts, as the note shows the delay: a
// delay that reads 10.0 ms gets it, one that reads 9.9 ms doesn't.
TEST_CASE ("External hardware: the hint starts at kLargeDelayMs, as shown")
{
    constexpr double sr = scopetest::kSR;
    // 478 samples is 9.958 ms, shown as 10.0; 477 is 9.9375, shown as 9.9.
    CHECK (scope::delay_note::linedUp (478, sr, true) == "lined up for 10.0 ms, " + juce::String (Names::kLargeDelayHint));
    CHECK (scope::delay_note::linedUp (477, sr, true) == "lined up for 477 samples (9.9 ms) of plugin delay");
    CHECK (scope::delay_note::eqCurve (scope::kLargeDelayMs - 0.04) == "plugin delay 10.0 ms, " + juce::String (Names::kLargeDelayHint));
    CHECK (scope::delay_note::eqCurve (scope::kLargeDelayMs - 0.06).isEmpty());
    // A delay kept from before the window opened says so, in place of the hint.
    CHECK (scope::delay_note::linedUp (480, sr, false) == "lined up for 480 samples (10.0 ms) of plugin delay, as last measured");
}

// Through the editor: a window reopened on a hardware loop keeps the delay
// as last measured, without the hint, until the audio confirms it; a tab
// that lines nothing up has no note.
TEST_CASE ("External hardware: a kept delay says so before the hint, and a tab that lines nothing up says nothing")
{
    constexpr double sr = scopetest::kSR;
    const int large = roundTrip (256);
    Rig rig (sr);
    HardwareLoop hw { large, sr };
    const auto pre = preNoise (rig.seconds (6.0));
    rig.play (pre, hw.render (pre));
    REQUIRE (rig.p.getAlignLag() == large);

    rig.e.reset();   // the host closes the window and opens it again
    rig.e = openPostUi (rig.p);
    rig.e->selectTabForTest (E::TabTransfer);
    rig.e->tickForTest();
    CHECK (rig.e->delayNoteForTest() == "lined up for 592 samples (12.3 ms) of plugin delay, as last measured");

    rig.e->selectTabForTest (E::TabSpectrum);
    rig.e->tickForTest();
    CHECK (rig.e->delayNoteForTest().isEmpty());
}

// The longest note the hint makes, the search's longest delay, fits the
// status line at the smallest window.
TEST_CASE ("External hardware: the hint fits the status line at the smallest window")
{
    namespace tk = biltroy::theme;
    P p;
    p.prepareToPlay (scopetest::kSR, scopetest::kBlk);
    auto e = openPostUi (p);
    e->setSize (tk::size::windowMinW, tk::size::windowMinH);
    const int room   = e->layoutForTest().status.getWidth();
    const auto font  = scope::theme::font (tk::font::legend);
    const int longest = (int) std::lround (scope::analysis::kMaxLagMs * scopetest::kSR / 1000.0);
    for (const auto& note : { scope::delay_note::linedUp (longest, scopetest::kSR, true),
                              scope::delay_note::eqCurve (scope::analysis::kMaxLagMs) })
    {
        CAPTURE (note);
        CHECK (scopetest::textWidth (font, note) <= room);
    }
}
