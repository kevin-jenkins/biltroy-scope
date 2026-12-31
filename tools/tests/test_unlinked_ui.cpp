// Measure in a window over a Post that runs without shared memory.
#include "doctest.h"
#include "post_ui.h"

#include <memory>
#include <vector>

TEST_CASE ("Unlinked UI: Measure goes off each time the audio ends, playing or not")
{
    std::vector<scope::CmdBlock> commands;   // outlives the window, which sends a stop as it closes
    const auto post = std::make_unique<PostProcessor>();
    post->setUnlinked ([&] (const scope::CmdBlock& c) { commands.push_back (c); });
    post->setPlayConfigDetails (2, 2, 48000.0, 512);
    post->prepareToPlay (48000.0, 512);
    const auto ui = std::make_unique<PostUi> (*post);
    ui->selectTabForTest (PostTabs::TabHarmonics);

    for (int i = 0; i < 2; ++i)   // the second time the transport had stopped already
    {
        ui->content().setMeasureActive (true);
        ui->tickForTest();
        REQUIRE (ui->content().measureActive());
        post->unlinkedAudioEnded();
        ui->tickForTest();
        CHECK_FALSE (ui->content().measureActive());
        CHECK (commands.back().testToneActive == 0);
    }

    ui->content().setMeasureActive (true);
    juce::AudioBuffer<float> in (2, 512), out (2, 512);
    in.clear();
    out.clear();
    post->unlinkedAudioEnded();
    post->analyseUnlinked (in, out, {});   // playing again before the window looks
    ui->tickForTest();
    CHECK_FALSE (ui->content().measureActive());
}
