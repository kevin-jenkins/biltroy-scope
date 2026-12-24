// The EQ curve tab on the shared plot component: level change and phase shift
// by frequency, a stored curve drawn dashed, the plugin's delay and the readout
// in words, the FFT size and curves as segmented groups in the window's
// controls look, every colour from the PlotStyle it is given, in Scope the
// tab's question and theme, and the headline when no curve can be mapped.

#include "doctest.h"
#include "Views/Plot.h"
#include "Views/LinearView.h"
#include "Theme/ScopePlotStyle.h"
#include "Frame/ScopeControls.h"
#include "Plugin/ScopeProcessor.h"
#include "Plugin/ScopeEditor.h"
#include "Frame/ScopeFrame.h"
#include "Views/ViewTheme.h"
#include "BiltroyThemeTokens.h"
#include "view_rig.h"
#include "post_ui.h"
#include "Post/Names.h"
#include "Theme/ScopeTheme.h"
using scopetest::countExact;
using scopetest::countNear;

#include <cmath>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace
{
namespace tk = biltroy::theme;
// How far a drawn pixel may be from the colour asked for, each channel:
constexpr int kCurveTol  = 24;   // an antialiased curve
constexpr int kTextTol   = 60;   // small antialiased text
constexpr int kAbsentTol = 8;    // a colour that must not show at all

// The processor on the heap: two of them overflow the test thread's stack.
struct EqRig
{
    std::unique_ptr<PostProcessor> p = std::make_unique<PostProcessor>();
    std::unique_ptr<LinearView> v;
    explicit EqRig (int curves = LinearView::CurvesOne, int w = 1000, int h = 600)
    {
        p->setRateAndBufferSizeDetails (scopetest::kSR, 512);
        p->prepareToPlay (scopetest::kSR, 512);
        v = std::make_unique<LinearView> (*p);
        v->setSize (w, h);
        v->fillForTest (scopetest::kSR, 32768, curves);
    }
    juce::Image snap() { return v->createComponentSnapshot (v->getLocalBounds()); }
};


float numberIn (const juce::String& row)
{
    return row.fromFirstOccurrenceOf (" ", false, false).getFloatValue();
}
} // namespace

TEST_CASE ("EQ curve: the well, both live curves, the stored curve and the legend come from the plot style")
{
    // Each field gets a colour nothing else on the tab uses; a view that went
    // back to a 1.x constant (or the old magenta) for one would count zero.
    EqRig r (LinearView::CurvesLR);
    auto style = scope::theme::plotStyle();
    style.well       = juce::Colour (0xFF202020u);
    style.post       = juce::Colour (0xFF00FF00u);
    style.second     = juce::Colour (0xFFFF00FFu);
    style.reference  = juce::Colour (0xFFFFFF00u);
    style.legendText = juce::Colour (0xFFFF0000u);
    style.glow = false;
    r.v->setPlotStyle (style);
    const auto img = r.snap();
    const auto plots = img.getClippedImage (r.v->magPlotRectForTest().getUnion (r.v->phasePlotRectForTest()).toNearestInt());
    CHECK (countExact (plots, style.well) > 50000);
    CHECK (countNear (plots, style.post,   kCurveTol)   > 300);
    CHECK (countNear (plots, style.second, kCurveTol)   > 300);
    CHECK (countNear (img,   style.legendText, kTextTol) > 50);   // the legend's names
    CHECK (countNear (img, juce::Colour (232, 121, 249), kAbsentTol) == 0);

    // One stored curve: the reference colour, where the live one has moved off it.
    EqRig one;
    one.v->freezeForTest();
    one.v->fillForTest (scopetest::kSR, 32768, LinearView::CurvesOne, 9.0f);
    one.v->setPlotStyle (style);
    const auto img1 = one.snap().getClippedImage (one.v->magPlotRectForTest().toNearestInt());
    CHECK (countNear (img1, style.reference, kCurveTol) > 300);
}

