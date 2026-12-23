// Guidance that explains itself, through Scope's own window: the headline's
// "What does this mean?" for every tab and mode, the jargon it marks and the
// tooltips that explain it, and that the words fit the smallest window.

#include "doctest.h"
#include "view_rig.h"
#include "test_window.h"
#include "waits.h"
#include "Frame/ScopeFrame.h"
#include "Frame/ScopeExplain.h"
#include "Frame/ScopeAbout.h"
#include "Post/HelpText.h"
#include "Theme/ScopeTheme.h"
#include "BiltroyThemeTokens.h"

namespace
{
namespace tk = biltroy::theme;
using Tabs = PostTabIds;
using help::Topic;

juce::MouseEvent clickAt (juce::Component& c, juce::Point<int> at)
{
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), {}, 0.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), at.toFloat(), juce::Time::getCurrentTime(), 1, false);
}

juce::String manual (const char* anchor) { return juce::String (help::kManualUrl) + "#" + anchor; }

// Opens the explanation from the headline, as a click does; what it shows.
scope::ScopeExplain& openExplain (scope::ScopeFrame& f)
{
    f.tickForTest();
    f.headlineHelpForTest().onClick();
    auto& ex = f.explainForTest();
    REQUIRE (ex.isVisible());
    return ex;
}

// The URL the "More in the manual" link opens.
juce::String linkOpened (scope::ScopeExplain& ex)
{
    juce::String opened;
    ex.launch = [&opened] (const juce::URL& u) { opened = u.toString (true); return true; };
    ex.linkButtonForTest().onClick();
    return opened;
}

// Output follows input 1:1 from -60 dB: no compression.
PostProcessor::TransferResult straightCurve()
{
    using E = scope::TransferEngine;
    PostProcessor::TransferResult t {};
    for (int b = 0; b < E::kBins; ++b)
        if (const float in = E::kMinDb + (float) b * E::kBinW; in >= -60.0f)
        {
            t.outDb[E::AllWindows][(size_t) b] = in;
            t.valid[E::AllWindows][(size_t) b] = true;
        }
    return t;
}
} // namespace

TEST_CASE ("Guidance UI: every tab's headline explains itself, and links to its section of the manual")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    auto& tabs = f.contentForTest();
    struct Want { int tab; Topic topic; const char* anchor; };
    // Nothing measured yet: each tab says what it measures.
    for (const auto& w : { Want { Tabs::TabSpectrum,     Topic::toneIntro,        "tone" },
                           Want { Tabs::TabDynamics,     Topic::dynamicsIntro,    "dynamics" },
                           Want { Tabs::TabOscilloscope, Topic::waveformIntro,    "waveform" },
                           Want { Tabs::TabStereo,       Topic::stereoIntro,      "stereo" },
                           Want { Tabs::TabNull,         Topic::nullIntro,        "null" },
                           Want { Tabs::TabHarmonics,    Topic::harmonicsIntro,   "harmonics" },
                           Want { Tabs::TabLinear,       Topic::eqIntro,          "eq-curve" },
                           Want { Tabs::TabTransfer,     Topic::compressionIntro, "compression" },
                           Want { Tabs::TabEnvelope,     Topic::attackIntro,      "attack-release" },
                           Want { Tabs::TabThd,          Topic::distortionIntro,  "distortion" } })
    {
        CAPTURE (w.tab);
        tabs.switchTab (w.tab);
        auto& ex = openExplain (f);
        if (w.tab != Tabs::TabStereo)   // a mono rig: Stereo has its verdict already
            CHECK (ex.topic() == w.topic);
        CHECK (ex.topic() == f.shownTopicForTest());
        CHECK (ex.text() == help::explainer (ex.topic()).text);
        CHECK (ex.text().isNotEmpty());
        CHECK (linkOpened (ex) == manual (w.anchor));
        ex.closeButtonForTest().onClick();
        CHECK_FALSE (ex.isVisible());
    }

    // A tab's other modes have their own words and sections.
    tabs.switchTab (Tabs::TabHarmonics);
    tabs.setHarmonicsShape (scope::ToneSmpte);
    {
        auto& ex = openExplain (f);
        CHECK (ex.topic() == Topic::imdIntro);
        CHECK (linkOpened (ex) == manual ("imd"));
        ex.close();
    }
    tabs.setHarmonicsShape (scope::ToneSine);
    tabs.harmonicsView().setScanMode (true);
    {
        auto& ex = openExplain (f);
        CHECK (ex.topic() == Topic::aliasScan);
        CHECK (linkOpened (ex) == manual ("harmonics"));
        ex.close();
    }
    tabs.harmonicsView().setScanMode (false);
    tabs.switchTab (Tabs::TabLinear);
    tabs.linearView().setCurvesForTest (LinearView::CurvesLevels);
    {
        auto& ex = openExplain (f);
        CHECK (ex.topic() == Topic::byLevelIntro);
        CHECK (linkOpened (ex) == manual ("by-level"));
        ex.close();
    }
    tabs.linearView().setCurvesForTest (LinearView::CurvesOne);
    tabs.switchTab (Tabs::TabThd);
    tabs.setDistortionMode (scope::DistortionMode::Kernels);
    {
        auto& ex = openExplain (f);
        CHECK (ex.topic() == Topic::kernels);
        CHECK (linkOpened (ex) == manual ("distortion"));
        ex.close();
    }
}

