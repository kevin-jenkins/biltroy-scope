/*
  ==============================================================================
    Names.h  -  product names in Post's interface, and where its controls are.

    Biltroy Scope's wording, in one place: Post's views and Scope's frame
    read these.
  ==============================================================================
*/

#pragma once

namespace Names
{
    inline constexpr const char* kProduct      = "Biltroy Scope";
    inline constexpr const char* kNeedsBoth    = "Biltroy Scope needs one instance before the plugin and one after it.";
    inline constexpr const char* kSearching    = "Searching for the first Scope...";
    inline constexpr const char* kVersionClash = "Can't reach the other Biltroy Scope: a different version is loaded somewhere. Update both, then restart the host.";
    inline constexpr const char* kTwoPres      = "Two Biltroy Scopes are sending. Only the first one is used: remove the other.";
    // A host block larger than Scope analyzes: these go either side of that size, in samples.
    inline constexpr const char* kHostBlockTooLarge    = "The host buffer is over ";
    inline constexpr const char* kHostBlockTooLargeFix = " samples, so part of each block isn't analyzed. Use a smaller buffer.";
    // Short enough for the question line at the smallest window, with what to do.
    inline constexpr const char* kPluginOutputInvalid = "Your plugin puts out invalid samples, so readings are held: reset or reload it";
    inline constexpr const char* kNoPreSignal  = "No Pre signal - insert a Biltroy Scope before this plugin";
    // Where the test-signal controls are: Scope's dock, bottom right, on TEST tabs only.
    inline constexpr const char* kPressMeasure = "Press Measure (bottom right)";
    // A sweep capture with no fundamental clear of the noise: the routing is wrong.
    inline constexpr const char* kNotHearingPre = "Post isn't hearing Pre's sweep - check the routing (Pre before the plugin, Post after it, on the same track)";
    inline constexpr const char* kLiningUp     = "The plugin's delay changed: lining up again";
    inline constexpr const char* kStartTone    = "Press Measure (bottom right)";
    inline constexpr const char* kStartToneNow = "Press Measure";
    inline constexpr const char* kOscIdle      = "Play some audio";
    // The Waveform curve before the plugin's delay is known.
    inline constexpr const char* kCurveWaiting = "Finding your plugin's delay first: each sample out is paired with the sample in that made it, so the curve waits until the two are lined up";
    inline constexpr const char* kCurveFound   = "Your plugin's delay is found: play some audio to draw its curve";
    // Over the curve, when another trim pairs the moment clearly thinner.
    inline constexpr const char* kCurveThinnerAt  = "Pairs thinner at trim ";
    inline constexpr const char* kCurveThinnerWhy = ": your plugin's delay may have changed since it was found, or it delays this sound (a filter's phase)";
    inline constexpr const char* kCurveThinnerThanSet = " than at the trim set";
    inline constexpr const char* kCurveNoInput = "Nothing came into your plugin to pair its output with";
    inline constexpr const char* kCurveSilent  = "Your plugin's output is silent: there is no curve to draw";
    inline constexpr const char* kOscToneTip   = "";   // none: the dock offers the test waves
    // The EQ curve when, after it settles, no frequency can be trusted: the
    // headline's finding and why (short enough for the smallest window), and
    // over the plot, why and what to do instead.
    inline constexpr const char* kCantMapCurve  = "Can't map an EQ curve";
    inline constexpr const char* kCantMapCurves = "Can't map either EQ curve";
    // (What to do about each is a help::next step, after it.)
    inline constexpr const char* kCurveNotFollowed = "output doesn't follow input (distortion or a wrong delay)";
    inline constexpr const char* kEqOutputSilent   = "Your plugin's output is silent  -  there is no curve to map";
    // Two curves on a mono track: the headline's short form of the EQ
    // curve's message over the plot.
    inline constexpr const char* kTwoCurvesNeedStereo = "Two curves need stereo  -  Pre or Post is on a mono track";
    // The status line when no plugin delay could be found in the music (what to do follows it).
    inline constexpr const char* kDelayNotFound = "plugin delay unknown, assuming none";
    // After a large plugin delay (scope::kLargeDelayMs): it is expected.
    inline constexpr const char* kLargeDelayHint = "normal for external hardware or a lookahead plugin";
    inline constexpr const char* kCurveNotFollowedHelp =
        "The output doesn't follow the input closely enough at any frequency. A distorting plugin does this, "
        "or Pre and Post aren't lined up (check the plugin delay above). "
        "Lower LEVEL or the plugin's drive, or use the Harmonics and Distortion tabs.";
}