TEST_CASE ("EQ curve: a stored curve is dashed, named in the legend, and cleared from its slots' menu")
{
    EqRig r;
    auto& b = r.v->storeButtonForTest();
    CHECK (b.isEnabled());   // a trusted measurement to keep
    CHECK (b.getButtonText() == ReferenceSlots::kStoreText);
    CHECK (b.getProperties()[ReferenceSlots::kDashedProperty] == juce::var (true));
    CHECK_FALSE (r.v->hasFrozen());
    CHECK_FALSE (r.v->slotsForTest().slotsButtonForTest().isVisible());

    r.v->clickStoreForTest();
    CHECK (r.v->hasFrozen());
    CHECK (b.isVisible());   // room for more
    auto& slots = r.v->slotsForTest().slotsButtonForTest();
    CHECK (slots.isVisible());
    CHECK (slots.getButtonText() == "Stored 1");

    auto style = scope::theme::plotStyle();
    style.reference = juce::Colour (0xFFFFFF00u);
    r.v->setPlotStyle (style);
    const auto legend = r.v->legendForTest();
    REQUIRE (legend.size() == 2);
    CHECK (legend[0].name == LinearView::kPostName);
    CHECK (legend[1].name == "Curve 1");
    CHECK (legend[1].dashed);
    CHECK (legend[1].dash == 0);
    CHECK (legend[1].colour == style.reference);

    r.v->slotsForTest().choose (ReferenceSlots::kClear + 0);
    CHECK_FALSE (r.v->hasFrozen());
    CHECK_FALSE (slots.isVisible());
    CHECK (r.v->legendForTest().size() == 1);
}

TEST_CASE ("EQ curve: two curves name L and R, or Mid and Side, in the legend and the readout")
{
    EqRig r (LinearView::CurvesLR);
    auto names = [&r]
    {
        juce::StringArray s;
        for (const auto& i : r.v->legendForTest()) s.add (i.name);
        return s;
    };
    CHECK (names() == juce::StringArray { "L", "R" });
    r.v->freezeForTest();
    CHECK (names() == juce::StringArray { "L", "R", "Curve 1" });
    // One entry per slot, in the legend's text colour: the live entries say
    // which colour is L and which R, and the stored curves draw in those.
    const auto items = r.v->legendForTest();
    const auto style = scope::theme::plotStyle();
    CHECK (items[2].colour == style.legendText);
    CHECK (items[2].dashed);
    CHECK_FALSE (items[0].dashed);
    CHECK (items[1].colour == style.second);

    EqRig m (LinearView::CurvesMS);
    const auto rows = m.v->readoutForTest (1000.0);
    REQUIRE (rows.size() == 4);
    CHECK (rows[0] == "1.00 kHz  (Mid / Side)");
    CHECK (rows[1].contains (" / "));
    // Side is the test fill's Mid, 12 dB down.
    const auto pair = rows[1].fromFirstOccurrenceOf ("level ", false, false).upToFirstOccurrenceOf (" dB", false, false);
    const float a = pair.upToFirstOccurrenceOf (" / ", false, false).getFloatValue();
    const float b = pair.fromFirstOccurrenceOf (" / ", false, false).getFloatValue();
    CHECK (a - b == doctest::Approx (12.0f).epsilon (0.01));
}

TEST_CASE ("EQ curve: the readout gives level, phase and delay at the cursor's bin")
{
    EqRig r;
    const auto rows = r.v->readoutForTest (1000.0);
    REQUIRE (rows.size() == 4);
    CHECK (rows[0] == "1.00 kHz");
    // The test fill at the bin nearest 1 kHz.
    const int k = (int) std::lround (1000.0 * 32768 / scopetest::kSR);
    const double f = k * scopetest::kSR / 32768;
    const double s = f / (f + 1000.0);
    CHECK (rows[1].startsWith ("level "));
    CHECK (rows[1].endsWith (" dB"));
    CHECK (std::abs (numberIn (rows[1]) - (6.0 * s - 3.0 + std::sin (k * 0.37))) <= 0.05);   // one decimal
    CHECK (rows[2].startsWith ("phase "));
    CHECK (rows[2].endsWith (juce::String::fromUTF8 ("\xc2\xb0")));
    CHECK (rows[3].startsWith ("delay "));
    CHECK (rows[3].endsWith (" ms"));
    CHECK (r.v->readoutForTest (250.0)[0] == "250 Hz");

    // Over 15 kHz the test fill's coherence is 0.2: the curve draws faint
    // there, and the readout has no value to give.
    const auto faint = r.v->readoutForTest (17000.0);
    CHECK (faint[1] == "level --- dB");
    CHECK (faint[3] == "delay --- ms");
    // Both curves, each its own value or none.
    EqRig two (LinearView::CurvesLR);
    CHECK (two.v->readoutForTest (17000.0)[1] == "level --- / --- dB");

    // Nothing measured: no readout, and the message says how to start.
    EqRig empty;
    auto p = std::make_unique<PostProcessor>();
    p->prepareToPlay (scopetest::kSR, 512);
    LinearView fresh (*p);
    fresh.setSize (1000, 600);
    CHECK (fresh.readoutForTest (1000.0).isEmpty());
    CHECK (fresh.messageForTest().contains ("Pre plays noise through your plugin"));
    CHECK (fresh.legendForTest().empty());
    CHECK (fresh.delayNoteForTest().isEmpty());
    CHECK_FALSE (fresh.storeButtonForTest().isEnabled());   // nothing measured: nothing to store
    CHECK (empty.v->messageForTest().isEmpty());
}

