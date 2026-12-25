#include "Core/PixelSize.h"
#include "Gui/GridNumbersWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <string>

// The numbers of the shop family's grids drawn by season1's document are the ported numbers, pixel for pixel (the
// spec's "0 pixels of difference"): each state's recorded quads (data/shop/grids/quads.txt, as the batch held them) go
// through SpriteBatch on one frame, the document through the GUI on another, over a black world, on OpenGL and on SDL
// GPU, at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class GridNumberPixelsTest : public PortedPixelsTest
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "shop" / "grids", InventoryArtSlots);
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<GameGui::GridNumbersWindows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        for (const PieceState& state : GridStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, documents, key,
                                [&]
                                {
                                    windows->Show(DrawThePiece(scene, state).numbers, right);
                                    windows->Draw(right, documents.list);
                                });
        }
        targets.Close();
    }
};

TEST_F(GridNumberPixelsTest, TheDocumentDrawsTheNumbersOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga);
}

TEST_F(GridNumberPixelsTest, TheDocumentDrawsTheNumbersOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd);
}
} // namespace
} // namespace Client::Tests
