/*
  ==============================================================================
    Biltroy Scope  -  ProjectEdits.h

    Tells the host the project changed when only state no parameter carries
    did (the role, the channel, a stored curve, a tab's settings).

    VST3 and AAX act on ChangeDetails' non-parameter flag. JUCE's AU wrapper
    drops that flag; on AU, scope::projectChanged adds a program change, which
    has the wrapper send kAudioUnitProperty_ClassInfo, but no host has been
    shown to ask to save for it. What AU hosts do watch is a user's edit to a
    parameter. So, loaded as an AU, Scope also has one parameter, "edits",
    which it bumps, as one gesture, on each such change:
      - not automatable: the AU wrapper flags it NonRealTime, so hosts offer
        no automation lane for it;
      - nothing reads it, so it changes no measurement and no audio;
      - its value means nothing: JUCE's AU wrapper saves 0 for it in the
        preset data and never restores that, and Scope's state doesn't hold it.
    VST3 and AAX get no parameter: their hosts list none from Scope, as before.
  ==============================================================================
*/

#pragma once
#include <JuceHeader.h>
#include "Post/ProjectChanged.h"

namespace scope
{

class ProjectEdits
{
public:
    static constexpr const char* kParamId     = "edits";
    static constexpr int         kParamIdHint = 1;                  // JUCE's parameter version hint
    static constexpr const char* kParamName   = "Settings edits";   // what a host's generic list shows
    static constexpr int         kWrap        = 100;                // the count runs 0..kWrap-1, then over

    // From the processor's constructor: the AU wrapper reads the parameters
    // once the processor is made.
    explicit ProjectEdits (juce::AudioProcessor& proc) : m_proc (proc)
    {
        if (proc.wrapperType == juce::AudioProcessor::wrapperType_AudioUnit)
            m_param = addParameterTo (proc);
    }

    // A setting saved with the project changed. Message thread.
    void tell()
    {
        m_proc.updateHostDisplay (projectChanged (m_proc.wrapperType));
        if (m_param == nullptr) return;
        m_param->beginChangeGesture();   // a user's edit, as AU hosts know one
        *m_param = (m_param->get() + 1) % kWrap;
        m_param->endChangeGesture();
    }

    // The parameter, or nullptr outside AU.
    const juce::AudioParameterInt* parameter() const { return m_param; }

private:
    static juce::AudioParameterInt* addParameterTo (juce::AudioProcessor& proc)
    {
        auto p = std::make_unique<juce::AudioParameterInt> (
            juce::ParameterID { kParamId, kParamIdHint }, kParamName, 0, kWrap - 1, 0,
            juce::AudioParameterIntAttributes().withAutomatable (false));
        auto* raw = p.get();
        proc.addParameter (p.release());
        return raw;
    }

    juce::AudioProcessor&    m_proc;
    juce::AudioParameterInt* m_param = nullptr;   // owned by m_proc

    JUCE_DECLARE_NON_COPYABLE (ProjectEdits)
};

} // namespace scope