TEST_CASE ("EQ curve: the plugin's delay and the crosstalk read in words over the plot")
{
    EqRig r;
    CHECK (r.v->delayNoteForTest().isEmpty());   // nothing to line up: nothing to say
    r.v->setLatencyForTest (64);
    CHECK (r.v->delayNoteForTest() == "Plugin delay 64 samples (1.33 ms), lined up");
    CHECK (r.v->crosstalkNoteForTest().isEmpty());   // one curve: nothing crosses

    EqRig two (LinearView::CurvesLR);
    two.v->setCrosstalkForTest (-40.4f, -120.0f);
    CHECK (two.v->crosstalkNoteForTest() == "Crosstalk  L > R -40 dB   R > L ---");
}

TEST_CASE ("EQ curve: level lines every 12 dB and phase every 90 degrees, fewer when the panel is short")
{
    auto values = [] (const std::vector<scope::plot::Tick>& t)
    {
        std::vector<float> v;
        for (const auto& x : t) v.push_back ((float) x.value);
        return v;
    };
    {
        EqRig r;
        CHECK (values (r.v->magTicksForTest())   == std::vector<float> { 12, 0, -12, -24, -36, -48 });
        CHECK (values (r.v->phaseTicksForTest()) == std::vector<float> { 180, 90, 0, -90, -180 });
    }
    {
        EqRig r (LinearView::CurvesOne, 700, 300);
        CHECK (values (r.v->phaseTicksForTest()) == std::vector<float> { 180, 0, -180 });
    }
    // At any size the labels have room and the ends stay labelled.
    for (int h : { 120, 160, 200, 260, 300, 360, 420, 520, 700, 1000 })
    {
        CAPTURE (h);
        EqRig r (LinearView::CurvesOne, 900, h);
        for (auto [ticks, rect, lo, hi] : { std::tuple { r.v->magTicksForTest(),   r.v->magPlotRectForTest(),   -48.0f, 12.0f },
                                            std::tuple { r.v->phaseTicksForTest(), r.v->phasePlotRectForTest(), -180.0f, 180.0f } })
        {
            if (rect.getHeight() < 18.0f) continue;   // no room for two labels: the view is too short to draw at all
            REQUIRE (ticks.size() >= 2);
            CHECK (ticks.front().value == hi);
            CHECK (ticks.back().value == lo);
            const float gap = rect.getHeight() * (float) (ticks[0].value - ticks[1].value) / (hi - lo);
            CHECK (gap >= 18.0f);
        }
    }
}

TEST_CASE ("EQ curve: the curves mode comes back with the project, and a stored curve shows in its own mode")
{
    juce::ValueTree saved ("Linear");
    EqRig r (LinearView::CurvesLR);
    r.v->clickStoreForTest();
    REQUIRE (r.v->hasFrozen());
    r.v->saveState (saved);
    CHECK_FALSE (saved.getChildWithName ("Frozen").isValid());   // the processor's store keeps it

    EqRig back;
    back.v->loadState (saved);
    CHECK (back.v->curvesMode() == LinearView::CurvesLR);
    CHECK (back.v->curveButtonForTest (LinearView::CurvesLR).getToggleState());

    // An L/R curve isn't drawn over one curve: it waits for its mode.
    auto storedNames = [&r]
    {
        juce::StringArray s;
        for (const auto& i : r.v->legendForTest()) if (i.dashed) s.add (i.name);
        return s;
    };
    CHECK (storedNames() == juce::StringArray { "Curve 1" });
    r.v->selectCurvesForTest (LinearView::CurvesOne);
    CHECK (storedNames().isEmpty());
    CHECK (r.v->hasFrozen());   // still kept
    r.v->selectCurvesForTest (LinearView::CurvesLR);
    CHECK (storedNames() == juce::StringArray { "Curve 1" });
}

