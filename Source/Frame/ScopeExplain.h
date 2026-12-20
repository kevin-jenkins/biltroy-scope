/*
  ==============================================================================
    Biltroy Scope  -  Frame/ScopeExplain.h

    "What does this mean?" for the headline.

    - HeadlineHelp: a button over the headline's finding and supporting line.
      Hovering it shows the explanation as a tooltip (or, over a dotted word
      of jargon, that word's one line); clicking it, or Enter or Space on it,
      opens the explanation.
    - ScopeExplain: the explanation, a card under the headline with the
      paragraph for the verdict on show and a "More in the manual" link to its
      section. It follows About's pattern: it holds the keyboard while it
      shows (focus on its close button, Tab only among its own controls),
      Escape or a click outside the card closes it, closing hands the focus
      back to the headline if it was opened from the keyboard, and screen
      readers hear it as a dialog with the paragraph as its description.

    The words come from Post/HelpText.h; the frame says which topic is on
    show, and the card follows it while it stays open.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Theme/ScopeTheme.h"
#include "Post/HelpText.h"

namespace scope
{
class HeadlineHelp : public juce::Button
{
public:
    HeadlineHelp() : juce::Button (help::kExplainTitle)
    {
        setTitle (help::kExplainTitle);
        setMouseClickGrabsKeyboardFocus (false);   // a click leaves Space and Enter to the host
        setWantsKeyboardFocus (true);
    }

    // The tooltip at a point in this button: a term's line there, else the
    // explanation. Set by the frame, which knows where it drew the words.
    std::function<juce::String (juce::Point<float>)> tipAt;
    juce::String getTooltip() override
    {
        return tipAt != nullptr ? tipAt (getMouseXYRelative().toFloat()) : juce::String();
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        namespace tk = ::biltroy::theme;
        const auto b = getLocalBounds().toFloat().reduced (0.5f);
        // An outline only, so the words under it keep their contrast.
        const bool focused = hasKeyboardFocus (false);
        if (! (over || down || focused)) return;
        g.setColour (theme::colour (focused ? tk::colour::text::cursor : tk::colour::surface::hairline));
        g.drawRoundedRectangle (b, (float) tk::size::radiusControl, (float) tk::size::hairline);
    }
};

class ScopeExplain : public juce::Component
{
public:
    static constexpr int kCardMaxW = 480, kPad = 18, kTitleH = 18, kGap = 10, kLinkH = 28, kCloseSize = 28;

    ScopeExplain()
    {
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        setTitle (help::kExplainTitle);
        m_close.onClick = [this] { close(); };
        addAndMakeVisible (m_close);
        m_link.onClick = [this] { launch (juce::URL (help::manualLink (m_topic))); };
        addAndMakeVisible (m_link);
    }

    // The topic on show: its paragraph and its manual section.
    void setTopic (help::Topic t)
    {
        if (t == m_topic) return;
        m_topic = t;
        m_link.setTooltip (help::manualLink (t));
        resized();
        repaint();
    }
    help::Topic topic() const { return m_topic; }
    juce::String text() const { return help::explainer (m_topic).text; }
    juce::URL linkUrl() const { return juce::URL (help::manualLink (m_topic)); }

    // Where the card goes: under this area (the headline), from its left edge.
    void setAnchor (juce::Rectangle<int> under) { m_anchor = under; resized(); }

    void open (bool byKeyboard)
    {
        m_byKeyboard = byKeyboard;
        setVisible (true);
        toFront (false);
        if (isShowing()) m_close.grabKeyboardFocus();
    }
    void close()
    {
        if (! isVisible()) return;
        setVisible (false);
        if (onClosed) onClosed (m_byKeyboard);
    }
    std::function<void (bool byKeyboard)> onClosed;
    // How the link opens (a seam: tests stand in for the browser).
    std::function<bool (const juce::URL&)> launch = [] (const juce::URL& u) { return u.launchInDefaultBrowser(); };

    juce::Rectangle<int> cardBounds() const
    {
        const int w = juce::jmin (kCardMaxW, getWidth() - m_anchor.getX() - kPad);
        return { m_anchor.getX(), m_anchor.getBottom() + 4, juce::jmax (0, w), cardHeight (w) };
    }

    // Test seams.
    juce::Button& closeButtonForTest() { return m_close; }
    juce::Button& linkButtonForTest()  { return m_link; }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Handler : juce::AccessibilityHandler
        {
            explicit Handler (ScopeExplain& e) : juce::AccessibilityHandler (e, juce::AccessibilityRole::dialogWindow), ex (e) {}
            juce::String getTitle() const override       { return ex.getTitle(); }
            juce::String getDescription() const override { return ex.text(); }
            ScopeExplain& ex;
        };
        return std::make_unique<Handler> (*this);
    }

    void paint (juce::Graphics& g) override
    {
        namespace tk = ::biltroy::theme;
        const auto card = cardBounds();
        g.setColour (theme::colour (tk::colour::surface::tooltip));
        g.fillRoundedRectangle (card.toFloat(), (float) tk::size::radiusControl);
        g.setColour (theme::colour (tk::colour::surface::hairline));
        g.drawRoundedRectangle (card.toFloat().reduced (0.5f), (float) tk::size::radiusControl, (float) tk::size::hairline);

        auto c = card.reduced (kPad);
        g.setColour (theme::colour (tk::colour::text::secondary));
        g.setFont (theme::font (tk::font::question));
        g.drawText (help::kExplainTitle, c.removeFromTop (kTitleH).withTrimmedRight (kCloseSize), juce::Justification::centredLeft, true);
        c.removeFromTop (kGap);
        paragraph (c.getWidth()).draw (g, c.removeFromTop (paragraphHeight (c.getWidth())).toFloat());
    }

    void resized() override
    {
        const auto card = cardBounds();
        m_close.setBounds (card.getRight() - kCloseSize - 6, card.getY() + 6, kCloseSize, kCloseSize);
        const int lw = theme::textWidth (theme::font (::biltroy::theme::font::body), help::kMoreInManual) + 8;
        m_link.setBounds (card.getX() + kPad - 4, card.getBottom() - kPad - kLinkH + 6, lw, kLinkH);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! cardBounds().contains (e.getPosition())) close();
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { close(); return true; }
        return false;
    }

private:
    juce::TextLayout paragraph (int width) const
    {
        namespace tk = ::biltroy::theme;
        juce::AttributedString a;
        a.append (text(), theme::font (tk::font::body), theme::colour (tk::colour::text::primary));
        a.setLineSpacing (3.0f);
        juce::TextLayout l;
        l.createLayout (a, (float) juce::jmax (1, width));
        return l;
    }
    int paragraphHeight (int width) const { return (int) std::ceil (paragraph (width).getHeight()); }
    int cardHeight (int w) const
    {
        const int inner = w - 2 * kPad;
        return 2 * kPad + kTitleH + kGap + paragraphHeight (inner) + kGap + kLinkH - 6;
    }

    // "More in the manual": brand text, underlined when hovered or focused.
    class LinkButton : public juce::Button
    {
    public:
        LinkButton() : juce::Button (help::kMoreInManual) { setWantsKeyboardFocus (true); }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            namespace tk = ::biltroy::theme;
            g.setColour (theme::colour (tk::colour::accent::brand));
            g.setFont (theme::font (tk::font::body));
            const auto b = getLocalBounds().reduced (4, 0);
            g.drawText (getName(), b, juce::Justification::centredLeft, false);
            if (over || down || hasKeyboardFocus (false))
                g.fillRect (b.getX(), b.getCentreY() + 8, juce::jmin (b.getWidth(), theme::textWidth (theme::font (tk::font::body), getName())), 1);
        }
    };
    class CloseButton : public juce::Button
    {
    public:
        CloseButton() : juce::Button ("Close") { setTooltip ("Close"); setWantsKeyboardFocus (true); }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            namespace tk = ::biltroy::theme;
            const auto b = getLocalBounds().toFloat().reduced (9.0f);
            g.setColour (theme::colour ((over || down || hasKeyboardFocus (false)) ? tk::colour::text::primary
                                                                                  : tk::colour::text::secondary));
            juce::Path x;
            x.addLineSegment ({ b.getTopLeft(), b.getBottomRight() }, tk::stroke::icon);
            x.addLineSegment ({ b.getBottomLeft(), b.getTopRight() }, tk::stroke::icon);
            g.fillPath (x);
        }
    };

    help::Topic m_topic = help::Topic::none;
    juce::Rectangle<int> m_anchor;
    bool m_byKeyboard = false;
    CloseButton m_close;
    LinkButton  m_link;
};
} // namespace scope
