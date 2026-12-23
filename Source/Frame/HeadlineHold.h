/*
  ==============================================================================
    Biltroy Scope  -  Frame/HeadlineHold.h

    How long the headline keeps a verdict on screen. The tabs rebuild their
    verdict every tick, and a reading near an edge can flip it back and forth;
    the frame shows the verdict through this hold, so a new one waits until it
    is steady and then stays long enough to read. The hold changes only when
    the text updates, never what a tab measured. Pure: the caller passes the
    time in, so tests drive it without a window or a clock.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "FrameText.h"
#include <cstring>

namespace scope::headline
{
// The timings, in milliseconds.
inline constexpr double kVerdictSettleMs   = 1500.0;   // a new verdict is steady this long before it shows
inline constexpr double kVerdictMinShownMs = 3000.0;   // and then stays at least this long
inline constexpr double kWarnSettleMs      =  500.0;   // a warning shows sooner
inline constexpr double kWarnLingerMs      = 3000.0;   // and stays this long after its cause clears
inline constexpr double kSentenceNumbersMs = 1000.0;   // the numbers in a shown sentence refresh this often
inline constexpr double kHeroMs            =  250.0;   // the hero number refreshes this often

// A tab gives a verdict with the name of its hero number (shown or, for a
// while, blank). Without one it is a setup or silence message ("Play some
// audio", "Press Measure", "Measuring..."), which shows at once.
inline bool isVerdict (const text::Verdict& s) { return s.heroLabel.isNotEmpty(); }

// The length of a frequency's unit (" Hz", " kHz") at p, or 0.
inline int frequencyUnitLength (juce::String::CharPointerType p)
{
    for (const char* unit : { " kHz", " Hz" })
        if (juce::String (p).startsWith (unit)) return (int) std::strlen (unit);
    return 0;
}

// What a sentence says with its numbers taken out, so two readings of the
// same verdict match: "Wider by 1.2 dB" and "Wider by 1.4 dB" are one
// verdict, "Wider" and "Narrower" are two. A number written onto letters
// ("2nd", "3rd") names a thing, not an amount, and stays. A frequency's
// unit goes with its number: "near 990 Hz" and "near 1.0 kHz" are one.
inline juce::String verdictKey (const juce::String& text)
{
    juce::String key;
    auto p = text.getCharPointer();
    while (! p.isEmpty())
    {
        if (! juce::CharacterFunctions::isDigit (*p)) { key += *p++; continue; }
        auto end = p;
        while (juce::CharacterFunctions::isDigit (*end) || *end == '.') ++end;
        if (juce::CharacterFunctions::isLetter (*end))
            while (p != end) key += *p++;   // an ordinal: part of the words
        else
        {
            key += '#';
            p = end + frequencyUnitLength (end);
        }
    }
    return key;
}

// The verdict on screen, from the tab's verdict each tick.
class HeadlineHold
{
public:
    // Shows `s` at once: a tab switch or a new view on the same tab, so the
    // old view's text never shows over the new one.
    void reset (const text::Verdict& s, double nowMs)
    {
        show (s, nowMs);
    }

    // The tab's verdict this tick. True if what shows changed.
    bool update (const text::Verdict& candidate, double nowMs)
    {
        const auto before = m_shown;
        if (! isVerdict (candidate))
            show (candidate, nowMs);                      // setup and silence: at once
        else if (sameVerdict (candidate))
        {
            m_pendingKey.clear();                         // a different one, if waiting, starts again
            refreshNumbers (candidate, nowMs);
        }
        else if (due (candidate, nowMs))
            show (candidate, nowMs);                      // else the hero waits with its sentence
        return before != m_shown;
    }

    const text::Verdict& shown() const noexcept { return m_shown; }

private:
    bool sameVerdict (const text::Verdict& c) const
    {
        return isVerdict (m_shown) && c.warn == m_shown.warn && heroMatches (c)
            && verdictKey (c.text) == verdictKey (m_shown.text);
    }

    bool heroMatches (const text::Verdict& c) const
    {
        return c.heroLabel == m_shown.heroLabel && c.heroUnit == m_shown.heroUnit;
    }

    // A different verdict, steady for long enough: a warning soon, its end
    // only after it has lingered, any other once the shown one has been read.
    bool due (const text::Verdict& c, double nowMs)
    {
        const auto key = (c.warn ? "!" : "") + verdictKey (c.text) + "|" + c.heroLabel;
        if (key != m_pendingKey) { m_pendingKey = key; m_pendingSinceMs = nowMs; }
        const double steady = nowMs - m_pendingSinceMs;
        if (c.warn && ! m_shown.warn) return steady >= kWarnSettleMs;
        if (m_shown.warn && ! c.warn) return steady >= kWarnLingerMs;
        if (! isVerdict (m_shown))    return steady >= kVerdictSettleMs;
        return steady >= kVerdictSettleMs && nowMs - m_shownSinceMs >= kVerdictMinShownMs;
    }

    void refreshNumbers (const text::Verdict& c, double nowMs)
    {
        if (nowMs - m_textSinceMs >= kSentenceNumbersMs)
        {
            m_shown.text  = c.text;   // the next step and its topic go with the sentence
            m_shown.next  = c.next;
            m_shown.topic = c.topic;
            m_textSinceMs = nowMs;
            if (c.heroInText) m_shown.heroValue = c.heroValue;
        }
        if (! c.heroInText) refreshHero (c, nowMs);   // else only with the sentence, so the two agree
    }

    // The hero keeps up while it names the same number and both have one.
    void refreshHero (const text::Verdict& c, double nowMs)
    {
        if (! heroMatches (c) || c.heroValue.isEmpty() || m_shown.heroValue.isEmpty()) return;
        if (c.heroValue == m_shown.heroValue) return;   // so a number changed less often than kHeroMs shows at once
        if (nowMs - m_heroSinceMs >= kHeroMs) { m_shown.heroValue = c.heroValue; m_heroSinceMs = nowMs; }
    }

    void show (const text::Verdict& s, double nowMs)
    {
        m_shown = s;
        m_shownSinceMs = m_textSinceMs = m_heroSinceMs = nowMs;
        m_pendingKey.clear();
    }

    text::Verdict m_shown;
    double m_shownSinceMs = 0.0, m_textSinceMs = 0.0, m_heroSinceMs = 0.0;
    juce::String m_pendingKey;   // the verdict waiting to show, steady since m_pendingSinceMs
    double m_pendingSinceMs = 0.0;
};
} // namespace scope::headline
