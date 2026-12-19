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
        auto feed = scopetest::feedFor (0);
        feed.device = [&feed] (int at, double) { return scopetest::bandLimitedShaper (feed.plan, at, feed.amp, 0.1, 0.0); };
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
        CHECK (title.getRight() < (float) k.orderButtonForTest (HammersteinView::kLowestOrder).getX());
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
    // The cursor reads every kernel at its frequency.
    r.kernel().setCursorForTest ((int) r.kernel().plotRectForTest().getCentreX());
    const auto rows = r.kernel().readoutForTest (k.size() / 2);
    CHECK (rows.size() == 1 + k.order);
    CHECK (rows[1].startsWith ("G1 "));

    clickSegment (r.kernel().orderButtonForTest (3));
    CHECK (r.p->getHammersteinOrder() == 3);
    CHECK (r.kernel().resultForTest().order == 3);   // at once, no new sweep
    CHECK (r.kernel().legendForTest().size() == 3u);
    CHECK (r.e->summaryForTest().text.contains ("order 3"));

    // Export CSV has a column per kernel.
    const auto table = r.kernel().exportTable();
    CHECK (table.columns.size() == 3u);
    CHECK (table.columns[0].name == "G1 (dB)");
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

