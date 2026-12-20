/*
  ==============================================================================
    Biltroy Scope  -  Frame/ScopeFrame.h

    Scope's window in the Post role:
    the title bar, headline, toolbar and dock around the tabs, which PostTabs
    supplies. The frame only draws and forwards input; every measurement, test
    signal and saved setting stays in PostTabs and the Post processor.

    The dock's tabs, knobs and Test Tone, the channel choice and About are
    plain working versions here; their own issues restyle them.
  ==============================================================================
*/

#pragma once

#include "Plugin/ScopeUserSettings.h"
#include "Plugin/ScopeUpdateCheck.h"
#include <JuceHeader.h>
#include "FrameLayout.h"
#include "ScopeChannelMenu.h"
#include "Post/PostTabs.h"
#include "Views/ViewTheme.h"
#include "ScopeControls.h"   // the tabs' own controls
#include "ScopeSnapshot.h"
#include "CpuReadout.h"
#include "FrameTab.h"
#include "MeasureButton.h"
#include "FrameText.h"
#include "ScopeExplain.h"
#include "HeadlineHold.h"

namespace scope
{
class AboutButton;
class ScopeAbout;

class ScopeFrame : public juce::Component,
                   public PostTabIds,
                   private juce::Timer,
                   private juce::ComponentListener,
                   private UserSettings::Listener,
                   private update::Checker::Listener
{
public:
    explicit ScopeFrame (PostProcessor&);
    ~ScopeFrame() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // Applies the project's saved tab, tone, view settings and, the first
    // time only, its window size (through onSavedSize).
    void applyHostState();
    std::function<void (int w, int h)> onSavedSize;

    // About opens and closes: the editor hides its role switch, which sits
    // above the frame, so nothing is clickable over the modal.
    std::function<void (bool shown)> onAboutShown;

    // Where the editor puts its role switch, in this component's coordinates.
    juce::Rectangle<int> roleSlot() const { return m_layout.roleBox; }

    // What the headline says, for the tab on show (tests read it).
    // warn: a test signal or the difference replaces what you hear (amber).
    // compare: before/after is on. setup: a setup problem to fix.
    using HeadlineText = text::Headline;
    HeadlineText headlineText() const;
    // A test signal or Null's difference replaces what you hear: the amber
    // frame, the amber question line.
    bool replacingAudio() const;
    // The window's frame: amber, the calmer Compare while before/after
    // changes what you hear, or none.
    text::Frame frameKind() const;
    // Before/after is changing what you hear: Before plays (the plugin
    // bypassed, or silence until matched), or After is turned down to match.
    bool beforeAfterHeard() const;
    // Whether the host is bypassing Scope now (the editor reads it from the
    // Scope processor). Bypassed, the difference isn't heard.
    std::function<bool()> hostBypassed;
    // A setting saved with the project changed (the editor tells the host).
    std::function<void()> onProjectChanged;

    // Test seams.
    PostTabs&                    contentForTest()            { return m_content; }
    ControlsLookAndFeel&         controlsLookForTest()       { return m_controlsLaf; }
    const frame::Layout&         layoutForTest() const       { return m_layout; }
    FrameTab&                    tabForTest (int i)          { return *m_tabs[i]; }
    PostTabs::TestPanel&         testPanelForTest()          { return m_panel; }
    juce::Slider&                knobForTest (int slot)      { return m_knobs[(size_t) juce::jlimit (0, kKnobSlots - 1, slot)]; }
    MeasureButton&               measureButtonForTest()      { return m_measureBtn; }
    ChannelChip&                 channelChipForTest()        { return m_channel; }
    juce::TextButton&            beforeButtonForTest()       { return m_beforeBtn; }
    juce::TextButton&            afterButtonForTest()        { return m_afterBtn; }
    juce::TextButton&            matchButtonForTest()        { return m_matchBtn; }
    const juce::String&          matchTextForTest() const    { return m_matchText; }
    const juce::String&          shownQuestionForTest() const { return m_shownQuestion; }
    static float                 shownDbForTest (float db)   { return text::shownDb (db); }
    AboutButton&                 aboutButtonForTest()        { return *m_infoBtn; }
    ScopeAbout&                  aboutForTest()              { return *m_about; }
    void                         tickForTest()               { timerCallback(); }
    void                         followVerdictForTest()      { followVerdict(); }
    help::Topic                  shownTopicForTest() const   { return shownTopic(); }
    // The headline hold's clock, in milliseconds (the real one by default).
    void setHeadlineClockForTest (std::function<double()> c) { m_headlineClock = std::move (c); }
    // A clock an hour on at every look: each tick's verdict shows by the next, as with no hold.
    void skipHeadlineHoldForTest() { setHeadlineClockForTest ([t = 0.0]() mutable { return t += 3.6e6; }); }
    void syncHeadlineForTest() { syncHeadline(); }   // the hold's look a tick takes
    // How often a tick found the frame changed and repainted for it.
    int                          frameChangesForTest() const { return m_frameChanges; }
    void                         showAboutForTest (bool on);
    HeadlineHelp&                headlineHelpForTest()       { return m_headlineHelp; }
    ScopeExplain&                explainForTest()            { return m_explain; }
    juce::TooltipWindow&         tooltipWindowForTest()      { return *m_tooltips; }
    // The jargon the headline drew, where it drew it (frame coordinates).
    const help::TermSpots&       headlineTermsForTest() const { return m_headlineTerms; }
    // The update check's answer shown again, as when the check ends.
    void                         refreshUpdateForTest()      { refreshUpdate(); }
    update::Checker&             updateCheckerForTest()      { return *m_updates; }

    // The snapshot menu's actions on the active tab; the menu asks for
    // the files. Each says whether it worked.
    juce::Image snapshotImage();                     // the graph, at snapshot::kScale
    scope::exporting::Table exportTable();             // the tab's numbers, named for the tab
    bool savePng (const juce::File&);
    bool exportCsv (const juce::File&);
    bool copyImage();
    void chooseSnapshot (int itemId);                // what a menu choice does
    std::function<bool (const juce::Image&)> imageToClipboard = snapshot::copyImage;   // a seam
    SnapshotButton&              snapshotButtonForTest()     { return m_snapBtn; }
    CpuReadout&                  cpuReadoutForTest()         { return m_cpu; }

private:
    // The constructor's stages, in the order the children stack and take focus.
    void addContent();
    void addTabs();
    void addKnobs();
    void addMeasure();
    void addChannelChoice();
    void addBeforeAfter();
    void wireEdits();
    void addAboutButton();
    void addHelp();   // "What does this mean?" and the tooltips
    void addSnapshotAndCpu();
    void addAbout();
    void addAboutInfo();
    void addAboutDefaults();
    void addUpdateCheck();
    void refreshUpdate();   // About's link and the button's dot, from the check
    void updateCheckFinished() override { refreshUpdate(); }

    void timerCallback() override;
    void followVerdict();
    void userPaletteChanged() override { applyPalette (UserSettings::paletteName()); }
    void applyPalette (const juce::String& name);   // every tab, and About's choice
    void componentVisibilityChanged (juce::Component&) override;
    void onTabChanged();
    void onStimulusChanged();
    void moveTabFocus (int from, int step);
    const PostTabs::TestKnob* knobSpec (int slot) const;   // the knob in this slot, or none
    void syncKnobs();
    void rebuildTestPanel();   // the dock's knobs and signal, from the active tab's testPanel()
    void refreshTestPanel();   // the same tab's panel changed: rebuilt if its knobs did, else their values
    void syncChannelButtons();
    void chooseSide (bool before);   // Before or After clicked: on to that side, or off if it was on
    void syncBeforeAfter();          // the buttons, the readout and the question line, from the engine
    // As the last tick read it: the frame, the line and the readout
    // all describe the match the louder side was decided from.
    text::Match match() const { return m_match; }
    text::Match readMatch() const;   // now, from one read (a drop is never seen half-published)
    void        takeMatch();         // reads the match and moves the louder side, once a tick
    text::Monitor monitor() const;   // what may be changing what you hear, as the engine reports it
    void updateChannelEnable();
    void updateSetupWarning();
    void syncHeadline();   // the shown verdict, through the hold; at once for a new view
    text::Verdict tabVerdict() const;   // the showing tab's verdict now, before the hold
    void paintTitleBar (juce::Graphics&);
    void paintHeadline (juce::Graphics&, const HeadlineText&);
    void paintFinding (juce::Graphics&, const juce::String& finding);
    void paintSubline (juce::Graphics&, const juce::Font&, const HeadlineText&);
    void markTerms (juce::Graphics&, const juce::Font&, const juce::String&, juce::Rectangle<int> line, float hScale);
    juce::String headlineTipAt (juce::Point<float> inFrame) const;
    text::Verdict shownVerdict() const;
    help::Topic   shownTopic() const;
    void paintToolbar (juce::Graphics&, const HeadlineText&);
    void paintDock (juce::Graphics&);

    // The finding squeezes to this much of its width before it's cut; the
    // "?" after it, and its gap; how long the mouse rests before a tooltip.
    static constexpr float kFindingMinScale = 0.8f;
    static constexpr int   kHelpMark = 16, kHelpMarkGap = 10, kTooltipDelayMs = 600;

    PostProcessor& m_proc;
    ControlsLookAndFeel       m_controlsLaf;   // the tabs' own controls, in the Scope look
    FocusVisibility           m_focusCue { *this, m_controlsLaf };   // focus rings for the keyboard only
    PostTabs                  m_content;
    frame::Layout             m_layout;

    juce::OwnedArray<FrameTab> m_tabs;
    static constexpr int kKnobSlots = PostTabs::kMaxTestKnobs;
    std::array<juce::Slider, kKnobSlots> m_knobs;   // the TEST tab's knobs, right-aligned to Measure
    PostTabs::TestPanel       m_panel;              // what the active tab put in the dock
    MeasureButton             m_measureBtn;
    ChannelChip               m_channel;
    juce::TextButton          m_beforeBtn { "Before" }, m_afterBtn { "After" }, m_matchBtn { "Match" };
    juce::String              m_matchText;      // the readout beside Match
    juce::String              m_shownQuestion;  // the question line as last painted
    SnapshotButton            m_snapBtn;
    CpuReadout                m_cpu;            // the plugin's processing cost
    std::unique_ptr<juce::FileChooser> m_chooser;   // the open Save PNG or Export CSV dialog
    std::unique_ptr<AboutButton> m_infoBtn;
    std::unique_ptr<ScopeAbout>  m_about;
    HeadlineHelp              m_headlineHelp;    // over the finding and supporting line
    ScopeExplain              m_explain;         // what the headline means, when asked
    help::TermSpots           m_headlineTerms;   // the jargon the headline drew, for its tooltips
    std::unique_ptr<juce::TooltipWindow> m_tooltips;   // shows every control's tooltip
    juce::SharedResourcePointer<update::Checker> m_updates;   // the process's one check

    juce::String m_setupWarning;   // a setup problem to fix, or empty
    bool         m_sizeApplied = false;
    int          m_tick = 0;
    bool         m_knobDragging = false, m_editPending = false;   // one note per drag
    void         projectEdited();
    int          m_shownTab = -1;
    text::Frame  m_wasFrame = text::Frame::none;   // frameKind() at the last tick
    text::Louder m_louder = text::Louder::neither; // the louder side, with hysteresis
    text::Match  m_match;                          // the match it was decided from
    int          m_frameChanges = 0;
    headline::HeadlineHold     m_headline;               // the verdict on screen
    PostTabs::SummarySource    m_headlineSource;         // what it is a verdict of
    std::function<double()>    m_headlineClock = [] { return juce::Time::getMillisecondCounterHiRes(); };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScopeFrame)
};
} // namespace scope
