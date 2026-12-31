// Unlinked Pre and Post: a program that runs the plugin itself plays the test
// signals and hands over both sides, and no shared memory is opened, so a
// Scope running in a DAW never hears of it.
#include "doctest.h"
#include "helpers.h"
#include "Post/PostProcessor.h"
#include "Pre/PreProcessor.h"
#include "Engines/Envelope.h"
#include "Engines/Null.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace
{
constexpr float kIncoming = 0.25f;

void prepare (juce::AudioProcessor& p)
{
    p.setRateAndBufferSizeDetails (scopetest::kSR, scopetest::kBlk);
    p.prepareToPlay (scopetest::kSR, scopetest::kBlk);
}

std::unique_ptr<PreProcessor> unlinkedPre()
{
    auto pre = std::make_unique<PreProcessor>();
    pre->setUnlinked();
    prepare (*pre);
    return pre;
}

std::unique_ptr<PostProcessor> unlinkedPost (std::vector<scope::CmdBlock>& commands)
{
    auto post = std::make_unique<PostProcessor>();
    post->setUnlinked ([&commands] (const scope::CmdBlock& c) { commands.push_back (c); });
    prepare (*post);
    return post;
}

juce::AudioBuffer<float> incoming()
{
    juce::AudioBuffer<float> b (2, scopetest::kBlk);
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), kIncoming, b.getNumSamples());
    return b;
}

bool same (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < 2; ++c)
        if (! std::equal (a.getReadPointer (c), a.getReadPointer (c) + a.getNumSamples(), b.getReadPointer (c))) return false;
    return true;
}

scope::CmdBlock tone()
{
    scope::CmdBlock c;
    c.testToneActive = 1u;
    return c;
}
scope::CmdBlock stimulus (uint32_t mode)
{
    scope::CmdBlock c;
    c.dynMeasureMode = mode;
    c.stimulusId = 7u;
    c.sweepLength = 1u;
    return c;
}
} // namespace

TEST_CASE ("Unlinked: Pre and Post open no shared memory")
{
    std::vector<scope::CmdBlock> commands;
    const auto pre = unlinkedPre();
    const auto post = unlinkedPost (commands);
    CHECK_FALSE (pre->ipcOpenForTest());
    CHECK_FALSE (post->ipcOpenForTest());
    CHECK_FALSE (post->isVersionClash());
}

TEST_CASE ("Unlinked: Post hears its audio while blocks come, and Measure's transport follows them")
{
    static uint32_t now;
    now = 5000;
    std::vector<scope::CmdBlock> commands;
    const auto post = unlinkedPost (commands);
    post->setMsClockForTest ([] { return now; });
    CHECK_FALSE (post->isPreActive());

    auto in = incoming(), out = incoming();
    post->analyseUnlinked (in, out, {});
    CHECK (post->isPreActive());
    CHECK (post->isTransportPlaying());
    now += scope::kHeartbeatTimeoutMs;
    CHECK_FALSE (post->isPreActive());

    post->analyseUnlinked (in, out, { {}, 0, false });
    CHECK_FALSE (post->isTransportPlaying());
    post->analyseUnlinked (in, out, {});
    post->unlinkedAudioEnded();
    CHECK_FALSE (post->isTransportPlaying());
}

TEST_CASE ("Unlinked: a command goes to the program, never to a Pre on the segment")
{
    scope::Transport daw;   // a Scope running in a DAW
    REQUIRE (daw.open());
    daw.writeCommand ({});

    std::vector<scope::CmdBlock> commands;
    const auto post = unlinkedPost (commands);
    post->postCommand (tone());
    REQUIRE (commands.size() == 1u);
    CHECK (commands[0].testToneActive == 1u);
    scope::CmdBlock heard;
    REQUIRE (daw.readCommand (heard));
    CHECK (heard.testToneActive == 0u);

    post->releaseResources();   // nothing measures now: a start goes out as a stop
    post->postCommand (tone());
    REQUIRE (commands.size() == 2u);
    CHECK (commands[1].testToneActive == 0u);
}

