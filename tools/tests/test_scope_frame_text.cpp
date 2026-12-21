// What Scope's frame says: the setup warning and its order, the headline's
// question line, and whether Scope is changing what you hear, from the facts
// alone, with no window.

#include "doctest.h"
#include "Frame/FrameText.h"

#include <limits>

namespace
{
using namespace scope::text;

const float kNone = std::numeric_limits<float>::quiet_NaN();

// Every setup problem at once: each case clears the ones ranked above it.
SetupFacts everyProblem()
{
    SetupFacts f;
    f.prepared = f.versionClash = f.secondPre = f.hostBlockTooLarge = f.pluginOutputInvalid = true;
    return f;
}

// Match on, and Bypass on or off.
Monitor compare (bool bypass, float valid, float inForce)
{
    Monitor m;
    m.preActive = m.matchOn = true;
    m.bypassOn = bypass;
    m.match = matchFrom (valid, inForce);
    m.louder = nextLouder (Louder::neither, m.match);   // as a window that has just ticked
    return m;
}

HeadlineFacts facts (const Monitor& m)
{
    HeadlineFacts f;
    f.monitor = m;
    f.tabQuestion = "How hard it compresses";
    return f;
}

juce::String question (const Monitor& m) { return headline (facts (m)).question; }
} // namespace

TEST_CASE ("Scope frame text: the setup problem to fix first")
{
    auto f = everyProblem();
    CHECK (setupWarning (f) == Names::kVersionClash);
    f.versionClash = false;
    CHECK (setupWarning (f) == Names::kTwoPres);
    f.secondPre = false;
    CHECK (setupWarning (f) == "The host buffer is over 32768 samples, so part of each block isn't analyzed. Use a smaller buffer.");
    f.hostBlockTooLarge = false;
    CHECK (setupWarning (f) == Names::kPluginOutputInvalid);
    f.pluginOutputInvalid = false;
    CHECK (setupWarning (f).isEmpty());
}

TEST_CASE ("Scope frame text: a version clash isn't told before the host gives a sample rate")
{
    auto f = everyProblem();
    f.prepared = false;
    CHECK (setupWarning (f) == Names::kTwoPres);
}

TEST_CASE ("Scope frame text: the match to 0.1 dB, never -0.0, and none from NaN")
{
    CHECK (shownDb (1.26f) == doctest::Approx (1.3f));
    CHECK (shownDb (-0.04f) == 0.0f);
    CHECK_FALSE (std::signbit (shownDb (-0.04f)));
    const auto m = matchFrom (kNone, -2.04f);
    CHECK_FALSE (m.valid);
    CHECK (m.inForce);
    CHECK (m.validDb == 0.0f);
    CHECK (m.inForceDb == doctest::Approx (-2.0f));
    CHECK (m.drop());
    CHECK_FALSE (matchFrom (1.0f, 1.0f).drop());
}