TEST_CASE ("Guidance UI: the explanation is the verdict's, and follows the headline while open")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    auto& tabs = f.contentForTest();
    tabs.switchTab (Tabs::TabTransfer);
    auto& ex = openExplain (f);
    CHECK (ex.topic() == Topic::compressionIntro);

    // A curve comes in while it's open: it explains that verdict once the
    // headline shows it, and not before.
    f.skipHeadlineHoldForTest();
    tabs.transferView().setTransferForTest (straightCurve());
    tabs.refreshHeadlineForTest();   // a tick would read the processor's curve over it
    f.followVerdictForTest();
    CHECK (ex.topic() == Topic::compressionIntro);   // the new verdict waits in the hold
    f.syncHeadlineForTest();
    f.followVerdictForTest();
    REQUIRE (ex.isVisible());
    CHECK (ex.topic() == Topic::compressionNone);
    CHECK (ex.text() == help::explainer (Topic::compressionNone).text);
    CHECK (linkOpened (ex) == manual ("compression"));
    // The headline says it to a screen reader too.
    CHECK (f.headlineHelpForTest().getDescription() == ex.text());

    // And another tab's, when the headline moves there.
    tabs.switchTab (Tabs::TabEnvelope);
    f.tickForTest();
    CHECK (ex.isVisible());
    CHECK (ex.topic() == f.shownTopicForTest());
    CHECK (help::manualLink (ex.topic()) == manual ("attack-release"));
}

TEST_CASE ("Guidance UI: the explanation closes by its button, Escape and a click outside, and fits the smallest window")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    f.setSize (tk::size::windowMinW, tk::size::windowMinH);
    auto& ex = openExplain (f);

    // Under the headline, inside the window, whichever paragraph it holds.
    for (int t = 1; t < (int) Topic::count; ++t)
    {
        CAPTURE (t);
        ex.setTopic ((Topic) t);
        const auto card = ex.cardBounds();
        CHECK (f.getLocalBounds().contains (card));
        CHECK (card.getY() >= f.layoutForTest().subline.getBottom());
        CHECK (card.contains (ex.linkButtonForTest().getBounds()));
        CHECK (card.contains (ex.closeButtonForTest().getBounds()));
    }

    CHECK (ex.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (ex.isVisible());

    // Outside the card nothing of it takes the mouse: a click there reaches
    // what's under it, and (heard as every click is, while it shows) closes it.
    openExplain (f);
    const auto outside = ex.cardBounds().getBottomRight() + juce::Point<int> (10, 10);
    CHECK_FALSE (ex.hitTest (outside.x, outside.y));
    CHECK (f.getComponentAt (outside) != &ex);
    auto& tabs = f.contentForTest();
    ex.mouseDown (clickAt (tabs, tabs.getLocalPoint (&f, outside)));
    CHECK_FALSE (ex.isVisible());

    openExplain (f);
    CHECK (ex.hitTest (ex.cardBounds().getCentreX(), ex.cardBounds().getCentreY()));
    ex.mouseDown (clickAt (ex, ex.cardBounds().getCentre()));
    CHECK (ex.isVisible());   // a click on the card leaves it open
    // The headline is its opener: a click there toggles it, not an outside click.
    auto& head = f.headlineHelpForTest();
    ex.mouseDown (clickAt (head, { 2, 2 }));
    CHECK (ex.isVisible());
    head.onClick();
    CHECK_FALSE (ex.isVisible());
    openExplain (f);
    ex.closeButtonForTest().onClick();
    CHECK_FALSE (ex.isVisible());

    // About takes over from it.
    openExplain (f);
    f.aboutButtonForTest().onClick();
    CHECK_FALSE (ex.isVisible());
    CHECK (f.aboutForTest().isVisible());
}

