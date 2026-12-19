// The Distortion tab's Kernels mode, through Scope's own window: the THD |
// Kernels switch and its default, the kernel view in the THD view's place,
// the explainer and title at the smallest window, kernels drawn from a real
// sweep, the order, and both kept with the project without marking it
// changed.
#include "doctest.h"
#include "helpers.h"
#include "sweep_helpers.h"
#include "Post/PostProcessor.h"
#include "post_ui.h"
#include "Views/HammersteinView.h"
#include "Plugin/ScopeUserSettings.h"
#include "Post/Names.h"
#include "waits.h"

#include <cmath>
#include <memory>

using P = PostProcessor;
using E = PostUi;
using Mode = scope::DistortionMode;

namespace
{
std::unique_ptr<P> prepared()
{
    auto p = std::make_unique<P>();
    p->setRateAndBufferSizeDetails (scopetest::kSR, scopetest::kBlk);
    p->prepareToPlay (scopetest::kSR, scopetest::kBlk);
    return p;
}
juce::MemoryBlock stateOf (P& p) { juce::MemoryBlock mb; p.getStateInformation (mb); return mb; }
void settle (E& e) { scopetest::pumpMessages (50); for (int i = 0; i < 3; ++i) e.tickForTest(); }

// A click on a segment, as the mouse makes it.
void clickSegment (juce::TextButton& b)
{
    b.setToggleState (true, juce::dontSendNotification);
    if (b.onClick) b.onClick();
}
void clickMode (DistortionModeSegments& seg, Mode m) { clickSegment (seg.buttonForTest ((int) m)); }

struct KernelRig
{
    std::unique_ptr<P> p = prepared();
    std::unique_ptr<E> e = openPostUi (*p);
    KernelRig() { e->selectTabForTest (E::TabThd); }
    PostTabs&        tabs()   { return e->content(); }
    ThdSweepView&    thd()    { return tabs().thdView(); }
    HammersteinView& kernel() { return tabs().kernelView(); }

    // Measure on, and one whole cycle of the 1 s sweep through y = x + 0.1 x²
    // (band-limited): its G1 is 1 and its G2 0.1, flat.
    bool measureShaper()
    {
        if (! thd().isMeasureActive()) thd().clickMeasureForTest();
        thd().clickLengthForTest (0);
        return sweepThrough (0.1);
    }
    // One whole cycle of the 1 s sweep through y = x + a2 x² (0: a wire;
    // `unrouted`: Post hears only hiss, not the sweep), then the kernels.
    bool sweepThrough (double a2, bool unrouted = false)
    {
        auto feed = scopetest::feedFor (0);
        juce::Random hiss (71);
        feed.device = [&feed, &hiss, a2, unrouted] (int at, double)
        {
            return unrouted ? 1.0e-3 * (hiss.nextDouble() - 0.5)
                            : scopetest::bandLimitedShaper (feed.plan, at, feed.amp, a2, 0.0);
        };
        feed.run (*p, feed.plan.cycleSamples + scopetest::kBlk);
        scopetest::waitUntil ([&] { return kernel().resultForTest().valid; },
                              [&] { scopetest::pumpMessages (50); kernel().update(); });
        settle (*e);
        return kernel().resultForTest().valid;
    }
};
} // namespace

TEST_CASE ("Kernels UI: the Distortion tab opens on THD, and the switch swaps in the kernel view")
{
    KernelRig r;
    CHECK (r.tabs().distortionMode() == Mode::Thd);
    CHECK (r.thd().isVisible());
    CHECK (r.thd().modeSegments().isVisible());
    CHECK (r.thd().modeSegments().mode() == Mode::Thd);
    CHECK_FALSE (r.kernel().isVisible());

    clickMode (r.thd().modeSegments(), Mode::Kernels);
    CHECK (r.tabs().distortionMode() == Mode::Kernels);
    CHECK (r.kernel().isVisible());
    CHECK_FALSE (r.thd().isVisible());
    CHECK (r.kernel().modeSegments().mode() == Mode::Kernels);   // the shown view's segments agree
    CHECK (&r.tabs().activeView() == &r.kernel());

    clickMode (r.kernel().modeSegments(), Mode::Thd);
    CHECK (r.thd().isVisible());
    CHECK_FALSE (r.kernel().isVisible());

    // Another tab hides both; back on Distortion, the mode chosen shows.
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    r.e->selectTabForTest (E::TabHarmonics);
    CHECK_FALSE (r.kernel().isVisible());
    r.e->selectTabForTest (E::TabThd);
    CHECK (r.kernel().isVisible());
}

