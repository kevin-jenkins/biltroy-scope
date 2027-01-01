// Two plugins in one plot: setBehind draws another plugin's curve behind this
// one's, in its own colour, on a scale that holds both, named in the legend
// and the cursor's box. And what a style's own names and dashes do.
// Every view: nothing of the other one shows until it's set, or once it's
// cleared, and this one's picture is then the same as it was.

#include "doctest.h"
#include "helpers.h"
#include "view_rig.h"
#include "post_ui.h"
#include "Post/PostProcessor.h"
#include "Theme/ScopePlotStyle.h"
#include "Views/DynamicsView.h"
#include "Views/EnvelopeView.h"
#include "Views/HarmonicsView.h"
#include "Views/ImdView.h"
#include "Views/LinearView.h"
#include "Views/NullView.h"
#include "Views/OscilloscopeView.h"
#include "Views/SpectrumView.h"
#include "Views/StereoView.h"
#include "Views/ThdSweepView.h"
#include "Views/TransferView.h"

#include <cmath>
#include <memory>
#include <vector>

namespace
{
using P = PostProcessor;
const juce::Colour kOurs { 0xff10e020 }, kTheirs { 0xffe010e0 };   // nothing else draws either hue

scope::plot::PlotStyle styleOf (juce::Colour post, const juce::String& name, bool dashed)
{
    auto s = scope::theme::plotStyle();
    s.post = post;
    s.postName = name;
    s.preName = "Song";
    s.postDashed = dashed;
    return s;
}

std::unique_ptr<P> prepared()   // too large for a stack
{
    auto p = std::make_unique<P>();
    p->setRateAndBufferSizeDetails (scopetest::kSR, scopetest::kBlk);
    p->prepareToPlay (scopetest::kSR, scopetest::kBlk);
    return p;
}

// A plugin's processor and one view of it.
template <typename V>
struct One
{
    std::unique_ptr<P> p = prepared();
    std::unique_ptr<V> v = std::make_unique<V> (*p);
    explicit One (const scope::plot::PlotStyle& s)
    {
        v->setPlotStyle (s);
        v->setSize (1100, 640);
    }
};

// "Alpha" in front, "Beta" (dashed) behind it once join() is called.
template <typename V>
struct Two
{
    One<V> a { styleOf (kOurs, "Alpha", false) }, b { styleOf (kTheirs, "Beta", true) };
    void join()  { a.v->setBehind (b.v.get()); }
    void part()  { a.v->setBehind (nullptr); }
    juce::Image snap() { return a.v->createComponentSnapshot (a.v->getLocalBounds()); }
};

bool same (const juce::Image& x, const juce::Image& y)
{
    for (int j = 0; j < x.getHeight(); ++j)
        for (int i = 0; i < x.getWidth(); ++i)
            if (x.getPixelAt (i, j) != y.getPixelAt (i, j)) return false;
    return true;
}

// The other's curve shows only while it is set, and ours still shows with it.
template <typename V>
void showsBehindOnlyWhenSet (Two<V>& t, int atLeast = 150)
{
    const auto alone = t.snap();
    CHECK (scopetest::countHue (alone, kTheirs) == 0);
    const int ours = scopetest::countHue (alone, kOurs);
    CHECK (ours > 0);
    t.join();
    const auto both = t.snap();
    CHECK (scopetest::countHue (both, kTheirs) > atLeast);
    CHECK (scopetest::countHue (both, kOurs) > ours / 4);
    t.part();
    CHECK (same (t.snap(), alone));
}

bool names (const std::vector<scope::plot::LegendItem>& items, const juce::String& name)
{
    for (const auto& i : items) if (i.name == name) return true;
    return false;
}

scope::NullEngine::Result nullResult (float db)
{
    scope::NullEngine::Result r;
    r.frames = 40; r.signalPresent = true; r.sampleRate = scopetest::kSR;
    r.nullDepthDb = db;
    r.relativeDb.assign ((size_t) scope::NullEngine::kNumBins, db);
    return r;
}

P::HarmResult harmonics (double h2)
{
    P::HarmResult r;
    r.frames = r.preFrames = 20;
    r.toneHz = 1000.0;
    for (auto* s : { &r.pre, &r.post })
    {
        for (bool& b : s->inBand) b = true;
        s->amp[0] = 0.25;
        s->floorDb = -130.0;
    }
    r.post.amp[1] = h2;
    return r;
}

P::TransferResult compressor (float ratio)
{
    using E = scope::TransferEngine;
    P::TransferResult t {};
    for (int b = 0; b < E::kBins; ++b)
    {
        const float in = (float) (E::kMinDb + b * E::kBinW);
        if (in < -60.0f || in > 0.0f) continue;
        t.outDb[E::AllWindows][(size_t) b] = in <= -20.0f ? in : -20.0f + (in + 20.0f) / ratio;
        t.valid[E::AllWindows][(size_t) b] = true;
    }
    return t;
}

P::EnvResult cut (float db)
{
    P::EnvResult e;
    e.sampleRate = scopetest::kSR;
    for (size_t b = 0; b < e.grDb.size(); ++b)
    {
        e.grDb[b] = b < e.grDb.size() / 2 ? db : 0.5f;
        e.valid[b] = true;
    }
    return e;
}

scope::SweepDistortion sweep (float pct)
{
    scope::SweepDistortion d;
    d.valid = true;
    d.status = scope::SweepStatus::Read;
    d.sampleRate = scopetest::kSR;
    constexpr int n = 100;
    for (auto& v : d.harmonicPct) v.assign (n, 0.0f);
    for (auto& v : d.harmonicOk)  v.assign (n, 0);
    for (auto& v : d.harmonicFl)  v.assign (n, 0);
    for (int i = 0; i < n; ++i)
    {
        d.freqHz.push_back (20.0 * std::pow (600.0, (double) i / (n - 1)));
        d.thdPct.push_back (pct);
        d.thdOk.push_back (1);
        d.thdFl.push_back (0);
        d.thdFloorPct.push_back (0.002f);
        d.thdTop.push_back ((uint8_t) scope::sweepdist::kMaxHarmonic);
    }
    return d;
}

// `bent`: with a third harmonic, as a plugin that adds some leaves it. The
// tab matches loudness, so a level of its own wouldn't tell two apart.
std::vector<float> wave (float amp, int cycles = 4, bool bent = false)
{
    std::vector<float> v (4800);
    for (size_t i = 0; i < v.size(); ++i)
        v[i] = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * cycles * (double) i / (double) v.size());
    if (bent)
    {
        const auto third = wave (0.5f * amp, 3 * cycles);
        for (size_t i = 0; i < v.size(); ++i) v[i] += third[i];
    }
    return v;
}
} // namespace