TEST_CASE ("Scope frame text: what changes what you hear")
{
    SUBCASE ("a test signal only with a Pre to play it")
    {
        Monitor m;
        m.stimulusActive = true;
        CHECK_FALSE (replacingAudio (m));
        m.preActive = true;
        CHECK (replacingAudio (m));
    }
    SUBCASE ("the difference only while the null runs, in real time, not bypassed")
    {
        Monitor m;
        m.nullListening = m.nullActive = true;
        CHECK (replacingAudio (m));
        m.nonRealtime = true;
        CHECK_FALSE (replacingAudio (m));
        m.nonRealtime = false;
        m.hostBypassed = true;
        CHECK_FALSE (replacingAudio (m));
        m.hostBypassed = false;
        m.nullActive = false;
        CHECK_FALSE (replacingAudio (m));
    }
    SUBCASE ("Bypass always; Match alone only while it turns the plugin down, by a match in force")
    {
        CHECK (compareHeard (compare (true, kNone, kNone)));
        CHECK (compareHeard (compare (false, 2.0f, 2.0f)));
        CHECK (compareHeard (compare (false, kNone, 2.0f)));   // dropped: still applied
        CHECK_FALSE (compareHeard (compare (false, -2.0f, -2.0f)));   // the plugin the quieter: untouched
        CHECK_FALSE (compareHeard (compare (false, 0.04f, 0.04f)));   // 0.0 dB as shown
        auto off = compare (false, 2.0f, 2.0f);
        off.matchOn = false;
        CHECK_FALSE (compareHeard (off));
        off.bypassOn = true;   // Bypass needs no Match
        CHECK (compareHeard (off));
    }
    SUBCASE ("Bypass and Match: never offline, the difference wins, and a host bypass silences them")
    {
      for (const bool bypass : { true, false })
      {
        CAPTURE (bypass);
        auto m = compare (bypass, 1.0f, 1.0f);
        REQUIRE (compareHeard (m));
        m.nonRealtime = true;
        CHECK_FALSE (compareHeard (m));
        m.nonRealtime = false;
        m.nullListening = m.nullActive = true;
        CHECK_FALSE (compareHeard (m));
        m.nullListening = m.nullActive = false;
        m.hostBypassed = true;
        CHECK_FALSE (compareHeard (m));
        CHECK_FALSE (replacingAudio (m));
      }
    }
    SUBCASE ("the frame: amber for a test signal or the difference only; Compare while Bypass or Match changes what you hear")
    {
        CHECK (frameFor (compare (true, 1.0f, 1.0f)) == Frame::compare);       // Bypass
        CHECK (frameFor (compare (false, 2.0f, 2.0f)) == Frame::compare);      // the plugin turned down
        CHECK (frameFor (compare (false, -2.0f, -2.0f)) == Frame::none);       // the plugin the quieter: plain
        auto plain = compare (false, 2.0f, 2.0f);
        plain.matchOn = false;
        CHECK (frameFor (plain) == Frame::none);                                   // both off: plain
        CHECK_FALSE (replacingAudio (compare (true, 1.0f, 1.0f)));             // never amber
        auto host = compare (true, 1.0f, 1.0f);
        host.hostBypassed = true;
        CHECK (frameFor (host) == Frame::none);
        auto signal = compare (true, 1.0f, 1.0f);
        signal.stimulusActive = true;
        CHECK (frameFor (signal) == Frame::warning);                               // amber wins
        Monitor diff;
        diff.nullListening = diff.nullActive = true;
        CHECK (frameFor (diff) == Frame::warning);
        CHECK (frameFor (Monitor{}) == Frame::none);
    }
}

