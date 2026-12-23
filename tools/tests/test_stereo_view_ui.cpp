// The Stereo tab's broadband numbers: the headline, the big number and the
// table show one reading, taken a few times a second.

#include "doctest.h"
#include "helpers.h"
#include "programme.h"
#include "Post/PostProcessor.h"
#include "Views/StereoView.h"
#include "Frame/ScopeFrame.h"
#include "view_rig.h"

#include <cmath>
#include <vector>

namespace
{
using V = StereoView;

// The table's "Pre / Post" widths, as text on the export and the panel.
juce::StringArray tableWidths (const V& v)
{
    for (const auto& s : v.exportTable().settings)
        if (s.first == "Broadband width Pre / Post (dB)")
            return juce::StringArray::fromTokens (s.second, " / ", "");
    return {};
}
int tenths (const juce::String& s) { return juce::roundToInt (s.getFloatValue() * 10.0f); }
} // namespace

TEST_CASE ("Stereo view: the sentence names the change and leaves its size to the big number")
{
    PostProcessor p;
    V v (p);
    v.setBroadbandForTest (-17.7f, -15.8f, 0.95f, -0.1f, -0.1f);
    CHECK (v.summary().text == "Wider  -  safe in mono");
    CHECK (v.summary().heroValue == "+1.9");
    v.setBroadbandForTest (-10.0f, -14.2f, 0.95f, -0.1f, -0.1f);
    CHECK (v.summary().text == "Narrower  -  safe in mono");
    CHECK (v.summary().heroValue == "-4.2");
}

TEST_CASE ("Stereo view: the big number is the table's Post less its Pre, and both change together")
{
    PostProcessor p;
    p.prepareToPlay (scopetest::kSR, scopetest::kBlk);
    V v (p);
    v.setSize (800, 500);
    const int tick = (int) (scopetest::kSR / 30.0), n = (int) (8.0 * scopetest::kSR);
    const auto mid = scopetest::programme (n, 11, scopetest::kSR), side = scopetest::programme (n, 12, scopetest::kSR);
    std::vector<float> l ((size_t) tick), r (l), wl (l), wr (l);
    int changes = 0, since = 0;   // changes: from the first reading heard on
    juce::String last;
    for (int at = 0; at + tick <= n; at += tick)
    {
        for (int i = 0; i < tick; ++i)
        {
            const float m = mid[(size_t) (at + i)], s = 0.3f * side[(size_t) (at + i)];
            l [(size_t) i] = m + s;         r [(size_t) i] = m - s;
            wl[(size_t) i] = m + 1.5f * s;  wr[(size_t) i] = m - 1.5f * s;
        }
        p.injectStereoBlock (l.data(), r.data(), wl.data(), wr.data(), tick);
        v.update();
        ++since;
        const auto w = tableWidths (v);
        REQUIRE (w.size() >= 2);
        const auto shown = w.joinIntoString ("|");
        if (shown != last && v.summary().heroValue.isNotEmpty())
        {
            if (changes++ > 0) CHECK (since >= scope::StereoReadout::kEveryUpdates);   // steady between readings
            since = 0;
            last = shown;
        }
        const auto hero = v.summary().heroValue;
        if (hero.isNotEmpty())
            CHECK (tenths (hero) == tenths (w[w.size() - 1]) - tenths (w[0]));
    }
    CHECK (changes > 10);
}

TEST_CASE ("Stereo view: the mono warning gives the table's number")
{
    PostProcessor p;
    V v (p);
    v.setBroadbandForTest (-12.0f, -2.0f, 0.1f, -0.2f, -4.3f);
    CHECK (v.summary().text == "Wider  -  careful: loses 4.3 dB in mono");
}

TEST_CASE ("Stereo view: after Start over the first reading shows at once")
{
    PostProcessor p;
    p.prepareToPlay (scopetest::kSR, scopetest::kBlk);
    V v (p);
    const int n = 3 * PostProcessor::kFftSize;
    const auto mid = scopetest::programme (n, 5, scopetest::kSR), side = scopetest::programme (n, 6, scopetest::kSR);
    std::vector<float> l ((size_t) n), r (l);
    for (size_t i = 0; i < l.size(); ++i) { l[i] = mid[i] + 0.3f * side[i]; r[i] = mid[i] - 0.3f * side[i]; }
    auto play = [&] { for (int at = 0; at < n; at += 512) p.injectStereoBlock (l.data() + at, r.data() + at, l.data() + at, r.data() + at, 512); };
    play();
    v.update();
    REQUIRE (v.summary().heroValue.isNotEmpty());
    v.reset();
    v.update();                                    // nothing heard yet
    CHECK (v.summary().text.startsWith ("Listening for audio"));
    CHECK (v.summary().heroLabel.isEmpty());         // no verdict, so the frame's hold lets the next one through
    play();
    v.update();                                    // the next update, not kEveryUpdates later
    CHECK (v.summary().heroValue.isNotEmpty());
}

TEST_CASE ("Stereo in Scope's window: no verdict before a reading, and none kept from the last visit")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    auto& tabs = f.contentForTest();
    auto& p = r.p.postProcessor();
    double nowMs = 0.0;
    f.setHeadlineClockForTest ([&nowMs] { return nowMs; });
    const int n = 512;
    std::vector<float> l ((size_t) n), wide (l), rr (l), wideR (l);
    long at = 0;
    // `ms` of audio through a widener (gain on the side), ticking the view as the window does.
    auto run = [&] (double ms, float gain)
    {
        for (const double end = nowMs + ms; nowMs < end; nowMs += 1000.0 * n / scopetest::kSR)
        {
            for (int i = 0; i < n; ++i, ++at)
            {
                const float m = 0.3f * (float) std::sin (0.13 * (double) at), s = 0.1f * (float) std::sin (0.19 * (double) at);
                l[(size_t) i] = m + s;            rr[(size_t) i] = m - s;
                wide[(size_t) i] = m + gain * s;  wideR[(size_t) i] = m - gain * s;
            }
            p.injectStereoBlock (l.data(), rr.data(), wide.data(), wideR.data(), n);
            tabs.stereoView().update();
            tabs.refreshHeadlineForTest();
            f.syncHeadlineForTest();
        }
    };
    p.injectStereoBlock (l.data(), rr.data(), l.data(), rr.data(), 1);   // a stereo track
    tabs.stereoView().update();
    tabs.switchTab (PostTabs::TabStereo);
    f.syncHeadlineForTest();
    CHECK (f.headlineText().finding == "Listening for audio");
    run (2500.0, 2.0f);
    CHECK (f.headlineText().finding == "Wider");
    CHECK (f.headlineText().heroValue == "+6.0");

    tabs.switchTab (PostTabs::TabSpectrum);
    f.syncHeadlineForTest();
    tabs.switchTab (PostTabs::TabStereo);
    f.syncHeadlineForTest();
    CHECK_FALSE (f.headlineText().finding.startsWith ("Wider"));   // the widener may be off by now
    run (2500.0, 1.0f);
    CHECK (f.headlineText().finding == "Stereo width unchanged");
}
