// LagTracker: the delay estimate runs on the tracker's own worker,
// never on the thread calling update() (the editor's tick, on the message
// thread), and an answer for audio from before the tracking started over is
// dropped.

#include "doctest.h"
#include "helpers.h"
#include "programme.h"
#include "distorted_noise.h"
#include "step_mark.h"
#include "Engines/LagTracker.h"
#include "Engines/SweepPlan.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>
#include "waits.h"

namespace
{

struct Feed
{
    std::atomic<bool> hold { false };   // first: outlives the tracker, whose worker reads it
    scope::LagTracker t;
    std::vector<float> pre, post;
    uint64_t pos = 0;

    Feed (int lag, double seconds = 30.0)
    {
        pre = scopetest::programme ((int) (seconds * scopetest::kSR), 154, scopetest::kSR);
        post.assign (pre.size(), 0.0f);
        for (size_t i = (size_t) lag; i < pre.size(); ++i) post[i] = 0.5f * pre[i - (size_t) lag];
        t.setEstimateHookForTest ([this] { while (hold.load()) std::this_thread::sleep_for (std::chrono::milliseconds (1)); });
    }
    ~Feed() { hold = false; }
    // One editor tick's capture (1/60 s), as PostTabs hands it over.
    void tick (double sr = scopetest::kSR)
    {
        const int n = (int) (scopetest::kSR / 60.0);
        const size_t at = (size_t) (pos % (uint64_t) (pre.size() - (size_t) n));
        pos += (uint64_t) n;
        t.update (pre.data() + at, post.data() + at, n, sr, pos);
    }
    // Ticks until an estimate has been handed to the worker.
    void tickUntilRunning (double sr = scopetest::kSR)
    {
        for (int i = 0; i < 60 * 20 && ! t.estimateRunningForTest(); ++i) tick (sr);
        REQUIRE (t.estimateRunningForTest());
    }
    // Waits (bounded) for the worker to have run `n` estimates in all.
    void waitForEstimates (int n)
    {
        scopetest::waitUntil ([&] { return t.estimatesForTest() >= n; });
        REQUIRE (t.estimatesForTest() >= n);
    }
    // Ticks, letting each estimate finish, until the lag locks.
    void lockOn()
    {
        for (int i = 0; i < 60 * 20 && ! t.locked(); ++i)
        {
            tick();
            if (t.estimateRunningForTest()) waitForEstimates (t.estimatesForTest() + 1);
        }
        REQUIRE (t.locked());
    }
};
} // namespace

TEST_CASE ("Delay estimate: update hands the estimate to a worker and returns; the answer is applied on a later tick")
{
    Feed f (300);
    f.hold = true;   // the worker stays inside its estimate
    f.tickUntilRunning();
    // A second of ticks while the estimate runs: every one returns, none
    // runs an estimate of its own or queues a second.
    for (int i = 0; i < 60; ++i) f.tick();
    CHECK (f.t.estimatesForTest() == 0);
    CHECK_FALSE (f.t.locked());

    f.hold = false;
    f.waitForEstimates (1);
    CHECK (f.t.estimatesForTest() == 1);
    f.tick();
    CHECK (f.t.locked());
    CHECK (f.t.lagSamples() == 300);
}

TEST_CASE ("Delay estimate: the answer is the same as when the estimate ran inline")
{
    // Waiting for each estimate makes the timing the old inline one; the
    // estimate itself is the same function on the same window.
    for (const int lag : { 0, 128, 300, 4800 })
    {
        CAPTURE (lag);
        Feed f (lag);
        f.t.setWaitForEstimateForTest (true);
        int ticks = 0;
        while (! f.t.locked() && ticks < 60 * 20) { f.tick(); ++ticks; }
        REQUIRE (f.t.locked());
        CHECK (f.t.lagSamples() == lag);
    }
}

TEST_CASE ("Delay estimate: an answer for audio from before a reconfirm is dropped")
{
    Feed f (300);
    f.lockOn();
    REQUIRE (f.t.lagSamples() == 300);

    f.hold = true;
    f.tickUntilRunning();
    const int before = f.t.estimatesForTest();
    f.t.reconfirm();          // a new window: that estimate heard the old one's audio
    f.hold = false;
    f.waitForEstimates (before + 1);
    f.tick();
    CHECK_FALSE (f.t.locked());     // not confirmed by audio from before
    CHECK (f.t.aligning());         // the kept lag still lines Pre up meanwhile
    CHECK (f.t.lagSamples() == 300);
}

