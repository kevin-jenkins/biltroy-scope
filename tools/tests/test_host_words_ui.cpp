// What a host that isn't Scope's own two plugins gives the tabs: its words for
// the sentences they show (PlotStyle::words), and a curve of the plugin it
// knows from elsewhere (LinearView::setKnownCurve).

#include "doctest.h"
#include "helpers.h"
#include "view_rig.h"
#include "post_ui.h"
#include "Post/PostProcessor.h"
#include "Theme/ScopePlotStyle.h"
#include "Views/DynamicsView.h"
#include "Views/EnvelopeView.h"
#include "Views/HammersteinView.h"
#include "Views/HarmonicsView.h"
#include "Views/ImdView.h"
#include "Views/LinearView.h"
#include "Views/NullView.h"
#include "Views/OscilloscopeView.h"
#include "Views/StereoView.h"
#include "Views/ThdSweepView.h"
#include "Views/TransferView.h"

#include <limits>
#include <memory>

namespace
{
using P = PostProcessor;
const juce::Colour kLive { 0xff10e020 }, kKnown { 0xffe010e0 };   // nothing else draws either hue

int differingPixels (const juce::Image& a, const juce::Image& b)
{
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt (x, y) != b.getPixelAt (x, y) ? 1 : 0;
    return n;
}

// One view, and every sentence it asked the host to put in its words.
template <typename V>
struct Hosted
{
    std::unique_ptr<P> p = std::make_unique<P>();   // too large for a stack
    std::unique_ptr<V> v;
    std::shared_ptr<juce::StringArray> asked = std::make_shared<juce::StringArray>();
    std::shared_ptr<juce::String> blanked = std::make_shared<juce::String>();   // the sentence with this part is a space

    explicit Hosted (bool ownWords = true)
    {
        p->setRateAndBufferSizeDetails (scopetest::kSR, scopetest::kBlk);
        p->prepareToPlay (scopetest::kSR, scopetest::kBlk);
        v = std::make_unique<V> (*p);
        auto s = scope::theme::plotStyle();
        s.post = kLive;
        s.reference = kKnown;
        if (ownWords) s.words = [said = asked, blank = blanked] (const juce::String& t) { said->add (t); if (blank->isNotEmpty() && t.contains (*blank)) return juce::String (" "); return t.replace ("Pre's", "The host's").replace ("Pre,", "The host,").replace ("Pre ", "The host "); };
        v->setPlotStyle (s);
        v->setSize (1100, 640);
    }
    juce::Image snap() { return v->createComponentSnapshot (v->getLocalBounds()); }
    // Whether the view asks for the sentence with this part, and draws the answer: another answer, another picture.
    bool drew (const juce::String& part)
    {
        asked->clear();
        const auto said = snap();
        bool askedFor = false;
        for (const auto& t : *asked) askedFor = askedFor || t.contains (part);
        *blanked = part;
        const bool differs = differingPixels (said, snap()) > 0;
        blanked->clear();
        return askedFor && differs;
    }
};

LinearView::KnownCurve known (float db) { return { "Last time", { 20.0f, 1000.0f, 19000.0f }, { db, db, db } }; }

bool names (const std::vector<scope::plot::LegendItem>& items, const juce::String& name)
{
    for (const auto& i : items) if (i.name == name) return true;
    return false;
}
} // namespace

TEST_CASE ("Words: what Measure does is said in the host's words on every measuring tab")
{
    Hosted<HarmonicsView> h;
    CHECK (h.v->wellMessageForTest().contains ("The host plays a pure tone"));
    CHECK (h.drew ("Pre plays a pure tone"));
    Hosted<ImdView> i;
    CHECK (i.v->wellMessageForTest().contains ("The host plays two tones"));
    Hosted<LinearView> l;
    CHECK (l.v->messageForTest().contains ("The host plays noise"));
    Hosted<EnvelopeView> e;
    CHECK (e.v->messageForTest().contains ("The host steps the level"));
    Hosted<ThdSweepView> d;
    CHECK (d.v->statusForTest().contains ("The host plays a sweep"));
    Hosted<TransferView> t;
    CHECK (t.drew ("Pre ramps a tone"));
    Hosted<HammersteinView> k;
    k.v->statusForTest();
    CHECK (k.asked->joinIntoString ("\n").contains ("the kernels are solved"));
    CHECK (k.drew (HammersteinView::kExplainer));
    Hosted<DynamicsView> y;
    y.v->setPreConnectedForTest (false);
    CHECK (y.drew (Names::kNoPreSignal));
}