TEST_CASE ("Scope frame text: the question line")
{
    const auto& dot = scope::theme::separatorDot();
    SUBCASE ("a setup problem first, not amber")
    {
        auto f = facts (compare (true, 1.0f, 1.0f));
        f.setupWarning = Names::kTwoPres;
        const auto t = headline (f);
        CHECK (t.question == bullet() + "Check your setup" + dot + Names::kTwoPres);
        CHECK (t.setup);
        CHECK_FALSE (t.warn);
    }
    SUBCASE ("the tab's question, LISTEN or TEST")
    {
        auto f = facts ({});
        CHECK (headline (f).question == "LISTEN" + dot + "How hard it compresses");
        f.isTest = true;
        CHECK (headline (f).question == "TEST" + dot + "How hard it compresses");
        CHECK_FALSE (headline (f).warn);
    }
    SUBCASE ("a test signal or the difference replaces your audio, in amber")
    {
        Monitor m;
        m.stimulusActive = m.preActive = true;
        const auto t = headline (facts (m));
        CHECK (t.question == bullet() + "Test signal playing" + dot + "your audio is replaced until you stop or leave this tab");
        CHECK (t.warn);
        Monitor d;
        d.nullListening = d.nullActive = true;
        CHECK (question (d) == bullet() + "Listening to the difference" + dot + "your audio is replaced until you stop or leave this tab");
    }
    SUBCASE ("Match alone says by how much it turns your plugin down, and nothing while it doesn't")
    {
        const juce::String tab = "LISTEN" + dot + "How hard it compresses";
        const auto t = headline (facts (compare (false, 2.04f, 2.04f)));
        CHECK (t.question == bullet() + "Match on: playing 2.0 dB quieter than your plugin");
        CHECK (t.compare);
        CHECK_FALSE (t.warn);
        CHECK (question (compare (false, kNone, 2.0f)) == bullet() + "Match on: playing 2.0 dB quieter than your plugin" + dot
                                                        + "the level changed: measuring again");
        CHECK (question (compare (false, -2.0f, -2.0f)) == tab);   // the plugin the quieter: Bypass is turned down instead
        CHECK (question (compare (false, 0.04f, 0.04f)) == tab);
        CHECK (question (compare (false, kNone, kNone)) == tab);
        auto noPre = compare (false, 2.0f, 2.0f);   // nothing to match to: the engine lets go
        noPre.preActive = false;
        CHECK (question (noPre) == tab);
        CHECK (frameFor (noPre) == Frame::none);
        auto off = compare (false, 2.0f, 2.0f);
        off.matchOn = false;
        CHECK (question (off) == tab);
        CHECK_FALSE (headline (facts (off)).compare);
    }
    SUBCASE ("Bypass says what you hear, and at what level")
    {
        const auto head = bullet() + "Bypass on" + dot;
        const auto hearing = head + "hearing the audio before your plugin" + dot;
        CHECK (question (compare (true, -1.5f, -1.5f)) == hearing + "turned down 1.5 dB to match it");
        CHECK (question (compare (true, 1.5f, 1.5f)) == hearing + "as loud as with it");
        CHECK (question (compare (true, kNone, kNone)) == head + "silent" + dot + "until the loudness is measured");
        CHECK (question (compare (true, kNone, 1.0f)) == head + "silent" + dot + "the level changed: measuring again");
        auto noPre = compare (true, 1.0f, 1.0f);
        noPre.preActive = false;
        CHECK (question (noPre) == head + "silent" + dot + "the first Scope isn't sending");
        auto unmatched = compare (true, -1.5f, -1.5f);
        unmatched.matchOn = false;
        CHECK (question (unmatched) == hearing + "not matched");
        auto unmeasured = compare (true, kNone, kNone);   // Match off needs no match: it plays
        unmeasured.matchOn = false;
        CHECK (question (unmeasured) == hearing + "not matched");
        const auto t = headline (facts (unmatched));
        CHECK (t.compare);
        CHECK_FALSE (t.warn);
    }
    SUBCASE ("offline, or with the host bypassing Scope: the tab's own line")
    {
        for (const bool bypass : { true, false })
        {
            CAPTURE (bypass);
            auto m = compare (bypass, 1.0f, 1.0f);
            m.nonRealtime = true;
            CHECK_FALSE (headline (facts (m)).compare);
            CHECK (question (m) == "LISTEN" + dot + "How hard it compresses");
            auto host = compare (bypass, 1.0f, 1.0f);
            host.hostBypassed = true;
            CHECK_FALSE (headline (facts (host)).compare);
        }
    }
    SUBCASE ("a test signal outranks Bypass and Match in the line")
    {
        for (const bool bypass : { true, false })
        {
            auto m = compare (bypass, 1.0f, 1.0f);
            m.stimulusActive = true;
            CHECK (question (m).contains ("Test signal playing"));
        }
    }
}

