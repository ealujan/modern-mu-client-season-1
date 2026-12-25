#include "Core/PixelSize.h"
#include "Gui/NpcShopWindows.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <utility>

// The NPC shop drawn by season1's document is the ported window, pixel for pixel (the spec's "0 pixels of
// difference"): each state's recorded quads (data/shop/tienda/quads.txt, as the batch held them) go through SpriteBatch
// on one frame, the document through the GUI on another, over a black world, on OpenGL and on SDL GPU, at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class NpcWindowPixelsTest : public PortedPixelsTest
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        const std::filesystem::path folder = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / "tienda";
        Load(folder, ShopArtSlots);
        ASSERT_FALSE(HasFailure());
        // The recording keeps each grid once: every case whole.
        m_ported.clear();
        for (RecordedCase& recorded : NpcDrawingsOf(folder / "quads.txt"))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<GameGui::NpcShopWindows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        for (const PieceState& state : NpcWindowStates(ShopPiece::Shop))
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            const std::optional<Npc::ShopView> view = ShopViewOf(scene, state);
            if (!view.has_value())
                continue;
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, documents, key,
                                [&]
                                {
                                    static_cast<void>(windows->Show(*view, right));
                                    windows->Draw(right, documents.list);
                                });
        }
        targets.Close();
    }
};

TEST_F(NpcWindowPixelsTest, TheShopDocumentDrawsThePortedShopAt1024x768)
{
    ExpectTheSamePixelsOn(Xga);
}

TEST_F(NpcWindowPixelsTest, TheShopDocumentDrawsThePortedShopAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd);
}
} // namespace
} // namespace Client::Tests
