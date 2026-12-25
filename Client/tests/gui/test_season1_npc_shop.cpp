#include "Gui/NpcShopWindows.h"

#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <functional>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <utility>

// season1's shop document against the ported window (shop Task 6): shown the view of each recorded state and drawn, it
// gives the quads the ported window gave, with the colors, the art and the blends (data/shop/tienda/quads.txt, recorded
// before the drawing was deleted), and its zones give the places the steps had.
namespace Client::GameGui
{
namespace
{
using Tests::PieceState;
using Tests::RecordedCase;
using Tests::ShopPiece;
using Tests::ShopScene;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

Render::CanvasTransform RightOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
}

class Season1NpcShopTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::ShopArtSlots);
        ASSERT_FALSE(HasFailure());
        const std::filesystem::path quads =
            std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / "tienda" / "quads.txt";
        for (RecordedCase& recorded : Tests::NpcDrawingsOf(quads))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    void ExpectTheShopOn(Core::PixelSize screen)
    {
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<NpcShopWindows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = RightOf(screen);
        for (const PieceState& state : Tests::NpcWindowStates(ShopPiece::Shop))
        {
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            SCOPED_TRACE(key);
            ShopScene scene(m_data, screen);
            const std::optional<Npc::ShopView> view = Tests::ShopViewOf(scene, state);
            const auto ported = m_ported.find(key);
            ASSERT_NE(ported, m_ported.end());
            // The closed shop hands no view: the ported window drew nothing.
            ASSERT_EQ(view.has_value(), !ported->second.vertices.empty());
            if (!view.has_value())
                continue;
            static_cast<void>(windows->Show(*view, right));
            documents.list.ClearCommands();
            windows->Draw(right, documents.list);
            Tests::ExpectTheSameVertices(Tests::GuiVertices(documents.list, documents.store, *m_art),
                                         ported->second.vertices);
        }
        Tests::ExpectNoWarning(documents.sink);
    }

    // The view of the repairing shop, whose document shows every element.
    Npc::ShopView TheRepairShop()
    {
        for (const PieceState& state : Tests::NpcWindowStates(ShopPiece::Shop))
        {
            if (state.name != "tienda-repara")
                continue;
            ShopScene scene(m_data, FullHd);
            return Tests::ShopViewOf(scene, state).value_or(Npc::ShopView{});
        }
        ADD_FAILURE() << "no tienda-repara";
        return {};
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

TEST_F(Season1NpcShopTest, EachStateDrawsAsThePortedWindow)
{
    ExpectTheShopOn(Xga);
    ExpectTheShopOn(FullHd);
}

TEST_F(Season1NpcShopTest, TheDocumentsLayoutIsTheOriginals)
{
    const Npc::ShopView view = TheRepairShop();
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        SCOPED_TRACE(screen.width);
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<NpcShopWindows>();
        ASSERT_NE(windows, nullptr);
        EXPECT_EQ(windows->Show(view, RightOf(screen)), Kernel::ShopLayout{});
        documents.host->Resize(Hd900);
        EXPECT_EQ(windows->Show(view, RightOf(Hd900)), Kernel::ShopLayout{});
        const Tests::ScopedInterfaceScale larger(150);
        documents.host->Resize(FullHd);
        EXPECT_EQ(windows->Show(view, RightOf(FullHd)), Kernel::ShopLayout{});
        Tests::ExpectNoWarning(documents.sink);
    }
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the original's box.
TEST_F(Season1NpcShopTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Npc::ShopView view = TheRepairShop();
    const auto shown = [&view](std::string rule)
    {
        Tests::GuiSkins skins;
        skins.Append("tienda.rcss", std::move(rule));
        Tests::SkinDocuments documents(FullHd, Tests::SkinDocuments::FakeLetters, &skins);
        const auto windows = documents.OpenWindows<NpcShopWindows>();
        EXPECT_NE(windows, nullptr);
        return windows->Show(view, RightOf(FullHd));
    };

    const Kernel::ShopLayout moved = shown("#grid-zone { display: none; } #buy-zone { left: 30dp; }");
    EXPECT_EQ(moved.grid, Kernel::ShopLayout{}.grid);
    EXPECT_EQ(moved.buy, (Kernel::LayoutBox{30, 365, 24, 24}));
    // Without the window's own zone, the boxes count from the original's corner.
    const Kernel::ShopLayout windowless = shown("#window { left: 250dp; } #sell-zone { display: none; }");
    EXPECT_EQ(windowless.window, (Kernel::LayoutBox{250, 0, 190, 433}));
    EXPECT_EQ(windowless.sell, Kernel::ShopLayout{}.sell);
}
} // namespace
} // namespace Client::GameGui