TEST_CASE ("Words: Null and Waveform ask for theirs in an empty plot, and nothing to say isn't asked about")
{
    Hosted<NullView> n;
    CHECK (n.drew (n.v->summary().text));
    Hosted<OscilloscopeView> o;
    CHECK (o.drew (Names::kOscIdle));
    auto s = scope::theme::plotStyle();
    s.words = [] (const juce::String&) { return juce::String ("never"); };
    CHECK (scope::plot::inWords (s, {}).isEmpty());
}

TEST_CASE ("Words: Stereo's, Waveform's curve's and Null's note beside Solo are drawn in the host's")
{
    Hosted<StereoView> s;
    s.v->setStereoSourceForTest (false);
    CHECK (s.drew ("needs a stereo track"));
    Hosted<OscilloscopeView> o;
    o.v->displayButtonForTest (1).setToggleState (true, juce::sendNotificationSync);
    CHECK (o.drew (Names::kOscIdle));
    Hosted<NullView> n;
    n.p->setTestPreActive (true);
    scope::NullEngine::Result r;
    r.frames = 50;
    r.signalPresent = true;
    r.nullDepthDb = -12.0;
    r.depth = scope::NullEngine::depthOf (r.nullDepthDb, 0.0, r.frames);
    n.v->setResultForTest (r);
    REQUIRE (n.v->listenNote().isNotEmpty());
    CHECK (n.drew (n.v->listenNote()));
}

TEST_CASE ("Words: Dynamics' note that its readings restarted is drawn in the host's")
{
    Hosted<DynamicsView> d;
    auto& stats = d.v->grStatsForTest();
    double now = juce::Time::getMillisecondCounterHiRes();
    const auto play = [&] (float cutDb, int seconds)
    {
        scope::GrStats::Tick t;
        t.samples = (int) scopetest::kSR / scope::GrStats::kLaneRateHz;
        t.sampleRate = scopetest::kSR;
        t.preValid = t.audible = true;
        t.meanDb = t.deepestDb = cutDb;
        t.preDb = -12.0f;
        t.postDb = -12.0f + cutDb;
        for (int i = 0; i < seconds * scope::GrStats::kLaneRateHz; ++i) stats.add (t, now += 1000.0 / scope::GrStats::kLaneRateHz);
    };
    play (-2.0f, 3);
    play (-10.0f, 10);
    REQUIRE (stats.restartNoteEnd() > now - 10000.0);
    CHECK (d.drew ("Readings restarted"));
}

TEST_CASE ("Words: a result the tabs can't read says so in the host's")
{
    Hosted<HarmonicsView> h;
    PostProcessor::HarmResult r;
    r.frames = 1;
    h.v->setToneActive (true);
    h.v->setResultForTest (r);
    h.v->wellMessageForTest();
    CHECK (h.asked->joinIntoString ("\n").contains ("coming through your plugin clearly"));
    Hosted<ImdView> i;
    PostProcessor::ImdResult t;
    t.frames = 1;
    i.v->setToneActive (true);
    i.v->setResultForTest (t);
    i.v->wellMessageForTest();
    CHECK (i.asked->joinIntoString ("\n").contains ("coming through your plugin clearly"));
    Hosted<LinearView> l;
    l.v->curveButtonForTest (1).setToggleState (true, juce::sendNotificationSync);   // L / R
    CHECK (l.v->messageForTest().contains ("The host plays separate noise"));
    l.v->curveButtonForTest (3).setToggleState (true, juce::sendNotificationSync);   // by level
    CHECK (l.v->messageForTest().contains ("The host plays a sweep at each drive level"));
    l.v->setMeasureForTest (true);
    CHECK (l.v->statusForTest().contains ("Waiting for The host to play"));
}