TEST_CASE ("Behind: Spectrum draws the other plugin's average, or its live curve with averages off")
{
    Two<SpectrumView> t;
    t.a.v->fillLevelsForTest (0.1f, 0.1f);
    t.b.v->fillLevelsForTest (0.1f, 0.01f);   // 20 dB lower: clear of ours
    for (const bool average : { true, false })
    {
        CAPTURE (average);
        t.a.v->showAverageForTest (average);
        showsBehindOnlyWhenSet (t);
    }
    t.join();
    t.a.v->setCursorForTest (t.a.v->plotRectForTest().getCentreX());
    const auto without = scopetest::countHue (t.snap(), kTheirs);
    t.a.v->setCursorForTest (-1.0f);
    CHECK (without > scopetest::countHue (t.snap(), kTheirs));   // its row in the cursor's box
}

TEST_CASE ("Behind: Dynamics draws the other plugin's level and its gain, on a scale that holds both")
{
    Two<DynamicsView> t;
    t.a.v->fillForTest();
    t.b.v->fillForTest();
    showsBehindOnlyWhenSet (t);
    t.join();
    const auto upperRow = t.snap().getClippedImage ({ 0, 0, t.a.v->optionsForTest().pillArea().getX(), 16 });
    CHECK (scopetest::countHue (upperRow, kTheirs) > 5);   // its key, clear of the options' pill

    CHECK (t.a.v->grFloorForTest() == -6.0f);
    t.b.v->setReadingsForTest (-9.0f, -9.5f, -12.0f, -21.0f);   // it cuts deeper
    CHECK (t.a.v->grFloorForTest() == -12.0f);

    const auto upper = [&t] { return t.snap().getClippedImage ({ 0, 20, 1100, 150 }); };
    const auto together = upper();
    t.b.v->optionsForTest().select (0, 0);   // 6 s across, beside our 12
    CHECK_FALSE (same (upper(), together));
    CHECK (scopetest::countHue (t.snap().getClippedImage ({ 0, 0, 1100, 170 }), kTheirs) == 0);   // nor is it in the key
}

