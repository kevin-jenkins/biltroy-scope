/*
  ==============================================================================
    Biltroy Scope  -  Frame/FrameText.h

    What the frame's headline and setup warning say, and whether Scope is
    changing what you hear, as pure functions of what the processor and the
    tabs report. The frame gathers the facts and draws; the wording and its
    order of precedence live here, where they are tested without a window.
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <cmath>
#include "Theme/ScopeTheme.h"
#include "Post/Names.h"
#include "Post/HelpText.h"
#include "Transport/SharedMemoryBlock.h"

namespace scope::text
{
// The loudness match as shown, to 0.1 dB, so the readout, the headline and
// the amber agree: under 0.05 dB is 0.0, never "-0.0".
inline float shownDb (float db)
{
    const float r = std::round (db * 10.0f) / 10.0f;
    return r == 0.0f ? 0.0f : r;
}

// The loudness match from one read, to 0.1 dB.
struct Match
{
    bool valid = false, inForce = false;        // a match now; one still applied
    float validDb = 0.0f, inForceDb = 0.0f;     // to 0.1 dB, 0 when there is none
    float inForceRawDb = 0.0f;                  // unrounded, for the hysteresis
    bool drop() const { return inForce && ! valid; }   // left behind: measuring again
};

// The processor's readout (NaN: none) as a Match.
inline Match matchFrom (float valid, float inForce)
{
    Match m;
    m.valid   = ! std::isnan (valid);
    m.inForce = ! std::isnan (inForce);
    m.validDb   = m.valid   ? shownDb (valid)   : 0.0f;
    m.inForceDb = m.inForce ? shownDb (inForce) : 0.0f;
    m.inForceRawDb = m.inForce ? inForce : 0.0f;
    return m;
}

// A setup problem the processor reports. `prepared`: the host has given a
// sample rate (before that, a version clash can't be told yet).
struct SetupFacts
{
    bool prepared = false, versionClash = false, secondPre = false;
    bool hostBlockTooLarge = false, pluginOutputInvalid = false;
};

// The setup problem to fix first, or empty. A version clash first: nothing
// else can work until it is fixed.
inline juce::String setupWarning (const SetupFacts& f)
{
    if (f.prepared && f.versionClash) return Names::kVersionClash;
    if (f.secondPre)                  return Names::kTwoPres;
    if (f.hostBlockTooLarge)
        return Names::kHostBlockTooLarge + juce::String (scope::kMaxSamples)
             + Names::kHostBlockTooLargeFix;
    if (f.pluginOutputInvalid)        return Names::kPluginOutputInvalid;
    return {};
}

// Which side the match turns down, as the window shows it. The
// short-term match wobbles by a tenth of a dB or so; were the window to follow
// its sign, After's frame and the line would flicker when the two sides are
// about as loud. So a side counts as the louder only once the unrounded match
// is kLouderOnDb or more, and stays it while the match is more than
// kLouderOffDb: a band of 0.2 dB, twice the wobble. kLouderOffDb is no lower
// than where shownDb() rounds to 0.0, so the line never says "turned down
// 0.0 dB". Between, the two are
// about as loud: "the same loudness". The engine still applies the match
// itself, a turn far below what anyone hears.
enum class Louder { neither, after, before };
inline constexpr float kLouderOnDb  = 0.25f;   // unrounded: shown as 0.2 or 0.3
inline constexpr float kLouderOffDb = 0.05f;   // unrounded: above it, shown as 0.1 or more
static_assert (kLouderOffDb >= 0.05f, "a held side is shown as at least 0.1 dB");
static_assert (kLouderOnDb - kLouderOffDb >= 0.199f, "a band of twice the 0.1 dB wobble");

// The next tick's louder side, from the last and the match in force
// (Post minus Pre: above 0, After is the louder).
inline Louder nextLouder (Louder was, const Match& m)
{
    if (! m.inForce) return Louder::neither;
    const float raw = m.inForceRawDb;
    if (raw >=  kLouderOnDb) return Louder::after;
    if (raw <= -kLouderOnDb) return Louder::before;
    if (was == Louder::after  && raw >  kLouderOffDb) return Louder::after;
    if (was == Louder::before && raw < -kLouderOffDb) return Louder::before;
    return Louder::neither;
}

// What may be changing what you hear, as the engine reports it.
struct Monitor
{
    bool stimulusActive = false;   // a test signal asked for
    bool preActive = false;        // a Pre is there to play it
    bool nullListening = false, nullActive = false;   // Null's difference asked for; the null running
    bool nonRealtime = false;      // an offline render
    bool hostBypassed = false;     // the host bypasses Scope
    bool bypassOn = false, matchOn = false;   // the title bar's Bypass and Match
    Match match;
    Louder louder = Louder::neither;   // nextLouder(), held by the window from tick to tick
};

// Match is turning your plugin down: it is the louder, by the match in force,
// with a Pre sending to match to.
// A dropped match still turns it down while a new one is measured: that shows
// whatever the latch says, or the line would hide why.
inline bool turnedDown (const Monitor& m)
{
    return m.matchOn && m.preActive && (m.louder == Louder::after || (m.match.drop() && m.match.inForceDb > 0.0f));
}

// Bypass or Match is changing what you hear, as the engine plays it: Bypass
// always; Match alone only while it turns your plugin down. Never offline, nor
// with the host bypassing Scope, and the difference wins.
inline bool compareHeard (const Monitor& m)
{
    if (m.nonRealtime || m.hostBypassed || (m.nullListening && m.nullActive)) return false;
    return m.bypassOn || turnedDown (m);
}

// Null's difference is what you hear: asked for, on its tab, in real time,
// the host not bypassing Scope. Null's Solo button fills amber on it.
inline bool differenceHeard (const Monitor& m)
{
    return m.nullListening && m.nullActive && ! m.nonRealtime && ! m.hostBypassed;
}

// What is heard, not only what was asked for: a test signal plays only while
// a Pre is there to play it, and the difference only while the null runs, in
// real time, with the host not bypassing Scope. These replace your audio:
// amber. Bypass and Match are a choice to listen, not a hazard: they have
// their own calmer frame (frameFor).
inline bool replacingAudio (const Monitor& m)
{
    const bool signal = m.stimulusActive && m.preActive;
    return signal || differenceHeard (m);
}

// The window's frame. Amber while a test signal or the difference
// replaces your audio. The calmer Compare while Bypass or Match changes what
// you hear, so neither can be left on by accident. Match with nothing to turn
// down is the plain output: no frame.
enum class Frame { none, compare, warning };
inline Frame frameFor (const Monitor& m)
{
    if (replacingAudio (m)) return Frame::warning;
    if (compareHeard (m))   return Frame::compare;
    return Frame::none;
}

// The showing tab's verdict: a sentence (its clauses split by "  -  ") and
// the one number that answers its question, empty while there is none.
struct Verdict
{
    juce::String text, heroLabel, heroValue, heroUnit;
    bool warn = false;             // a result worth acting on: its subline says so in the warning colour
    juce::String next;             // what to do about it, after the supporting line
    help::Topic topic = help::Topic::none;   // what "What does this mean?" explains
    bool heroInText = false;       // the sentence gives the number too: they change together

    bool operator== (const Verdict& o) const
    {
        return text == o.text && heroLabel == o.heroLabel && heroValue == o.heroValue
            && heroUnit == o.heroUnit && warn == o.warn && next == o.next && topic == o.topic
            && heroInText == o.heroInText;
    }
    bool operator!= (const Verdict& o) const { return ! (*this == o); }
};

struct HeadlineFacts
{
    juce::String setupWarning;     // from setupWarning(), or empty
    Monitor monitor;
    juce::String tabQuestion;      // the showing tab's question
    Verdict verdict;               // the showing tab's verdict and its number
    juce::String delayNote;        // the plugin's delay, once a Pre is found
};

// What the headline says. warn: a test signal or the difference replaces
// what you hear (amber). compare: Bypass or Match does. setup: a setup
// problem to fix. sublineWarn: the verdict is worth acting on.
struct Headline
{
    juce::String question, finding, subline, heroLabel, heroValue, heroUnit, status;
    juce::String next;   // the subline's last part, what to do: kept whole when the line is cut
    bool warn = false, compare = false, setup = false, sublineWarn = false;
};

inline const juce::String& bullet()
{
    static const juce::String b = juce::String::fromUTF8 ("\xe2\x97\x8f  ");
    return b;
}

inline const char* const kMeasuringAgain = "the level changed: measuring again";

// Bypass's line: what you hear with it on (the audio before everything between
// the two Scopes, one plugin or a whole chain), and at what level.
inline juce::String bypassLine (const Monitor& h)
{
    const auto& dot = theme::separatorDot();
    const auto& m = h.match;
    const auto head   = bullet() + "Bypass on" + dot;
    const auto silent = head + "silent" + dot;
    if (! h.preActive)           return silent + "the first Scope isn't sending";
    if (h.matchOn && ! m.valid)  return silent + (m.drop() ? kMeasuringAgain : "until the loudness is measured");
    const auto hearing = head + "hearing the audio before your plugin" + dot;
    if (! h.matchOn)                return hearing + "not matched";
    if (h.louder != Louder::before) return hearing + "as loud as with it";
    return hearing + "turned down " + juce::String (std::abs (m.validDb), 1) + " dB to match it";
}

// Match's line, with Bypass off: by how much it turns your plugin down.
inline juce::String matchLine (const Monitor& h)
{
    const auto& m = h.match;
    return bullet() + "Match on: playing " + juce::String (m.inForceDb, 1) + " dB quieter than your plugin"
         + (m.drop() ? theme::separatorDot() + kMeasuringAgain : juce::String());
}

// The line while Bypass or Match changes what you hear (compareHeard).
inline juce::String compareLine (const Monitor& h) { return h.bypassOn ? bypassLine (h) : matchLine (h); }

// The line while a test signal or the difference replaces what you hear.
inline juce::String replacingLine (const Monitor& h)
{
    return bullet() + (h.stimulusActive && h.preActive ? "Test signal playing" : "Listening to the difference")
         + theme::separatorDot() + "your audio is replaced until you stop or leave this tab";
}

// The question line, and whether it warns or asks for a fix.
inline void putQuestion (Headline& t, const HeadlineFacts& f)
{
    const auto& dot = theme::separatorDot();
    if (f.setupWarning.isNotEmpty())
    {
        // First: it explains why a signal asked for may not play. Not amber:
        // amber only ever means Scope is changing what you hear (the frame
        // still says so while it does).
        t.question = bullet() + "Check your setup" + dot + f.setupWarning;
        t.setup = true;
    }
    else if (replacingAudio (f.monitor))
    {
        t.question = replacingLine (f.monitor);
        t.warn = true;
    }
    else if (compareHeard (f.monitor))
    {
        t.question = compareLine (f.monitor);
        t.compare = true;
    }
    else
        t.question = f.tabQuestion;
}

// The verdict's first clause is the finding; the rest supports it, and
// what to do about it comes last.
inline void putVerdict (Headline& t, const Verdict& s)
{
    const juce::String sep ("  -  ");
    t.finding   = s.text.upToFirstOccurrenceOf (sep, false, false);
    t.subline   = s.text.fromFirstOccurrenceOf (sep, false, false).replace (sep, theme::separatorDot());
    if (s.next.isNotEmpty())
        t.subline = t.subline.isEmpty() ? s.next : t.subline + theme::separatorDot() + s.next;
    t.heroLabel = s.heroLabel.toUpperCase();
    t.heroValue = s.heroValue;
    t.heroUnit  = s.heroUnit;
    t.sublineWarn = s.warn;
    t.next = s.next;
}

// The subline in `width` px: whole if it fits; otherwise the supporting part
// is cut (drawn with an ellipsis in supportW) so that what to do still shows.
struct SublineParts
{
    juce::String support, tail;   // tail: the separator and the next step, or empty
    int supportW = 0;
};

inline SublineParts sublineParts (const juce::Font& f, const Headline& t, int width)
{
    if (t.next.isEmpty() || theme::textWidth (f, t.subline) <= width)
        return { t.subline, {}, width };
    const bool alone = t.subline == t.next;
    const juce::String tail = alone ? t.next : theme::separatorDot() + t.next;
    return { t.subline.dropLastCharacters (tail.length()), tail, juce::jmax (0, width - theme::textWidth (f, tail)) };
}

inline Headline headline (const HeadlineFacts& f)
{
    Headline t;
    putQuestion (t, f);
    putVerdict (t, f.verdict);
    t.status = f.monitor.preActive ? f.delayNote : juce::String (Names::kSearching);
    return t;
}
} // namespace scope::text