TEST_CASE ("Guidance UI: in a real window the explanation keeps the keyboard, and a screen reader hears it as a dialog")
{
    scopetest::ScopeRig r;
    auto& f = r.openPost();
    auto& e = *r.e;
    scopetest::TestWindow w (e);
    auto& ex = f.explainForTest();
    auto& head = f.headlineHelpForTest();
    auto pressKey = [&e] (juce::KeyPress k) { REQUIRE (e.getPeer() != nullptr); return e.getPeer()->handleKeyPress (k); };

    CHECK (head.getTitle() == help::kExplainTitle);
    CHECK (head.getWantsKeyboardFocus());

    // From the keyboard: Enter on the headline opens it, focus on its close
    // button; Tab stays inside; Escape closes and hands the focus back.
    head.grabKeyboardFocus();
    REQUIRE (head.hasKeyboardFocus (false));
    CHECK (pressKey (juce::KeyPress (juce::KeyPress::returnKey)));
    scopetest::pumpMessages (50);   // a button's click comes as a message
    REQUIRE (ex.isVisible());
    CHECK (ex.closeButtonForTest().hasKeyboardFocus (false));
    for (int i = 0; i < 4; ++i)
    {
        pressKey (juce::KeyPress (juce::KeyPress::tabKey));
        REQUIRE (juce::Component::getCurrentlyFocusedComponent() != nullptr);
        CHECK (ex.isParentOf (juce::Component::getCurrentlyFocusedComponent()));
    }
    CHECK (pressKey (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (ex.isVisible());
    CHECK (head.hasKeyboardFocus (false));

    // A screen reader hears a dialog with the paragraph, and only it.
    head.onClick();
    auto h = ex.createAccessibilityHandler();
    REQUIRE (h != nullptr);
    CHECK (h->getRole() == juce::AccessibilityRole::dialogWindow);
    CHECK (h->getTitle() == help::kExplainTitle);
    CHECK (h->getDescription() == ex.text());
    CHECK_FALSE (f.contentForTest().isAccessible());
    ex.close();
    CHECK (f.contentForTest().isAccessible());
    CHECK_FALSE (f.tooltipWindowForTest().isAccessible());   // a tooltip never joins the reader's tree

    // Opened with the mouse it leaves the keyboard where it was (Space and
    // Enter stay the host's), and closing doesn't take it.
    f.aboutButtonForTest().grabKeyboardFocus();
    auto* before = juce::Component::getCurrentlyFocusedComponent();
    REQUIRE (before == &f.aboutButtonForTest());
    head.onClick();
    REQUIRE (ex.isVisible());
    CHECK (juce::Component::getCurrentlyFocusedComponent() == before);
    ex.close();
    CHECK (juce::Component::getCurrentlyFocusedComponent() == before);
}

TEST_CASE ("Guidance UI: jargon in the headline is underlined, and hovering it says what it means")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    auto& tabs = f.contentForTest();
    tabs.switchTab (Tabs::TabThd);
    tabs.setDistortionMode (scope::DistortionMode::Kernels);   // "... the kernels are solved from its harmonics"
    f.tickForTest();
    const auto shot = f.createComponentSnapshot (f.getLocalBounds());   // paints: the spots are where it drew
    juce::ignoreUnused (shot);

    const auto& spots = f.headlineTermsForTest().spots();
    REQUIRE (spots.size() == 1);
    CHECK (spots[0].term == help::Term::kernels);
    CHECK (f.layoutForTest().subline.toFloat().contains (spots[0].area.getCentre()));

    // The headline's tooltip: the term's line over it, the explanation elsewhere.
    auto& head = f.headlineHelpForTest();
    REQUIRE (head.tipAt != nullptr);
    const auto at = spots[0].area.getCentre() - head.getPosition().toFloat();
    CHECK (head.tipAt (at) == help::tipFor (help::Term::kernels));
    CHECK (head.tipAt ({ 2.0f, 2.0f }) == help::explainer (Topic::kernels).text);

    // Scope shows tooltips at all: a window for them, in the theme.
    auto& tw = f.tooltipWindowForTest();
    CHECK (tw.getParentComponent() == &f);
    CHECK (tw.findColour (juce::TooltipWindow::backgroundColourId)
           == scope::theme::colour (tk::colour::surface::tooltip));
}

TEST_CASE ("Guidance UI: the dock's jargon buttons say what their words mean")
{
    scopetest::PostRig r;
    auto& tabs = r.frame().contentForTest();
    auto& shape = tabs.harmonicsView().shapeSegments();
    CHECK (shape.buttonForTest (1).getTooltip().contains (help::tipFor (help::Term::smpte)));
    CHECK (shape.buttonForTest (1).getTooltip().contains (help::tipFor (help::Term::intermodulation)));
    CHECK (shape.buttonForTest (2).getTooltip().contains (help::tipFor (help::Term::ccif)));
    auto& mode = tabs.thdView().modeSegments();
    CHECK (mode.buttonForTest ((int) scope::DistortionMode::Kernels).getTooltip().contains (help::tipFor (help::Term::hammerstein)));
    auto& band = tabs.harmonicsView().bandButtonForTest (2);   // "20-Nyq"
    CHECK (band.getTooltip().contains (help::tipFor (help::Term::nyquist)));
    CHECK (band.getTooltip().contains (help::tipFor (help::Term::thdn)));
}

TEST_CASE ("Guidance UI: a warning's next step fits the headline at the smallest window")
{
    scopetest::PostRig r;
    auto& f = r.frame();
    f.setSize (tk::size::windowMinW, tk::size::windowMinH);
    auto& tabs = f.contentForTest();
    const auto font = scope::theme::font (tk::font::subline);
    const int room = f.layoutForTest().subline.getWidth();
    auto fits = [&] (const juce::String& line) { CAPTURE (line); CHECK (scope::theme::textWidth (font, line) <= room); };

    // Stereo: the mono loss, with what to do.
    tabs.switchTab (Tabs::TabStereo);
    tabs.stereoView().fillForTest();   // Post loses 4.5 dB in mono
    const auto stereo = tabs.stereoView().summary();
    CHECK (stereo.warn);
    CHECK (stereo.topic == Topic::stereoMonoLoss);
    CHECK (stereo.next == help::next::kNarrowOrPhase);
    fits ("careful: loses 24.0 dB in mono" + scope::theme::separatorDot() + help::next::kNarrowOrPhase);

    // The rest, at their longest.
    const auto& dot = scope::theme::separatorDot();
    const std::vector<juce::String> lines {
             "the tops are being cut off (clipping)" + dot + help::next::kTurnDownOutput,
             "the tone isn't coming through your plugin clearly" + dot + help::next::kCheckPasses,
             "the two tones aren't coming through clearly" + dot + help::next::kCheckPasses,
             "no kernel stands clear of the noise" + dot + help::next::kCheckSweep,
             juce::String (Names::kCurveNotFollowed) + dot + help::next::kLowerDrive,
             "there is no curve to map" + dot + help::next::kCheckMuteOrGate,
             "Pre or Post is on a mono track" + dot + help::next::kStereoOrOne,
             "a gate shut, or Post isn't after your plugin" + dot + "2 of 5 levels read" + dot + help::next::kCheckRouting,
             "output is 12.5 dB quieter" + dot + "firm compression: check the transients still punch",
             "ratio about 12.5:1, like a limiter",
             "ratio about 12.5:1" + dot + "up to 20.5 dB different coming down (slow release or hysteresis)",
             "practically no change, unlikely to be heard on a mix, after a -12.5 dB level match",
             "even - smooth, warm, usually subtle under 1%" + dot + "aliasing -100 dB, above hearing",
             "every band within 1 dB, subtle on a mix" };
    for (const auto& line : lines)
        fits (line);

    // Too long for the line: the supporting part is cut, never what to do.
    scope::text::Headline t;
    scope::text::Verdict v;
    v.text = "Adds mostly the 3rd harmonic  -  aliasing likely audible: 14.2 kHz, below the note, 62 dB below the tone";
    v.warn = true;
    v.next = help::next::kTryOversampling;
    scope::text::putVerdict (t, v);
    REQUIRE (scope::theme::textWidth (font, t.subline) > room);   // the case this is for
    const auto parts = scope::text::sublineParts (font, t, room);
    CHECK (parts.tail == dot + help::next::kTryOversampling);
    CHECK (parts.supportW + scope::theme::textWidth (font, parts.tail) <= room);
    CHECK (parts.supportW > room / 2);
    const auto whole = scope::text::sublineParts (font, t, 4000);
    CHECK (whole.support == t.subline);
    CHECK (whole.tail.isEmpty());

    // The status line's delay note and the setup warning fit their rows.
    const auto legend = scope::theme::font (tk::font::legend);
    CHECK (scope::theme::textWidth (legend, juce::String (Names::kDelayNotFound) + ": " + help::next::kMoreMovement)
           <= f.layoutForTest().status.getWidth());
    const auto question = scope::theme::font (tk::font::question);
    CHECK (scope::theme::textWidth (question, scope::text::bullet() + "Check your setup" + dot + Names::kPluginOutputInvalid)
           <= f.layoutForTest().question.getWidth());
}

TEST_CASE ("Guidance UI: every warning says what to do next")
{
    scopetest::PostRig r;
    auto& tabs = r.frame().contentForTest();
    auto saysNext = [] (const ViewTheme::Summary& s, Topic topic, const char* next)
    {
        CAPTURE (s.text);
        CHECK (s.topic == topic);
        CHECK (s.next == next);
    };

    // Waveform: the output peaks at full scale.
    std::vector<float> pre (960), post (960);
    for (size_t i = 0; i < pre.size(); ++i)
    {
        pre[i]  = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 2.0 * (double) i / 960.0);
        post[i] = juce::jlimit (-1.0f, 1.0f, 4.0f * pre[i]);
    }
    tabs.oscilloscopeView().setSnapshotForTest (pre, post);
    const auto clip = tabs.oscilloscopeView().summary();
    CHECK (clip.warn);
    saysNext (clip, Topic::waveClipping, help::next::kTurnDownOutput);

    // Harmonics and IMD: the tone measured, but nothing read at Post.
    auto& harm = tabs.harmonicsView();
    harm.setToneActive (true);
    PostProcessor::HarmResult hr {};
    hr.frames = 4;
    harm.setResultForTest (hr);
    saysNext (harm.summary(), Topic::harmonicsNoTone, help::next::kCheckPasses);

    auto& imd = tabs.imdView();
    imd.setToneActive (true);
    PostProcessor::ImdResult ir {};
    ir.frames = 4;
    imd.setResultForTest (ir);
    saysNext (imd.summary(), Topic::imdNoTone, help::next::kCheckPasses);

    // Kernels: a sweep solved, nothing clear of the noise, not even the linear one.
    scope::HammersteinKernels k;
    k.valid = true;
    k.order = 3;
    tabs.kernelView().setResultForTest (k);
    saysNext (tabs.kernelView().summary(), Topic::kernelsNone, help::next::kCheckSweep);

    // A plugin that puts out invalid samples: the setup line says what to do.
    CHECK (juce::String (Names::kPluginOutputInvalid).endsWith ("reset or reload it"));
}