TEST_CASE ("Delay estimate: an answer for the old sample rate is dropped")
{
    Feed f (300);
    f.lockOn();

    f.hold = true;
    f.tickUntilRunning();
    const int before = f.t.estimatesForTest();
    f.tick (96000.0);         // the host changed rate: the tracking starts over
    f.hold = false;
    f.waitForEstimates (before + 1);
    f.tick (96000.0);
    CHECK_FALSE (f.t.locked());
    CHECK_FALSE (f.t.aligning());
}

TEST_CASE ("Delay estimate: a first estimate still out when the window closes doesn't lock the reopened one")
{
    // Nothing kept yet: the answer from the old window's audio would lock
    // the new one, Null Listen and all, with no fresh measurement.
    Feed f (300);
    f.hold = true;
    f.tickUntilRunning();
    REQUIRE_FALSE (f.t.locked());
    const int before = f.t.estimatesForTest();
    f.t.reconfirm();          // the window closed and a new one opened
    f.hold = false;
    f.waitForEstimates (before + 1);
    f.tick();
    CHECK_FALSE (f.t.locked());
}

TEST_CASE ("Delay estimate: an answer for the old rate that finished before the rate change is dropped too")
{
    Feed f (300);
    f.hold = true;
    f.tickUntilRunning();
    const int before = f.t.estimatesForTest();
    f.hold = false;
    f.waitForEstimates (before + 1);   // finished, not yet taken
    f.tick (96000.0);
    CHECK_FALSE (f.t.locked());
    CHECK (f.t.lagSamples() == 0);     // never applied
}

// The Attack/Release step through a compressor that adds no delay read 22
// samples at 44.1 kHz, half a cycle of its 1 kHz tone. While the step plays,
// the tracker finds the delay from its edges.
namespace
{
// Ticks a step through a compressor at `lag` into t for `seconds`.
void feedStep (scope::LagTracker& t, int lag, double sr, double seconds)
{
    const auto pre = scopetest::levelStep ((int) (seconds * sr), sr);
    const auto comp = scopetest::compressAt (pre, sr);
    std::vector<float> post (pre.size(), 0.0f);
    for (size_t i = (size_t) lag; i < pre.size(); ++i) post[i] = comp[i - (size_t) lag];
    const int n = (int) (sr / 60.0);
    for (size_t at = 0; at + (size_t) n <= pre.size(); at += (size_t) n)
        t.update (pre.data() + at, post.data() + at, n, sr, (uint64_t) (at + (size_t) n));
}
} // namespace

TEST_CASE ("LagTracker: while the Attack/Release step plays, the delay is the plugin's, not half a cycle")
{
    for (int lag : { 0, 64 })
    {
        CAPTURE (lag);
        scope::LagTracker t;
        t.setWaitForEstimateForTest (true);
        t.setStepTone (1000.0);
        feedStep (t, lag, 44100.0, 20.0);
        CHECK (t.locked());
        CHECK (t.lagSamples() == lag);
    }
    // Without being told, the tracker lands half a cycle out: the test is not vacuous.
    scope::LagTracker blind;
    blind.setWaitForEstimateForTest (true);
    feedStep (blind, 0, 44100.0, 20.0);
    CHECK (blind.lagSamples() != 0);
}

// A compressor with a 0.1 ms attack clamps the step's edge within its first
// period, and the edge alone gives no delay: Pre's mark before the rise does.
TEST_CASE ("LagTracker: Pre's marked step locks a fast compressor's delay")
{
    const double sr = 44100.0;
    const auto pre  = scopetest::markedStep ((int) (20.0 * sr), sr);
    const auto comp = scopetest::compressAt (pre, sr, 0.1);
    for (int lag : { 0, 64 })
    {
        CAPTURE (lag);
        std::vector<float> post (pre.size(), 0.0f);
        for (size_t i = (size_t) lag; i < pre.size(); ++i) post[i] = comp[i - (size_t) lag];
        scope::LagTracker t;
        t.setWaitForEstimateForTest (true);
        t.setStepTone (1000.0);
        const int n = (int) (sr / 60.0);
        for (size_t at = 0; at + (size_t) n <= pre.size(); at += (size_t) n)
            t.update (pre.data() + at, post.data() + at, n, sr, (uint64_t) (at + (size_t) n));
        CHECK (t.locked());
        CHECK (t.lagSamples() == lag);
    }
}

