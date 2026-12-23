#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/HeadDocuments.h"
#include "support/HudNoticeScenes.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/PortedQuads.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The chat bubbles and the personal shops' signs drawn by season1's documents are the ported ones, pixel for pixel (the
// spec's "0 pixels of difference"): each recorded state's quads (data/heads/quads.txt, as the batch held them) go
// through SpriteBatch on one frame, the documents (shown by the HUD's own frame) through the GUI on another, over a
// black world, on OpenGL and on SDL GPU, at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class HeadPixelsTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, HeadArtSlots);
        m_ported = ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "quads.txt");
        ASSERT_FALSE(m_ported.empty());
    }

    // Both backends draw the ported quads and the documents of each state of `layer`, and each draws the two alike.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, HudLayer layer)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        HeadDocuments heads(screen);
        ASSERT_TRUE(heads.Opened());
        std::size_t drawn = 0;
        for (const HudState& state : HeadStates())
        {
            if (state.layer != layer)
                continue;
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const auto ported = std::ranges::find_if(m_ported, [&](const RecordedCase& one)
                                                     { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(ported, m_ported.end());
            heads.Forget();
            ExpectTheSameAs(targets, heads, state, *ported);
            drawn += ported->vertices.empty() ? 0U : 1U;
        }
        // Not vacuous.
        EXPECT_GT(drawn, 0U);
        targets.Close();
    }

    void ExpectTheSameAs(ParityTargets& targets, HeadDocuments& heads, const HudState& state,
                         const RecordedCase& ported)
    {
        static_cast<void>(DrawnHudState(state, heads.documents.screenOf, m_data,
                                        [this, &heads](HudScene& scene) { heads.Install(scene, *m_art); }));
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        KeepTheTexts(heads.documents, heads.pieces, texts, textures);
        for (Data::Textures::LoadedTexture& texture : UploadedTo(heads.documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(textures).HasValue());

        const ParityPictures drawnPorted = targets.Draw([&](Render::Frame::SceneCanvas& canvas)
                                                        { DrawPortedQuads(canvas.sprites, ported, texts, *m_art); });
        const ParityPictures documents =
            targets.Draw([&heads](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(heads.pieces, canvas); });
        if (!ported.vertices.empty())
        {
            // The piece is on both pictures: a black one would be "identical" too.
            EXPECT_NE(std::ranges::count(drawnPorted.openGl, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.openGl.size()));
        }
        EXPECT_EQ(ComparePictures(documents.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(documents.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    TemporaryFolder m_folder{"head-pixels"};
    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::vector<RecordedCase> m_ported;
};

TEST_F(HeadPixelsTest, EveryBubbleStateIsPixelForPixelAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, HudLayer::Bubbles);
}

TEST_F(HeadPixelsTest, EveryBubbleStateIsPixelForPixelAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, HudLayer::Bubbles);
}

TEST_F(HeadPixelsTest, EverySignStateIsPixelForPixelAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, HudLayer::Signs);
}

TEST_F(HeadPixelsTest, EverySignStateIsPixelForPixelAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, HudLayer::Signs);
}
} // namespace
} // namespace Client::Tests
