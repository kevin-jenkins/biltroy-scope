// The Dynamics tab's headline: the average cut reads the same in the sentence
// and in the big number, and the peak cut is never under it.

#include "doctest.h"
#include "Post/PostProcessor.h"
#include "Views/DynamicsView.h"

#include <memory>


TEST_CASE ("Dynamics view: the sentence's average cut is the big number")
{
    auto p = std::make_unique<PostProcessor>();
    auto view = std::make_unique<DynamicsView> (*p);   // ~4.6 MB of sample ring: not on the stack
    auto& v = *view;
    for (int i = 6; i < 120; ++i)
    {
        const float average = (float) i * 0.1f + 0.03f;
        for (float over : { 0.0f, 0.1f, 0.4f, 5.3f })
        {
            v.setReadingsForTest (-average, -(average + over), -18.0f, -18.0f - average);
            const auto s = v.summary();
            CAPTURE (s.text.toStdString());
            CHECK (s.heroInText);   // so the frame changes them together
            CHECK (s.text.startsWith ("Turning down about " + s.heroValue + " dB on average, up to "));
            const auto peak = s.text.fromFirstOccurrenceOf ("up to ", false, false).getFloatValue();
            CHECK (peak >= s.heroValue.getFloatValue());
        }
    }
}

TEST_CASE ("Dynamics view: with no drop in level, the sentence gives no number of its own")
{
    auto p = std::make_unique<PostProcessor>();
    auto view = std::make_unique<DynamicsView> (*p);   // ~4.6 MB of sample ring: not on the stack
    auto& v = *view;
    v.setReadingsForTest (0.0f, 0.0f, -18.0f, -18.0f);
    CHECK (v.summary().text.startsWith ("No drop in level measured"));
    CHECK_FALSE (v.summary().heroInText);
}