TEST_CASE ("EQ curve in Scope: the tab asks how it shapes the frequencies, with its controls in the window's look")
{
    using L = scope::ControlsLookAndFeel;
    scopetest::PostRig r;
    auto& f = r.frame();
    f.tabForTest (PostTabIds::TabLinear).onClick();
    CHECK (f.headlineText().question == PostTabs::tabQuestion (PostTabIds::TabLinear));
    CHECK (f.headlineText().question.endsWith ("How does it shape the frequencies?"));

    auto& v = f.contentForTest().linearView();
    REQUIRE (v.isVisible());
    v.fillForTest (scopetest::kSR, 32768);

    // The FFT sizes (three) and the curves (four, by level the last):
    // two segmented groups, joined, at the segment height.
    for (int i = 0; i < 4; ++i)
        for (auto* b : { &v.sizeButtonForTest (juce::jmin (i, 2)), &v.curveButtonForTest (i) })
        {
            const int last = b == &v.curveButtonForTest (i) ? 3 : 2;
            CAPTURE (b->getButtonText());
            CHECK (L::kindOf (*b) == L::Kind::Segment);
            CHECK (b->getHeight() == tk::size::segmentHeight);
            CHECK (b->isConnectedOnLeft()  == (juce::jmin (i, last) > 0));
            CHECK (b->isConnectedOnRight() == (juce::jmin (i, last) < last));
            CHECK (dynamic_cast<L*> (&b->getLookAndFeel()) != nullptr);
            juce::GlyphArrangement ga;
            ga.addLineOfText (b->getLookAndFeel().getTextButtonFont (*b, b->getHeight()), b->getButtonText(), 0.0f, 0.0f);
            CHECK ((float) b->getWidth() - 16.0f >= std::ceil (ga.getBoundingBox (0, -1, true).getWidth()));   // drawButtonText's 8 px each side
        }
    // The chosen segment fills with selection.segment, the rest with the control colour.
    auto fillOf = [] (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds()).getPixelAt (5, 5).getARGB(); };
    CHECK (fillOf (v.curveButtonForTest (LinearView::CurvesOne)) == tk::colour::selection::segment);
    CHECK (fillOf (v.curveButtonForTest (LinearView::CurvesLR))  == tk::colour::surface::control);

    // Store: dashed while it offers; the slots' menu beside it, plain.
    CHECK (juce::String (ReferenceSlots::kDashedProperty) == juce::String (L::kDashed));
    auto& store = v.storeButtonForTest();
    CHECK (L::kindOf (store) == L::Kind::Dashed);
    auto fits = [] (juce::TextButton& b)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (b.getLookAndFeel().getTextButtonFont (b, b.getHeight()), b.getButtonText(), 0.0f, 0.0f);
        CAPTURE (b.getButtonText());
        CHECK ((float) b.getWidth() - 16.0f >= std::ceil (ga.getBoundingBox (0, -1, true).getWidth()));
    };
    fits (store);
    CHECK (store.getHeight() == tk::size::controlHeight);
    v.clickStoreForTest();
    auto& stored = v.slotsForTest().slotsButtonForTest();
    CHECK (L::kindOf (stored) == L::Kind::Plain);
    fits (stored);
    CHECK (stored.getHeight() == tk::size::controlHeight);
    v.slotsForTest().choose (ReferenceSlots::kClearAll);

    // The theme, and none of 1.x's colours. Not kAccentPrimary: the theme's
    // post colour is the same cyan.
    const auto img = v.createComponentSnapshot (v.getLocalBounds());
    CHECK (countExact (img, juce::Colour (tk::colour::surface::plotWell)) > 50000);
    for (auto old : { ViewTheme::kBgDark, ViewTheme::kBgPanel, ViewTheme::kBorderSubtle, ViewTheme::kGridLine, ViewTheme::kWarn })
    {
        CAPTURE (old.toDisplayString (true));
        CHECK (countExact (img, old) == 0);
    }
}