TEST_CASE ("LagTracker: the step starting drops what was heard before it")
{
    Feed f (0, 10.0);
    f.t.setWaitForEstimateForTest (true);
    f.lockOn();
    const int before = f.t.estimatesForTest();
    f.t.setStepTone (1000.0);
    // No estimate until a whole window of audio from after the switch.
    const int need = scope::analysis::requiredLagSamples (scopetest::kSR);
    const int ticks = need / (int) (scopetest::kSR / 60.0) - 1;
    for (int i = 0; i < ticks; ++i) f.tick();
    CHECK (f.t.estimatesForTest() == before);
    CHECK (f.t.lagSamples() == 0);   // kept meanwhile
}

// A sweep is a tone at every moment: an estimate from it lands a period or
// more out, a different one each time, and each answer moved the
// alignment, dropping the Distortion tab's capture under way.
// `cycles` of Pre's sweep at length `length`, through `delay` samples, an
// editor tick (1/60 s) at a time; `afterTick` runs after each.
template <typename AfterTick>
static void feedSweep (Feed& f, int delay, int cycles, int length, AfterTick afterTick)
{
    const auto plan = scope::sweep::planFor (scopetest::kSR, scope::sweep::kLengths[length].seconds);
    const int total = cycles * plan.cycleSamples;
    std::vector<float> pre ((size_t) total), post ((size_t) total, 0.0f);
    for (int i = 0; i < total; ++i) pre[(size_t) i] = (float) (0.5 * scope::sweep::sample (plan, i % plan.cycleSamples));
    for (int i = delay; i < total; ++i) post[(size_t) i] = 0.8f * pre[(size_t) (i - delay)];
    const int n = (int) (scopetest::kSR / 60.0);
    for (int at = 0; at + n <= total; at += n)
    {
        f.pos += (uint64_t) n;
        f.t.update (pre.data() + at, post.data() + at, n, scopetest::kSR, f.pos);
        afterTick();
    }
}

TEST_CASE ("LagTracker: while the sweep plays, the delay music gave it holds")
{
    Feed f (64, 10.0);
    f.t.setWaitForEstimateForTest (true);
    f.lockOn();
    REQUIRE (f.t.lagSamples() == 64);
    const int before = f.t.estimatesForTest();

    f.t.setSweepPlaying (true);
    feedSweep (f, 64, 4, 1, [&] { CHECK (f.t.lagSamples() == 64); });
    CHECK (f.t.estimatesForTest() == before);   // none from the sweep

    // Music again: the tracker estimates from it, and from it only. The
    // capture drained as the sweep stops ends with it, and Post carries it
    // for up to the longest delay looked for: neither is heard.
    f.t.setSweepPlaying (false);
    f.tick();   // the capture drained as it stops, which ends with the sweep
    const int n = (int) (scopetest::kSR / 60.0);
    const int need = scope::analysis::requiredLagSamples (scopetest::kSR);
    const int tail = (int) (scope::analysis::kMaxLagMs * 1.0e-3 * scopetest::kSR);
    for (int i = 0; i < (need + tail) / n - 1; ++i) f.tick();
    CHECK (f.t.estimatesForTest() == before);   // not until a whole window of music
    for (int i = 0; i < 60 && f.t.estimatesForTest() == before; ++i) f.tick();
    CHECK (f.t.estimatesForTest() > before);
    CHECK (f.t.lagSamples() == 64);
}

