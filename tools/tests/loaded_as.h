// A processor made while a LoadedAs is alive is loaded as that format, as
// JUCE's createPluginFilterOfType makes the plugin for a wrapper.
#pragma once
#include <JuceHeader.h>

namespace scopetest
{
struct LoadedAs
{
    juce::AudioProcessor::WrapperType was = juce::PluginHostType::jucePlugInClientCurrentWrapperType;
    explicit LoadedAs (juce::AudioProcessor::WrapperType w)
    {
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = w;
        juce::AudioProcessor::setTypeOfNextNewPlugin (w);
    }
    ~LoadedAs()
    {
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = was;
    }
    JUCE_DECLARE_NON_COPYABLE (LoadedAs)
};

// Counts what a processor tells its host: parameter changes (by index),
// finished gestures, project changes and program changes.
struct HostWatch : juce::AudioProcessorListener
{
    int params = 0, changes = 0, programs = 0, gestures = 0, open = 0;
    int lastIndex = -1;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override { ++params; lastIndex = index; }
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++open; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { if (open-- == 1) ++gestures; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override
    {
        if (d.nonParameterStateChanged) ++changes;
        if (d.programChanged) ++programs;
    }
};
} // namespace scopetest