TEST_CASE ("EQ curve in Scope: the row and both panels fit the smallest window")
{
    scopetest::PostRig r;
    r.e->setSize (tk::size::windowMinW, tk::size::windowMinH);
    auto& f = r.frame();
    f.tabForTest (PostTabIds::TabLinear).onClick();
    auto& v = f.contentForTest().linearView();
    REQUIRE (v.isVisible());
    v.fillForTest (scopetest::kSR, 32768, LinearView::CurvesLR);
    v.setLatencyForTest (12345);
    v.setCrosstalkForTest (-40.0f, -41.0f);
    v.setCursorForTest ((int) v.magPlotRectForTest().getRight() - 4);
    v.createComponentSnapshot (v.getLocalBounds());
    // The delay note fits left of the controls, in the plot style's font.
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (scope::theme::plotStyle().legendFont, v.delayNoteForTest(), 0.0f, 0.0f);
        CHECK (8.0f + ga.getBoundingBox (0, -1, true).getWidth() <= (float) v.sizeButtonForTest (0).getX() - 10.0f);
    }
    // Every control inside the view, none on top of another.
    std::vector<juce::Rectangle<int>> boxes;
    for (int i = 0; i < 3; ++i) { boxes.push_back (v.sizeButtonForTest (i).getBounds()); boxes.push_back (v.curveButtonForTest (i).getBounds()); }
    boxes.push_back (v.curveButtonForTest (LinearView::CurvesLevels).getBounds());
    boxes.push_back (v.storeButtonForTest().getBounds());
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        CHECK (v.getLocalBounds().contains (boxes[i]));
        for (size_t j = i + 1; j < boxes.size(); ++j)
            CHECK_FALSE (boxes[i].intersects (boxes[j]));
    }
    const auto mag = v.magPlotRectForTest(), ph = v.phasePlotRectForTest();
    CHECK (mag.getHeight() >= 80.0f);
    CHECK (ph.getHeight()  >= 30.0f);
    CHECK (mag.getBottom() < ph.getY());
    CHECK (ph.getBottom() <= (float) v.getHeight());
    for (const auto& b : boxes) CHECK ((float) b.getBottom() <= mag.getY());
}

TEST_CASE ("EQ curve: Store opens only when every curve has something trusted to keep")
{
    EqRig r;
    CHECK (r.v->storeEnabledForTest());
    r.v->setCoherenceForTest (0, 0, 1u << 20, 0.2f);   // noise everywhere: nothing to keep
    CHECK_FALSE (r.v->storeEnabledForTest());
    r.v->setCoherenceForTest (0, 600, 700, 0.85f);        // bright on the plot, but not what the headline judges by
    CHECK_FALSE (r.v->storeEnabledForTest());
    r.v->setCoherenceForTest (0, 600, 700, 0.95f);
    CHECK (r.v->storeEnabledForTest());
    CHECK (r.v->summary().text != "Measuring... keep playback running.");   // the verdict judges it too

    // Two curves: one solved and one not (a stereo measurement that solved nothing on R).
    EqRig two (LinearView::CurvesLR);
    CHECK (two.v->storeEnabledForTest());
    two.v->setCoherenceForTest (1, 0, 1u << 20, 0.0f);
    CHECK_FALSE (two.v->storeEnabledForTest());

    // Above the top the curve is judged to, a trusted bin doesn't count.
    EqRig high;
    high.v->setCoherenceForTest (0, 0, 1u << 20, 0.2f);
    high.v->setCoherenceForTest (0, 16300, 16385, 0.95f);   // 23.9 kHz and up at 48 kHz / 32k
    CHECK_FALSE (high.v->storeEnabledForTest());
}

TEST_CASE ("EQ curve: the readout trusts a bin as the line drawn there is, over its pixel column")
{
    EqRig r;
    const double f = 1000.0;
    const auto k = (size_t) std::lround (f * 32768 / scopetest::kSR);
    // A bright column with one weak bin at the cursor: the line is bright, so it reads.
    r.v->setCoherenceForTest (0, k - 20, k + 21, 0.9f);
    r.v->setCoherenceForTest (0, k, k + 1, 0.3f);
    CHECK (r.v->readoutForTest (f, f * 0.99, f * 1.01)[1] != "level --- dB");
    // A faint column with one strong bin: faint, so it doesn't.
    r.v->setCoherenceForTest (0, k - 20, k + 21, 0.2f);
    r.v->setCoherenceForTest (0, k, k + 1, 0.95f);
    CHECK (r.v->readoutForTest (f, f * 0.99, f * 1.01)[1] == "level --- dB");
    // The delay's slope reads the bins either side: one strong bin between weak ones isn't enough.
    CHECK (r.v->readoutForTest (f)[3] == "delay --- ms");
}