TEST_CASE ("Unlinked: Pre plays what a linked Pre plays, and says what it was")
{
    for (const auto& command : { tone(), stimulus (scope::StimSweep), stimulus (scope::StimLevelRamp), stimulus (scope::StimLevelStep) })
    {
        CAPTURE (command.dynMeasureMode);
        const auto pre = unlinkedPre();
        PreProcessor linked;
        prepare (linked);
        linked.setTestCommand (command);
        juce::MidiBuffer midi;
        for (int block = 0; block < 3; ++block)
        {
            auto a = incoming(), b = incoming();
            const auto played = pre->playUnlinked (a, command);
            linked.processBlock (b, midi);
            CHECK (same (a, b));
            CHECK (played.mode        == command.dynMeasureMode);
            CHECK (played.stimulusId  == command.stimulusId);
            CHECK (played.position    == linked.publishedPositionForTest());
            CHECK (played.sweepLength == linked.publishedSweepLengthForTest());
            CHECK (played.cycleLength == linked.publishedRampCycleForTest());
            CHECK (played.riseLength  == linked.publishedRampRiseForTest());
        }
        CHECK (pre->isSendingTestSignal());
    }
}

TEST_CASE ("Unlinked: Pre reports the noise's level, and leaves the audio alone when nothing is asked for")
{
    const auto pre = unlinkedPre();
    scope::CmdBlock noise;
    noise.measureActive = 1u;
    noise.noiseLevelDb = -30.0;
    auto b = incoming();
    CHECK (pre->playUnlinked (b, noise).noiseLevelDb == doctest::Approx (-30.0));
    CHECK_FALSE (same (b, incoming()));

    b = incoming();
    const auto played = pre->playUnlinked (b, {});
    CHECK (same (b, incoming()));
    CHECK (played.mode == (uint32_t) scope::StimOff);
    CHECK (played.noiseLevelDb == doctest::Approx (scope::kNoNoiseDb));
    CHECK_FALSE (pre->isSendingTestSignal());
}

TEST_CASE ("Unlinked: a ramp through a plugin that halves the level reads -6 dB")
{
    std::vector<scope::CmdBlock> commands;
    const auto pre = unlinkedPre();
    const auto post = unlinkedPost (commands);
    post->postCommand (stimulus (scope::StimLevelRamp));
    REQUIRE (commands.size() == 1u);

    for (double played = 0.0; played < 16.0; played += scopetest::kBlk / scopetest::kSR)
    {
        auto in = incoming();
        const auto what = pre->playUnlinked (in, commands.back());
        auto out = in;
        out.applyGain (0.5f);
        post->analyseUnlinked (in, out, { what });
    }
    PostProcessor::TransferResult r;
    post->getTransfer (r);
    int read = 0;
    for (size_t bin = 0; bin < r.outDb[PostProcessor::Rising].size(); ++bin)
    {
        if (! r.valid[PostProcessor::Rising][bin]) continue;
        ++read;
        const float in = PostProcessor::kTransferMinDb + PostProcessor::kTransferBinW * (float) bin;
        CHECK (std::abs (r.outDb[PostProcessor::Rising][bin] - (in - 6.02f)) < 0.5f);   // a bin is 0.5 dB wide
    }
    CHECK (read > 50);
}

namespace
{
// A plugin that delays by kDelay, given a signal whose samples kLostFrom to
// kLostFrom + lost never reach Post.
constexpr int kDelay = 900, kLostFrom = 151200, kTotal = 600000, kPiece = 480;

template <typename Signal>
void playWithLoss (PostProcessor& post, int lost, bool told, Signal&& at)
{
    juce::AudioBuffer<float> in (2, kPiece), out (2, kPiece);
    for (int from = 0; from < kTotal; from += kPiece)
    {
        const bool after = from == kLostFrom;
        if (after) from += lost;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < kPiece; ++i)
            {
                in .setSample (c, i, at (from + i));
                out.setSample (c, i, 0.5f * at (from + i - kDelay));
            }
        post.analyseUnlinked (in, out, { {}, after && told ? lost : 0 });
        REQUIRE (post.waitForEqWorkerForTest (scopetest::kWorkerWaitMs));
    }
}

float noiseAt (int i)   // the same sample wherever it is asked for
{
    uint32_t x = (uint32_t) i * 2654435761u;
    x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
    return 0.5f * ((float) x / 4294967296.0f - 0.5f);
}
} // namespace

TEST_CASE ("Unlinked: the null leaves out what crosses lost audio")
{
    auto depth = [] (int lost, bool told)
    {
        std::vector<scope::CmdBlock> commands;
        const auto post = unlinkedPost (commands);
        post->setAlignLag (kDelay);
        post->setNullActive (true);
        playWithLoss (*post, lost, told, noiseAt);
        scope::NullEngine::Result r;
        post->getNull (r);
        CHECK (r.frames > 10);
        return r.nullDepthDb;
    };
    CHECK (depth (0, false) < -90.0);
    CHECK (depth (7 * kPiece, true) < -90.0);
    CHECK (depth (7 * kPiece, false) > -60.0);   // joined up, it shows a difference the plugin didn't make
}

