// The Dynamics tab's headline: the average cut reads the same in the sentence
// and in the big number, and the peak cut is never under it.

#include "doctest.h"
#include "Post/PostProcessor.h"
#include "Views/DynamicsView.h"
#include "Frame/ScopeFrame.h"
#include "view_rig.h"

#include <memory>


TEST_CASE ("Dynamics view: the sentence's average cut is the big number")
{
    auto p = std::make_unique<PostProcessor>();
    auto view = std::make_unique<DynamicsView> (*p);   // ~4.6 MB of sample ring: not on the stack
    auto& v = *view;
    for (int i = 12; i < 120; ++i)
    {
        const float average = (float) i * 0.1f + 0.03f;
        for (float over : { -2.0f, -0.5f, 0.0f, 0.1f, 0.4f, 5.3f })   // under: the peak hold fades first
        {
            v.setReadingsForTest (-average, -(average + over), -18.0f, -18.0f - average);
            const auto s = v.summary();
            CAPTURE (s.text.toStdString());
            CHECK (s.heroInText);   // so the frame changes them together
            CHECK (s.text.startsWith ("Turning down about " + s.heroValue + " dB on average, up to "));
            const auto peak = s.text.fromFirstOccurrenceOf ("up to ", false, false).getFloatValue();
            CHECK (peak >= s.heroValue.getFloatValue());
            if (peak < DynamicsView::kFirmPeakCutDb) CHECK_FALSE (s.text.contains ("firm"));
            if (peak >= DynamicsView::kFirmPeakCutDb + 0.5f) CHECK (s.text.contains ("firm"));
        }
    }
}

TEST_CASE ("Dynamics view: with no drop in level, the sentence gives no number of its own")
{
    auto p = std::make_unique<PostProcessor>();
    auto view = std::make_unique<DynamicsView> (*p);   // ~4.6 MB of sample ring: not on the stack
    auto& v = *view;
    v.setReadingsForTest (0.0f, 0.0f, -18.0f, -18.0f);
    CHECK (v.summary().text.startsWith ("No drop in level measured"));
    CHECK_FALSE (v.summary().heroInText);
}

TEST_CASE ("Dynamics in Scope's window: the headline's cut and the big number stay equal as the average moves")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    auto& tabs = f.contentForTest();
    double nowMs = 0.0;
    f.setHeadlineClockForTest ([&nowMs] { return nowMs; });
    tabs.switchTab (PostTabs::TabDynamics);
    juce::StringArray heroes;
    for (int i = 0; i < 600; ++i, nowMs += 1000.0 / 60.0)
    {
        const float average = 4.0f + 0.01f * (float) i;
        tabs.dynamicsView().setReadingsForTest (-average, -(average + 3.0f), -18.0f, -18.0f - average);
        tabs.refreshHeadlineForTest();   // a tick would read the processor's cuts over it
        f.syncHeadlineForTest();
        const auto t = f.headlineText();
        if (! t.finding.startsWith ("Turning down")) continue;   // the first verdict settling
        CHECK (t.finding.startsWith ("Turning down about " + t.heroValue + " dB on average"));
        heroes.addIfNotAlreadyThere (t.heroValue);
    }
    CHECK (heroes.size() >= 6);
}