TEST_CASE ("Scope frame text: the verdict splits into finding and subline, and the status waits for a Pre")
{
    auto f = facts ({});
    f.verdict = { "Compresses hard  -  4 dB of cut  -  fast attack", "Cut", "4.2", "dB" };
    f.delayNote = "Plugin delay 64 samples";
    auto t = headline (f);
    CHECK (t.finding == "Compresses hard");
    CHECK (t.subline == "4 dB of cut" + scope::theme::separatorDot() + "fast attack");
    CHECK (t.heroLabel == "CUT");
    CHECK (t.heroValue == "4.2");
    CHECK (t.heroUnit == "dB");
    CHECK (t.status == Names::kSearching);
    f.monitor.preActive = true;
    CHECK (headline (f).status == "Plugin delay 64 samples");
}

TEST_CASE ("Scope frame text: a side is the louder from kLouderOnDb, until the match is back to kLouderOffDb")
{
    auto at = [] (float db) { return matchFrom (db, db); };
    SUBCASE ("the thresholds, both ways, on the unrounded match")
    {
        CHECK (nextLouder (Louder::neither, at (0.24f)) == Louder::neither);   // shown 0.2: not yet
        CHECK (nextLouder (Louder::neither, at (0.25f)) == Louder::after);
        CHECK (nextLouder (Louder::after,   at (0.06f)) == Louder::after);     // shown 0.1: held
        CHECK (nextLouder (Louder::after,   at (0.04f)) == Louder::neither);   // shown 0.0: level
        CHECK (nextLouder (Louder::neither, at (-0.25f)) == Louder::before);
        CHECK (nextLouder (Louder::before,  at (-0.06f)) == Louder::before);
        CHECK (nextLouder (Louder::before,  at (-0.04f)) == Louder::neither);
        CHECK (nextLouder (Louder::after,   at (-0.3f)) == Louder::before);    // straight over
        CHECK (nextLouder (Louder::after,   matchFrom (kNone, kNone)) == Louder::neither);  // no match
        CHECK (nextLouder (Louder::after,   matchFrom (kNone, 0.1f)) == Louder::after);     // a dropped one in force
    }
    SUBCASE ("held, the line never says 0.0 dB quieter")
    {
        for (float db = 0.3f; db > -0.01f; db -= 0.01f)
        {
            CAPTURE (db);
            auto m = compare (false, db, db);
            m.louder = nextLouder (Louder::after, m.match);
            CHECK (! question (m).contains ("playing 0.0"));
        }
    }
    SUBCASE ("a match that wobbles keeps the frame and the line steady, on either side")
    {
        // Each a tick's unrounded match, as the short-term loudness moves it:
        // shown, the first crosses 0.0 and 0.2 both, and the last 0.1 and 0.3.
        const float aboutLevel[]  = { 0.04f, 0.16f, -0.12f, 0.2f, 0.0f, 0.24f, 0.03f, -0.1f };
        const float afterLouder[] = { 0.3f, 0.1f, 0.24f, 0.06f, 0.16f, 0.26f, 0.07f, 0.2f };
        struct Run { const float* dbs; bool bypass; Frame frame; const char* says; };
        const Run runs[] = {
            { aboutLevel,  false, Frame::none,    "LISTEN" },
            { aboutLevel,  true,  Frame::compare, "as loud as with it" },
            { afterLouder, false, Frame::compare, "quieter than your plugin" },
        };
        for (const auto& r : runs)
        {
            CAPTURE (r.bypass);
            auto m = compare (r.bypass, 1.0f, 1.0f);
            m.louder = Louder::neither;
            for (int i = 0; i < 8; ++i)
            {
                CAPTURE (i);
                m.match  = at (r.dbs[i]);
                m.louder = nextLouder (m.louder, m.match);
                CHECK (frameFor (m) == r.frame);
                CHECK (question (m).contains (r.says));
            }
        }
    }
    SUBCASE ("a dropped match near 0 dB still says the plugin is turned down while it measures again")
    {
        auto m = compare (false, kNone, 0.1f);
        m.louder = Louder::neither;   // it never reached kLouderOnDb
        CHECK (frameFor (m) == Frame::compare);
        CHECK (question (m).contains ("playing 0.1 dB quieter than your plugin" + scope::theme::separatorDot() + "the level changed"));
    }
}