TEST_CASE ("Unlinked: the Harmonics average stays in phase with the tone across lost audio")
{
    auto level = [] (int lost, bool told)
    {
        std::vector<scope::CmdBlock> commands;
        const auto post = unlinkedPost (commands);
        const double hz = post->setHarmonicsTone (1000.0, -6.0, true);
        playWithLoss (*post, lost, told, [hz] (int i) { return 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * std::fmod (hz * i / scopetest::kSR, 1.0)); });
        PostProcessor::HarmResult r;
        post->getHarmonics (r);
        CHECK (r.frames > 2);
        return (double) r.specPostDb[(size_t) scopetest::binAt (hz, r.fftSize)];
    };
    const double whole = level (0, false);
    CHECK (std::abs (level (kPiece + 24, true) - whole) < 0.01);    // half a turn of the tone
    CHECK (std::abs (level (kPiece + 24, false) - whole) > 0.5);
}

TEST_CASE ("Unlinked: an EQ frame never runs across lost audio, on one curve or two")
{
    static constexpr int delay = 8192;   // half a frame
    auto leastTrust = [] (bool two, int lost, bool told)
    {
        std::vector<scope::CmdBlock> commands;
        const auto post = unlinkedPost (commands);
        post->setAlignLag (delay);
        post->setLinearMeasuring (! two);
        post->setStereoMeasuring (two);
        // Two curves tell the sides apart, so the sides mustn't be the same.
        juce::AudioBuffer<float> in (2, kPiece), out (2, kPiece);
        for (int from = 0; from < kTotal; from += kPiece)
        {
            const bool after = from == kLostFrom;
            if (after) from += lost;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < kPiece; ++i)
                {
                    in .setSample (c, i, noiseAt (from + i + c * 10 * kTotal));
                    out.setSample (c, i, 0.5f * noiseAt (from + i - delay + c * 10 * kTotal));
                }
            post->analyseUnlinked (in, out, { {}, after && told ? lost : 0 });
            REQUIRE (post->waitForEqWorkerForTest (scopetest::kWorkerWaitMs));
        }
        std::vector<float> trust;
        if (two) { PostProcessor::StereoMeasResult r; post->getStereoMeasurement (r, false); trust = r.coh[0]; }
        else     { PostProcessor::MeasResult r; post->getMeasurement (r); trust = r.coh; }
        REQUIRE (trust.size() > 1000);
        return *std::min_element (trust.begin() + 100, trust.end() - 100);
    };
    for (const bool two : { false, true })
    {
        CAPTURE (two);
        // The run's own start has no Pre before it either, so even whole audio isn't trusted fully.
        CHECK (leastTrust (two, 7 * kPiece, true)  > leastTrust (two, 0, false) - 0.0005f);
        CHECK (leastTrust (two, 7 * kPiece, false) < 0.99f);
    }
}

TEST_CASE ("Unlinked: lost audio is a silence on the waveform, not a join")
{
    std::vector<scope::CmdBlock> commands;
    const auto post = unlinkedPost (commands);
    uint64_t at = 0;
    juce::AudioBuffer<float> before, after;
    post->readCaptureSince (at, before, after);
    auto in = incoming(), out = incoming();
    post->analyseUnlinked (in, out, {});
    post->analyseUnlinked (in, out, { {}, 5000 });
    CHECK (post->readCaptureSince (at, before, after) == 2 * scopetest::kBlk + 5000);
    CHECK (after.getSample (0, scopetest::kBlk - 1) == kIncoming);
    CHECK (after.getSample (0, scopetest::kBlk) == 0.0f);
    CHECK (after.getSample (0, scopetest::kBlk + 4999) == 0.0f);
    CHECK (after.getSample (0, scopetest::kBlk + 5000) == kIncoming);
}

TEST_CASE ("Unlinked: a loudness match doesn't outlive the audio it was made on")
{
    static uint32_t now;
    now = 5000;
    std::vector<scope::CmdBlock> commands;
    const auto post = unlinkedPost (commands);
    post->setMsClockForTest ([] { return now; });
    auto play = [&] (int blocks)
    {
        for (int b = 0; b < blocks; ++b, now += 100)
        {
            juce::AudioBuffer<float> in (2, scopetest::kBlk);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < scopetest::kBlk; ++i) in.setSample (c, i, noiseAt (b * scopetest::kBlk + i));
            auto out = in;
            out.applyGain (0.5f);
            post->analyseUnlinked (in, out, {});
        }
    };
    float db = 0.0f;
    play (100);
    REQUIRE (post->getMatchInForceDb (db));
    CHECK (db == doctest::Approx (-6.02f).epsilon (0.02));
    play (1);
    CHECK (post->getMatchInForceDb (db));
    now += 1000;   // the audio ended, and other audio starts
    play (1);
    CHECK_FALSE (post->getMatchInForceDb (db));
}