TEST_CASE ("Behind: Waveform draws what the other plugin made of our moment, live, and keeps it while frozen")
{
    double now = 1000.0;
    const auto pa = prepared(), pb = prepared();
    OscilloscopeView a (*pa, [&now] { return now; }), b (*pb, [&now] { return now; });
    a.setPlotStyle (styleOf (kOurs, "Alpha", false));
    b.setPlotStyle (styleOf (kTheirs, "Beta", true));
    for (auto* v : { &a, &b })
    {
        v->setSize (1100, 640);
        v->setVisible (true);
        v->setLagSamples (0, true);
    }
    // Two bursts; Beta bends the wave and turns the louder one down, so it would show the other.
    const int n = (int) (scopetest::kSR * 3.0);
    std::vector<float> song ((size_t) n), bent ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / scopetest::kSR;
        const double level = t > 2.2 && t < 2.3 ? 0.6 : t > 2.6 && t < 2.7 ? 0.5 : 0.05;
        song[(size_t) i] = (float) (level * std::sin (2.0 * juce::MathConstants<double>::pi * 200.3 * t));
        bent[(size_t) i] = (float) ((level > 0.55 ? 0.3 : 1.0) * level * (0.6 * std::sin (2.0 * juce::MathConstants<double>::pi * 200.3 * t)
                                                                          + 0.4 * std::sin (6.0 * juce::MathConstants<double>::pi * 200.3 * t)));
    }
    auto feed = [&] (OscilloscopeView& v, const std::vector<float>& post, int from, int to)
    {
        for (int at = from; at < to; at += 512)
        {
            const int k = std::min (512, to - at);
            CaptureChunk c;
            c.pre .setSize (1, k);
            c.post.setSize (1, k);
            c.pre .copyFrom (0, 0, song.data() + at, k);
            c.post.copyFrom (0, 0, post.data() + at, k);
            c.n = k;
            c.elapsed = (uint64_t) k;
            v.consumeCapture (c);
        }
    };
    a.setBehind (&b);
    auto theirs = [&a] { return scopetest::countHue (a.createComponentSnapshot (a.getLocalBounds()), kTheirs); };
    feed (a, song, 0, n);
    a.update();
    CHECK (theirs() == 0);   // Beta hasn't heard it
    feed (b, bent, 0, n);
    a.update();   // no new moment: still looked for
    CHECK (theirs() > 150);
    b.update();
    now += 300.0;
    a.update();
    CHECK (a.shownForTest (false) != b.shownForTest (false));   // each has its own loudest moment
    CHECK (theirs() > 150);
    a.freezeButtonForTest().onClick();
    REQUIRE (a.isFrozen());
    std::fill (song.begin(), song.end(), 0.01f);
    feed (b, song, 0, n);   // gone from Beta's memory
    now += 300.0;
    b.update();
    a.update();
    CHECK (theirs() > 150);
}

TEST_CASE ("Behind: Waveform draws nothing of a plugin that hasn't heard our moment")
{
    Two<OscilloscopeView> t;
    t.a.v->setSnapshotForTest (wave (0.5f), wave (0.5f));
    t.b.v->setSnapshotForTest (wave (0.5f), wave (0.25f, 4, true));
    showsBehindOnlyWhenSet (t);
    t.b.v->setSnapshotForTest (wave (0.5f, 6), wave (0.25f, 6, true));   // another moment
    t.join();
    CHECK (scopetest::countHue (t.snap(), kTheirs) == 0);
}

TEST_CASE ("Behind: Stereo draws the other plugin in both lanes")
{
    Two<StereoView> t;
    t.a.v->fillForTest();
    t.b.v->fillForTest();
    const auto alone = t.snap();
    CHECK (scopetest::countHue (alone, kTheirs) == 0);
    t.join();
    const auto both = t.snap();
    // The same readings in both: ours is drawn over it, and its dashes show through at the edges.
    for (int lane = 0; lane < 2; ++lane)
    {
        CAPTURE (lane);
        t.a.v->setStereoSourceForTest (true);
        t.b.v->setStereoSourceForTest (true);
        const auto area = t.a.v->laneAreaForTest (lane).toNearestInt();
        int changed = 0;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                changed += both.getPixelAt (x, y) != alone.getPixelAt (x, y) ? 1 : 0;
        CHECK (changed > 100);
    }
    t.b.v->setStereoSourceForTest (false);   // a mono one has no width to draw
    CHECK_FALSE (same (t.snap(), both));
    t.part();
    CHECK (same (t.snap(), alone));
}

