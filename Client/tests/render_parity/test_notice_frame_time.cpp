#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/TextureSlot.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/NoticeRig.h"
#include "support/NoticeScenes.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <iostream>
#include <map>
#include <ratio>
#include <string>
#include <utility>
#include <vector>

// What the fullest event notice costs as a document against the ported quads of the same state (events Tasks 17 and
// 19), at 1920 x 1080 on OpenGL and on SDL GPU, by the mean of blocks of 24 frames. The ported side replays the
// recorded quads, so it leaves out what the ported drawing spent making them. It measures only with
// MU_MEASURE_NOTICES=1, and then prints and fails on no time.
namespace Client::Tests
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_NOTICES";
constexpr int Blocks = 25;
constexpr int BlockFrames = 24;
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr auto FrameClock = std::chrono::milliseconds{40};

double MeanFrameMs(Render::Frame::IFrameTarget& target, const std::function<void(Render::Frame::SceneCanvas&)>& frame)
{
    const auto began = std::chrono::steady_clock::now();
    for (int drawn = 0; drawn < BlockFrames; ++drawn)
    {
        Render::Frame::SceneCanvas& canvas = target.BeginFrame(FrameClock);
        frame(canvas);
        canvas.flushModels();
        canvas.flushSprites();
        canvas.flushGui();
        target.Present();
    }
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() / BlockFrames;
}

class NoticeFrameTimeTest : public PortedPixelsTest
{
};

TEST_F(NoticeFrameTimeTest, TheFullestNoticeIsTimedAgainstItsPortedQuads)
{
    if (Core::ReadEnvironmentVariable(MeasureVariable) != "1")
        GTEST_SKIP() << "measures only with " << MeasureVariable << "=1";
    Load(RecordedDataDir() / "notices", NoticeArtSlots);
    ASSERT_FALSE(HasFatalFailure());
    const std::vector<ShownNotice> states = ShownNoticeViews(FullHd);
    const auto quadsOf = [this](const ShownNotice& state)
    {
        const auto found = m_ported.find(std::format("1920x1080 {}", RootOf(state.name)));
        return found == m_ported.end() ? 0u : found->second.vertices.size();
    };
    const auto fullest = std::ranges::max_element(states, {}, quadsOf);
    ASSERT_NE(fullest, states.end());
    const RecordedCase& ported = m_ported.at(std::format("1920x1080 {}", RootOf(fullest->name)));
    ParityTargets targets(FullHd);
    targets.Open(TinyFonts(m_folder.Path()));
    if (IsSkipped() || HasFatalFailure())
        return;
    ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
    {
        NoticeRig rig(FullHd);
        ASSERT_NE(rig.windows, nullptr);
        rig.documents.list.ClearCommands();
        rig.Show(fullest->drawn.shown);
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        KeepTheTexts(rig.documents, texts, textures);
        for (Data::Textures::LoadedTexture& texture : UploadedTo(rig.documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(textures).HasValue());
        for (const auto& [target, name] :
             {std::pair{&targets.OpenGlFrame(), "opengl"}, std::pair{&targets.SdlGpuFrame(), "sdlgpu"}})
        {
            double quads = 0.0;
            double documents = 0.0;
            // The first block, not counted, uploads; the two sides take turns so that the load falls on both.
            for (int block = 0; block <= Blocks; ++block)
            {
                const double replayed = MeanFrameMs(*target, [&](Render::Frame::SceneCanvas& canvas)
                                                    { DrawPorted(canvas.sprites, ported, texts); });
                const double shown = MeanFrameMs(*target,
                                                 [&](Render::Frame::SceneCanvas& canvas)
                                                 {
                                                     rig.documents.list.ClearCommands();
                                                     rig.Show(fullest->drawn.shown);
                                                     DrawAtTheGuisPoint(PiecesOf(rig.documents.list), canvas);
                                                 });
                quads += block == 0 ? 0.0 : replayed;
                documents += block == 0 ? 0.0 : shown;
            }
            std::cout << std::format("{} {} quads={} ported_mean_ms={:.3f} documents_mean_ms={:.3f}", name,
                                     fullest->name, ported.vertices.size() / 6, quads / Blocks, documents / Blocks)
                      << std::endl;
        }
    }
    targets.Close();
}
} // namespace
} // namespace Client::Tests