TEST_CASE ("Guidance UI: the explanations quote the numbers the verdicts switch at, judged as shown")
{
    auto said = [] (Topic t) { return juce::String (help::explainer (t).text); };
    CHECK (said (Topic::compressionRatio).contains ("Under " + juce::String ((int) TransferView::kFirmRatio) + ":1 is gentle"));
    CHECK (said (Topic::compressionRatio).contains (juce::String ((int) TransferView::kLimiterRatio) + ":1 or more acts like a limiter"));
    CHECK (said (Topic::dynamicsCut).contains ("Under " + juce::String ((int) DynamicsView::kGentleAverageCutDb) + " dB on average"));
    CHECK (said (Topic::dynamicsCut).contains (juce::String ((int) DynamicsView::kFirmPeakCutDb) + " dB or more on peaks"));
    for (auto t : { Topic::harmonicsEven, Topic::harmonicsOdd })
        CHECK (said (t).contains ("Under " + juce::String (juce::roundToInt (HarmonicsView::kSubtleThdPct)) + "%"));
    CHECK (said (Topic::eqFlat).contains ("within " + juce::String (LinearView::kFlatDb, 1) + " dB"));

    // A number shown as 3.0 isn't "under 3".
    CHECK (TransferView::ratioMeaning (2.96) == ", firm");
    CHECK (TransferView::ratioMeaning (2.94) == ", gentle");
    CHECK (TransferView::ratioMeaning (7.96) == ", like a limiter");
    // The sentence shows the average cut in tenths, and the peak cut to the nearest 0.5 dB.
    CHECK (DynamicsView::cutMeaning (-2.96f, -4.0f).isEmpty());
    CHECK (DynamicsView::cutMeaning (-2.94f, -4.0f) == "  -  gentle leveling");
    CHECK (DynamicsView::cutMeaning (-4.0f, -5.76f).contains ("firm"));
    CHECK_FALSE (DynamicsView::cutMeaning (-4.0f, -5.74f).contains ("firm"));

    scopetest::PostRig r;
    auto& harm = r.frame().contentForTest().harmonicsView();
    harm.setToneActive (true);
    PostProcessor::HarmResult hr {};
    hr.frames = hr.preFrames = 16;
    hr.toneHz = 1000.0;
    for (auto* h : { &hr.pre, &hr.post })
    {
        h->amp[0] = 0.5;
        for (auto& b : h->inBand) b = true;
        h->floorDb = -150.0;
    }
    hr.post.amp[1] = 0.5 * 0.00996;
    hr.post.thdPct = 0.996;   // the hero shows 1.00 %
    harm.setResultForTest (hr);
    CAPTURE (harm.summary().text);
    CHECK_FALSE (harm.summary().text.contains ("subtle"));
    hr.post.thdPct = 0.994;   // 0.99 %
    hr.post.amp[1] = 0.5 * 0.00994;
    harm.setToneActive (false);   // a fresh tone: a first judgement, with nothing held
    harm.setToneActive (true);
    harm.setResultForTest (hr);
    CHECK (harm.summary().text.contains ("usually subtle under 1%"));
}