TEST_CASE ("Kernels UI: the switch and the order are view state: they don't mark the project changed")
{
    KernelRig r;
    int edits = 0;
    r.tabs().onEdited = [&edits] { ++edits; };
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    clickSegment (r.kernel().orderButtonForTest (3));
    clickMode (r.kernel().modeSegments(), Mode::Thd);
    CHECK (edits == 0);
    CHECK (r.p->getHammersteinOrder() == 3);
}

TEST_CASE ("Kernels UI: the explainer and the title fit at the smallest window")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    for (const auto size : { juce::Point<int> (960, 600), juce::Point<int> (1280, 800) })
    {
        CAPTURE (size.x);
        r.e->setSize (size.x, size.y);
        auto& k = r.kernel();
        const auto explainer = k.explainerRectForTest();
        const auto plotRect = k.plotRectForTest();
        CHECK (k.explainerForTest().startsWith ("How your plugin's distortion splits"));
        CHECK (explainer.getBottom() <= plotRect.getY());   // between the title row and the plot
        CHECK (explainer.getY() >= TitleRow::kContentTop);
        const float textW = ViewTheme::textWidth (scope::theme::plotStyle().legendFont, k.explainerForTest());
        CHECK (textW <= explainer.getWidth());   // whole, never cut short
        // The title between the mode segments and the orders, with room.
        const auto seg = k.modeSegments().getBounds();
        const auto title = k.titleAreaForTest();
        CHECK (seg.getX() < 20);
        CHECK (title.getX() >= (float) (seg.getRight() + DistortionModeSegments::kGapAfter));
        CHECK (title.getRight() < (float) k.lengthButtonForTest (0).getX());
        CHECK (k.lengthButtonForTest (scope::sweep::kNumLengths - 1).getRight()
               < k.orderButtonForTest (HammersteinView::kLowestOrder).getX());
        CHECK (title.getWidth() > 100.0f);
        // And on the THD view, between its segments and the sweep lengths.
        const auto thdTitle = r.thd().titleAreaForTest();
        CHECK (thdTitle.getX() >= (float) (r.thd().modeSegments().getRight() + DistortionModeSegments::kGapAfter));
        CHECK (thdTitle.getRight() < (float) r.thd().lengthButtonForTest (0).getX());
        CHECK (thdTitle.getWidth() > 100.0f);
    }
}

TEST_CASE ("Kernels UI: nothing measured says what to do")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    settle (*r.e);
    CHECK_FALSE (r.kernel().resultForTest().valid);
    CHECK (r.kernel().statusForTest().contains ("kernels are solved from the sweep"));
    CHECK (r.kernel().legendForTest().empty());
    CHECK (r.e->summaryForTest().text.startsWith ("Press Measure"));
}

