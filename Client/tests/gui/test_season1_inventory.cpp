#include "Gui/InventoryWindows.h"

#include "Core/PixelSize.h"
#include "Hud/InventoryView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/InventoryViews.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's inventory documents against the ported drawing (inventory Task 4): each layer, shown the view of the HUD's
// stage 18 or 28 and drawn, gives the quads the ported window and numbers gave, with the colors, the art and the
// blends, as recorded before the drawing was deleted (data/inventory/quads.txt), and the window lies where the game
// stood it with the layout the steps had.
namespace Client::GameGui
{
namespace
{
using Hud::InventoryLayer;
using Tests::InventoryState;
using Tests::InventoryStates;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

std::filesystem::path QuadsData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "inventory" / "quads.txt";
}

Render::CanvasTransform RightOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
}

std::string_view LayerName(InventoryLayer layer)
{
    return layer == InventoryLayer::Window ? "window" : "numbers";
}

class Season1InventoryTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::InventoryArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(QuadsData()))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // Each layer of each state, shown and drawn by the documents on `screen`, against the recorded ported drawing.
    void ExpectTheInventoryOn(Core::PixelSize screen)
    {
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<InventoryWindows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = RightOf(screen);
        for (const InventoryState& state : InventoryStates)
        {
            for (const InventoryLayer layer : {InventoryLayer::Window, InventoryLayer::Numbers})
            {
                const std::string key =
                    std::format("{}x{} {} {}", screen.width, screen.height, state.name, LayerName(layer));
                SCOPED_TRACE(key);
                const Hud::InventoryView view = Tests::InventoryViewOf(m_data, state, screen, layer);
                windows->Show(layer, view, right);
                documents.list.ClearCommands();
                windows->Draw(layer, right, documents.list);
                const auto ported = m_ported.find(key);
                ASSERT_NE(ported, m_ported.end());
                if (layer == InventoryLayer::Window)
                {
                    EXPECT_FALSE(ported->second.vertices.empty());
                }
                Tests::ExpectTheSameVertices(Tests::GuiVertices(documents.list, documents.store, *m_art),
                                             ported->second.vertices);
            }
        }
        Tests::ExpectNoWarning(documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

// The two layers of the states (the helps one at a time) at both sizes: the same vertices, colors, art and blends as
// the ported drawing.
TEST_F(Season1InventoryTest, EachLayerDrawsAsThePortedInventory)
{
    ExpectTheInventoryOn(Xga);
    ExpectTheInventoryOn(FullHd);
}

// For a state in each corner (alone and beside the character): the corner the zone gives and the layout the steps had.
class Season1InventoryPlaceTest : public Season1InventoryTest
{
protected:
    void ExpectTheOriginalsPlace(Tests::SkinDocuments& documents, InventoryWindows& windows, Core::PixelSize screen)
    {
        const Render::CanvasTransform right = RightOf(screen);
        for (const std::string_view name : {"busy", "beside", "magic-gladiator", "repair-help", "empty"})
        {
            const auto state = std::ranges::find(InventoryStates, name, &InventoryState::name);
            ASSERT_NE(state, InventoryStates.end());
            SCOPED_TRACE(std::format("{} at {}x{}", name, screen.width, screen.height));
            const Hud::InventoryView view = Tests::InventoryViewOf(m_data, *state, screen, InventoryLayer::Window);
            const std::optional<Hud::InventoryPlace> place = windows.Place(view, right);
            ASSERT_TRUE(place.has_value());
            EXPECT_EQ(place->x, view.neighborOpen ? 260 : 450);
            EXPECT_EQ(place->y, 0);
            EXPECT_EQ(place->layout, Kernel::InventoryLayout{});
        }
        Tests::ExpectNoWarning(documents.sink);
    }
};

TEST_F(Season1InventoryPlaceTest, TheDocumentsLayoutIsTheOriginals)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<InventoryWindows>();
        ASSERT_NE(windows, nullptr);
        ExpectTheOriginalsPlace(documents, *windows, screen);
    }
}

TEST_F(Season1InventoryPlaceTest, TheLayoutFollowsAResize)
{
    Tests::SkinDocuments documents(Xga);
    const auto windows = documents.OpenWindows<InventoryWindows>();
    ASSERT_NE(windows, nullptr);
    ExpectTheOriginalsPlace(documents, *windows, Xga);

    documents.host->Resize(Hd900);

    ExpectTheOriginalsPlace(documents, *windows, Hd900);
}

