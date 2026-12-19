/*
  ==============================================================================
    ProjectChanged.h
    What a processor tells the host when the project changed but no parameter
    did: a setting saved with the project (the role, the channel, a stored
    curve, the view's state).

    VST3 marks the project changed (setDirty) from the non-parameter flag, and
    AAX counts it as a change to the session. JUCE's AU wrapper ignores the
    flag, so on AU Scope also bumps a hidden parameter (Plugin/ProjectEdits.h).
  ==============================================================================
*/

#pragma once
#include <JuceHeader.h>

namespace scope
{

inline juce::AudioProcessor::ChangeDetails projectChanged()
{
    return juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true);
}

} // namespace scope