TEST_CASE ("Kernels UI: a real sweep draws the kernels, and a new order solves it again at once")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    REQUIRE (r.measureShaper());
    const auto& k = r.kernel().resultForTest();
    CHECK (k.order == scope::hammerstein::kDefaultOrder);
    CHECK (r.kernel().legendForTest().size() == (size_t) k.order);
    CHECK (r.kernel().orderButtonForTest (7).getToggleState());
    int read = 0;
    for (int i = 0; i < k.size(); ++i)
    {
        if (k.freqHz[(size_t) i] < 1000.0 || k.freqHz[(size_t) i] > 10000.0 || ! k.ok (2, i)) continue;
        ++read;
        CHECK (std::abs (k.db (1, i)) < 0.5);
        CHECK (std::abs (k.db (2, i) - 20.0 * std::log10 (0.1)) < 0.5);
    }
    CHECK (read > 50);
    CHECK (r.e->summaryForTest().text.contains ("strongest past the linear is G2"));
    // The cursor reads the kernels clear of the noise at its frequency:
    // this shaper has G1 and G2 only.
    r.kernel().setCursorForTest ((int) r.kernel().plotRectForTest().getCentreX());
    const auto rows = r.kernel().readoutForTest (k.size() / 2);
    REQUIRE (rows.size() == 3);
    CHECK (rows[1].startsWith ("G1 "));
    CHECK (rows[2].startsWith ("G2 "));

    clickSegment (r.kernel().orderButtonForTest (3));
    CHECK (r.p->getHammersteinOrder() == 3);
    CHECK (r.kernel().resultForTest().order == 3);   // at once, no new sweep
    CHECK (r.kernel().legendForTest().size() == 3u);
    CHECK (r.e->summaryForTest().text.contains ("order 3"));

    // Export CSV has a level and a phase column per kernel, the sweep's
    // level the kernels are scaled by, and no value where a kernel isn't
    // clear of the noise.
    const auto table = r.kernel().exportTable();
    REQUIRE (table.columns.size() == 6u);
    CHECK (table.columns[0].name == "G1 (dB)");
    CHECK (table.columns[1].name == "G1 phase (deg)");
    CHECK (table.columns[4].name == "G3 (dB)");
    bool level = false;
    for (const auto& kv : table.settings) level = level || kv.first == "Sweep peak (dBFS)";
    CHECK (level);
    const auto& k3 = r.kernel().resultForTest();
    for (int i = 0; i < k3.size(); ++i)
    {
        CHECK (std::isnan (table.columns[4].values[(size_t) i]) == ! k3.ok (3, i));
        CHECK (std::isnan (table.columns[1].values[(size_t) i]) == ! k3.ok (1, i));
    }
}

TEST_CASE ("Kernels UI: the sweep's length is chosen in the kernel view too")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    settle (*r.e);
    CHECK (r.kernel().lengthButtonForTest (r.p->getSweepLength()).getToggleState());
    clickSegment (r.kernel().lengthButtonForTest (2));
    CHECK (r.p->getSweepLength() == 2);
    settle (*r.e);
    CHECK (r.kernel().lengthButtonForTest (2).getToggleState());
    clickMode (r.kernel().modeSegments(), Mode::Thd);
    settle (*r.e);
    CHECK (r.thd().lengthButtonForTest (2).getToggleState());   // one length, the tab's
}

TEST_CASE ("Kernels UI: the dock's Measure runs the sweep while the kernels show")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    REQUIRE (r.kernel().isVisible());
    clickSegment (r.kernel().lengthButtonForTest (0));
    r.e->measureButtonForTest().onClick();
    CHECK (r.p->isSweepMeasuring());
    REQUIRE (r.sweepThrough (0.1));
    CHECK (r.kernel().legendForTest().size() == (size_t) scope::hammerstein::kDefaultOrder);
}

TEST_CASE ("Kernels UI: a wire reads G1 only, and a sweep Post didn't hear keeps the kernels and says why")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    if (! r.thd().isMeasureActive()) r.thd().clickMeasureForTest();
    r.thd().clickLengthForTest (0);
    REQUIRE (r.sweepThrough (0.0));
    const auto& k = r.kernel().resultForTest();
    int g1 = 0;
    for (int i = 0; i < k.size(); ++i)
    {
        g1 += k.ok (1, i) ? 1 : 0;
        for (int m = 2; m <= k.order; ++m) CHECK_FALSE (k.ok (m, i));
    }
    CHECK (g1 > k.size() / 2);
    CHECK (r.e->summaryForTest().text.contains ("no kernel past the linear one stands clear of the noise"));
    const auto capture = k.capture;

    r.sweepThrough (0.0, true);
    scopetest::waitUntil ([&] { return r.p->sweepStatus() == scope::SweepStatus::NotHearingPre; },
                          [&] { scopetest::pumpMessages (50); r.kernel().update(); });
    settle (*r.e);
    CHECK (r.kernel().statusForTest().contains (Names::kNotHearingPre));
    CHECK (r.kernel().resultForTest().valid);
    CHECK (r.kernel().resultForTest().capture == capture);
}

