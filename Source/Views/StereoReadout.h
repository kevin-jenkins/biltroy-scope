/*
  ==============================================================================
    Biltroy Scope  -  Views/StereoReadout.h

    The Stereo tab's broadband numbers as they show: one reading that the big
    number, the table and the verdict all take. The view takes a new one a few
    times a second. (While a new verdict waits in HeadlineHold, the headline
    keeps the last one with its number.)
  ==============================================================================
*/

#pragma once

#include "Engines/StereoImage.h"

namespace scope
{
struct StereoReadout
{
    // Updates of the view (30 a second) from one reading to the next: just
    // over HeadlineHold's kHeroMs, so the big number takes every reading.
    static constexpr int kEveryUpdates = 8;

    float widthPre = StereoImage::kFloorDb, widthPost = StereoImage::kFloorDb;   // dB, side against mid
    float corrPre = 1.0f, corrPost = 1.0f;
    float monoLossPre = 0.0f, monoLossPost = 0.0f;   // dB

    static StereoReadout from (const StereoImage::Result& r)
    {
        return { r.bbWidthPre, r.bbWidthPost, r.bbCorrPre, r.bbCorrPost, r.monoLossPre, r.monoLossPost };
    }

    static bool isMono (float widthDb) { return widthDb <= StereoImage::kFloorDb + 0.01f; }
    // No width on either side: nothing heard yet, or a mono signal.
    bool allMono() const { return isMono (widthPre) && isMono (widthPost); }
    static juce::String widthText (float widthDb) { return juce::String (widthDb, 1); }

    // The table's Post less its Pre, to the tenths the table shows.
    float widthChangeShown() const
    {
        return widthText (widthPost).getFloatValue() - widthText (widthPre).getFloatValue();
    }
};
} // namespace scope