TEST_CASE ("EQ curve: a stored curve keeps its coherence; a project's one frozen curve comes in as the first slot, with or without it")
{
    EqRig r;
    r.v->clickStoreForTest();
    const auto c = r.p->references().slot (scope::refs::Tab::Eq, 0);
    REQUIRE (c.has_value());
    for (auto key : { "mag0", "phase0", "group0", "coh0" }) CHECK (c->get (key) != nullptr);
    CHECK ((int) c->settings["fftSize"] == 32768);

    // The shape 1.x and Scope's first EQ curve tab saved: one Frozen child, the
    // curve's coherence optional.
    auto frozenTree = [] (const scope::refs::Curve& from, bool coh)
    {
        juce::ValueTree v ("Linear"), fz ("Frozen"), cv ("Curve");
        v.setProperty ("curves", "One", nullptr);
        fz.setProperty ("fftSize", from.settings["fftSize"], nullptr);
        fz.setProperty ("sampleRate", from.settings["sampleRate"], nullptr);
        cv.setProperty ("mag",   scope::state::encodeFloats (*from.get ("mag0")),   nullptr);
        cv.setProperty ("phase", scope::state::encodeFloats (*from.get ("phase0")), nullptr);
        cv.setProperty ("group", scope::state::encodeFloats (*from.get ("group0")), nullptr);
        if (coh) cv.setProperty ("coh", scope::state::encodeFloats (*from.get ("coh0")), nullptr);
        fz.appendChild (cv, nullptr);
        v.appendChild (fz, nullptr);
        return v;
    };
    for (bool coh : { true, false })
    {
        CAPTURE (coh);
        EqRig back;
        back.p->references().allowLegacy (back.p->stateGeneration());   // as a version-1 state does
        back.v->loadState (frozenTree (*c, coh));
        REQUIRE (back.v->hasFrozen());
        const auto got = back.p->references().slot (scope::refs::Tab::Eq, 0);
        CHECK (got->name == "Frozen");
        CHECK ((got->get ("coh0") != nullptr) == coh);
        back.v->createComponentSnapshot (back.v->getLocalBounds());   // draws either way

        // Once: the editor reloading the same tree doesn't add it again.
        back.v->loadState (frozenTree (*c, coh));
        CHECK (back.p->references().count (scope::refs::Tab::Eq) == 1);
    }
    // Without a version-1 state behind it, a stray Frozen child is ignored.
    EqRig fresh;
    fresh.v->loadState (frozenTree (*c, true));
    CHECK_FALSE (fresh.v->hasFrozen());
}

namespace
{
// What Post carries, beside Pre's noise.
enum class Out
{
    Follows,   // Pre at half level: a plugin the curve maps
    Own,       // noise of its own: the output doesn't follow the input at any frequency
    Partial,   // Pre at half level under its own noise, coherence about 0.55: drawn bright, never judged
    Silent     // nothing: a muted plugin, or a gate shut on the noise
};

// Scope's window over a Post processor on the EQ curve tab, its curve fed
// straight into the engine, the view updated at each frame as the window's
// timer does.
struct FedEq
{
    std::unique_ptr<PostProcessor> p = std::make_unique<PostProcessor>();
    std::unique_ptr<PostUi> e;
    juce::Random rng { 11 };

    explicit FedEq (int curves = LinearView::CurvesOne)
    {
        p->setRateAndBufferSizeDetails (scopetest::kSR, 512);
        p->prepareToPlay (scopetest::kSR, 512);
        e = openPostUi (*p);
        e->selectTabForTest (PostUi::TabLinear);
        e->setLinearCurvesForTest (curves);
    }
    float noise() { return 0.25f * (rng.nextFloat() * 2.0f - 1.0f); }
    LinearView& eq() { return e->content().linearView(); }
    bool one() const { return e->linearCurvesForTest() == LinearView::CurvesOne; }

    float postOf (float x, Out out)
    {
        switch (out)
        {
            case Out::Follows: return 0.5f * x;
            case Out::Own:     return noise();
            case Out::Partial: return 0.5f * x + 0.452f * noise();
            case Out::Silent:  break;
        }
        return 0.0f;
    }

    // Feeds blocks until the curve has averaged `frames` frames.
    void feedTo (int frames, Out out)
    {
        std::vector<float> pre (512), post (512), preR (512), postR (512);
        for (int guard = 0, seen = framesNow(); seen < frames && guard < 100000; ++guard)
        {
            for (size_t i = 0; i < pre.size(); ++i)
            {
                pre[i] = noise(); preR[i] = noise();
                post[i] = postOf (pre[i], out); postR[i] = postOf (preR[i], out);
            }
            if (one()) p->injectMeasurementBlock (pre.data(), post.data(), (int) pre.size());
            else       p->injectStereoMeasurementBlock (pre.data(), preR.data(), post.data(), postR.data(), (int) pre.size());
            if (framesNow() != seen) { seen = framesNow(); e->updateLinearForTest(); }
        }
        for (int i = 0; i < 3; ++i) { e->updateLinearForTest(); e->tickForTest(); }
    }
    int framesNow() const
    {
        if (one())
        {
            PostProcessor::MeasResult r;
            p->getMeasurement (r);
            return r.frames;
        }
        PostProcessor::StereoMeasResult r;
        p->getStereoMeasurement (r, false);
        return r.frames;
    }
};

// A summary's later clauses as the headline's subline shows them.
juce::String sublineOf (const char* clauses)
{
    return juce::String (clauses).replace ("  -  ", scope::theme::separatorDot());
}
} // namespace

