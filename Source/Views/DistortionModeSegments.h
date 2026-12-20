#pragma once

#include <JuceHeader.h>
#include "Post/HelpText.h"
#include <array>
#include <functional>
#include "ViewTheme.h"

//==============================================================================
// The Distortion tab's view, as segments at the left of its title row: THD
// by frequency, or the Hammerstein kernels from the same sweep. The THD and
// kernel views each show one; PostTabs keeps them in step, as the Harmonics
// tab's signal segments are. Draws and forwards input only.
//==============================================================================
namespace scope
{
enum class DistortionMode : int { Thd = 0, Kernels, Count };
}

class DistortionModeSegments : public juce::Component
{
public:
    static constexpr int kNumModes = (int) scope::DistortionMode::Count;
    // A segment is its label's width in the look's font and kTextPad each
    // side, never under kMinSegmentW (as ToneShapeSegments').
    static constexpr int kSegmentH = 28, kGapAfter = 12, kTextPad = 12, kMinSegmentW = 48;

    DistortionModeSegments()
    {
        static constexpr const char* kLabels[kNumModes]   = { "THD", "Kernels" };
        static constexpr const char* kTooltips[kNumModes] = {
            "Total harmonic distortion by frequency",
            "The Hammerstein model: a curve per harmonic order, for modeling the plugin" };
        for (int i = 0; i < kNumModes; ++i)
        {
            auto& b = m_btn[(size_t) i];
            b.setButtonText (kLabels[i]);
            b.setTooltip (help::withTermTips (kTooltips[i]));
            b.setClickingTogglesState (true);
            b.setRadioGroupId (7366);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                               | (i + 1 < kNumModes ? juce::Button::ConnectedOnRight : 0));
            b.onClick = [this, i]
            {
                if (m_btn[(size_t) i].getToggleState() && onChange) onChange ((scope::DistortionMode) i);
            };
            addAndMakeVisible (b);
        }
        m_btn[0].setToggleState (true, juce::dontSendNotification);
    }

    // The mode shown, without calling onChange.
    void setMode (scope::DistortionMode mode)
    {
        m_btn[(size_t) juce::jlimit (0, kNumModes - 1, (int) mode)].setToggleState (true, juce::dontSendNotification);
    }
    scope::DistortionMode mode() const
    {
        for (int i = 0; i < kNumModes; ++i)
            if (m_btn[(size_t) i].getToggleState()) return (scope::DistortionMode) i;
        return scope::DistortionMode::Thd;
    }
    std::function<void (scope::DistortionMode)> onChange;   // a segment clicked: the mode asked for

    int preferredWidth() const
    {
        int w = 0;
        for (int i = 0; i < kNumModes; ++i) w += segmentWidth (i);
        return w;
    }
    juce::TextButton& buttonForTest (int i) { return m_btn[(size_t) i]; }

    void resized() override
    {
        auto r = getLocalBounds();
        for (int i = 0; i < kNumModes; ++i)
        {
            const int w = segmentWidth (i);
            m_btn[(size_t) i].setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, kSegmentH));
        }
    }

private:
    int segmentWidth (int i) const
    {
        auto& b = const_cast<juce::TextButton&> (m_btn[(size_t) i]);
        return juce::jmax (kMinSegmentW, (int) ViewTheme::textWidth (b.getLookAndFeel().getTextButtonFont (b, kSegmentH), b.getButtonText()) + 2 * kTextPad);
    }

    std::array<juce::TextButton, kNumModes> m_btn;
};
