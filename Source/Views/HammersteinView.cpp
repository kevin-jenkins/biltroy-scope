#include "HammersteinView.h"
#include "Post/Names.h"
#include "Engines/SweepDistortion.h"

#include <algorithm>
#include <cmath>

namespace
{
using ViewTheme::textWidth;
constexpr float kLegendClear = 28.0f;   // the status and the cursor box start under the legend

juce::String kernelName (int m) { return "G" + juce::String (m); }
juce::String dbText (double db) { return juce::String (db, 1) + " dB"; }
juce::String hzText (double f)
{
    return f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String ((int) std::lround (f)) + " Hz";
}
} // namespace

//==============================================================================
HammersteinView::HammersteinView (PostProcessor& p) : m_proc (p)
{
    addAndMakeVisible (m_modeSeg);
    m_modeSeg.setMode (scope::DistortionMode::Kernels);
    for (int i = 0; i < kNumOrders; ++i)
    {
        auto& b = m_orderBtn[(size_t) i];
        const int order = kLowestOrder + i;
        b.setButtonText (juce::String (order));
        b.setTooltip ("Model order " + juce::String (order) + ": kernels G1 to G" + juce::String (order)
                      + ". A lower order reads lower frequencies.");
        b.setClickingTogglesState (true);
        b.setRadioGroupId (7367);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                           | (i + 1 < kNumOrders ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i, order] { if (m_orderBtn[(size_t) i].getToggleState()) chooseOrder (order); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < scope::sweep::kNumLengths; ++i)
    {
        auto& b = m_lengthBtn[(size_t) i];
        b.setButtonText (scope::sweep::kLengths[i].name);
        b.setTooltip ("Sweep length: longer reads lower kernels at the bottom and averages more noise away");
        b.setClickingTogglesState (true);
        b.setRadioGroupId (7201);
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                           | (i + 1 < scope::sweep::kNumLengths ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { if (m_lengthBtn[(size_t) i].getToggleState()) chooseLength (i); };
        addAndMakeVisible (b);
    }
    syncButtons();
}

void HammersteinView::setPlotStyle (const scope::plot::PlotStyle& s)
{
    m_style = s;
    m_kernelStyle = stylesFor (s);
    repaint();
}

void HammersteinView::syncButtons()
{
    const int order = juce::jlimit (kLowestOrder, scope::hammerstein::kMaxOrder, m_proc.getHammersteinOrder());
    m_orderBtn[(size_t) (order - kLowestOrder)].setToggleState (true, juce::dontSendNotification);
    const int len = m_proc.getSweepLength();
    for (int i = 0; i < scope::sweep::kNumLengths; ++i)
        m_lengthBtn[(size_t) i].setToggleState (i == len, juce::dontSendNotification);
}

void HammersteinView::chooseOrder (int order)
{
    if (order == m_proc.getHammersteinOrder()) return;
    m_proc.setHammersteinOrder (order);   // the same capture, solved again
    update();
    if (onOrderChanged) onOrderChanged();
}

// As the THD view's lengths: the processor drops the capture under way, and
// Pre must hear of it (the editor sends the command).
void HammersteinView::chooseLength (int index)
{
    if (index == m_proc.getSweepLength()) return;
    m_proc.setSweepLength (index);
    if (onMeasureChanged) onMeasureChanged();
}

// The mode segments at the title row's left; the lengths, then the orders, at its right.
void HammersteinView::resized()
{
    auto row = titleRow().toNearestInt();
    m_modeSeg.setBounds (row.withWidth (m_modeSeg.preferredWidth()));
    for (int i = kNumOrders - 1; i >= 0; --i)
        m_orderBtn[(size_t) i].setBounds (row.removeFromRight (kOrderW).withSizeKeepingCentre (kOrderW, TitleRow::kSegmentH));
    row.removeFromRight (kGroupGap);
    for (int i = scope::sweep::kNumLengths - 1; i >= 0; --i)
        m_lengthBtn[(size_t) i].setBounds (row.removeFromRight (kLengthW).withSizeKeepingCentre (kLengthW, TitleRow::kSegmentH));
}

void HammersteinView::update()
{
    syncButtons();
    const float progress = m_proc.getSweepProgress();
    const bool  running  = m_proc.isSweepRunning() && m_proc.isSweepMeasuring() && ! m_proc.isDriveFamilyOn();
    bool changed = progress != m_progress || running != m_running;
    m_progress = progress;
    m_running  = running;
    if (m_proc.hammersteinGeneration() != m_gen)
    {
        m_gen = m_proc.hammersteinGeneration();
        m_proc.getHammerstein (m_kernels);
        changed = true;
    }
    if (changed) repaint();
}

//==============================================================================
juce::Rectangle<float> HammersteinView::titleArea() const
{
    auto r = titleRow().withTrimmedLeft ((float) (m_modeSeg.preferredWidth() + DistortionModeSegments::kGapAfter));
    r.setRight (juce::jmax (r.getX(), (float) m_lengthBtn[0].getX() - (float) kGroupGap));
    return r;
}

juce::Rectangle<float> HammersteinView::explainerRect() const
{
    return TitleRow::below (getLocalBounds()).withHeight (kExplainerH).withTrimmedLeft (44.0f);
}

double HammersteinView::rateShown() const
{
    if (m_kernels.valid) return m_kernels.sampleRate;
    return scope::rateOrFallback (m_proc.getSampleRate());
}

// 20 Hz up to the kernels' top, the level in dB, kSpanDb tall and topped
// 10 dB above the highest kernel.
scope::plot::Plot HammersteinView::plot() const
{
    auto area = TitleRow::below (getLocalBounds());
    area.removeFromTop (kExplainerH);
    scope::plot::PlotGeometry geo;
    geo.marginL = 44.0f; geo.marginR = 4.0f; geo.marginT = 0.0f; geo.marginB = 22.0f;
    geo.zeroLabelBright = false;
    double peak = -std::numeric_limits<double>::infinity();
    for (int m = 1; m <= m_kernels.order; ++m)
        for (int i = 0; i < m_kernels.size(); ++i)
            if (m_kernels.ok (m, i) && m_kernels.db (m, i) > scope::hammerstein::kFloorDb) peak = std::max (peak, m_kernels.db (m, i));
    const float hi = std::isfinite (peak) ? (float) (10.0 * std::ceil (peak / 10.0) + 10.0) : 20.0f;
    // The kernels' grid: up to 20 kHz, or the sweep's top at a low rate.
    const double hiHz = scope::sweep::gridHiHz (scope::sweep::planFor (rateShown(), scope::sweep::kLengths[0].seconds));
    return { m_style, geo, area, m_zoom.x (scope::plot::Axis::log (scope::sweepdist::kLoHz, hiHz)),
             m_zoom.y (scope::plot::Axis::linear (hi - kSpanDb, hi)) };
}

// G1 in Post's colour. The rest take the drive-level family's colours that
// aren't Post's (the family shares some with the live curves), in turn; past
// the last, the turn starts again dashed, so no two kernels look alike.
std::array<HammersteinView::KernelStyle, scope::hammerstein::kMaxOrder> HammersteinView::stylesFor (const scope::plot::PlotStyle& s)
{
    std::vector<juce::Colour> own;
    for (auto c : s.levels)
        if (c != s.post && std::find (own.begin(), own.end(), c) == own.end()) own.push_back (c);
    if (own.empty()) own.push_back (s.second);
    std::array<KernelStyle, scope::hammerstein::kMaxOrder> styles;
    styles[0] = { s.post, false };
    for (int i = 0; i + 1 < scope::hammerstein::kMaxOrder; ++i)
        styles[(size_t) i + 1] = { own[(size_t) i % own.size()], i >= (int) own.size() };
    return styles;
}

juce::Path HammersteinView::kernelPath (const scope::plot::Plot& p, int m) const
{
    return scope::plot::curvePath (p, m_kernels.size(),
                                   [&] (int i) { return m_kernels.freqHz[(size_t) i]; },
                                   [&] (int i) { return m_kernels.db (m, i); },
                                   [&] (int i) { return m_kernels.ok (m, i) ? 1.0 : 0.0; },
                                   scope::plot::Reduce::None, 0.5);
}

void HammersteinView::drawTitle (juce::Graphics& g, const scope::plot::Plot& p) const
{
    const auto r = titleArea();
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (r.toNearestInt());
    p.drawTitle (g, r, kPlotTitle, kPlotTech);
}

// The highest order first, so G1 stays on top.
void HammersteinView::drawCurves (juce::Graphics& g, const scope::plot::Plot& p) const
{
    if (! m_kernels.valid) return;
    for (int m = m_kernels.order; m >= 1; --m)
    {
        const auto path = kernelPath (p, m);
        const auto k = kernelStyle (m);
        if (m == 1)        p.strokePost (g, path);
        else if (k.dashed) p.strokeReference (g, path, k.colour, 0);
        else               p.strokeLine (g, path, k.colour, m_style.postStroke * 0.75f, false);
    }
}

std::vector<scope::plot::LegendItem> HammersteinView::legend() const
{
    std::vector<scope::plot::LegendItem> items;
    if (! m_kernels.valid) return items;
    for (int m = 1; m <= m_kernels.order; ++m)
    {
        const auto k = kernelStyle (m);
        items.push_back ({ kernelName (m), k.colour, k.dashed });
    }
    return items;
}

// What the view is doing, in words: empty when there are kernels and nothing new.
juce::String HammersteinView::statusText() const { return scope::plot::inWords (m_style, ownStatus()); }

juce::String HammersteinView::ownStatus() const
{
    if (m_proc.isSweepMeasuring() && m_proc.isDriveFamilyOn())
        return "The sweep is busy measuring drive levels for the EQ curve tab. Measure here takes it back.";
    // As the THD view: a sweep in progress always shows, with the routing
    // hint from the last capture; then the hint; then a wait for Pre.
    if (m_proc.isSweepMeasuring() && m_running)
        return "Sweeping  " + juce::String (juce::roundToInt (m_progress * 100.0f)) + "%"
             + (m_proc.isSweepLiningUp() ? juce::String ("  -  ") + Names::kLiningUp
                : notHearingPre()          ? juce::String ("  -  ") + Names::kNotHearingPre : juce::String());
    if (notHearingPre()) return Names::kNotHearingPre;
    if (m_proc.isSweepMeasuring()) return "Waiting for Pre to play the sweep";
    if (! m_kernels.valid)
        return juce::String (Names::kPressMeasure) + " - the kernels are solved from the sweep's harmonics";
    return {};
}

void HammersteinView::drawStatus (juce::Graphics& g, const scope::plot::Plot& p) const
{
    const auto text = statusText();
    const auto r = p.rect();
    if (text.isNotEmpty())
    {
        g.setColour (m_style.legendText);
        if (! m_kernels.valid && ! m_proc.isSweepMeasuring() && ! notHearingPre())
        {
            g.setFont (m_style.messageFont);
            g.drawFittedText (text, r.reduced (20.0f).toNearestInt(), juce::Justification::centred, 2);
        }
        else
        {
            g.setFont (m_style.legendFont);
            const float top = r.getY() + kLegendClear - 6.0f;
            g.drawFittedText (text, juce::Rectangle<float> (r.getX() + 10.0f, top, r.getWidth() - 20.0f, 30.0f).toNearestInt(),
                              juce::Justification::topLeft, 2);
        }
    }
    if (m_running)
    {
        juce::Graphics::ScopedSaveState clip (g);
        p.clipToWell (g);
        g.setColour (m_style.post);
        g.fillRect (r.getX(), r.getBottom() - 2.0f, r.getWidth() * m_progress, 2.0f);
    }
}

// Frequency, then each kernel read there.
juce::StringArray HammersteinView::readoutRows (int i) const
{
    juce::StringArray rows;
    rows.add (hzText (m_kernels.freqHz[(size_t) i]));
    for (int m = 1; m <= m_kernels.order; ++m)
        if (m_kernels.ok (m, i)) rows.add (kernelName (m) + " " + dbText (m_kernels.db (m, i)));
    return rows;
}

int HammersteinView::pointAt (double f) const
{
    int best = 0;
    for (int k = 0; k < m_kernels.size(); ++k)
        if (std::abs (std::log (m_kernels.freqHz[(size_t) k] / f)) < std::abs (std::log (m_kernels.freqHz[(size_t) best] / f))) best = k;
    return best;
}

void HammersteinView::drawCursor (juce::Graphics& g, const scope::plot::Plot& p) const
{
    if (! m_kernels.valid || m_kernels.size() == 0 || m_cursor.x < 0.0f) return;
    const auto r = p.rect();
    const float cx = juce::jlimit (r.getX(), r.getRight(), m_cursor.x);
    const int i = pointAt (p.xValueAt (cx));
    std::vector<scope::plot::Plot::CursorDot> dots;
    for (int m = 1; m <= m_kernels.order; ++m)
        if (m_kernels.ok (m, i))
            dots.push_back ({ juce::jlimit (r.getY(), r.getBottom(), p.y (m_kernels.db (m, i))), kernelStyle (m).colour });
    if (dots.empty()) return;
    p.drawCursorLine (g, cx, dots);
    const auto rows = readoutRows (i);
    float w = 0.0f;
    for (const auto& row : rows) w = juce::jmax (w, textWidth (m_style.cursorFont, row));
    p.drawCursorBox (g, cx, r.getY() + kLegendClear, w + 18.0f, rows, m_cursor.locked, r.getRight());
}

void HammersteinView::paint (juce::Graphics& g)
{
    g.fillAll (m_style.background);
    const auto p = plot();
    if (! p.isValid()) return;
    drawTitle (g, p);
    g.setFont (m_style.legendFont);
    g.setColour (m_style.legendText);
    g.drawText (scope::plot::inWords (m_style, kExplainer), explainerRect(), juce::Justification::centredLeft, true);
    p.drawWell (g);
    p.drawYGrid (g, scope::plot::linearTicks (p.yAxis(), 8));
    p.drawXGrid (g, scope::plot::frequencyTicks (p.xAxis(), p.rect().getWidth(), 36.0f));
    {
        const scope::plot::Plot::WellClip clip (p, g);
        drawCurves (g, p);
    }
    m_zoom.drawBand (g, p);
    p.drawLegend (g, legend());
    drawStatus (g, p);
    drawCursor (g, p);
}

//==============================================================================
void HammersteinView::mouseMove (const juce::MouseEvent& e)
{
    if (m_cursor.move (e.position, plot().contains (e.position))) repaint();
}

void HammersteinView::mouseExit (const juce::MouseEvent&)
{
    if (m_cursor.exit()) repaint();
}

void HammersteinView::mouseDown (const juce::MouseEvent& e)
{
    m_zoom.down (e.position, plot());
    if (e.getNumberOfClicks() < 2 && m_cursor.down (e.position, plot().contains (e.position))) repaint();
}

//==============================================================================
// The strongest kernel past the linear one, by its peak level.
ViewTheme::Summary HammersteinView::summary() const
{
    if (! m_kernels.valid)
        return { "Press Measure  -  Pre plays a sweep and the kernels are solved from its harmonics." };
    int strongest = 0;
    double peak = scope::hammerstein::kFloorDb;
    for (int m = 2; m <= m_kernels.order; ++m)
        for (int i = 0; i < m_kernels.size(); ++i)
            if (m_kernels.ok (m, i) && m_kernels.db (m, i) > peak) { peak = m_kernels.db (m, i); strongest = m; }
    const auto model = "Hammerstein model to order " + juce::String (m_kernels.order);
    if (strongest == 0)
    {
        bool linear = false;
        for (int i = 0; i < m_kernels.size() && ! linear; ++i) linear = m_kernels.ok (1, i);
        const ViewTheme::Summary s { model + (linear ? "  -  no kernel past the linear one stands clear of the noise"
                                                     : "  -  no kernel stands clear of the noise") };
        return linear ? s.about (help::Topic::kernelsNone) : s.about (help::Topic::kernelsNone).then (help::next::kCheckSweep);
    }
    return ViewTheme::Summary { model + "  -  the strongest past the linear is " + kernelName (strongest) + ", peaking at " + dbText (peak) }
        .about (help::Topic::kernels);
}

scope::exporting::Table HammersteinView::exportTable() const
{
    scope::exporting::Table t;
    t.settings = { { "Sample rate (Hz)", juce::String (rateShown(), 0) },
                   { "Model order", juce::String (m_kernels.order) } };
    if (m_kernels.valid)   // the kernels scale with it: G_m is read per A^(m-1)
        t.settings.push_back ({ "Sweep peak (dBFS)", juce::String (juce::Decibels::gainToDecibels (m_kernels.inputPeak, -300.0), 1) });
    t.xName = "Frequency (Hz)";
    if (! m_kernels.valid) return t;
    t.x = m_kernels.freqHz;
    for (int m = 1; m <= m_kernels.order; ++m)
    {
        t.add (kernelName (m) + " (dB)");
        t.add (kernelName (m) + " phase (deg)");   // after both adds: an add moves the columns
        auto& level = t.columns[t.columns.size() - 2].values;
        auto& phase = t.columns.back().values;
        for (int i = 0; i < m_kernels.size() && i < (int) level.size(); ++i)
            if (m_kernels.ok (m, i))
            {
                level[(size_t) i] = m_kernels.db (m, i);
                phase[(size_t) i] = juce::radiansToDegrees (std::arg (m_kernels.kernel[(size_t) (m - 1)][(size_t) i]));
            }
    }
    return t;
}