TEST_CASE ("Behind: Null draws the other plugin's difference, and names whose is whose")
{
    Two<NullView> t;
    t.a.v->setResultForTest (nullResult (-30.0f));
    t.b.v->setResultForTest (nullResult (-50.0f));
    showsBehindOnlyWhenSet (t);
    t.join();
    t.b.v->setResultForTest ({});   // nothing read yet: its name only
    CHECK (scopetest::countHue (t.snap(), kTheirs) < 150);
}

TEST_CASE ("Null: a null of two plugins has its own title, and no Solo")
{
    One<NullView> n (styleOf (kOurs, "Beta", false));
    n.v->setResultForTest (nullResult (-3.0f));
    REQUIRE (n.v->listenNote().isNotEmpty());
    auto snap = [&] { return n.v->createComponentSnapshot (n.v->getLocalBounds()); };
    const auto before = snap();
    n.v->setListenForTest (true);
    n.v->setComparison ("How Alpha and Beta differ");
    CHECK_FALSE (n.v->listenRequested());
    CHECK_FALSE (n.v->soloButtonForTest().isVisible());
    const auto after = snap();
    const auto note = n.v->noteAreaForTest();
    bool noteBlank = true;
    for (int x = note.getX(); x < note.getRight(); ++x)
        for (int y = note.getY(); y < note.getBottom(); ++y)
            noteBlank = noteBlank && after.getPixelAt (x, y) == after.getPixelAt (2, 2);
    CHECK (noteBlank);
    CHECK_FALSE (same (before, after));
}

TEST_CASE ("Behind: Harmonics draws the other plugin's bars beside this one's, apart from them")
{
    Two<HarmonicsView> t;
    t.a.v->setToneActive (true);
    t.b.v->setToneActive (true);
    t.a.v->setResultForTest (harmonics (0.002));
    t.b.v->setResultForTest (harmonics (0.01));
    showsBehindOnlyWhenSet (t);
    t.join();
    auto quieter = harmonics (0.01);
    quieter.post.floorDb = -150.0;   // its floor stays in view
    const auto axis = t.snap();
    t.b.v->setResultForTest (quieter);
    CHECK_FALSE (same (t.snap(), axis));
    CHECK (names (t.a.v->legendForTest(), "Alpha"));
    CHECK (names (t.a.v->legendForTest(), "Beta"));
    const auto rows = t.a.v->readoutForTest (1).joinIntoString ("\n");
    CHECK (rows.contains ("Alpha  "));
    CHECK (rows.contains ("Beta  "));
}

TEST_CASE ("Behind: the twin tone draws the other plugin's spectrum")
{
    Two<ImdView> t;
    for (auto* v : { t.a.v.get(), t.b.v.get() })
    {
        P::ImdResult r;
        r.sampleRate = scopetest::kSR;
        r.fftSize = 32768;
        r.frames = r.preFrames = 8;
        r.specPreDb.assign ((size_t) r.fftSize / 2 + 1, -120.0f);
        r.specPostDb.assign ((size_t) r.fftSize / 2 + 1, v == t.a.v.get() ? -60.0f : -90.0f);
        r.post.valid = true;
        v->setShape (scope::ToneSmpte);
        v->setToneActive (true);
        v->setResultForTest (r);
    }
    showsBehindOnlyWhenSet (t);
}

TEST_CASE ("Behind: EQ curve draws the other plugin's one curve, and not beside L / R")
{
    Two<LinearView> t;
    t.a.v->fillForTest (scopetest::kSR, 4096);
    t.b.v->fillForTest (scopetest::kSR, 4096);
    t.a.v->setFlatForTest (0.0f, 0.0f);
    t.b.v->setFlatForTest (-12.0f, 60.0f);
    showsBehindOnlyWhenSet (t);
    t.join();
    CHECK (names (t.a.v->legendForTest(), "Beta"));
    CHECK (t.a.v->readoutForTest (1000.0).joinIntoString ("\n").contains ("Beta  -12.0 dB"));
    t.a.v->fillForTest (scopetest::kSR, 4096, LinearView::CurvesLR);
    CHECK_FALSE (names (t.a.v->legendForTest(), "Beta"));
    const auto two = t.snap();
    t.part();
    CHECK (same (t.snap(), two));
}

