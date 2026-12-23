// The headline's hold (Frame/HeadlineHold.h): how long a verdict waits
// before it shows and stays once shown, a warning sooner and longer, the
// numbers' own pace, and what shows at once. Driven by a clock in the test's
// hands, with no window.

#include "doctest.h"
#include "Frame/HeadlineHold.h"

namespace
{
using namespace scope::headline;
using scope::text::Verdict;

Verdict verdict (const juce::String& text, const juce::String& hero = "1.0", bool warn = false)
{
    return { text, "Width change", hero, "dB", warn };
}

Verdict waiting (const juce::String& text) { return { text, {}, {}, {}, false }; }

// Feeds `v` every 33 ms (the editor's tick) from `from` up to `to`.
void feed (HeadlineHold& h, const Verdict& v, double from, double to)
{
    for (double t = from; t <= to; t += 33.0) h.update (v, t);
}

// A hold showing `v`, shown at time 0.
HeadlineHold showing (const Verdict& v)
{
    HeadlineHold h;
    h.reset (v, 0.0);
    return h;
}
} // namespace

TEST_CASE ("Headline hold: a verdict's numbers are not part of it, a harmonic's number is")
{
    CHECK (verdictKey ("Wider by 1.2 dB  -  safe in mono") == verdictKey ("Wider by 14.5 dB  -  safe in mono"));
    CHECK (verdictKey ("Wider by 1.2 dB") != verdictKey ("Narrower by 1.2 dB"));
    CHECK (verdictKey ("Adds mostly the 2nd harmonic") != verdictKey ("Adds mostly the 3rd harmonic"));
    CHECK (verdictKey ("near 990 Hz") == verdictKey ("near 1.0 kHz"));   // a frequency's unit is part of its number
    CHECK (verdictKey ("cuts 2.0 dB near 990 Hz") != verdictKey ("cuts 2.0 dB near 990 Hz,  boosts"));
    CHECK (verdictKey ("Nulls to -61 dB") == verdictKey ("Nulls to -64 dB"));
    CHECK (verdictKey ("ends on 4.") == verdictKey ("ends on 12."));
}

TEST_CASE ("Headline hold: a new verdict shows once it has been steady for kVerdictSettleMs")
{
    auto h = showing (waiting ("Play some audio"));
    const auto wider = verdict ("Wider by 1.2 dB");
    feed (h, wider, 100.0, 1550.0);   // about kVerdictSettleMs: not yet
    CHECK (h.shown().text == "Play some audio");
    feed (h, wider, 1600.0, 1640.0);
    CHECK (h.shown().text == "Wider by 1.2 dB");
}

TEST_CASE ("Headline hold: a shown verdict stays at least kVerdictMinShownMs")
{
    auto h = showing (verdict ("Stereo width unchanged"));
    const auto wider = verdict ("Wider by 1.2 dB");
    // Steady past the settle time, but the shown one hasn't been up long enough.
    feed (h, wider, 10.0, 2950.0);   // about kVerdictMinShownMs: not yet
    CHECK (h.shown().text == "Stereo width unchanged");
    feed (h, wider, 3000.0, 3040.0);
    CHECK (h.shown().text == "Wider by 1.2 dB");
}

TEST_CASE ("Headline hold: a verdict that keeps flipping never replaces the one shown")
{
    auto h = showing (verdict ("Stereo width unchanged"));
    for (double t = 0.0; t < 20000.0; t += 500.0)   // 0.5 s each way, for 20 s
    {
        feed (h, verdict ("Wider by 1.1 dB"), t, t + 240.0);
        feed (h, verdict ("Narrower by 1.1 dB"), t + 250.0, t + 490.0);
    }
    CHECK (h.shown().text == "Stereo width unchanged");
}

TEST_CASE ("Headline hold: a warning shows after kWarnSettleMs, even over a verdict just shown")
{
    auto h = showing (verdict ("Wider by 1.2 dB  -  safe in mono"));
    const auto careful = verdict ("Wider by 1.2 dB  -  careful: loses 4.0 dB when played in mono", "1.0", true);
    feed (h, careful, 10.0, 450.0);   // about kWarnSettleMs: not yet
    CHECK_FALSE (h.shown().warn);
    feed (h, careful, 500.0, 560.0);
    CHECK (h.shown().warn);
    CHECK (h.shown().text.contains ("careful"));
}

TEST_CASE ("Headline hold: a warning stays kWarnLingerMs after its cause clears")
{
    auto h = showing (verdict ("Hitting 0 dBFS", "0.0", true));
    feed (h, verdict ("Hitting 0 dBFS", "0.0", true), 0.0, 5000.0);   // up a while: the minimum is past
    const auto clean = verdict ("Shape unchanged", "-1.0");
    feed (h, clean, 5000.0, 7950.0);   // about kWarnLingerMs: still up
    CHECK (h.shown().warn);
    feed (h, clean, 8000.0, 8040.0);
    CHECK_FALSE (h.shown().warn);
    CHECK (h.shown().text == "Shape unchanged");
}

