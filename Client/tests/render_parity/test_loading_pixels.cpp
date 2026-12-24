#include "Assets/TextureSets.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/LoadingWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/LoadingPorted.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/SkinDocuments.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

// The loading screens drawn by season1's documents are the ported drawing's, pixel for pixel (front end Task 8, the
// spec's "0 pixels of difference"): SpriteBatch::Image with the art the game's texture sets load, against the
// documents' pieces through the GUI with the art GuiTextures loaded, over black, on OpenGL and on SDL GPU, at both
// sizes. The vertex checks cannot see how a texture is sampled: the art is LinearClamp in the game's sets and the bar's
// LinearRepeat.
namespace Client::Tests
{
namespace
{
constexpr std::array<Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

class LoadingPixelsTest : public ::testing::Test
{
protected:
    // `ported` and the documents' `drawn`, on both backends, with the art of `set` in the game's slots.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, std::span<const Data::Textures::TextureSetEntry> set,
                               std::span<const PortedImage> images, std::optional<std::int32_t> barWidth, bool world)
    {
        const BarArt art(RepoDataDir(), set);
        SkinDocuments documents(screen);
        const Render::CanvasTransform center = LoadingCenterOf(screen);
        std::unique_ptr<GameGui::LoadingWindows> windows = documents.OpenWindows<GameGui::LoadingWindows>();
        ASSERT_NE(windows, nullptr);
        if (world)
            windows->worldLoading->Show(WorldLoadingViewAt(screen), center);
        else
            windows->loading->Show(LoadingViewAt(screen, *barWidth * 10 / 656), center);
        documents.list.ClearCommands();
        if (world)
            windows->worldLoading->Draw(center, documents.list);
        else
            windows->loading->Draw(center, documents.list);
        const std::vector<GuiPiece> pieces = PiecesOf(documents.list);
        ASSERT_FALSE(pieces.empty());

        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(art.Loaded()).HasValue());
        ASSERT_TRUE(targets.Load(UploadedTo(documents.store)).HasValue());
        const ParityPictures ported = targets.Draw([&](Render::Frame::SceneCanvas& canvas)
                                                   { DrawPortedImages(canvas.sprites, images, barWidth, art); });
        const ParityPictures drawn =
            targets.Draw([&](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(pieces, canvas); });
        // The art is on both pictures: a black one would be "identical" too.
        EXPECT_NE(std::ranges::count(ported.openGl, std::uint8_t{0}),
                  static_cast<std::ptrdiff_t>(ported.openGl.size()));
        EXPECT_NE(std::ranges::count(ported.sdlGpu, std::uint8_t{0}),
                  static_cast<std::ptrdiff_t>(ported.sdlGpu.size()));
        EXPECT_EQ(ComparePictures(drawn.openGl, ported.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(drawn.sdlGpu, ported.sdlGpu), PictureDifference{}) << "SDL GPU";
        targets.Close();
    }

    TemporaryFolder m_folder{"loading-pixels"};
};

TEST_F(LoadingPixelsTest, TheLoadingAtProgress5IsThePortedOneAtBothSizes)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        ExpectTheSamePixelsOn(screen, Assets::LoadingTextureSet, PortedLoadingImages, 328, false);
    }
}

TEST_F(LoadingPixelsTest, TheWorldLoadingIsThePortedOneAtBothSizes)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        ExpectTheSamePixelsOn(screen, Assets::WorldLoadingTextureSet, PortedMosaicTiles, std::nullopt, true);
    }
}
} // namespace
} // namespace Client::Tests