TEST_CASE ("LagTracker: a sweep with no delay locked finds one close enough for the sweep, then holds it")
{
    // Measure pressed before any music: a linear-phase EQ's 150 ms is
    // further out than the 2 s sweep looks for its own delay.
    constexpr int kDelay = 7200;
    const auto plan = scope::sweep::planFor (scopetest::kSR, scope::sweep::kLengths[1].seconds);
    const double reach = 0.5 * -scope::sweep::harmonicDelaySamples (plan, 2);
    REQUIRE (kDelay > reach);

    Feed f (kDelay, 10.0);
    f.t.setWaitForEstimateForTest (true);
    f.t.setSweepPlaying (true);
    int lockedAt = -1, moves = 0;
    feedSweep (f, kDelay, 6, 1, [&]
    {
        if (! f.t.locked()) return;
        if (lockedAt >= 0 && f.t.lagSamples() != lockedAt) ++moves;
        lockedAt = f.t.lagSamples();
    });
    REQUIRE (f.t.locked());
    CHECK (std::abs (f.t.lagSamples() - kDelay) < reach);
    CHECK (moves == 0);   // locked once, then held
}

TEST_CASE ("LagTracker: the delay a sweep finds replaces the held one, only while it plays")
{
    Feed f (64, 10.0);
    f.t.setWaitForEstimateForTest (true);
    f.lockOn();
    REQUIRE (f.t.lagSamples() == 64);
    f.t.sweepFound (7200, scopetest::kSR);
    CHECK (f.t.lagSamples() == 64);   // no sweep playing: music finds it

    f.t.setSweepPlaying (true);
    f.t.sweepFound (-1, scopetest::kSR);       // none found
    f.t.sweepFound (7200, 2.0 * scopetest::kSR);   // at another rate
    CHECK (f.t.lagSamples() == 64);
    f.t.sweepFound (7200, scopetest::kSR);
    CHECK (f.t.locked());
    CHECK (f.t.lagSamples() == 7200);
    feedSweep (f, 7200, 2, 1, [&] { CHECK (f.t.lagSamples() == 7200); });   // and holds

    // The chain is still the old one here, so music brings its delay back.
    f.t.setSweepPlaying (false);
    CHECK (f.t.aligning());
    CHECK (f.t.locked());             // waiting for Pre to take a new length
    f.t.sweepOver();
    CHECK (f.t.aligning());
    CHECK_FALSE (f.t.locked());       // in force, but music has the last word
    f.t.sweepFound (300, scopetest::kSR);
    CHECK (f.t.lagSamples() == 7200);
    for (int i = 0; i < 600 && f.t.lagSamples() != 64; ++i) f.tick();
    CHECK (f.t.lagSamples() == 64);
}

TEST_CASE ("LagTracker: an estimate under way when the sweep starts is dropped")
{
    Feed f (64, 10.0);
    f.hold = true;
    f.tickUntilRunning();
    f.t.setSweepPlaying (true);
    f.hold = false;
    f.waitForEstimates (1);
    f.tick();   // takes the answer: from before the sweep, so dropped
    CHECK_FALSE (f.t.locked());
}

TEST_CASE ("LagTracker: a step it can't read keeps the delay music gave it")
{
    // A low tone through a compressor: once, this locked about 250 ms out
    // over the right lag.
    Feed f (64, 10.0);
    f.t.setWaitForEstimateForTest (true);
    f.lockOn();
    REQUIRE (f.t.lagSamples() == 64);
    f.t.setStepTone (100.0);
    const auto pre = scopetest::levelSteps ((int) (15.0 * scopetest::kSR), scopetest::kSR, { -10.0, -40.0 }, 0.5, 100.0);
    const auto comp = scopetest::compressAt (pre, scopetest::kSR);
    std::vector<float> post (pre.size(), 0.0f);
    for (size_t i = 64; i < pre.size(); ++i) post[i] = comp[i - 64];
    const int n = (int) (scopetest::kSR / 60.0);
    for (size_t at = 0; at + (size_t) n <= pre.size(); at += (size_t) n)
    {
        f.pos += (uint64_t) n;
        f.t.update (pre.data() + at, post.data() + at, n, scopetest::kSR, f.pos);
    }
    CHECK (f.t.lagSamples() == 64);
}