TEST_CASE ("EQ curve: one curve whose output doesn't follow its input says so once it settles, and why")
{
    FedEq r;
    r.feedTo (LinearView::kSettleFrames / 2, Out::Own);
    CHECK (r.e->summaryForTest().text == "Measuring... keep playback running.");   // still settling
    CHECK_FALSE (r.e->summaryForTest().warn);
    CHECK (r.eq().messageForTest().isEmpty());   // the curve, faint, and nothing over it

    r.feedTo (LinearView::kSettleFrames, Out::Own);
    const auto s = r.e->summaryForTest();
    CHECK (s.warn);
    CHECK (s.heroValue.isEmpty());   // no number to answer with
    const auto t = r.e->headlineText();
    CHECK (t.finding == Names::kCantMapCurve);
    CHECK (t.subline == sublineOf (Names::kCurveNotFollowed) + scope::theme::separatorDot() + help::next::kLowerDrive);
    CHECK (t.sublineWarn);
    CHECK (r.eq().messageForTest() == Names::kCurveNotFollowedHelp);   // what to do, over the plot
}

TEST_CASE ("EQ curve: one curve that follows its input still reads as a curve once it settles")
{
    FedEq r;
    r.feedTo (LinearView::kSettleFrames, Out::Follows);
    const auto s = r.e->summaryForTest();
    CHECK (s.text.startsWith ("Cuts up to 6.0 dB"));   // Post is Pre at half level
    CHECK (s.heroInText);   // the sentence gives it too: they change together
    CHECK_FALSE (s.warn);
    CHECK (s.heroLabel == "Biggest cut");
    CHECK (r.eq().messageForTest().isEmpty());
}

TEST_CASE ("EQ curve: a curve that stops following its input waits kSettleFrames from its last reading before saying so")
{
    FedEq r;
    r.feedTo (LinearView::kSettleFrames + 4, Out::Follows);
    REQUIRE (r.e->summaryForTest().text.startsWith ("Cuts up to"));
    // Nothing judged within a few frames of noise, but a reading only just
    // went: not yet the warning, however many frames came before.
    r.feedTo (LinearView::kSettleFrames + 14, Out::Own);
    CHECK (r.e->summaryForTest().text == "Measuring... keep playback running.");
    r.feedTo (LinearView::kSettleFrames * 3, Out::Own);
    CHECK (r.e->headlineText().finding == Names::kCantMapCurve);
}

TEST_CASE ("EQ curve: the warning leaves only once a curve has been judged for a few frames in a row")
{
    FedEq r;
    r.feedTo (LinearView::kSettleFrames * 3, Out::Own);
    REQUIRE (r.e->headlineText().finding == Names::kCantMapCurve);
    // The plugin follows again: frame by frame until the curve is judged
    // (Store opens), as a lone bin crossing the bar by chance would be.
    for (int guard = 0; ! r.eq().storeEnabledForTest() && guard < 40; ++guard)
        r.feedTo (r.framesNow() + 1, Out::Follows);
    REQUIRE (r.eq().storeEnabledForTest());
    CHECK (r.e->headlineText().finding == Names::kCantMapCurve);   // one judged frame doesn't end it
    r.feedTo (r.framesNow() + LinearView::kLeaveFrames, Out::Follows);
    CHECK (r.e->summaryForTest().text.startsWith ("Cuts up to"));
}

TEST_CASE ("EQ curve: a curve drawn bright but never judged keeps the plot and its cursor; the headline still warns")
{
    FedEq r;
    r.feedTo (LinearView::kSettleFrames * 3, Out::Partial);
    REQUIRE (r.e->headlineText().finding == Names::kCantMapCurve);
    CHECK (r.e->summaryForTest().warn);
    CHECK (r.eq().messageForTest().isEmpty());   // the well isn't taken: the cursor reads the bright stretches
}

TEST_CASE ("EQ curve: a silent output says it's silent, not that it doesn't follow")
{
    for (int curves : { (int) LinearView::CurvesOne, (int) LinearView::CurvesLR })
    {
        CAPTURE (curves);
        FedEq r (curves);
        r.feedTo (LinearView::kSettleFrames, Out::Silent);
        const auto s = r.e->summaryForTest();
        CHECK (s.text == Names::kEqOutputSilent);
        CHECK (s.warn);
        CHECK (r.eq().messageForTest().isEmpty());   // no advice on LEVEL for a muted plugin
    }
}