TEST_F(Season1InventoryPlaceTest, TheLayoutFollowsAnInterfaceSize)
{
    Tests::SkinDocuments documents(FullHd);
    const auto windows = documents.OpenWindows<InventoryWindows>();
    ASSERT_NE(windows, nullptr);
    ExpectTheOriginalsPlace(documents, *windows, FullHd);

    const Tests::ScopedInterfaceScale larger(150);
    documents.host->Resize(FullHd);

    ExpectTheOriginalsPlace(documents, *windows, FullHd);
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the layout keeps the original's
// box (a skin cannot take a click away yet: step 5's guide settles that).
TEST_F(Season1InventoryPlaceTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const auto state = std::ranges::find(InventoryStates, std::string_view{"busy"}, &InventoryState::name);
    ASSERT_NE(state, InventoryStates.end());
    const Hud::InventoryView view = Tests::InventoryViewOf(m_data, *state, FullHd, InventoryLayer::Window);
    const Render::CanvasTransform right = RightOf(FullHd);
    {
        Tests::GuiSkins skins;
        skins.Append("inventario.rcss", "#set-label-zone { left: 20dp; } #close-zone { left: 30dp; }");
        Tests::SkinDocuments documents(FullHd, Tests::SkinDocuments::FakeLetters, &skins);
        const auto windows = documents.OpenWindows<InventoryWindows>();
        ASSERT_NE(windows, nullptr);
        const std::optional<Hud::InventoryPlace> place = windows->Place(view, right);
        ASSERT_TRUE(place.has_value());
        EXPECT_EQ(place->layout.setLabel.left, 20);
        EXPECT_EQ(place->layout.close.left, 30);
        EXPECT_EQ(place->layout.repair, Kernel::InventoryLayout{}.repair);
    }
    Tests::GuiSkins hidden;
    hidden.Append("inventario.rcss", "#set-label-zone { display: none; } #close-zone { left: 30dp; }");
    Tests::SkinDocuments documents(FullHd, Tests::SkinDocuments::FakeLetters, &hidden);
    const auto windows = documents.OpenWindows<InventoryWindows>();
    ASSERT_NE(windows, nullptr);
    const std::optional<Hud::InventoryPlace> place = windows->Place(view, right);
    ASSERT_TRUE(place.has_value());
    EXPECT_EQ(place->layout.setLabel, Kernel::InventoryLayout{}.setLabel);
    EXPECT_EQ(place->layout.close.left, 30);
}

// With an NPC's window open the original takes the cross's click in another place, which season1 marks with a zone of
// its own. A skin without that zone has one place for its cross.
TEST_F(Season1InventoryPlaceTest, TheCrossOfTheNpcWindowsIsTheCrossUnlessTheSkinGivesItAZone)
{
    const auto state = std::ranges::find(InventoryStates, std::string_view{"busy"}, &InventoryState::name);
    ASSERT_NE(state, InventoryStates.end());
    const Hud::InventoryView view = Tests::InventoryViewOf(m_data, *state, FullHd, InventoryLayer::Window);
    const auto placed = [&view](std::string rule)
    {
        Tests::GuiSkins skins;
        skins.Append("inventario.rcss", std::move(rule));
        Tests::SkinDocuments documents(FullHd, Tests::SkinDocuments::FakeLetters, &skins);
        const auto windows = documents.OpenWindows<InventoryWindows>();
        EXPECT_NE(windows, nullptr);
        return windows->Place(view, RightOf(FullHd)).value_or(Hud::InventoryPlace{}).layout;
    };
    constexpr Kernel::LayoutBox Moved{160, 4, 20, 16};

    const Kernel::InventoryLayout own =
        placed("#close-zone { left: 160dp; top: 4dp; width: 20dp; height: 16dp; } #npc-close-zone { left: 30dp; }");
    EXPECT_EQ(own.close, Moved);
    EXPECT_EQ(own.npcClose, (Kernel::LayoutBox{30, 395, 24, 24}));

    const Kernel::InventoryLayout one =
        placed("#close-zone { left: 160dp; top: 4dp; width: 20dp; height: 16dp; } #npc-close-zone { display: none; }");
    EXPECT_EQ(one.close, Moved);
    EXPECT_EQ(one.npcClose, Moved);

    const Kernel::InventoryLayout none = placed("#close-zone, #npc-close-zone { display: none; }");
    EXPECT_EQ(none.close, Kernel::InventoryLayout{}.close);
    EXPECT_EQ(none.npcClose, Kernel::InventoryLayout{}.npcClose);
}

TEST(InventoryKindsTest, EachMarkAndEachZenKindHasItsWord)
{
    using Ui::ItemMark;
    using Ui::ZenKind;
    EXPECT_EQ(KindOf(ItemMark::Normal), "normal");
    EXPECT_EQ(KindOf(ItemMark::Grey), "gris");
    EXPECT_EQ(KindOf(ItemMark::Over), "encima");
    EXPECT_EQ(KindOf(ItemMark::Refused), "rechazada");
    EXPECT_EQ(KindOf(ItemMark::Jewel), "joya");
    EXPECT_EQ(KindOf(ItemMark::Worn), "gastada");
    EXPECT_EQ(KindOf(ItemMark::VeryWorn), "muy-gastada");
    EXPECT_EQ(KindOf(ItemMark::NearlyBroken), "casi-rota");
    EXPECT_EQ(KindOf(ItemMark::Broken), "rota");
    EXPECT_EQ(KindOf(ZenKind::Little), "poco");
    EXPECT_EQ(KindOf(ZenKind::HundredThousand), "cien-mil");
    EXPECT_EQ(KindOf(ZenKind::Million), "millon");
    EXPECT_EQ(KindOf(ZenKind::TenMillion), "diez-millones");
}
} // namespace
} // namespace Client::GameGui