TEST_CASE ("Guidance UI: a term an ellipsis would cut gets no underline or tooltip, by any fraction of a pixel")
{
    // Widths in float, as drawText compares them: rounding to whole pixels
    // hides the sub-pixel window where one platform's metrics cut a line
    // and another's don't.
    const auto font = scope::theme::font (tk::font::subline);
    const juce::String line ("a long line that ends with aliasing");
    juce::GlyphArrangement whole;
    whole.addLineOfText (font, line, 0.0f, 0.0f);
    const float exact = whole.getBoundingBox (0, -1, true).getWidth();
    auto boxesAt = [&] (float w) { return help::termBoxes (font, line, { 0.0f, 0.0f, w, 20.0f }); };
    auto drawnCut = [&] (float w)
    {
        juce::GlyphArrangement cut;
        cut.addCurtailedLineOfText (font, line, 0.0f, 0.0f, w, true);
        return cut.getNumGlyphs() != whole.getNumGlyphs()
            || cut.getGlyph (cut.getNumGlyphs() - 1).getGlyphIndex() != whole.getGlyph (whole.getNumGlyphs() - 1).getGlyphIndex();
    };

    REQUIRE_FALSE (drawnCut (exact + 0.1f));
    const auto fits = boxesAt (exact + 0.1f);
    REQUIRE (fits.size() == 1);
    CHECK (fits[0].term == help::Term::aliasing);

    // Short by less than half a pixel, or more: drawText draws an ellipsis
    // over the end, and the term goes with it.
    for (const float shortBy : { 0.05f, 0.25f, 0.45f, 1.0f, 4.0f })
    {
        CAPTURE (shortBy);
        REQUIRE (drawnCut (exact - shortBy));
        CHECK (boxesAt (exact - shortBy).empty());
    }

    // A term before the cut keeps its mark.
    const juce::String early ("aliasing, then a long tail of words that the ellipsis cuts off");
    const auto marked = help::termBoxes (font, early, { 0.0f, 0.0f, (float) scope::theme::textWidth (font, "aliasing, then a long"), 20.0f });
    REQUIRE (marked.size() == 1);
    CHECK (marked[0].term == help::Term::aliasing);
}