TEST_CASE ("Headline hold: setup and silence messages show at once")
{
    auto h = showing (verdict ("Wider by 1.2 dB"));
    CHECK (h.update (waiting ("This track is mono  -  there is no stereo image to compare."), 10.0));
    CHECK (h.shown().text.startsWith ("This track is mono"));
    CHECK (h.update (waiting ("Play some audio"), 20.0));
    CHECK (h.shown().text == "Play some audio");
}

TEST_CASE ("Headline hold: a reset (a tab switch) shows the new view's verdict at once")
{
    auto h = showing (verdict ("Wider by 1.2 dB"));
    feed (h, verdict ("Wider by 1.2 dB"), 0.0, 1000.0);
    h.reset ({ "Turning down about 3.0 dB on average", "Average cut", "3.1", "dB", false }, 1010.0);
    CHECK (h.shown().text == "Turning down about 3.0 dB on average");
    CHECK (h.shown().heroLabel == "Average cut");
}

TEST_CASE ("Headline hold: a shown sentence's numbers refresh every kSentenceNumbersMs, the hero every kHeroMs")
{
    auto h = showing (verdict ("Wider by 1.0 dB", "1.0"));
    int textChanges = 0, heroChanges = 0;
    juce::String lastText = h.shown().text, lastHero = h.shown().heroValue;
    int i = 0;
    for (double t = 33.0; t < 4000.0; t += 33.0, ++i)   // a new number every tick, for 4 s
    {
        const auto n = juce::String (1.0 + 0.1 * (i % 7), 1);   // never the same twice a second apart
        h.update (verdict ("Wider by " + n + " dB", n), t);
        if (h.shown().text != lastText)      { ++textChanges; lastText = h.shown().text; }
        if (h.shown().heroValue != lastHero) { ++heroChanges; lastHero = h.shown().heroValue; }
    }
    CHECK (textChanges <= 4);    // about once a second (kSentenceNumbersMs)
    CHECK (textChanges >= 3);
    CHECK (heroChanges <= 16);   // about 4 times a second (kHeroMs)
    CHECK (heroChanges >= 12);
}

TEST_CASE ("Headline hold: a hero its sentence gives too never disagrees with it, and both keep refreshing")
{
    auto cut = [] (double db)
    {
        auto v = verdict ("Turning down about " + juce::String (db, 1) + " dB on average", juce::String (db, 1));
        v.heroInText = true;
        return v;
    };
    auto h = showing (cut (3.0));
    int changes = 0, i = 0;
    for (double t = 33.0; t < 6000.0; t += 33.4)
    {
        const auto before = h.shown().text;
        h.update (cut (3.0 + 0.1 * (++i % 9)), t);
        changes += h.shown().text != before ? 1 : 0;
        CHECK (h.shown().text.contains ("about " + h.shown().heroValue + " dB"));
    }
    CHECK (changes >= 4);
}

TEST_CASE ("Headline hold: a hero that changes less often than kHeroMs shows on the tick it changes")
{
    // The Stereo tab's: a new reading every 8 updates (267 ms), the table beside it moving with it.
    auto h = showing (verdict ("Wider", "1.0"));
    int i = 0;
    for (double t = 33.0; t < 6000.0; t += 33.4, ++i)
    {
        const auto n = juce::String (1.0 + 0.1 * (i / 8), 1);
        h.update (verdict ("Wider", n), t);
        if (t > 300.0) CHECK (h.shown().heroValue == n);
    }
}

TEST_CASE ("Headline hold: the hero waits with its sentence, so the two never disagree")
{
    auto h = showing (verdict ("Stereo width unchanged", "0.9"));
    feed (h, verdict ("Wider by 4.0 dB", "4.0"), 260.0, 2900.0);
    CHECK (h.shown().text == "Stereo width unchanged");
    CHECK (h.shown().heroValue == "0.9");
    feed (h, verdict ("Wider by 4.0 dB", "4.0"), 3000.0, 3040.0);
    CHECK (h.shown().heroValue == "4.0");
}

TEST_CASE ("Headline hold: the same words with the hero in another unit are a new verdict")
{
    auto h = showing ({ "Clean  -  no measurable harmonics added", "Distortion", "0.0004", "%", false });
    feed (h, { "Clean  -  no measurable harmonics added", "Distortion", "-108", "dB", false }, 3000.0, 4400.0);
    CHECK (h.shown().heroUnit == "%");
    feed (h, { "Clean  -  no measurable harmonics added", "Distortion", "-108", "dB", false }, 4500.0, 4540.0);
    CHECK (h.shown().heroUnit == "dB");
}
