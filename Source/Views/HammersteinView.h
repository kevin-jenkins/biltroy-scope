#pragma once

#include <JuceHeader.h>
#include "ExportTable.h"
#include "ViewTheme.h"
#include "Post/PostProcessor.h"
#include "Engines/Hammerstein.h"
#include "ViewCommon.h"
#include "Plot.h"
#include "PlotZoom.h"
#include "Theme/ScopePlotStyle.h"
#include "DistortionModeSegments.h"

#include <array>

//==============================================================================
// The Distortion tab's Kernels mode: the Hammerstein kernels G1 .. GN of the
// last sweep, each one's magnitude against frequency, on the shared plot.
// The order (2 .. 7) is chosen at the title row's right. The kernels are
// the processor's (getHammerstein, Hammerstein.h), solved from the same
// sweep the THD view reads: the view draws and forwards input only. Measure
// and the sweep's length stay the tab's (ThdSweepView).
//==============================================================================
class HammersteinView : public juce::Component,
                        public scope::exporting::Source
{
public:
    explicit HammersteinView (PostProcessor& p);

    void paint   (juce::Graphics& g) override;
    void resized () override;
    void update  ();                      // timer: new kernels, the sweep's progress
    ViewTheme::Summary summary() const;   // one-line verdict for the headline
    void setPlotStyle (const scope::plot::PlotStyle& s) { m_style = s; repaint(); }
    // Frequency, then each kernel's level where it was read.
    scope::exporting::Table exportTable() const override;

    DistortionModeSegments& modeSegments() noexcept { return m_modeSeg; }
    // The order shown (the processor's), without telling anyone.
    void syncOrder();
    std::function<void()> onOrderChanged;   // an order segment clicked

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override        { if (m_zoom.drag (e.position)) repaint(); }
    void mouseUp   (const juce::MouseEvent& e) override        { if (m_zoom.up (e.position, plot())) repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (m_zoom.doubleClick (e.position, plot())) repaint(); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (m_zoom.wheel (e.position, w, plot())) repaint();
    }

    // The orders offered, lowest first: order 1 would be the linear
    // response alone, which the EQ curve tab shows.
    static constexpr int kLowestOrder = 2;
    static constexpr int kNumOrders = scope::hammerstein::kMaxOrder - kLowestOrder + 1;
    static constexpr const char* kPlotTitle = "Kernels by order";
    static constexpr const char* kPlotTech  = "Hammerstein model, dB";
    static constexpr const char* kExplainer =
        "How your plugin's distortion splits into a curve per harmonic order: for modeling, more than mixing";
    static constexpr float kSpanDb = 120.0f;   // the level axis
    static constexpr float kExplainerH = 18.0f;   // the explainer's row, between the title row and the plot

    // Test seams.
    void setResultForTest (const scope::HammersteinKernels& k) { m_kernels = k; repaint(); }
    const scope::HammersteinKernels& resultForTest() const { return m_kernels; }
    juce::TextButton& orderButtonForTest (int order) { return m_orderBtn[(size_t) (order - kLowestOrder)]; }
    juce::String explainerForTest() const { return kExplainer; }
    juce::Rectangle<float> explainerRectForTest() const { return explainerRect(); }
    juce::Rectangle<float> plotRectForTest() const { return plot().rect(); }
    juce::Rectangle<float> titleAreaForTest() const { return titleArea(); }
    std::vector<scope::plot::LegendItem> legendForTest() const { return legend(); }
    juce::String statusForTest() const { return statusText(); }
    juce::StringArray readoutForTest (int i) const { return readoutRows (i); }
    void setCursorForTest (int x) { m_cursor.lockAt (x); }
    scope::plot::Zoom& zoomForTest() noexcept { return m_zoom; }

private:
    static constexpr int kOrderW = 30;
    juce::Rectangle<float> titleRow() const { return TitleRow::in (getLocalBounds()); }
    juce::Rectangle<float> titleArea() const;      // between the mode segments and the order segments
    juce::Rectangle<float> explainerRect() const;
    scope::plot::Plot plot() const;
    struct KernelStyle { juce::Colour colour; bool dashed = false; };
    KernelStyle kernelStyle (int m) const;         // G1 in Post's colour; no two kernels alike
    juce::Path kernelPath (const scope::plot::Plot&, int m) const;
    void drawTitle   (juce::Graphics&, const scope::plot::Plot&) const;
    void drawCurves  (juce::Graphics&, const scope::plot::Plot&) const;
    void drawStatus  (juce::Graphics&, const scope::plot::Plot&) const;
    void drawCursor  (juce::Graphics&, const scope::plot::Plot&) const;
    std::vector<scope::plot::LegendItem> legend() const;
    juce::String statusText() const;
    juce::StringArray readoutRows (int i) const;
    int pointAt (double hz) const;
    double rateShown() const;
    void chooseOrder (int order);

    PostProcessor& m_proc;
    scope::plot::PlotStyle m_style = scope::theme::plotStyle();
    scope::HammersteinKernels m_kernels;
    uint32_t m_gen = 0;
    float    m_progress = 0.0f;
    bool     m_running = false;
    HoverCursor m_cursor;
    scope::plot::Zoom m_zoom;

    DistortionModeSegments m_modeSeg;
    std::array<juce::TextButton, kNumOrders> m_orderBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HammersteinView)
};