TEST_CASE ("EQ curve: two curves whose outputs don't follow their inputs say so as one curve does")
{
    FedEq r (LinearView::CurvesLR);
    REQUIRE_FALSE (r.p->isStereoMeasureBlocked());
    r.feedTo (LinearView::kSettleFrames / 2, Out::Own);
    CHECK (r.e->summaryForTest().text == "Measuring... keep playback running.");
    r.feedTo (LinearView::kSettleFrames, Out::Own);
    const auto s = r.e->summaryForTest();
    CHECK (s.text == juce::String (Names::kCantMapCurves) + "  -  " + Names::kCurveNotFollowed);
    CHECK (s.warn);
    CHECK (r.eq().messageForTest() == Names::kCurveNotFollowedHelp);
}

TEST_CASE ("EQ curve: the can't-map and silent headlines, and what to do over the plot, fit at the default and the smallest window")
{
    for (auto out : { Out::Own, Out::Silent })
    for (int curves : { (int) LinearView::CurvesOne, (int) LinearView::CurvesLR })
        for (auto [w, h] : { std::pair { 1280, 800 }, std::pair { tk::size::windowMinW, tk::size::windowMinH } })
        {
            CAPTURE (out == Out::Silent); CAPTURE (curves); CAPTURE (w);
            FedEq r (curves);
            r.e->setSize (w, h);
            r.feedTo (LinearView::kSettleFrames, out);
            const auto t = r.e->headlineText();
            const auto& L = r.e->layoutForTest();
            CAPTURE (t.finding); CAPTURE (t.subline);
            REQUIRE (r.e->summaryForTest().warn);
            CHECK (scope::theme::textWidth (scope::theme::font (tk::font::headline), t.finding) <= L.finding.getWidth());
            CHECK (scope::theme::textWidth (scope::theme::font (tk::font::subline), t.subline) <= L.subline.getWidth());

            // Over the plot, in the three lines drawWellMessage allows, unsquashed.
            const auto msg = r.eq().messageForTest();
            REQUIRE ((out == Out::Own) == msg.isNotEmpty());
            if (msg.isEmpty()) continue;
            const auto box  = r.eq().magPlotRectForTest().reduced (20.0f);
            const auto font = scope::theme::plotStyle().messageFont;
            juce::GlyphArrangement ga;
            ga.addJustifiedText (font, msg, box.getX(), box.getY() + font.getAscent(),
                                 box.getWidth(), juce::Justification::centred);
            CHECK (juce::roundToInt (ga.getBoundingBox (0, -1, true).getHeight() / font.getHeight()) <= 3);
            CHECK (3.0f * font.getHeight() <= box.getHeight());
        }
}

TEST_CASE ("EQ curve: beside a curve that can't be measured, a flat one isn't explained as the plugin not EQing")
{
    EqRig two (LinearView::CurvesLR);
    two.v->setFlatForTest (0.0f, 0.0f);
    two.v->setCoherenceForTest (1, 0, 1u << 20, 0.0f);   // R solved nothing
    const auto s = two.v->summary();
    CAPTURE (s.text);
    REQUIRE (s.text.contains ("can't be measured"));
    CHECK (s.text.contains ("flat"));
    CHECK (s.topic != help::Topic::eqFlat);

    EqRig one;
    one.v->setFlatForTest (0.0f, 0.0f);
    CHECK (one.v->summary().topic == help::Topic::eqFlat);
}

TEST_CASE ("EQ curve: the hero's label never contradicts its sign, whichever side was held")
{
    FedEq r;
    auto& v = r.e->content().linearView();
    v.fillForTest (scopetest::kSR, 32768);
    // The whole curve a little over 0, then a little under: inside the
    // boost/cut band, whichever side the hero held gives way to the sign.
    v.setFlatForTest (0.3f, 0.0f);
    auto s = v.summary();
    CAPTURE (s.text);
    CHECK (s.heroLabel == "Biggest boost");
    CHECK (s.heroValue == "+0.3");
    CHECK_FALSE (s.heroInText);   // "flat": the sentence gives no reading
    v.setFlatForTest (-0.3f, 0.0f);
    s = v.summary();
    CHECK (s.heroLabel == "Biggest cut");
    CHECK (s.heroValue == "-0.3");
}
