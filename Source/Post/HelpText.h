/*
  ==============================================================================
    HelpText.h  -  what Scope says to explain itself, in one place.

    - Topic: the family of a tab's verdict ("adds mostly odd harmonics"). Each
      tab's summary() names one; the headline's "What does this mean?" shows
      its paragraph, with a link to its section of the online manual.
    - next: what to do about a warning, appended to the headline's subline.
    - Term: a word of jargon on screen ("THD+N", "<fl"), with the one line a
      tooltip shows for it.

    Plain words for mixers, in American English. Every claim here is one
    Scope can back from what it measures: "usually subtle", not "inaudible".
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace help
{
// Where "More in the manual" goes: a section of this page, by its anchor.
inline constexpr const char* kManualUrl = "https://www.biltroyaudio.com/scope/manual";
inline constexpr const char* kExplainTitle = "What does this mean?";
inline constexpr const char* kMoreInManual = "More in the manual";
inline constexpr const char* kClose = "Close";   // the explanation's close button, to a screen reader and as its tooltip

//==============================================================================
// A verdict's family. `none`: the tab's own intro stands in (PostTabs maps a
// tab to its intro), so a tab that only says "Press Measure" still explains
// what it measures.
enum class Topic : int
{
    none = 0,
    toneIntro, toneSame, toneChanged, toneAdded, toneTooQuiet,
    dynamicsIntro, dynamicsNoDrop, dynamicsCut,
    waveformIntro, waveClipping, waveHardClip, waveRounded, waveSharper, waveUnchanged, waveSilent,
    stereoIntro, stereoSafe, stereoMonoLoss,
    nullIntro, nullDeep, nullSmall, nullClear,
    harmonicsIntro, harmonicsClean, harmonicsEven, harmonicsOdd, harmonicsAliasing, harmonicsNoTone, aliasScan,
    imdIntro, imdClean, imdAdds, imdNoTone,
    eqIntro, eqFlat, eqShape, eqCantMap, byLevelIntro, byLevelSame, byLevelChanges,
    compressionIntro, compressionNone, compressionRatio, compressionLimit,
    attackIntro, attackTimes, attackNoReduction,
    distortionIntro, distortionClean, distortionPeak, distortionFloor, kernels, kernelsNone,
    count
};

// A topic's paragraph and the manual section it belongs to.
struct Explainer
{
    Topic topic;
    const char* anchor;   // the manual's section id, without '#'
    const char* text;
};

// In Topic's order (checked below), so a topic is its own index.
inline constexpr Explainer kExplainers[] = {
    { Topic::none, "", "" },

    { Topic::toneIntro, "tone",
      "Tone compares the sound going into your plugin with the sound coming out, band by band. "
      "Play the part you're mixing: the headline names the bands the plugin turns up or down." },
    { Topic::toneSame, "tone",
      "Every band comes out within 1 dB of how it went in, so the plugin isn't changing the overall tone "
      "of this material. A change this small is subtle: most listeners need a careful A/B to hear it." },
    { Topic::toneChanged, "tone",
      "The bands named come out louder (+) or quieter (-) than they went in. 1 to 2 dB is a gentle move, "
      "like a light EQ touch; 6 dB or more is a big one you'll clearly hear. Check it matches what you set the plugin to do." },
    { Topic::toneAdded, "tone",
      "The plugin puts out sound in these bands where almost none went in, on this channel. On Side, "
      "that usually means it pans or widens; on Left or Right, that it moves sound between the channels." },
    { Topic::toneTooQuiet, "tone",
      "Too little went into this channel in these bands to compare, so there's nothing to judge there yet. "
      "Play material with more in that range, or pick another channel." },

    { Topic::dynamicsIntro, "dynamics",
      "Dynamics shows how much quieter your plugin makes the music, moment to moment: its gain reduction. "
      "Play the part you're mixing to read it." },
    { Topic::dynamicsNoDrop, "dynamics",
      "The output is as loud as the input, so no gain reduction shows. A compressor with make-up gain can still be "
      "working: it turns the peaks down, then the whole sound back up. The Compression tab measures that directly." },
    { Topic::dynamicsCut, "dynamics",
      "This is how far the plugin turns the level down: on average, and the most on peaks. Under 3 dB on "
      "average is gentle leveling; 6 dB or more on peaks is firm compression, so check that the transients still punch." },

    { Topic::waveformIntro, "waveform",
      "Waveform shows the shape of the loudest moment, going in and coming out, lined up for the plugin's delay. "
      "A change of shape is distortion, which you may hear as grit, warmth or punch." },
    { Topic::waveClipping, "waveform",
      "The output reaches 0 dBFS, the top of digital level, so its peaks are cut flat. That's harsh distortion "
      "you can hear on loud parts. Turn down the plugin's output, or the level going into it." },
    { Topic::waveHardClip, "waveform",
      "The peaks come out flattened: hard clipping. It adds loudness and aggression, and on drums it can sound "
      "crunchy or harsh. Back off the drive if it's more than you want." },
    { Topic::waveRounded, "waveform",
      "The peaks come out rounded: soft clipping or saturation. Gently, that adds warmth and glue; pushed hard, "
      "it softens the transients." },
    { Topic::waveSharper, "waveform",
      "The output's peaks are sharper than the input's: the plugin adds edges, as a transient shaper or an "
      "exciter does. It can add snap; too much sounds spiky." },
    { Topic::waveUnchanged, "waveform",
      "The wave keeps its shape: here the plugin changes the level at most, with no distortion you'd see in the "
      "wave. Any change it makes to the tone shows on the Tone tab." },
    { Topic::waveSilent, "waveform",
      "Nothing measurable comes out while the input plays. Check that the plugin isn't muted, set to silence, "
      "or gating this material." },

    { Topic::stereoIntro, "stereo",
      "Stereo compares the width going in with the width coming out, and checks what happens when the sound is "
      "summed to mono, as on a phone or a club system. It needs a stereo track." },
    { Topic::stereoSafe, "stereo",
      "Width is how much the left and right channels differ. Summed to mono, this sound keeps its level, "
      "so it holds up on mono speakers." },
    { Topic::stereoMonoLoss, "stereo",
      "Part of the sound cancels when left and right are summed to mono, so it drops away on phones, many "
      "speakers and mono club systems. Narrow the effect, or check the plugin's phase or mono settings." },

    { Topic::nullIntro, "null",
      "Null subtracts the input from the output, lined up in time and level. What's left is exactly what the "
      "plugin changes. The deeper the null (the more negative), the less it changes." },
    { Topic::nullDeep, "null",
      "What's left after the subtraction is far below the music, so the plugin changes practically nothing here. "
      "A difference this small is unlikely to be heard on a mix." },
    { Topic::nullSmall, "null",
      "There's a small difference, mostly in the band named. You may hear it soloed, less so in the mix. "
      "Listen to the difference to hear exactly what it is." },
    { Topic::nullClear, "null",
      "The plugin clearly changes the sound: what's left is close to the music's own level. That's expected from "
      "EQ, compression or saturation that's doing its job. Listen to the difference to hear what it adds or removes." },

    { Topic::harmonicsIntro, "harmonics",
      "Harmonics plays a pure tone through your plugin and measures the overtones it adds, at whole multiples of "
      "the tone's pitch. They are the character of its saturation or distortion." },
    { Topic::harmonicsClean, "harmonics",
      "No harmonic rises above the measurement floor: at this tone and level the plugin adds no measurable "
      "distortion. Many plugins only color the sound when driven, so try a higher LEVEL." },
    { Topic::harmonicsEven, "harmonics",
      "Even harmonics (2nd, 4th) sit one and two octaves above the note, so they blend in: they add warmth and "
      "fullness, like tape or tubes. Under 1% is usually subtle on a full mix." },
    { Topic::harmonicsOdd, "harmonics",
      "Odd harmonics (3rd, 5th) add edge and grit, like a fuzz pedal. Under 1% is usually subtle on a full mix; "
      "the higher the harmonic, the sooner it's noticed." },
    { Topic::harmonicsAliasing, "harmonics",
      "Some overtones land above the highest frequency the sample rate can hold, and fold back down as aliasing: "
      "tones at pitches unrelated to the note, which can sound harsh or metallic. Turn on the plugin's "
      "oversampling, or work at a higher sample rate." },
    { Topic::harmonicsNoTone, "harmonics",
      "The test tone isn't coming through your plugin clearly enough to read, so there is nothing to measure. "
      "Check that the plugin passes audio, and isn't muted, gating or filtering out this pitch." },
    { Topic::aliasScan, "harmonics",
      "The scan steps the tone up the spectrum to find where the plugin starts aliasing: making tones unrelated "
      "to the note. Aliasing that starts high and stays quiet is rarely heard; if it starts low, try the plugin's "
      "oversampling." },

    { Topic::imdIntro, "imd",
      "IMD plays two tones at once and measures the new tones the plugin makes from them: intermodulation. "
      "It shows how distortion can muddy a busy mix, where many notes play together." },
    { Topic::imdClean, "imd",
      "No intermodulation rises above the floor: the two tones go through without making new ones, so at this "
      "level the plugin shouldn't muddy busy material." },
    { Topic::imdAdds, "imd",
      "The plugin makes new tones from the two, at pitches related to neither: intermodulation. A little thickens "
      "a sound; more makes dense mixes sound muddy or harsh. The lower it reads, the cleaner busy material stays." },
    { Topic::imdNoTone, "imd",
      "The two test tones aren't coming through your plugin clearly enough to read. Check that it passes audio "
      "and isn't filtering out one of the tones (CCIF plays 19 and 20 kHz)." },

    { Topic::eqIntro, "eq-curve",
      "EQ curve plays noise through your plugin and maps how much it boosts or cuts each frequency, with the "
      "phase shift under it." },
    { Topic::eqFlat, "eq-curve",
      "Every frequency comes out within 0.5 dB of how it went in: the plugin doesn't EQ the sound. "
      "Changes that small are rarely heard." },
    { Topic::eqShape, "eq-curve",
      "The curve shows the boost (up) and cut (down) at each frequency. Faint stretches are where the output "
      "doesn't follow the input closely (low coherence): the reading there is noise, not your plugin." },
    { Topic::eqCantMap, "eq-curve",
      "The output doesn't follow the input at any frequency, so no curve can be drawn. A distorting plugin does "
      "this, and so does one that is silent or gating. Lower LEVEL or the plugin's drive, or use the Harmonics "
      "and Distortion tabs." },
    { Topic::byLevelIntro, "by-level",
      "By level plays a sweep at several levels and draws a curve for each, to show whether the plugin's tone "
      "changes as you drive it harder." },
    { Topic::byLevelSame, "by-level",
      "The curves match at every level: the tone doesn't change as you drive the plugin. Only its level may "
      "change, as a compressor's does." },
    { Topic::byLevelChanges, "by-level",
      "The curves differ by level: the tone changes as you drive the plugin, as tape, tubes or a dynamic EQ do. "
      "Set it at the level you'll mix at, so you hear the tone you'll get." },

    { Topic::compressionIntro, "compression",
      "Compression ramps a tone up in level and plots output against input. Where the line bends is the "
      "threshold; how flat it gets above that is the ratio." },
    { Topic::compressionNone, "compression",
      "The output rises as fast as the input across the range, so the plugin doesn't compress here. If you "
      "expected it to, lower its threshold or raise LEVEL." },
    { Topic::compressionRatio, "compression",
      "Above the threshold, extra input gives less extra output: at 4:1, 4 dB more in gives 1 dB more out. "
      "Under 3:1 is gentle, 3:1 to 8:1 firm, and 8:1 or more acts like a limiter." },
    { Topic::compressionLimit, "compression",
      "Above the threshold the output stops rising: limiting. It holds peaks under a ceiling; pushed hard, "
      "it flattens transients and can pump." },

    { Topic::attackIntro, "attack-release",
      "Attack/Rel steps the level up and down, and times how fast the plugin turns down after the step "
      "(attack) and recovers after it (release)." },
    { Topic::attackTimes, "attack-release",
      "Attack is how fast it grabs a loud sound; release, how fast it lets go. A fast attack tames transients "
      "and can dull the punch; a slower one lets the hit through. A fast release can pump; a slow one holds the "
      "level down longer." },
    { Topic::attackNoReduction, "attack-release",
      "The level step didn't push the plugin into gain reduction, so there's nothing to time. Lower its "
      "threshold, then measure again." },

    { Topic::distortionIntro, "distortion",
      "Distortion sweeps a tone from 20 Hz up and reads its harmonics at every frequency, to show where the "
      "plugin distorts most. Tape and transformers often distort most in the lows." },
    { Topic::distortionClean, "distortion",
      "Under 0.01% at every frequency: the plugin adds no distortion worth worrying about at this level. "
      "Try a higher LEVEL to see whether it colors the sound when driven." },
    { Topic::distortionPeak, "distortion",
      "The curve shows total harmonic distortion at each frequency, and the headline names the worst. In the lows "
      "it tends to thicken; in the highs it adds bite. Under 1% is usually subtle on a mix." },
    { Topic::distortionFloor, "distortion",
      "Every reading is under the measurement floor: the plugin is cleaner than the noise lets Scope read." },
    { Topic::kernels, "distortion",
      "The Hammerstein model splits the plugin's distortion into one filter per harmonic order (its kernels): how "
      "strongly each order is made, at each frequency. It's for modeling the plugin; THD is the mixing answer." },
    { Topic::kernelsNone, "distortion",
      "No kernel past the linear one stands clear of the noise, so the model sees no distortion. If none shows "
      "at all, the sweep isn't reaching this Scope: check the plugin passes audio." },
};
static_assert (std::size (kExplainers) == (size_t) Topic::count, "an explainer per topic");

constexpr bool explainersInOrder()
{
    for (size_t i = 0; i < std::size (kExplainers); ++i)
        if ((size_t) kExplainers[i].topic != i) return false;
    return true;
}
static_assert (explainersInOrder(), "kExplainers is in Topic's order");

inline const Explainer& explainer (Topic t)
{
    const auto i = (size_t) t;
    return kExplainers[i < std::size (kExplainers) ? i : 0];
}

// "More in the manual": the manual at the topic's section.
inline juce::String manualLink (Topic t)
{
    const juce::String anchor (explainer (t).anchor);
    return anchor.isEmpty() ? juce::String (kManualUrl) : juce::String (kManualUrl) + "#" + anchor;
}

//==============================================================================
// What to do about a warning: the headline adds it to the subline.
namespace next
{
    inline constexpr const char* kTurnDownOutput  = "turn the plugin's output down";
    inline constexpr const char* kNarrowOrPhase   = "narrow it or check its phase";
    inline constexpr const char* kCheckPasses     = "check the plugin passes audio";
    inline constexpr const char* kCheckSweep      = "check the plugin passes the sweep";
    inline constexpr const char* kTryOversampling = "try its oversampling";
    inline constexpr const char* kCheckRouting    = "check the routing";
    inline constexpr const char* kMoreMovement    = "play busier music";
    inline constexpr const char* kLowerDrive      = "lower LEVEL or drive";
    inline constexpr const char* kCheckMuteOrGate = "check it isn't muted or gating the noise";
    inline constexpr const char* kStereoOrOne     = "use stereo tracks or One curve";
}

//==============================================================================
// Jargon on screen. Where one shows, it gets a dotted underline and its tip.
enum class Term : int
{
    thdn, aliasing, intermodulation, smpte, ccif, nyquist, coherence, kernels, hammerstein,
    upwardCompression, hysteresis, belowFloor, notApplicable, count
};

struct TermInfo
{
    Term term;
    const char* word;   // as it shows on screen (case matters)
    const char* tip;
};

inline constexpr TermInfo kTerms[] = {
    { Term::thdn, "THD+N",
      "THD+N: total harmonic distortion plus noise, everything the plugin adds to a pure tone, as a share of the tone" },
    { Term::aliasing, "aliasing",
      "Aliasing: overtones too high for the sample rate fold back down as tones unrelated to the note" },
    { Term::intermodulation, "intermodulation",
      "Intermodulation: new tones made from two notes played together, at pitches related to neither" },
    { Term::smpte, "SMPTE",
      "SMPTE: an intermodulation test with a low and a high tone (60 Hz and 7 kHz), like bass under a vocal" },
    { Term::ccif, "CCIF",
      "CCIF: an intermodulation test with two high tones close together (19 and 20 kHz); products land low" },
    { Term::nyquist, "Nyquist",
      "Nyquist: half the sample rate, the highest frequency the session can hold" },
    { Term::coherence, "coherence",
      "Coherence: how closely the output follows the input at each frequency; where it's low, the curve is faint and the reading is noise" },
    { Term::kernels, "kernel",
      "Kernel: in the Hammerstein model, the filter for one harmonic order: how strongly it's made at each frequency" },
    { Term::hammerstein, "Hammerstein",
      "Hammerstein model: the plugin described as a filter per harmonic order, for modeling it in software" },
    { Term::upwardCompression, "upward compression",
      "Upward compression: quiet sounds turned up rather than loud ones turned down" },
    { Term::hysteresis, "hysteresis",
      "Hysteresis: the plugin responds differently as the level falls than as it rises" },
    { Term::belowFloor, "<fl",
      "<fl: below the measurement floor: too quiet to read, which is a good sign" },
    { Term::notApplicable, "n/a",
      "n/a: can't be read here, as it lands past Nyquist or on top of another reading" },
};
constexpr bool everyTermHasATip()
{
    for (int t = 0; t < (int) Term::count; ++t)
    {
        bool found = false;
        for (const auto& i : kTerms) found = found || (int) i.term == t;
        if (! found) return false;
    }
    return true;
}
static_assert (everyTermHasATip(), "a tip per term");

inline juce::String tipFor (Term t)
{
    for (const auto& i : kTerms)
        if (i.term == t) return i.tip;
    return {};
}

// A tooltip, with the line for each word of jargon in it after it.
inline juce::String withTermTips (const juce::String& tooltip);

// Where each term shows in `text`: its first character and its length,
// first to last. A term counts only as a whole word ("n/a", not "n/an"),
// or with a plural "s"; a longer one wins where two start alike.
struct TermSpan { Term term; int start, length; };

inline bool wordEdge (const juce::String& text, int i)
{
    return i < 0 || i >= text.length() || ! juce::CharacterFunctions::isLetterOrDigit (text[i]);
}

// Whether `word` (plain ASCII) is spelled at `text`'s character `i`, case aside.
inline bool spelledAt (const juce::String& text, int i, const char* word)
{
    for (int k = 0; word[k] != 0; ++k)
        if (i + k >= text.length()
            || juce::CharacterFunctions::toLowerCase (text[i + k]) != juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) word[k]))
            return false;
    return true;
}

// The term at character i, as a whole word or a plural, the longest that is.
inline const TermInfo* termAt (const juce::String& text, int i)
{
    if (! wordEdge (text, i - 1)) return nullptr;
    const TermInfo* best = nullptr;
    for (const auto& t : kTerms)
    {
        const int end = i + (int) std::strlen (t.word);
        const bool plural = end < text.length() && text[end] == 's' && wordEdge (text, end + 1);
        if ((best == nullptr || std::strlen (t.word) > std::strlen (best->word))
            && spelledAt (text, i, t.word) && (wordEdge (text, end) || plural))
            best = &t;
    }
    return best;
}

inline std::vector<TermSpan> termSpans (const juce::String& text)
{
    std::vector<TermSpan> out;
    for (int i = 0; i < text.length(); ++i)
    {
        const auto* t = termAt (text, i);
        if (t == nullptr) continue;
        int len = (int) std::strlen (t->word);
        if (text[i + len] == 's' && wordEdge (text, i + len + 1)) ++len;   // "kernels" as "kernel"
        out.push_back ({ t->term, i, len });
        i += len - 1;
    }
    return out;
}

inline juce::String withTermTips (const juce::String& tooltip)
{
    juce::String out (tooltip);
    std::vector<Term> said;
    for (const auto& s : termSpans (tooltip))
        if (std::find (said.begin(), said.end(), s.term) == said.end())
        {
            said.push_back (s.term);
            out << "\n" << tipFor (s.term);
        }
    return out;
}

//==============================================================================
// Hot spots a component keeps for the terms it drew: where each is, so its
// tooltip says what the one under the mouse means. Cleared at each paint.
class TermSpots
{
public:
    // Off while a snapshot paints: a hover cue has no place in a saved image.
    bool underline = true;
    void clear() { m_spots.clear(); }
    void add (Term t, juce::Rectangle<float> r) { m_spots.push_back ({ t, r }); }
    juce::String tipAt (juce::Point<float> p) const
    {
        for (const auto& s : m_spots)
            if (s.area.contains (p)) return tipFor (s.term);
        return {};
    }
    const auto& spots() const { return m_spots; }

private:
    struct Spot { Term term; juce::Rectangle<float> area; };
    std::vector<Spot> m_spots;
};

// The dotted underline that marks a term, under its text's box.
inline void drawTermUnderline (juce::Graphics& g, juce::Rectangle<float> word, float baseline)
{
    for (float x = word.getX(); x < word.getRight(); x += 3.0f)
        g.fillRect (x, baseline, 1.5f, 1.0f);
}

// The boxes of the terms in a line of text set at `font` in `line`, placed
// as drawText places it (`just`: left, centred or right; vertically centred),
// squeezed by hScale as drawFittedText squeezes a line too long for it.
// Terms the ellipsis cuts off are left out (keptGlyphs).
struct TermBox { Term term; juce::Rectangle<float> box; };

// How many of `whole`'s glyphs (text set on one line) drawText keeps in
// maxWidth: all of them, or those before the ellipsis when it cuts. JUCE's
// own truncation decides, so the answer is what's drawn on every platform:
// it cuts a line longer than the box by any fraction of a pixel, and font
// metrics put that fraction in different places on Windows and macOS.
inline int keptGlyphs (const juce::Font& font, const juce::String& text, juce::GlyphArrangement& whole, float maxWidth)
{
    juce::GlyphArrangement cut;
    cut.addCurtailedLineOfText (font, text, 0.0f, 0.0f, maxWidth, true);
    const int n = juce::jmin (whole.getNumGlyphs(), cut.getNumGlyphs());
    int same = 0;
    while (same < n && cut.getGlyph (same).getGlyphIndex() == whole.getGlyph (same).getGlyphIndex()) ++same;
    // Cut: the last glyph is the ellipsis, even where the text's own glyph there matches it.
    return cut.getNumGlyphs() < whole.getNumGlyphs() || same < n ? juce::jmin (same, cut.getNumGlyphs() - 1) : same;
}
inline std::vector<TermBox> termBoxes (const juce::Font& font, const juce::String& text, juce::Rectangle<float> line,
                                       juce::Justification just = juce::Justification::centredLeft, float hScale = 1.0f)
{
    std::vector<TermBox> out;
    const auto spans = termSpans (text);
    if (spans.empty()) return out;
    juce::GlyphArrangement ga;
    ga.addLineOfText (font, text, 0.0f, 0.0f);
    const float width = ga.getBoundingBox (0, -1, true).getWidth() * hScale;
    const int kept = keptGlyphs (font, text, ga, line.getWidth() / hScale);
    const float left = just.testFlags (juce::Justification::horizontallyCentred) ? line.getX() + (line.getWidth() - width) * 0.5f
                     : just.testFlags (juce::Justification::right)               ? line.getRight() - width
                                                                                 : line.getX();
    for (const auto& s : spans)
    {
        if (s.start + s.length > ga.getNumGlyphs()) break;   // shaped into fewer glyphs: no boxes to trust
        if (s.start + s.length > kept) break;                // cut off by the ellipsis
        const float x0 = ga.getGlyph (s.start).getLeft() * hScale;
        const float x1 = ga.getGlyph (s.start + s.length - 1).getRight() * hScale;
        const juce::Rectangle<float> box (left + x0, line.getCentreY() - font.getHeight() * 0.5f, x1 - x0, font.getHeight());
        out.push_back ({ s.term, box });
    }
    return out;
}

// Marks the jargon in a line just drawn: a dotted underline in the current
// colour, and a spot for its tooltip.
inline void markTerms (juce::Graphics& g, TermSpots& spots, const juce::Font& font, const juce::String& text,
                       juce::Rectangle<float> line, juce::Justification just = juce::Justification::centredLeft,
                       float hScale = 1.0f)
{
    for (const auto& b : termBoxes (font, text, line, just, hScale))
    {
        if (spots.underline) drawTermUnderline (g, b.box, b.box.getBottom());
        spots.add (b.term, b.box);
    }
}

// The property a snapshot sets on the view it paints, so it leaves the
// underlines out.
inline constexpr const char* kSnapshotProperty = "scopeSnapshot";
inline bool inSnapshot (const juce::Component& c) { return c.getProperties().contains (kSnapshotProperty); }
} // namespace help