TEST_CASE ("Behind: Compression draws the other plugin on both plots, on a gain scale that holds it")
{
    Two<TransferView> t;
    t.a.v->setTransferForTest (compressor (1.2f));
    t.b.v->setTransferForTest (compressor (10.0f));   // -18 dB at the top
    showsBehindOnlyWhenSet (t);
    CHECK (t.a.v->gainAxisForTest().lo > -18.0f);
    t.join();
    CHECK (t.a.v->gainAxisForTest().lo <= -18.0f);
    CHECK (names (t.a.v->legendForTest(), "Alpha"));
    CHECK (names (t.a.v->legendForTest(), "Beta"));
}

TEST_CASE ("Compression: a ramp read both ways names the plugin, when the style does")
{
    using E = scope::TransferEngine;
    auto both = compressor (2.0f);
    for (auto c : { E::Rising, E::Falling }) { both.outDb[c] = both.outDb[E::AllWindows]; both.valid[c] = both.valid[E::AllWindows]; }
    One<TransferView> named (styleOf (kOurs, "Alpha", false)), plain (scope::theme::plotStyle());
    named.v->setTransferForTest (both);
    plain.v->setTransferForTest (both);
    CHECK (names (named.v->legendForTest(), "Alpha, level rising"));
    CHECK (names (named.v->legendForTest(), "Alpha, level falling"));
    CHECK (names (plain.v->legendForTest(), "Level rising"));

    One<TransferView> other (styleOf (kTheirs, "Beta", true));   // both its ways, too
    other.v->setTransferForTest (both);
    named.v->setBehind (other.v.get());
    CHECK (names (named.v->legendForTest(), "Beta, level rising"));
    CHECK (names (named.v->legendForTest(), "Beta, level falling"));
    other.v->setPlotStyle (scope::theme::plotStyle());   // given no name
    CHECK (names (named.v->legendForTest(), "Other plugin, level rising"));
}

TEST_CASE ("Follow: another window's options are taken on, and what is measured goes on")
{
    const auto pa = prepared(), pb = prepared();
    auto a = openPostUi (*pa), b = openPostUi (*pb);
    auto &ours = a->content(), &theirs = b->content();
    ours.switchTab (PostTabIds::TabHarmonics);
    ours.setMeasureActive (true);
    REQUIRE (ours.measureActive());
    ours.harmonicsView().setResultForTest (harmonics (0.01));
    const auto reading = [&ours] { const auto t = ours.harmonicsView().exportTable(); return t.columns.empty() ? 0.0 : t.columns.back().values[1]; };
    const double before = reading();

    theirs.switchTab (PostTabIds::TabHarmonics);
    theirs.dynamicsView().optionsForTest().select (0, 0);
    ours.follow (theirs.options());
    CHECK (ours.dynamicsView().optionsForTest().selected (0) == 0);
    CHECK (ours.measureActive());
    CHECK (reading() == before);

    theirs.setToneFreq (440.0);
    theirs.setDistortionMode (scope::DistortionMode::Kernels);
    ours.follow (theirs.options());
    CHECK (ours.toneFreq() == theirs.toneFreq());
    CHECK (ours.options().isEquivalentTo (theirs.options()));
    CHECK (ours.measureActive());
}

TEST_CASE ("Follow: on the same tab, it isn't opened again, which would take another reading")
{
    const auto pa = prepared(), pb = prepared();
    auto a = openPostUi (*pa), b = openPostUi (*pb);
    auto &ours = a->content(), &theirs = b->content();
    ours.switchTab (PostTabIds::TabStereo);
    theirs.switchTab (PostTabIds::TabStereo);
    auto& stereo = ours.stereoView();
    stereo.setSize (1100, 640);
    stereo.fillForTest();
    const auto picture = [&stereo] { return stereo.createComponentSnapshot (stereo.getLocalBounds()); };
    const auto shown = picture();
    ours.follow (theirs.options());
    CHECK (same (picture(), shown));
}