TEST_CASE ("Words: the scan's prompt is the host's, and asks for it once shown")
{
    Hosted<HarmonicsView> h;
    h.v->scanButtonForTest().setToggleState (true, juce::sendNotificationSync);
    CHECK (h.v->wellMessageForTest().contains ("The host plays the tone in steps"));
    CHECK (h.drew ("Pre plays the tone in steps"));
}

TEST_CASE ("Words: tooltips are the host's, and change with the style")
{
    Hosted<LinearView> l;
    CHECK (l.v->curveButtonForTest (3).getTooltip().contains ("The host plays a sweep at each level"));
    Hosted<OscilloscopeView> o;
    CHECK (o.v->levelButtonForTest (0).getTooltip().contains ("The host's loudness"));
    Hosted<NullView> n;
    CHECK (n.v->soloButtonForTest().getTooltip().contains ("Post minus The host"));
    Hosted<HarmonicsView> h;
    CHECK (h.asked->joinIntoString ("\n").contains ("finds where aliasing starts"));
    n.v->setPlotStyle (scope::theme::plotStyle());
    CHECK (n.v->soloButtonForTest().getTooltip() == juce::String (scope::SoloButton::kTooltip));
}

TEST_CASE ("Words: a style with none shows the tabs' own")
{
    Hosted<HarmonicsView> h (false);
    CHECK (h.v->wellMessageForTest() == juce::String (Names::kStartTone) + " - Pre plays a pure tone through your plugin");
    Hosted<LinearView> l (false);
    CHECK (l.v->curveButtonForTest (3).getTooltip().contains ("Pre plays a sweep at each level"));
    Hosted<OscilloscopeView> o (false);
    CHECK (o.v->levelButtonForTest (1).getTooltip() == "Post drawn at the level it plays");
}

TEST_CASE ("Known curve: drawn and named before anything is measured, and behind the live one after")
{
    Hosted<LinearView> h;
    const auto bare = h.snap();
    CHECK (scopetest::countHue (bare, kKnown) == 0);
    h.v->setKnownCurve (known (-12.0f));
    CHECK (scopetest::countHue (h.snap(), kKnown) > 100);
    CHECK (names (h.v->legendForTest(), "Last time"));

    h.v->fillForTest (scopetest::kSR, 4096);
    h.v->setFlatForTest (0.0f, 0.0f);
    const auto both = h.snap();
    CHECK (scopetest::countHue (both, kKnown) > 100);
    CHECK (scopetest::countHue (both, kLive) > 100);

    h.v->setFlatForTest (-12.0f, 0.0f);   // on top of it: the live one covers it
    CHECK (scopetest::countHue (h.snap(), kKnown) < scopetest::countHue (both, kKnown) / 2);
    h.v->setKnownCurve ({});
    CHECK_FALSE (names (h.v->legendForTest(), "Last time"));
    CHECK (scopetest::countHue (h.snap(), kKnown) == 0);
}

TEST_CASE ("Known curve: one curve only, never saved as a stored one, and a broken one isn't taken")
{
    Hosted<LinearView> h;
    h.v->setKnownCurve (known (-12.0f));
    CHECK (h.p->references().count (scope::refs::Tab::Eq) == 0);
    h.v->curveButtonForTest (1).setToggleState (true, juce::sendNotificationSync);   // L / R
    CHECK_FALSE (names (h.v->legendForTest(), "Last time"));
    CHECK (scopetest::countHue (h.snap(), kKnown) == 0);
    h.v->curveButtonForTest (0).setToggleState (true, juce::sendNotificationSync);
    CHECK (names (h.v->legendForTest(), "Last time"));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<std::vector<float>> broken { { 20.0f, 1000.0f }, { 20.0f, 1000.0f, 500.0f }, { 20.0f, 20.0f, 500.0f }, { 20.0f, nan, 500.0f }, { 0.0f, 20.0f, 500.0f }, {} };
    for (const auto& hz : broken)
    {
        h.v->setKnownCurve (LinearView::KnownCurve { "Last time", hz, { 1.0f, 1.0f, 1.0f } });
        CHECK_FALSE (names (h.v->legendForTest(), "Last time"));
    }
    h.v->setKnownCurve (LinearView::KnownCurve { "Last time", { 20.0f, 500.0f, 1000.0f }, { 1.0f, nan, 1.0f } });
    CHECK_FALSE (names (h.v->legendForTest(), "Last time"));
    h.v->setKnownCurve (LinearView::KnownCurve { "Last time", { 5.0f, 10.0f, 1000.0f }, { 1.0f, 1.0f, 1.0f } });   // one point in the plot
    CHECK_FALSE (names (h.v->legendForTest(), "Last time"));
}