TEST_CASE ("Envelope: a window under way is dropped at a break, not filled with both sides of it")
{
    using E = scope::EnvelopeEngine;
    constexpr uint32_t period = 48000;
    std::vector<float> loud (period, 0.5f), half (period, 0.25f);
    auto engine = std::make_unique<E>();
    engine->push (loud.data(), loud.data(), (int) period, 0, period, 48000.0, true);          // the first cycle only warms it up
    engine->push (loud.data(), half.data(), E::kWin / 2, 0, period, 48000.0, true);
    engine->dropWindow();
    engine->push (loud.data(), loud.data(), 4 * E::kWin, 20000, period, 48000.0, true);
    E::Curve c;
    engine->read (c);
    int read = 0;
    for (int b = 0; b < c.bins; ++b)
        if (c.valid[(size_t) b]) { ++read; CHECK (std::abs (c.grDb[(size_t) b]) < 0.01f); }
    CHECK (read > 0);
}

TEST_CASE ("Unlinked: no reading of the step mixes the audio on both sides of a loss")
{
    std::vector<scope::CmdBlock> commands;
    const auto post = unlinkedPost (commands);
    post->setAlignLag (0);
    scope::CmdBlock step;
    step.dynMeasureMode = scope::StimLevelStep;
    post->postCommand (step);
    REQUIRE_FALSE (commands.empty());
    constexpr int cycle = 48000, lostAt = cycle + 10 * kPiece, lost = 20 * kPiece;   // after the first cycle, which isn't read
    juce::AudioBuffer<float> in (2, kPiece), out (2, kPiece);
    for (int from = 0; from < lostAt + lost + 10 * kPiece; from += kPiece)
    {
        const bool after = from == lostAt;
        if (after) from += lost;
        for (int c = 0; c < 2; ++c)
        {
            juce::FloatVectorOperations::fill (in .getWritePointer (c), 0.5f, kPiece);
            juce::FloatVectorOperations::fill (out.getWritePointer (c), from < lostAt ? 0.5f : 0.25f, kPiece);
        }
        const scope::PlayedStimulus played { scope::StimLevelStep, (uint32_t) (from % cycle), 0, scope::kNoNoiseDb,
                                             commands.back().stimulusId, (uint32_t) cycle, 0 };
        post->analyseUnlinked (in, out, { played, after ? lost : 0 });
    }
    PostProcessor::EnvelopeCurve curve;
    post->getEnvelopeCurve (curve);
    int whole = 0, half = 0;
    for (int b = 0; b < curve.bins; ++b)
        if (curve.valid[(size_t) b])
        {
            const float gr = curve.grDb[(size_t) b];
            whole += std::abs (gr) < 0.01f;
            half  += std::abs (gr - 6.0206f) < 0.01f;
            CHECK ((std::abs (gr) < 0.01f || std::abs (gr - 6.0206f) < 0.01f));
        }
    CHECK (whole > 0);
    CHECK (half > 0);
}

TEST_CASE ("Linked: a block carries everything Pre says it played")
{
    for (const auto& command : { stimulus (scope::StimSweep), stimulus (scope::StimLevelRamp), stimulus (scope::StimLevelStep) })
    {
        CAPTURE (command.dynMeasureMode);
        scope::Transport post;
        REQUIRE (post.open());
        post.writeCommand (command);
        PreProcessor linked;
        prepare (linked);
        const auto unlinked = unlinkedPre();
        juce::MidiBuffer midi;
        auto got = std::make_unique<scope::AudioPayload>();
        for (int block = 0; block < 3; ++block)
        {
            auto a = incoming(), b = incoming();
            linked.processBlock (a, midi);
            const auto played = unlinked->playUnlinked (b, command);
            REQUIRE (post.readBlock (*got));
            CHECK (got->dynModeActive == played.mode);
            CHECK (got->dynEnvPos     == played.position);
            CHECK (got->sweepLength   == played.sweepLength);
            CHECK (got->noiseLevelDb  == played.noiseLevelDb);
            CHECK (got->stimulusId    == played.stimulusId);
            CHECK (got->cycleLength   == played.cycleLength);
            CHECK (got->riseLength    == played.riseLength);
        }
        CHECK ((got->dynEnvPos > 0 && got->stimulusId == 7u));
    }
}