TEST_CASE ("Follow: each plugin keeps its own aliasing readings, and only the scan's switch is taken on")
{
    const auto pa = prepared(), pb = prepared();
    auto a = openPostUi (*pa), b = openPostUi (*pb);
    auto &ours = a->content(), &theirs = b->content();
    const auto scanned = [] (const char* steps)
    {
        juce::ValueTree v ("Harmonics");
        v.setProperty ("aliasScanSteps", steps, nullptr);
        return v;
    };
    const auto steps = [] (PostTabs& t) { return t.options().getChildWithName ("Harmonics")["aliasScanSteps"].toString(); };
    ours.harmonicsView().loadState (scanned ("800,801,1,-70,-300"));
    const auto before = steps (ours);
    REQUIRE (before.isNotEmpty());

    theirs.harmonicsView().setScanMode (true);   // it has scanned nothing
    ours.follow (theirs.options());
    CHECK (ours.harmonicsView().scanMode());
    CHECK (steps (ours) == before);

    theirs.harmonicsView().loadState (scanned ("1000,1000,1,-50,-300"));
    REQUIRE (steps (theirs) != before);
    ours.follow (theirs.options());
    CHECK_FALSE (ours.harmonicsView().scanMode());
    CHECK (steps (ours) == before);
}

TEST_CASE ("Follow: a tone doesn't become a twin tone on a tab that has none")
{
    const auto pa = prepared(), pb = prepared();
    auto a = openPostUi (*pa), b = openPostUi (*pb);
    auto &ours = a->content(), &theirs = b->content();
    ours.onTabChanged = nullptr;   // Scope's own frame stops it too; a program with its own has the tabs alone
    for (auto* t : { &ours, &theirs }) t->switchTab (PostTabIds::TabSpectrum);
    ours.setToneActive (true);
    REQUIRE (pa->lastCommandForTest().testToneActive != 0);
    theirs.setHarmonicsShape (scope::ToneSmpte);
    ours.follow (theirs.options());
    CHECK (ours.harmonicsShape() == scope::ToneSmpte);
    CHECK (pa->lastCommandForTest().testToneActive == 0);
}

TEST_CASE ("Behind: a plugin that goes takes its curves with it")
{
    const auto pa = prepared();
    auto pb = prepared();
    auto a = openPostUi (*pa), b = openPostUi (*pb);
    a->content().setBehind (&b->content());
    a->content().nullView().setResultForTest (nullResult (-30.0f));
    b->content().nullView().setResultForTest (nullResult (-50.0f));
    auto& view = a->content().nullView();
    view.setSize (1100, 640);
    const auto pink = [&view] { return view.createComponentSnapshot (view.getLocalBounds()); };
    const auto both = pink();
    b.reset();
    pb.reset();
    CHECK_FALSE (same (pink(), both));
    a->content().envelopeView().update();   // reads the other's range as it scales
}

TEST_CASE ("Behind: Attack/Release draws the other plugin on a scale that holds it")
{
    Two<EnvelopeView> t;
    t.a.v->setResultForTest (cut (4.0f));
    t.b.v->setResultForTest (cut (18.0f));
    showsBehindOnlyWhenSet (t);
    t.join();
    CHECK (t.a.v->gainAxisForTest().lo <= -18.0f);
    CHECK (names (t.a.v->legendForTest(), "Beta"));
    CHECK (t.a.v->readoutForTest (200.0f).joinIntoString ("\n").contains ("Beta  18.00 dB"));
}

TEST_CASE ("Behind: Distortion draws the other plugin on a scale that holds it")
{
    Two<ThdSweepView> t;
    t.a.v->setResultForTest (sweep (0.05f));
    t.b.v->setResultForTest (sweep (4.0f));
    showsBehindOnlyWhenSet (t);
    t.join();
    CHECK (names (t.a.v->legendForTest(), "Alpha"));
    CHECK (names (t.a.v->legendForTest(), "Beta"));
    CHECK (t.a.v->readoutForTest (20).joinIntoString ("\n").contains ("Beta  "));
}