TEST_CASE ("Delay estimate: Pre's white noise through a distortion is found at its delay")
{
    // The EQ curve's noise has a steady level, and a distortion flattens it
    // further: the envelopes match nothing, though Post's waveform still
    // follows Pre's closely. Through Cubase's Distortion, no estimate came.
    const int n = scope::analysis::requiredLagSamples (scopetest::kSR) + 4800;
    const auto pre = scopetest::preNoise (n);
    for (auto d : scopetest::kDistortions)
        for (int delay : { 0, 64, 11432 })
        {
            const std::string distortion = scopetest::name (d);
            CAPTURE (distortion);
            CAPTURE (delay);
            const auto post = scopetest::distorted (pre, d, delay);
            CHECK (scope::analysis::estimateLag (pre.data(), post.data(), n, scopetest::kSR) == delay);
        }
}

// The waveform search has no coarse answer to anchor it, so it must refuse
// what it can't place: an echo as loud as the distortion (which is the
// delay?), and noise that isn't Pre's at all.
TEST_CASE ("Delay estimate: a distortion with an echo as loud as itself gives no answer, not the echo")
{
    const int n = scope::analysis::requiredLagSamples (scopetest::kSR) + 4800;
    const auto pre  = scopetest::seededNoise (n, 3);
    auto dry = scopetest::distorted (pre, scopetest::Distortion::SoftClip, 0);
    for (auto& v : dry) v *= 0.95f;   // the echo a little louder: the top peak is the echo's
    const auto post = scopetest::withEcho (dry, (int) (0.12 * scopetest::kSR), 1.0f / 0.95f);
    CHECK (scope::analysis::estimateLag (pre.data(), post.data(), n, scopetest::kSR) == -1);
}

TEST_CASE ("Delay estimate: a distortion into a cabinet's low-pass is found, within the filter's delay")
{
    // The low-pass leaves PHAT's equal vote mostly empty bins: the plain
    // correlation's peak answers, the filter's group delay late.
    for (double sr : { 48000.0, 192000.0 })
    {
        CAPTURE (sr);
        const int n = scope::analysis::requiredLagSamples (sr) + 4800;
        const auto pre  = scopetest::seededNoise (n, 5);
        const auto post = scopetest::cabinet (scopetest::distorted (pre, scopetest::Distortion::SoftClip, 100), 3000.0, sr);
        const int e = scope::analysis::estimateLag (pre.data(), post.data(), n, sr);
        CHECK (e >= 100);
        CHECK (e <= 100 + (int) (0.0002 * sr));   // a 24 dB/oct low-pass at 3 kHz: about 0.15 ms
    }
}

TEST_CASE ("Delay estimate: noise that isn't Pre's gives no answer")
{
    const int n = scope::analysis::requiredLagSamples (scopetest::kSR) + 4800;
    for (unsigned seed = 1; seed <= 30; ++seed)
    {
        CAPTURE (seed);
        const auto pre  = scopetest::seededNoise (n, seed);
        const auto post = scopetest::distorted (scopetest::seededNoise (n, seed + 1000), scopetest::Distortion::SoftClip, 0);
        CHECK (scope::analysis::estimateLag (pre.data(), post.data(), n, scopetest::kSR) == -1);
    }
}

TEST_CASE ("LagTracker: a delay locked on before moves to the true one once Pre's noise plays through a distortion")
{
    // Through Cubase's Distortion (no latency of its own), the EQ curve's
    // noise gave no estimate, so a delay of 238 ms found before stayed lined
    // up and the curve never measured.
    constexpr int kStale = 11432;
    Feed f (kStale, 10.0);
    f.t.setWaitForEstimateForTest (true);
    f.lockOn();
    REQUIRE (f.t.lagSamples() == kStale);
    const auto pre  = scopetest::preNoise ((int) (6.0 * scopetest::kSR));
    const auto post = scopetest::distorted (pre, scopetest::Distortion::SoftClip, 0);
    const int n = (int) (scopetest::kSR / 60.0);
    for (size_t at = 0; at + (size_t) n <= pre.size(); at += (size_t) n)
    {
        f.pos += (uint64_t) n;
        f.t.update (pre.data() + at, post.data() + at, n, scopetest::kSR, f.pos);
    }
    CHECK (f.t.locked());
    CHECK (f.t.lagSamples() == 0);
}
