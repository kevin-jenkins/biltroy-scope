// The words Scope explains itself with: every verdict family's paragraph and
// its section of the manual, the jargon it finds in a line and the tooltips
// that say what it means, and the headline's next step after its subline.

#include "doctest.h"
#include "Post/HelpText.h"
#include "Frame/FrameText.h"

namespace
{
using help::Term;
using help::Topic;

std::vector<Term> termsIn (const juce::String& text)
{
    std::vector<Term> out;
    for (const auto& s : help::termSpans (text)) out.push_back (s.term);
    return out;
}
} // namespace

TEST_CASE ("Help text: every topic has a paragraph and a section of the manual")
{
    for (int t = 1; t < (int) Topic::count; ++t)
    {
        CAPTURE (t);
        const auto& e = help::explainer ((Topic) t);
        CHECK (e.topic == (Topic) t);
        CHECK (juce::String (e.text).isNotEmpty());
        CHECK (juce::String (e.text).endsWithChar ('.'));
        CHECK (help::manualLink ((Topic) t).startsWith (juce::String (help::kManualUrl) + "#"));
        CHECK (juce::String (e.anchor).containsOnly ("abcdefghijklmnopqrstuvwxyz-"));
    }
    CHECK (help::manualLink (Topic::harmonicsAliasing) == "https://www.biltroyaudio.com/scope/manual#harmonics");
    CHECK (help::manualLink (Topic::kernelsNone) == "https://www.biltroyaudio.com/scope/manual#distortion");
    CHECK (help::manualLink (Topic::byLevelChanges) == "https://www.biltroyaudio.com/scope/manual#by-level");
}

TEST_CASE ("Help text: jargon is found as whole words, plural or not, whatever its case")
{
    CHECK (termsIn ("THD+N 0.01%") == std::vector<Term> { Term::thdn });
    CHECK (termsIn ("aliasing -100 dB, above hearing") == std::vector<Term> { Term::aliasing });
    CHECK (termsIn ("Aliasing  (harmonics past Nyquist, folded back)") == std::vector<Term> { Term::aliasing, Term::nyquist });
    CHECK (termsIn ("the kernels are solved from its harmonics") == std::vector<Term> { Term::kernels });
    CHECK (termsIn ("H5 <fl, H7 n/a") == std::vector<Term> { Term::belowFloor, Term::notApplicable });
    CHECK (termsIn ("ratio 2:1 with upward compression") == std::vector<Term> { Term::upwardCompression });

    // Not inside another word, and only where the plural ends the word.
    CHECK (termsIn ("n/an").empty());
    CHECK (termsIn ("dealiasing").empty());
    CHECK (termsIn ("kernelsx").empty());
    CHECK (termsIn ("").empty());

    // Where it is: the plural "s" is part of the term's span.
    const auto spans = help::termSpans ("no kernels stand clear");
    REQUIRE (spans.size() == 1);
    CHECK (spans[0].start == 3);
    CHECK (spans[0].length == 7);
}

TEST_CASE ("Help text: a tooltip gains one line per term it uses, once each")
{
    const juce::String tip ("Intermodulation, SMPTE: 60 Hz and 7 kHz; intermodulation again");
    const auto out = help::withTermTips (tip);
    CHECK (out.startsWith (tip));
    CHECK (out.contains (help::tipFor (Term::intermodulation)));
    CHECK (out.contains (help::tipFor (Term::smpte)));
    CHECK (out.indexOf (help::tipFor (Term::intermodulation)) == out.lastIndexOf (help::tipFor (Term::intermodulation)));
    CHECK (help::withTermTips ("A pure tone") == "A pure tone");
}

TEST_CASE ("Help text: hot spots answer for the term under the mouse")
{
    help::TermSpots spots;
    spots.add (Term::hysteresis, { 10.0f, 0.0f, 40.0f, 12.0f });
    CHECK (spots.tipAt ({ 20.0f, 6.0f }) == help::tipFor (Term::hysteresis));
    CHECK (spots.tipAt ({ 60.0f, 6.0f }).isEmpty());
    spots.clear();
    CHECK (spots.tipAt ({ 20.0f, 6.0f }).isEmpty());
}

TEST_CASE ("Help text: the headline puts the next step last, after the supporting line")
{
    using namespace scope::text;
    const auto& dot = scope::theme::separatorDot();
    Headline t;
    Verdict v;
    v.text = "Adds harmonics  -  aliasing -40 dB, likely audible";
    v.next = help::next::kTryOversampling;
    putVerdict (t, v);
    CHECK (t.finding == "Adds harmonics");
    CHECK (t.subline == "aliasing -40 dB, likely audible" + dot + help::next::kTryOversampling);

    v.text = "Can't measure";
    v.next = help::next::kCheckPasses;
    putVerdict (t, v);
    CHECK (t.subline == help::next::kCheckPasses);

    v.next = {};
    v.text = "Same tone  -  every band within 1 dB";
    putVerdict (t, v);
    CHECK (t.subline == "every band within 1 dB");
}
