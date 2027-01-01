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
// The sweep's length and the order (2 .. 7) are chosen at the title row's
// right. The kernels are the processor's (getHammerstein, Hammerstein.h),
// solved from the same sweep the THD view reads: the view draws and
// forwards input only. Measure stays the dock's.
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
    void setPlotStyle (const scope::plot::PlotStyle& s);
    // Frequency, then each kernel's level and phase where it stands clear of the noise.
    scope::exporting::Table exportTable() const override;

    DistortionModeSegments& modeSegments() noexcept { return m_modeSeg; }
    // The order and sweep length shown (the processor's), without telling anyone.
    void syncButtons();
    std::function<void()> onOrderChanged;     // an order segment clicked
    std::function<void()> onMeasureChanged;   // a new sweep length: Pre must hear of it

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
    juce::TextButton& lengthButtonForTest (int index) { return m_lengthBtn[(size_t) index]; }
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
    static constexpr int kOrderW = 30, kLengthW = 48, kGroupGap = 10;
    juce::Rectangle<float> titleRow() const { return TitleRow::in (getLocalBounds()); }
    juce::Rectangle<float> titleArea() const;      // between the mode segments and the length segments
    juce::Rectangle<float> explainerRect() const;
    scope::plot::Plot plot() const;
    struct KernelStyle { juce::Colour colour; bool dashed = false; };
    static std::array<KernelStyle, scope::hammerstein::kMaxOrder> stylesFor (const scope::plot::PlotStyle&);
    KernelStyle kernelStyle (int m) const { return m_kernelStyle[(size_t) (juce::jlimit (1, scope::hammerstein::kMaxOrder, m) - 1)]; }
    juce::Path kernelPath (const scope::plot::Plot&, int m) const;
    void drawTitle   (juce::Graphics&, const scope::plot::Plot&) const;
    void drawCurves  (juce::Graphics&, const scope::plot::Plot&) const;
    void drawStatus  (juce::Graphics&, const scope::plot::Plot&) const;
    void drawCursor  (juce::Graphics&, const scope::plot::Plot&) const;
    std::vector<scope::plot::LegendItem> legend() const;
    juce::String statusText() const;   // ownStatus, as the host puts it
    juce::String ownStatus() const;
    bool notHearingPre() const { return m_proc.sweepStatus() == scope::SweepStatus::NotHearingPre; }
    juce::StringArray readoutRows (int i) const;
    int pointAt (double hz) const;
    double rateShown() const;
    void chooseOrder (int order);
    void chooseLength (int index);

    PostProcessor& m_proc;
    scope::plot::PlotStyle m_style = scope::theme::plotStyle();
    std::array<KernelStyle, scope::hammerstein::kMaxOrder> m_kernelStyle = stylesFor (m_style);
    scope::HammersteinKernels m_kernels;
    uint32_t m_gen = 0;
    float    m_progress = 0.0f;
    bool     m_running = false;
    HoverCursor m_cursor;
    scope::plot::Zoom m_zoom;

    DistortionModeSegments m_modeSeg;
    std::array<juce::TextButton, kNumOrders> m_orderBtn;
    std::array<juce::TextButton, scope::sweep::kNumLengths> m_lengthBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HammersteinView)
};