TEST_CASE ("Kernels UI: the mode and the order survive save and reopen")
{
    auto a = prepared();
    {
        auto e = openPostUi (*a);
        e->selectTabForTest (E::TabThd);
        clickMode (e->content().thdView().modeSegments(), Mode::Kernels);
        clickSegment (e->content().kernelView().orderButtonForTest (5));
    }
    const auto blob = stateOf (*a);

    auto b = prepared();
    b->setStateInformation (blob.getData(), (int) blob.getSize());
    {
        auto e2 = openPostUi (*b);
        CHECK (e2->activeTabForTest() == E::TabThd);
        CHECK (e2->content().distortionMode() == Mode::Kernels);
        CHECK (e2->content().kernelView().isVisible());
        CHECK (e2->content().kernelView().modeSegments().mode() == Mode::Kernels);
        CHECK (e2->content().thdView().modeSegments().mode() == Mode::Kernels);
        CHECK (b->getHammersteinOrder() == 5);
        CHECK (e2->content().kernelView().orderButtonForTest (5).getToggleState());
        CHECK_FALSE (e2->isStimulusActiveForTest());
    }

    // A project from before the kernels has neither: THD, and order 7.
    juce::ValueTree ui ("UI");
    ui.setProperty ("tab", "distortion", nullptr);
    auto c = prepared();
    c->setHammersteinOrder (4);
    c->setUiStateFromEditor (ui, c->stateGeneration());
    auto e3 = openPostUi (*c);
    CHECK (e3->content().distortionMode() == Mode::Thd);
    CHECK (e3->content().thdView().isVisible());
    CHECK (c->getHammersteinOrder() == scope::hammerstein::kDefaultOrder);
}

TEST_CASE ("Kernels UI: a saved order the view doesn't offer loads as the default")
{
    for (const juce::var bad : { juce::var (0), juce::var (1), juce::var (9), juce::var (-3), juce::var ("abc") })
    {
        CAPTURE (bad.toString());
        juce::ValueTree ui ("UI");
        ui.setProperty ("tab", "distortion", nullptr);
        ui.setProperty ("distortionView", "kernels", nullptr);
        ui.setProperty ("kernelOrder", bad, nullptr);
        auto p = prepared();
        p->setHammersteinOrder (4);
        p->setUiStateFromEditor (ui, p->stateGeneration());
        auto e = openPostUi (*p);
        CHECK (p->getHammersteinOrder() == scope::hammerstein::kDefaultOrder);
        CHECK (e->content().kernelView().orderButtonForTest (scope::hammerstein::kDefaultOrder).getToggleState());
    }
}

TEST_CASE ("Kernels UI: no two kernels look alike, in either palette, and G1 is Post's")
{
    KernelRig r;
    clickMode (r.thd().modeSegments(), Mode::Kernels);
    for (const auto* pal : { "standard", "colourBlindSafe" })
    {
        CAPTURE (pal);
        const auto style = scope::theme::plotStyle (*scope::UserSettings::find (pal));
        r.kernel().setPlotStyle (style);
        scope::HammersteinKernels k;
        k.valid = true;
        k.order = scope::hammerstein::kMaxOrder;
        r.kernel().setResultForTest (k);
        const auto items = r.kernel().legendForTest();
        REQUIRE (items.size() == (size_t) scope::hammerstein::kMaxOrder);
        CHECK (items[0].colour == style.post);
        CHECK_FALSE (items[0].dashed);
        for (size_t a = 0; a < items.size(); ++a)
            for (size_t b = a + 1; b < items.size(); ++b)
            {
                CAPTURE (a);
                CAPTURE (b);
                CHECK_FALSE ((items[a].colour == items[b].colour && items[a].dashed == items[b].dashed));
            }
    }
}