TEST_CASE ("Plot: a dashed style breaks the plugin's curve, and no style of one's own leaves it whole")
{
    auto inked = [] (bool dashed)
    {
        const auto s = styleOf (kOurs, "Alpha", dashed);
        juce::Image img (juce::Image::ARGB, 400, 100, true);
        const scope::plot::Plot p (s, {}, { 0.0f, 0.0f, 400.0f, 100.0f }, scope::plot::Axis::linear (0.0, 1.0), scope::plot::Axis::linear (0.0, 1.0));
        juce::Path line;
        line.startNewSubPath (p.x (0.0), p.y (0.5));
        line.lineTo (p.x (1.0), p.y (0.5));
        {
            juce::Graphics g (img);
            p.strokePost (g, line);
        }   // drawn once it goes
        const int y = (int) p.y (0.5);
        int n = 0;
        for (int x = (int) p.rect().getX() + 4; x < (int) p.rect().getRight() - 4; ++x) n += img.getPixelAt (x, y).getAlpha() > 128 ? 1 : 0;
        return (float) n / (p.rect().getWidth() - 8.0f);
    };
    CHECK (inked (false) > 0.98f);
    CHECK (inked (true) > 0.5f);
    CHECK (inked (true) < 0.85f);
    CHECK_FALSE (scope::theme::plotStyle().postDashed);
    CHECK (scope::plot::postItem (scope::theme::plotStyle(), "Post").name == "Post");
}

TEST_CASE ("Behind: the tabs set every graph's other plugin, and clear it")
{
    const auto pa = prepared(), pb = prepared();
    auto a = openPostUi (*pa), b = openPostUi (*pb);
    auto& mine = a->content();
    auto& theirs = b->content();
    mine.setPlotStyle (styleOf (kOurs, "Alpha", false));
    theirs.setPlotStyle (styleOf (kTheirs, "Beta", true));
    for (auto* t : { &mine, &theirs })
    {
        const bool other = t == &theirs;
        t->envelopeView().setResultForTest (cut (other ? 8.0f : 7.0f));
        t->transferView().setTransferForTest (compressor (other ? 10.0f : 2.0f));
        t->thdView().setResultForTest (sweep (other ? 4.0f : 2.0f));
        t->harmonicsView().setToneActive (true);
        t->harmonicsView().setResultForTest (harmonics (other ? 0.01 : 0.002));
        t->linearView().fillForTest (scopetest::kSR, 4096);
        t->stereoView().fillForTest();
        t->dynamicsView().fillForTest();
        t->nullView().setResultForTest (nullResult (other ? -50.0f : -30.0f));
        t->spectrumView().fillLevelsForTest (0.1f, other ? 0.01f : 0.1f);
        t->oscilloscopeView().setSnapshotForTest (wave (0.5f), wave (0.5f, 4, other));
    }
    std::vector<juce::Component*> views { &mine.envelopeView(), &mine.transferView(), &mine.thdView(), &mine.harmonicsView(),
                                          &mine.linearView(), &mine.stereoView(), &mine.dynamicsView(), &mine.nullView(),
                                          &mine.spectrumView(), &mine.oscilloscopeView() };
    for (auto* v : views) v->setSize (1100, 640);
    auto shown = [&] (size_t i) { return scopetest::countHue (views[i]->createComponentSnapshot (views[i]->getLocalBounds()), kTheirs); };
    mine.setBehind (&theirs);
    for (size_t i = 0; i < views.size(); ++i) { CAPTURE (i); CHECK (shown (i) > 20); }
    mine.setBehind (nullptr);
    for (size_t i = 0; i < views.size(); ++i) { CAPTURE (i); CHECK (shown (i) == 0); }
}

TEST_CASE ("Names: an export's columns are called what the plots call the two sides")
{
    Two<StereoView> t;
    t.a.v->fillForTest();
    const auto table = t.a.v->exportTable();
    auto has = [&] (const juce::String& name)
    {
        for (const auto& c : table.columns) if (c.name == name) return true;
        return false;
    };
    CHECK (has ("Song width (dB)"));
    CHECK (has ("Alpha width (dB)"));
    CHECK_FALSE (has ("Pre width (dB)"));

    Two<OscilloscopeView> w;
    w.a.v->setSnapshotForTest (wave (0.5f), wave (0.5f));
    const auto wave = w.a.v->exportTable();
    REQUIRE (wave.columns.size() == 2);
    CHECK (wave.columns[0].name == "Song");
    CHECK (wave.columns[1].name == "Alpha");
    One<HarmonicsView> h (styleOf (kOurs, "Alpha", false));
    h.v->setToneActive (true);
    h.v->setResultForTest (harmonics (0.01));
    const auto tones = h.v->exportTable();
    auto named = [&] (const juce::String& name)
    {
        for (const auto& c : tones.columns) if (c.name == name) return true;
        return false;
    };
    CHECK (named ("Test tone alone (dB re tone)"));   // no song plays under it
    CHECK (named ("Alpha (dB re tone)"));
}