TEST_CASE ("Known curve: at a low sample rate it ends where the plot's own curves do, drawn and exported")
{
    Hosted<LinearView> h;
    h.v->fillForTest (32000.0, 4096);
    h.v->setFlatForTest (0.0f, 0.0f);
    const auto well = h.v->magPlotRectForTest();
    const auto past = [&]   // the known curve's pixels right of 15 kHz
    {
        const int x = juce::roundToInt (well.getX() + well.getWidth() * (float) h.v->freqAxisForTest().toUnit (15000.0));
        return scopetest::countHue (h.snap().getClippedImage ({ x, juce::roundToInt (well.getY()), juce::roundToInt (well.getRight()) - x, juce::roundToInt (well.getHeight()) }), kKnown);
    };
    h.v->setKnownCurve (LinearView::KnownCurve { "Last time", { 20.0f, 14000.0f, 15000.0f, 19000.0f }, { -12.0f, -12.0f, -12.0f, -12.0f } });
    CHECK (past() == 0);
    CHECK (h.v->exportTable().x.back() < 15000.0);
    h.v->fillForTest (scopetest::kSR, 4096);
    CHECK (past() > 10);
}

TEST_CASE ("Known curve: its dashes are its own beside four stored curves")
{
    static_assert (scope::plot::kKnownDash >= scope::refs::Store::kMaxSlots && scope::plot::kKnownDash < scope::plot::kNumDashes);
    Hosted<LinearView> h;
    h.v->setKnownCurve (known (-12.0f));
    const auto legend = h.v->legendForTest();
    REQUIRE (legend.size() == 1);
    CHECK (legend[0].dash == scope::plot::kKnownDash);
}

TEST_CASE ("Known curve: an export has it under its name, at its own frequencies")
{
    Hosted<LinearView> h;
    h.v->setKnownCurve (LinearView::KnownCurve { "Last time", { 5.0f, 20.0f, 1000.0f, 19000.0f, 23000.0f }, { 0.0f, -12.0f, -12.0f, -12.0f, 0.0f } });   // trimmed as it's drawn
    const auto t = h.v->exportTable();
    REQUIRE (t.columns.size() == 1);
    CHECK (t.columns[0].name == "Last time level (dB)");
    REQUIRE (t.x.size() == 3);
    CHECK (t.x[1] == doctest::Approx (1000.0));
    CHECK (t.columns[0].values[1] == doctest::Approx (-12.0));
}

TEST_CASE ("Words: the harmonics export calls the bare tone by its name once the output has one")
{
    Hosted<HarmonicsView> h (false);
    const auto sides = [&h] { const auto t = h.v->exportTable(); return t.settings[2].first + ", " + t.settings[3].first; };
    CHECK (sides() == "THD Pre / Post (%), Aliasing Pre / Post (re tone)");
    auto s = scope::theme::plotStyle();
    s.preName = "Input";
    h.v->setPlotStyle (s);
    CHECK (sides() == "THD Test tone alone / Post (%), Aliasing Test tone alone / Post (re tone)");
    s.postName = "A";
    h.v->setPlotStyle (s);
    CHECK (sides() == "THD Test tone alone / A (%), Aliasing Test tone alone / A (re tone)");
    s.preName = {};
    h.v->setPlotStyle (s);
    CHECK (sides() == "THD Pre / A (%), Aliasing Pre / A (re tone)");   // as its panel's row
}