namespace
{
// A curve of Alpha's, 1100 x 500, drawn by one of JUCE's engines, and how long that took.
struct Drawn { juce::Image image; double ms; };
Drawn drawCurve (bool dashed, const juce::ImageType& engine, const std::function<double (double)>& yAt)
{
    const auto s = styleOf (kOurs, "Alpha", dashed);
    const scope::plot::Plot p (s, {}, { 0.0f, 0.0f, 1100.0f, 500.0f }, scope::plot::Axis::linear (0.0, 1.0), scope::plot::Axis::linear (0.0, 1.0));
    juce::Path line;
    for (int i = 0; i <= 1000; ++i)
    {
        const juce::Point<float> at (p.x (i / 1000.0), p.y (yAt (i / 1000.0)));
        if (i == 0) line.startNewSubPath (at); else line.lineTo (at);
    }
    juce::Image img (juce::Image::ARGB, 1100, 500, true, engine);
    const double from = juce::Time::getMillisecondCounterHiRes();
    {
        juce::Graphics g (img);
        p.strokePost (g, line);
    }
    juce::ignoreUnused (img.getPixelAt (5, 5));   // waits for a window's engine to finish
    return { img, juce::Time::getMillisecondCounterHiRes() - from };
}
} // namespace

TEST_CASE ("Plot: a dashed curve as jagged as noise takes a few times a whole one, not dozens, and has its gaps")
{
    const auto noise = [random = juce::Random (1)] (double) mutable { return random.nextDouble(); };
    const juce::SoftwareImageType software;
    const juce::NativeImageType window;
    constexpr double kFewTimes = 20.0;   // 3 to 6 measured, either of which a busy machine can double; 30 to 60 with every speck drawn
    const auto zoomed = [random = juce::Random (1)] (double) mutable { return 200.0 * (random.nextDouble() - 0.5); };
    for (const juce::ImageType* engine : { (const juce::ImageType*) &software, (const juce::ImageType*) &window })
    {
        const double close = std::min (drawCurve (true, *engine, zoomed).ms, drawCurve (true, *engine, zoomed).ms);
        MESSAGE ("zoomed in 200 times: dashed " << close << " ms");
        CHECK (close < kFewTimes * drawCurve (false, *engine, zoomed).ms);
        auto best = [&] (bool dashed) { return std::min ({ drawCurve (dashed, *engine, noise).ms, drawCurve (dashed, *engine, noise).ms, drawCurve (dashed, *engine, noise).ms }); };
        const double whole = best (false), dashed = best (true);
        MESSAGE ("whole " << whole << " ms, dashed " << dashed << " ms");
        CHECK (dashed < kFewTimes * whole);
    }
    const auto ink = [&] (bool dashed) { return scopetest::countHue (drawCurve (dashed, software, noise).image, kOurs); };
    const int whole = ink (false), dashed = ink (true);
    MESSAGE ("ink: whole " << whole << ", dashed " << dashed);
    CHECK (dashed > whole / 2);
    CHECK (dashed < whole * 95 / 100);
}

TEST_CASE ("Plot: a dashed curve zoomed in on shows as the whole one does, bar its gaps")
{
    const juce::SoftwareImageType software;
    const auto steep = [] (double x) { return 0.5 + 40.0 * (x - 0.5); };   // off the bottom, across the well and off the top
    const auto whole = scopetest::countHue (drawCurve (false, software, steep).image, kOurs), dashed = scopetest::countHue (drawCurve (true, software, steep).image, kOurs);
    CHECK (dashed > whole / 2);
    CHECK (dashed < whole * 9 / 10);
}

TEST_CASE ("Plot: a click one sample wide shows in a dashed curve, wherever it falls")
{
    const juce::SoftwareImageType software;
    int least = 500;
    for (int at = 300; at < 340; ++at)
    {
        const auto img = drawCurve (true, software, [at] (double x) { return std::lround (x * 1000.0) == at ? 0.95 : 0.1; }).image;
        least = std::min (least, scopetest::countHue (img.getClippedImage ({ 0, 30, 1100, 400 }), kOurs));
    }
    CHECK (least > 200);   // most of its height
}
