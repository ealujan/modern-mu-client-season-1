#include "Assets/ArtSampling.h"
#include "Audio/SoundId.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Kernel/CursorItem.h"
#include "Kernel/HudState.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Tables/ItemCode.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/GoldenDir.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The places of the shop family's windows as layouts (shop Task 2): each reader follows a box that a skin moves. The
// recordings of test_shop_grid_scenes hold the defaults.
namespace
{
using Client::Kernel::LayoutBox;
using Client::Kernel::NpcWindowLayouts;
using Client::Kernel::WorldState;
using Client::Render::Canvas;
using Client::Tests::CellUnits;
using Client::Tests::Gesture;
using Client::Tests::GridPlace;
using Client::Tests::InventoryCornerX;
using Client::Tests::PieceState;
using Client::Tests::ScenePress;
using Client::Tests::ShopGrid;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::WindowCornerX;

constexpr LayoutBox Box(std::int32_t left, std::int32_t top, std::int32_t width, std::int32_t height)
{
    return LayoutBox{left, top, width, height};
}

TEST(ShopLayoutsTest, TheDefaultsAreTheOriginals)
{
    const NpcWindowLayouts npc;
    static_assert(Client::Kernel::ShopLayout{}.grid == Box(15, 50, 160, 300));

    EXPECT_EQ(npc.shop.window, Box(260, 0, 190, 433));
    EXPECT_EQ(npc.shop.grid, Box(15, 50, 160, 300));
    EXPECT_EQ(npc.shop.sellArea, Box(15, 50, 180, 320));
    EXPECT_EQ(npc.shop.buy, Box(25, 365, 24, 24));
    EXPECT_EQ(npc.shop.sell, Box(55, 365, 24, 24));
    EXPECT_EQ(npc.shop.repair, Box(85, 365, 24, 24));
    EXPECT_EQ(npc.shop.repairAll, Box(115, 365, 24, 24));
    EXPECT_EQ(npc.vault.window, Box(260, 0, 190, 433));
    EXPECT_EQ(npc.vault.grid, Box(15, 50, 160, 300));
    EXPECT_EQ(npc.vault.deposit, Box(26, 390, 24, 24));
    EXPECT_EQ(npc.vault.withdraw, Box(76, 390, 24, 24));
    EXPECT_EQ(npc.vault.lock, Box(126, 390, 24, 24));
    EXPECT_EQ(npc.chaosBox.window, Box(260, 0, 190, 433));
    EXPECT_EQ(npc.chaosBox.grid, Box(15, 110, 160, 80));
    EXPECT_EQ(npc.chaosBox.mix, Box(75, 300, 44, 32));
    EXPECT_EQ(npc.castleCraft.window, Box(260, 0, 190, 433));
    EXPECT_EQ(npc.castleCraft.grid, Box(15, 110, 160, 80));
    EXPECT_EQ(npc.agreement.window, Box(450, 0, 190, 433));
    EXPECT_EQ(npc.agreement.checkbox, Box(25, 240, 16, 16));
    EXPECT_EQ(npc.agreement.accept, Box(35, 320, 120, 24));
    EXPECT_EQ(npc.agreement.back, Box(35, 350, 120, 24));
    EXPECT_EQ(npc.agreement.close, Box(25, 395, 24, 24));
}

TEST(ShopLayoutsTest, TheDefaultTrainerAndKeypadAreTheOriginals)
{
    const NpcWindowLayouts npc;

    EXPECT_EQ(npc.trainer.small, Box(213, 90, 213, 200));
    EXPECT_EQ(npc.trainer.menu[0], Box(259, 180, 120, 22));
    EXPECT_EQ(npc.trainer.menu[1], Box(259, 210, 120, 22));
    EXPECT_EQ(npc.trainer.menu[2], Box(259, 240, 120, 22));
    EXPECT_EQ(npc.trainer.recovery[0], Box(259, 150, 120, 22));
    EXPECT_EQ(npc.trainer.recovery[1], Box(259, 210, 120, 22));
    EXPECT_EQ(npc.trainer.smallClose, Box(393, 265, 24, 24));
    EXPECT_EQ(npc.trainer.smallCloseHelp, Box(394, 265, 24, 24));
    EXPECT_EQ(npc.trainer.box, Box(260, 0, 190, 433));
    EXPECT_EQ(npc.trainer.grid, Box(275, 110, 160, 80));
    EXPECT_EQ(npc.trainer.mix, Box(335, 300, 44, 32));
    EXPECT_EQ(npc.trainer.boxClose, Box(280, 395, 24, 24));
    EXPECT_EQ(npc.keypad.keys[0], Box(223, 150, 32, 32));
    EXPECT_EQ(npc.keypad.keys[4], Box(383, 150, 32, 32));
    EXPECT_EQ(npc.keypad.keys[5], Box(223, 190, 32, 32));
    EXPECT_EQ(npc.keypad.keys[10], Box(223, 230, 32, 32));
    EXPECT_EQ(npc.keypad.ok, Box(265, 235, 70, 21));
    EXPECT_EQ(npc.keypad.cancel, Box(343, 235, 70, 21));
}

TEST(ShopLayoutsTest, TheDefaultTradeAndPersonalShopAreTheOriginals)
{
    const Client::Kernel::TradeLayout trade;
    const Client::Kernel::PersonalShopLayout shop;

    EXPECT_EQ(trade.window, Box(260, 0, 190, 433));
    EXPECT_EQ(trade.otherGrid, Box(15, 70, 160, 80));
    EXPECT_EQ(trade.ownGrid, Box(15, 270, 160, 80));
    EXPECT_EQ(trade.money, Box(26, 390, 24, 24));
    EXPECT_EQ(trade.ok, Box(97, 390, 24, 24));
    EXPECT_EQ(trade.close, Box(137, 390, 24, 24));
    EXPECT_EQ(shop.window, Box(260, 0, 190, 433));
    EXPECT_EQ(shop.grid, Box(15, 110, 160, 80));
    EXPECT_EQ(shop.open, Box(30, 396, 56, 24));
    EXPECT_EQ(shop.close, Box(105, 396, 56, 24));
    EXPECT_EQ(shop.title, Box(20, 65, 150, 24));
}

// The family's art is drawn by its documents with the game's sampling: nearest and clamp, but the trade's arrow. The
// terrain uploads accept_box01.jpg, so no set names it and it takes the default.
TEST(ShopLayoutsTest, TheFamilysArtIsSampledAsTheGames)
{
    using Client::Data::Textures::Filter;
    using Client::Data::Textures::Sampling;
    using Client::Data::Textures::Wrap;
    constexpr std::array<std::string_view, 36> Nearest{
        "Item_Back01.jpg",   "Item_Back02.jpg",  "Trading_line.jpg", "exit_01.jpg",      "exit_02.jpg",
        "buy_01.jpg",        "buy_02.jpg",       "sell_01.jpg",      "sell_02.jpg",      "repair_01.jpg",
        "repair_02.jpg",     "Item_Money.jpg",   "Money_01.jpg",     "Money_02.jpg",     "lock_01.jpg",
        "lock_02.jpg",       "lock_03.jpg",      "lock_04.jpg",      "Message_box.jpg",  "ok.jpg",
        "ok2.jpg",           "cancel.jpg",       "cancel2.jpg",      "Message_box1.jpg", "Message_box2.jpg",
        "bar.jpg",           "back1.jpg",        "back2.jpg",        "back3.jpg",        "Item_box.jpg",
        "InventoryBox2.jpg", "accept_box01.jpg", "accept_box02.jpg", "mix_button1.jpg",  "mix_button2.jpg",
        "text_button.jpg"};

    for (const std::string_view name : Nearest)
    {
        const std::optional<Sampling> sampling = Client::Assets::SamplingOfArt(std::format("Interface/{}", name));
        // The terrain uploads accept_box01.jpg (slot 0x122): it is in no set, and the default is the same.
        if (name == "accept_box01.jpg")
        {
            EXPECT_FALSE(sampling.has_value()) << name;
            continue;
        }
        ASSERT_TRUE(sampling.has_value()) << name;
        EXPECT_EQ(sampling->filter, Filter::Nearest) << name;
        EXPECT_EQ(sampling->wrap, Wrap::Clamp) << name;
    }
    const std::optional<Sampling> arrow = Client::Assets::SamplingOfArt("Interface/CursorSitDown.tga");
    ASSERT_TRUE(arrow.has_value());
    EXPECT_EQ(arrow->filter, Filter::Linear);
}

// ---------------------------------------------------------------------------------------------------------------
// The grids.

// How far the tests move a grid: two rows of cells down, so that the cell the old place had is not one of the new.
constexpr std::int32_t Down = 2 * CellUnits;

LayoutBox& GridBoxOf(WorldState& world, ShopGrid grid)
{
    NpcWindowLayouts& npc = world.GameUi().npcLayouts;
    switch (grid)
    {
    case ShopGrid::Shop:
        return npc.shop.grid;
    case ShopGrid::Vault:
        return npc.vault.grid;
    case ShopGrid::TradeOwn:
        return world.Hud().tradeLayout.ownGrid;
    case ShopGrid::TradeOther:
        return world.Hud().tradeLayout.otherGrid;
    case ShopGrid::ChaosBox:
        return npc.chaosBox.grid;
    case ShopGrid::CastleCraft:
        return npc.castleCraft.grid;
    case ShopGrid::TrainerBox:
        return npc.trainer.grid;
    default:
        return world.PersonalShop().layout.grid;
    }
}

// The corner a grid's window adds to its box.
std::int32_t OriginOf(ShopGrid grid)
{
    return grid == ShopGrid::TrainerBox ? 0 : WindowCornerX;
}

struct GridCase
{
    ShopGrid grid;
};

void PrintTo(const GridCase& tested, std::ostream* out)
{
    *out << Client::Tests::PlaceOfGrid(tested.grid).name;
}

constexpr std::array<GridCase, 9> Grids{{{ShopGrid::Shop},
                                         {ShopGrid::Vault},
                                         {ShopGrid::TradeOwn},
                                         {ShopGrid::TradeOther},
                                         {ShopGrid::ChaosBox},
                                         {ShopGrid::CastleCraft},
                                         {ShopGrid::TrainerBox},
                                         {ShopGrid::OwnShop},
                                         {ShopGrid::OtherShop}}};

constexpr std::uint16_t Potion = 0x1c00;
// The trainer's box takes no potion.
constexpr std::uint16_t ChaosJewel = 0x180f;

ScenePress On(Gesture gesture, std::int32_t x, std::int32_t y, const char* note, Canvas canvas = Canvas::Right)
{
    return {gesture, canvas, {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f}, {}, note};
}

class ShopMovedScene : public Client::Tests::ShopGuiScene
{
public:
    [[nodiscard]] WorldState& Mutable()
    {
        return *m_world;
    }
    void OpenTheWindow(ShopGrid grid)
    {
        OpenTheGrid(grid);
        Settle();
        // A window's document gives its layout at every frame; without its port, one moved by hand stays.
        if (grid == ShopGrid::Shop)
            m_world->States().npcWindows.ports.showShop = {};
        if (grid == ShopGrid::Vault)
            m_world->States().npcWindows.ports.showVault = {};
        if (grid == ShopGrid::CastleCraft)
            m_world->States().castleSiege.windowPorts = nullptr;
        if (grid == ShopGrid::TradeOwn || grid == ShopGrid::TradeOther)
            m_world->States().tradePorts.show = {};
        if (grid == ShopGrid::OwnShop || grid == ShopGrid::OtherShop)
            m_world->States().personalShopPorts.show = {};
        if (grid == ShopGrid::ChaosBox)
            m_world->States().chaosMix.ports.show = {};
        if (grid == ShopGrid::TrainerBox)
            m_world->States().npcWindows.trainerPorts = {};
    }
    void OpenThePiece(ShopPiece piece)
    {
        OpenByPacket(piece);
        Settle();
        if (piece == ShopPiece::Agreement)
            m_world->States().npcWindows.ports.showAgreement = {};
        if (piece == ShopPiece::Trade)
            m_world->States().tradePorts.show = {};
        if (piece == ShopPiece::Trainer)
            m_world->States().npcWindows.trainerPorts = {};
    }
    void Settle()
    {
        m_world->Dialogs().current = 0;
        Run("opened");
    }

    [[nodiscard]] std::vector<std::string> Lines(const ScenePress& press)
    {
        return Play(press, [](const Client::Tests::GuiScene& scene) { return Client::Tests::ShopProbe(scene); });
    }

    // The packets the press sent, as the frames' lines have them.
    [[nodiscard]] static std::string SentBy(const std::vector<std::string>& lines)
    {
        std::string sent;
        for (const std::string& line : lines)
        {
            const std::size_t from = line.find("| sent ");
            if (from == std::string::npos)
                continue;
            const std::string frame = line.substr(from + 7, line.find(" |", from + 7) - from - 7);
            if (frame != "-")
                sent += frame + " ";
        }
        return sent;
    }
};

class ShopMovedGridTest : public ShopMovedScene, public ::testing::WithParamInterface<GridCase>
{
protected:
    [[nodiscard]] static std::uint16_t ItemOf(ShopGrid grid)
    {
        return grid == ShopGrid::TrainerBox ? ChaosJewel : Potion;
    }
};

TEST_P(ShopMovedGridTest, AMovedGridMovesItsHoverAndItsDrop)
{
    const ShopGrid grid = GetParam().grid;
    OpenTheWindow(grid);
    LayoutBox& box = GridBoxOf(*m_world, grid);
    box.top += Down;
    Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, grid), 0, ItemOf(grid), 1, 1, 5);
    Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, ItemOf(grid), 1, 1, 3);
    const std::int32_t x = OriginOf(grid) + box.left + 9;
    const std::int32_t y = box.top + 9;
    static_cast<void>(Sent());

    static_cast<void>(Lines(On(Gesture::Hover, x, y - Down, "old")));
    EXPECT_EQ(static_cast<int>(m_world->GameUi().hoveredItem.place), 0);
    static_cast<void>(Lines(On(Gesture::Hover, x, y, "new")));
    EXPECT_NE(static_cast<int>(m_world->GameUi().hoveredItem.place), 0);

    // A drop on the shop's window is a sale, which has its own box (TheSaleFollowsItsArea), and neither the other's
    // grid of a trade nor another's shop takes a drop.
    if (grid == ShopGrid::Shop || grid == ShopGrid::TradeOther || grid == ShopGrid::OtherShop)
        return;
    // The inventory's potion, taken and left two cells to the right of the grid's first.
    const ScenePress take =
        On(Gesture::Left, InventoryCornerX + 15 + 2 * CellUnits + 9, 200 + 2 * CellUnits + 9, "take");
    static_cast<void>(Lines(take));
    ASSERT_GT(m_world->Cursor().count, 0);
    const std::vector<std::string> old = Lines(On(Gesture::Left, x + 4 * CellUnits, y - Down, "leave-old"));
    EXPECT_EQ(SentBy(old), "");
    if (m_world->Cursor().count == 0)
        static_cast<void>(Lines(take));
    ASSERT_GT(m_world->Cursor().count, 0);
    const std::vector<std::string> left = Lines(On(Gesture::Left, x + 4 * CellUnits, y, "leave-new"));
    // The own shop asks for the price; the others send the move.
    if (grid == ShopGrid::OwnShop)
        EXPECT_NE(m_world->Dialogs().current, 0);
    else
        EXPECT_NE(SentBy(left).find("c10e24"), std::string::npos) << SentBy(left);
}

INSTANTIATE_TEST_SUITE_P(Grids, ShopMovedGridTest, ::testing::ValuesIn(Grids));

class ShopMovedDrawingTest : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<GridCase>
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    Client::Tables::GameData m_data;

    [[nodiscard]] static PieceState FullGrid(ShopGrid grid)
    {
        const std::string name = std::format("{}-llena", Client::Tests::PlaceOfGrid(grid).name);
        for (PieceState& state : Client::Tests::GridStates())
        {
            if (state.name == name)
                return state;
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    // The full grid with `move` over what its window's opener leaves.
    [[nodiscard]] static PieceState Moved(const PieceState& full, std::function<void(WorldState&)> move)
    {
        PieceState state = full;
        state.setUp = [setUp = full.setUp, move = std::move(move)](ShopScene& scene)
        {
            setUp(scene);
            move(scene.world);
        };
        return state;
    }

    // The state the moved box must draw as: the window's corner moved as far, with the box where it was. The trainer
    // has no corner: its grid is where the chaos box's stands.
    [[nodiscard]] static PieceState WithTheCornerMoved(ShopGrid grid)
    {
        const ShopGrid same = grid == ShopGrid::TrainerBox ? ShopGrid::ChaosBox : grid;
        PieceState full = FullGrid(same);
        return Moved(full,
                     [same](WorldState& world)
                     {
                         if (same == ShopGrid::TradeOwn || same == ShopGrid::TradeOther)
                             world.Hud().tradeY += Down;
                         else if (same == ShopGrid::OwnShop || same == ShopGrid::OtherShop)
                             world.PersonalShop().windowY += Down;
                         else
                             world.GameUi().npcWindowY += Down;
                     });
    }

    // The full grid's state: the other's trade grid fills only itself, as the own one does.
    [[nodiscard]] static PieceState WithTheBoxMoved(ShopGrid grid)
    {
        return Moved(FullGrid(grid), [grid](WorldState& world) { GridBoxOf(world, grid).top += Down; });
    }
};

TEST_P(ShopMovedDrawingTest, AMovedGridMovesItsItemsAndItsNumbers)
{
    const ShopGrid grid = GetParam().grid;
    constexpr Client::Core::PixelSize Screen{1024, 768};
    const auto items = [this, Screen](const PieceState& state)
    {
        ShopScene scene(m_data, Screen);
        std::vector<std::string> lines = Client::Tests::ItemsOfTheGrids(scene, state);
        // The rand() is the window's own.
        std::erase_if(lines, [](const std::string& line) { return !line.starts_with("origin"); });
        return lines;
    };
    const auto numbers = [this, Screen](const PieceState& state)
    {
        ShopScene scene(m_data, Screen);
        return Client::Tests::DrawThePiece(scene, state).numbers.numbers;
    };

    EXPECT_EQ(items(WithTheBoxMoved(grid)), items(WithTheCornerMoved(grid)));
    EXPECT_NE(items(WithTheBoxMoved(grid)), items(FullGrid(grid)));
    EXPECT_EQ(numbers(WithTheBoxMoved(grid)), numbers(WithTheCornerMoved(grid)));
    EXPECT_NE(numbers(WithTheBoxMoved(grid)), numbers(FullGrid(grid)));
}

INSTANTIATE_TEST_SUITE_P(Grids, ShopMovedDrawingTest, ::testing::ValuesIn(Grids));

class ShopMovedReaderTest : public ShopMovedScene
{
};

TEST_F(ShopMovedReaderTest, TheAutomaticMoveAimsAtTheMovedVault)
{
    OpenTheWindow(ShopGrid::Vault);
    m_world->GameUi().npcLayouts.vault.grid.top += Down;
    const std::uint16_t sword = 0x0001;
    Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, sword, 1, 2, 20);
    static_cast<void>(Sent());

    const std::vector<std::string> lines =
        Lines(On(Gesture::Right, InventoryCornerX + 15 + 2 * CellUnits + 9, 200 + 2 * CellUnits + 9, "right"));

    // The free cell is the grid's last but one row of its right column: aimed at the old place, two rows off.
    EXPECT_NE(SentBy(lines).find("c10e24"), std::string::npos) << SentBy(lines);
    EXPECT_EQ(m_world->GameUi().automaticMouseX, WindowCornerX + 15 + 7 * CellUnits);
    EXPECT_EQ(m_world->GameUi().automaticMouseY, 50 + Down + 13 * CellUnits);
}

TEST_F(ShopMovedReaderTest, TheSaleFollowsItsArea)
{
    OpenTheWindow(ShopGrid::Shop);
    m_world->GameUi().npcLayouts.shop.sellArea = Box(0, 380, 100, 40);
    Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, Potion, 1, 1, 3);
    static_cast<void>(Sent());
    static_cast<void>(
        Lines(On(Gesture::Left, InventoryCornerX + 15 + 2 * CellUnits + 9, 200 + 2 * CellUnits + 9, "take")));
    ASSERT_GT(m_world->Cursor().count, 0);

    // Inside the original's area and outside the grid's cells: the item goes back to the inventory.
    const std::vector<std::string> old = Lines(On(Gesture::Left, WindowCornerX + 185, 100, "old"));
    EXPECT_EQ(SentBy(old), "");
    static_cast<void>(
        Lines(On(Gesture::Left, InventoryCornerX + 15 + 2 * CellUnits + 9, 200 + 2 * CellUnits + 9, "take")));
    ASSERT_GT(m_world->Cursor().count, 0);
    const std::vector<std::string> sold = Lines(On(Gesture::Left, WindowCornerX + 50, 400, "new"));
    EXPECT_NE(SentBy(sold).find("c10433"), std::string::npos) << SentBy(sold);
}

TEST_F(ShopMovedReaderTest, ABuyFollowsTheMovedGrid)
{
    OpenTheWindow(ShopGrid::Shop);
    m_world->GameUi().npcLayouts.shop.grid.top += Down;
    Client::Tests::PutGridItem(m_world->NpcGrids().grid, 0, Potion, 1, 1, 5);
    static_cast<void>(Sent());

    EXPECT_EQ(SentBy(Lines(On(Gesture::Left, WindowCornerX + 24, 59, "old"))), "");
    const std::vector<std::string> bought = Lines(On(Gesture::Left, WindowCornerX + 24, 59 + Down, "new"));
    EXPECT_NE(SentBy(bought).find("c10432"), std::string::npos) << SentBy(bought);
}

TEST_F(ShopMovedReaderTest, TheCraftListKeepsItsGridWhenTheChaosBoxMoves)
{
    OpenTheWindow(ShopGrid::CastleCraft);
    m_world->GameUi().npcLayouts.chaosBox.grid.top += Down;
    Client::Tests::PutGridItem(m_world->NpcGrids().chaosBox, 0, Potion, 1, 1, 5);

    static_cast<void>(Lines(On(Gesture::Hover, WindowCornerX + 24, 119, "hover")));

    EXPECT_NE(static_cast<int>(m_world->GameUi().hoveredItem.place), 0);
}

TEST_F(ShopMovedReaderTest, TheChaosBoxKeepsItsGridWhenTheCraftListMoves)
{
    OpenTheWindow(ShopGrid::ChaosBox);
    m_world->GameUi().npcLayouts.castleCraft.grid.top += Down;
    Client::Tests::PutGridItem(m_world->NpcGrids().chaosBox, 0, Potion, 1, 1, 5);

    static_cast<void>(Lines(On(Gesture::Hover, WindowCornerX + 24, 119, "hover")));

    EXPECT_NE(static_cast<int>(m_world->GameUi().hoveredItem.place), 0);
}

// ---------------------------------------------------------------------------------------------------------------
// The mouse over a window.

struct OverCase
{
    std::string_view name;
    std::function<void(ShopMovedScene&)> open;
    std::function<LayoutBox&(WorldState&)> box;
    std::int32_t left = WindowCornerX;
};

void PrintTo(const OverCase& tested, std::ostream* out)
{
    *out << tested.name;
}

std::function<void(ShopMovedScene&)> Grid(ShopGrid grid)
{
    return [grid](ShopMovedScene& scene) { scene.OpenTheWindow(grid); };
}

std::function<void(ShopMovedScene&)> Piece(ShopPiece piece)
{
    return [piece](ShopMovedScene& scene) { scene.OpenThePiece(piece); };
}

std::vector<OverCase> Windows()
{
    const auto npc = [](WorldState& world) -> NpcWindowLayouts& { return world.GameUi().npcLayouts; };
    return {
        {"tienda", Grid(ShopGrid::Shop), [npc](WorldState& world) -> LayoutBox& { return npc(world).shop.window; }},
        {"baul", Grid(ShopGrid::Vault), [npc](WorldState& world) -> LayoutBox& { return npc(world).vault.window; }},
        {"caos", Grid(ShopGrid::ChaosBox),
         [npc](WorldState& world) -> LayoutBox& { return npc(world).chaosBox.window; }},
        {"acuerdo", Piece(ShopPiece::Agreement),
         [npc](WorldState& world) -> LayoutBox& { return npc(world).agreement.window; }, InventoryCornerX},
        {"comercio", Grid(ShopGrid::TradeOwn),
         [](WorldState& world) -> LayoutBox& { return world.Hud().tradeLayout.window; }},
        {"tienda-personal", Grid(ShopGrid::OwnShop),
         [](WorldState& world) -> LayoutBox& { return world.PersonalShop().layout.window; }},
        {"entrenador", Piece(ShopPiece::Trainer),
         [npc](WorldState& world) -> LayoutBox& { return npc(world).trainer.small; }, 213},
        {"entrenador-caja", Grid(ShopGrid::TrainerBox),
         [npc](WorldState& world) -> LayoutBox& { return npc(world).trainer.box; }},
    };
}

class ShopWindowSizeTest : public ShopMovedScene, public ::testing::WithParamInterface<OverCase>
{
};

TEST_P(ShopWindowSizeTest, TheMouseOverAWindowFollowsItsSize)
{
    const OverCase& window = GetParam();
    window.open(*this);
    const auto onUi = [this, &window](std::int32_t x)
    {
        static_cast<void>(Lines(On(Gesture::Hover, window.left + x, 100, "over")));
        return m_world->GameUi().mouseOnUi != 0;
    };
    ASSERT_TRUE(onUi(150));

    window.box(*m_world).width = 100;

    EXPECT_FALSE(onUi(150));
    EXPECT_TRUE(onUi(50));
}

INSTANTIATE_TEST_SUITE_P(Windows, ShopWindowSizeTest, ::testing::ValuesIn(Windows()));

// ---------------------------------------------------------------------------------------------------------------
// The buttons.

struct Press
{
    const WorldState& world;
    const std::string& sent;
};

// A button of a window: how it is opened, its box, where the test moves it and what its press does.
struct ButtonCase
{
    std::string_view name;
    std::function<void(ShopMovedScene&)> ready;
    std::function<LayoutBox&(WorldState&)> box;
    // Added to the box: the screen's place of what counts from it.
    std::int32_t originX = 0;
    std::int32_t movedLeft = 0;
    std::int32_t movedTop = 0;
    std::function<bool(const Press&)> pressed;
    Canvas canvas = Canvas::Right;
};

void PrintTo(const ButtonCase& tested, std::ostream* out)
{
    *out << tested.name;
}

bool Sent(const Press& press, std::string_view bytes)
{
    return press.sent.find(bytes) != std::string::npos;
}

// What a press may change.
std::string StateOf(const WorldState& world)
{
    const Client::Ui::PanelState& panels = world.Panels();
    const auto& typed = world.WarehouseLock().typedNumber;
    return std::format("panels={}{}{}{}{}{} trainer={} agreed={} repair={},{} dialog={} warning={} keypad={} typed={} "
                       "ok={} shop={} sound={}",
                       panels.inventory, panels.npcShop, panels.warehouse, panels.chaosBox, panels.trade,
                       panels.panel2000, panels.delegated.trainer, panels.field78abb08, panels.repairMode,
                       panels.repairCursor, world.Dialogs().current, world.Trade().warningKind,
                       world.GameUi().field78abb20,
                       std::ranges::count_if(typed, [](std::uint8_t digit) { return digit != 0; }), world.Trade().ownOk,
                       world.PersonalShop().dialogMode, world.LastSoundId() ? world.LastSoundId()->Value() : -1);
}

// A sound no press asks for.
constexpr Client::Audio::SoundId NoPressSound{1};
constexpr std::int32_t ClickSound = 0x19;
// The slot of the personal shop's first cell.
constexpr std::int32_t FirstShopSlot = 0x4c;

std::function<void(ShopMovedScene&)> Repairs(ShopGrid grid)
{
    return [grid](ShopMovedScene& scene)
    {
        scene.OpenTheWindow(grid);
        scene.Mutable().Panels().field78abb09 = 1;
    };
}

std::function<void(ShopMovedScene&)> TrainerAt(std::int32_t mode)
{
    return [mode](ShopMovedScene& scene)
    {
        scene.OpenThePiece(ShopPiece::Trainer);
        scene.Mutable().Panels().delegated.trainer = mode;
        scene.Settle();
    };
}

// Both pets worn, damaged, with the zen for their recovery.
void PutThePets(WorldState& world)
{
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.zen = 1'000'000'000;
    for (const auto& [slot, type] : {std::pair{std::size_t{8}, Client::Tables::ItemCodes::DarkHorse},
                                     std::pair{std::size_t{1}, Client::Tables::ItemCodes::DarkRaven}})
    {
        Client::Kernel::ItemState& pet = own.equipment[slot];
        pet = Client::Kernel::ItemState{};
        pet.id = static_cast<std::uint16_t>(type);
        pet.durability = 1;
        pet.occupied = 1;
    }
}

// The raven's mix: a spirit of level 1, two jewels of bless and two of soul, one of creation and one of chaos.
void TrainerBoxWithTheMix(ShopMovedScene& scene)
{
    scene.OpenTheWindow(ShopGrid::TrainerBox);
    const std::span<Client::Kernel::ItemState> cells = scene.Mutable().NpcGrids().trainerBox;
    namespace Codes = Client::Tables::ItemCodes;
    const std::array<Client::Tables::ItemCode, 7> mix{Codes::Spirit,      Codes::JewelOfBless, Codes::JewelOfBless,
                                                      Codes::JewelOfSoul, Codes::JewelOfSoul,  Codes::JewelOfCreation,
                                                      Codes::JewelOfChaos};
    for (std::size_t at = 0; at < mix.size(); ++at)
        Client::Tests::PutGridItem(cells, at, static_cast<std::uint16_t>(mix[at]), 1, 1, 1, at == 0 ? 1 : 0);
}

std::function<void(ShopMovedScene&)> Keypad(std::string_view typed)
{
    return [typed](ShopMovedScene& scene)
    {
        scene.OpenTheWindow(ShopGrid::Vault);
        auto& number = scene.Mutable().WarehouseLock().typedNumber;
        number.fill(0);
        std::ranges::copy(typed, number.begin());
        scene.Mutable().GameUi().field78abb20 = 3;
        scene.Run("keypad");
        scene.Mutable().States().keypadPorts.show = {};
    };
}

NpcWindowLayouts& Npc(WorldState& world)
{
    return world.GameUi().npcLayouts;
}

void AddTheShopButtons(std::vector<ButtonCase>& cases)
{
    cases.push_back({"tienda-reparar-cursor", Repairs(ShopGrid::Shop),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).shop.buy; }, WindowCornerX, 25, 325,
                     [](const Press& press) { return press.world.Panels().repairCursor != 0; }});
    cases.push_back({"tienda-reparar", Repairs(ShopGrid::Shop),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).shop.repair; }, WindowCornerX, 85, 325,
                     [](const Press& press) { return press.world.Panels().repairMode != 0; }});
    cases.push_back({"tienda-reparar-todo", Repairs(ShopGrid::Shop),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).shop.repairAll; }, WindowCornerX, 115, 325,
                     [](const Press& press) { return Sent(press, "c10534"); }});
    cases.push_back({"baul-depositar", Grid(ShopGrid::Vault), [](WorldState& world) -> LayoutBox&
                     { return Npc(world).vault.deposit; }, WindowCornerX, 26, 355, [](const Press& press)
                     { return press.world.Dialogs().current == 0x73 && press.world.Trade().field78abacc == 0; }});
    cases.push_back({"baul-retirar", Grid(ShopGrid::Vault), [](WorldState& world) -> LayoutBox&
                     { return Npc(world).vault.withdraw; }, WindowCornerX, 76, 355, [](const Press& press)
                     { return press.world.Dialogs().current == 0x73 && press.world.Trade().field78abacc == 1; }});
    cases.push_back({"baul-candado", Grid(ShopGrid::Vault),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).vault.lock; }, WindowCornerX, 126, 355,
                     [](const Press& press) { return press.world.GameUi().field78abb20 != 0; }});
    cases.push_back({"caos-mezclar", Grid(ShopGrid::ChaosBox),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).chaosBox.mix; }, WindowCornerX, 75, 240,
                     [](const Press& press) { return press.world.LastSoundId()->Value() == ClickSound; }});
}

void AddTheAgreementButtons(std::vector<ButtonCase>& cases)
{
    const auto agreed = [](ShopMovedScene& scene)
    {
        scene.OpenThePiece(ShopPiece::Agreement);
        scene.Mutable().Panels().field78abb08 = 1;
    };
    cases.push_back({"acuerdo-casilla", Piece(ShopPiece::Agreement),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).agreement.checkbox; }, InventoryCornerX,
                     25, 100, [](const Press& press) { return press.world.Panels().field78abb08 == 1; }});
    cases.push_back({"acuerdo-aceptar", agreed,
                     [](WorldState& world) -> LayoutBox& { return Npc(world).agreement.accept; }, InventoryCornerX, 35,
                     130, [](const Press& press) { return press.world.Trade().warningKind == 4; }});
    cases.push_back({"acuerdo-volver", Piece(ShopPiece::Agreement),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).agreement.back; }, InventoryCornerX, 35,
                     160, [](const Press& press) { return Sent(press, "c10331"); }});
    cases.push_back({"acuerdo-cerrar", Piece(ShopPiece::Agreement),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).agreement.close; }, InventoryCornerX, 25,
                     200, [](const Press& press) { return Sent(press, "c10331"); }});
}

void AddTheTradeAndShopButtons(std::vector<ButtonCase>& cases)
{
    const auto trade = [](WorldState& world) -> Client::Kernel::TradeLayout& { return world.Hud().tradeLayout; };
    const auto shop = [](WorldState& world) -> Client::Kernel::PersonalShopLayout&
    { return world.PersonalShop().layout; };
    cases.push_back({"comercio-zen", Grid(ShopGrid::TradeOwn),
                     [trade](WorldState& world) -> LayoutBox& { return trade(world).money; }, WindowCornerX, 26, 200,
                     [](const Press& press) { return press.world.Dialogs().current == 0x73; }});
    cases.push_back({"comercio-ok", Grid(ShopGrid::TradeOwn),
                     [trade](WorldState& world) -> LayoutBox& { return trade(world).ok; }, WindowCornerX, 97, 200,
                     [](const Press& press) { return press.world.Trade().ownOk == 1; }});
    cases.push_back({"comercio-cerrar", Grid(ShopGrid::TradeOwn),
                     [trade](WorldState& world) -> LayoutBox& { return trade(world).close; }, WindowCornerX, 137, 200,
                     [](const Press& press) { return Sent(press, "c1033d"); }});
    const auto opened = [](ShopMovedScene& scene)
    {
        scene.OpenTheWindow(ShopGrid::OwnShop);
        scene.Mutable().PersonalShop().ownOpen = 1;
    };
    // An item with its price and a title: the button asks whether to open the shop.
    const auto ready = [](ShopMovedScene& scene)
    {
        scene.OpenTheWindow(ShopGrid::OwnShop);
        Client::Kernel::PersonalShopState& shops = scene.Mutable().PersonalShop();
        Client::Tests::PutGridItem(scene.Mutable().Inventory().secondCells, 0, Potion, 1, 1, 1);
        shops.pricesBuilt = true;
        shops.ownPrices[FirstShopSlot] = 100;
        shops.ownTitle = "x";
    };
    cases.push_back({"tienda-personal-abrir", ready,
                     [shop](WorldState& world) -> LayoutBox& { return shop(world).open; }, WindowCornerX, 30, 330,
                     [](const Press& press) { return press.world.Dialogs().current != 0; }});
    cases.push_back({"tienda-personal-cerrar", opened,
                     [shop](WorldState& world) -> LayoutBox& { return shop(world).close; }, WindowCornerX, 105, 330,
                     [](const Press& press) { return Sent(press, "3f03"); }});
    cases.push_back({"tienda-personal-titulo", Grid(ShopGrid::OwnShop),
                     [shop](WorldState& world) -> LayoutBox& { return shop(world).title; }, WindowCornerX, 20, 30,
                     [](const Press& press) { return press.world.PersonalShop().dialogMode == 1; }});
}

void AddTheTrainerButtons(std::vector<ButtonCase>& cases)
{
    const auto recovery = [](ShopMovedScene& scene)
    {
        TrainerAt(2)(scene);
        PutThePets(scene.Mutable());
    };
    const auto mode = [](std::int32_t wanted)
    { return [wanted](const Press& press) { return press.world.Panels().delegated.trainer == wanted; }; };
    cases.push_back({"entrenador-menu-recuperar", TrainerAt(1),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).trainer.menu[0]; }, 0, 259, 110, mode(2)});
    cases.push_back({"entrenador-menu-caja", TrainerAt(1),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).trainer.menu[1]; }, 0, 259, 110, mode(3)});
    cases.push_back({"entrenador-menu-cerrar", TrainerAt(1), [](WorldState& world) -> LayoutBox&
                     { return Npc(world).trainer.smallClose; }, 0, 393, 100, mode(0)});
    cases.push_back({"entrenador-caballo", recovery,
                     [](WorldState& world) -> LayoutBox& { return Npc(world).trainer.recovery[0]; }, 0, 259, 100,
                     [](const Press& press) { return Sent(press, "3408"); }});
    cases.push_back({"entrenador-cuervo", recovery,
                     [](WorldState& world) -> LayoutBox& { return Npc(world).trainer.recovery[1]; }, 0, 259, 100,
                     [](const Press& press) { return Sent(press, "3401"); }});
    cases.push_back({"entrenador-mezclar", TrainerBoxWithTheMix,
                     [](WorldState& world) -> LayoutBox& { return Npc(world).trainer.mix; }, 0, 335, 250,
                     [](const Press& press) { return Sent(press, "86"); }});
    cases.push_back({"entrenador-caja-cerrar", Grid(ShopGrid::TrainerBox), [](WorldState& world) -> LayoutBox&
                     { return Npc(world).trainer.boxClose; }, 0, 280, 340, mode(0)});
}

void AddTheKeypadButtons(std::vector<ButtonCase>& cases)
{
    const auto typed = [](std::ptrdiff_t length)
    {
        return [length](const Press& press)
        {
            const auto& number = press.world.WarehouseLock().typedNumber;
            return press.world.LastSoundId()->Value() == ClickSound &&
                   std::ranges::count_if(number, [](std::uint8_t digit) { return digit != 0; }) == length;
        };
    };
    const auto key = [](std::size_t at)
    {
        return [at](WorldState& world) -> LayoutBox& { return Npc(world).keypad.keys[at]; };
    };
    cases.push_back({"teclado-0", Keypad(""), key(0), 0, 223, 300, typed(1), Canvas::Hud});
    cases.push_back({"teclado-7", Keypad(""), key(7), 0, 303, 300, typed(1), Canvas::Hud});
    cases.push_back({"teclado-borrar", Keypad("12"), key(10), 0, 223, 300, typed(1), Canvas::Hud});
    cases.push_back({"teclado-ok", Keypad("1234"), [](WorldState& world) -> LayoutBox& { return Npc(world).keypad.ok; },
                     0, 265, 300, [](const Press& press) { return press.world.LastSoundId()->Value() == ClickSound; },
                     Canvas::Hud});
    cases.push_back({"teclado-cancelar", Keypad("12"),
                     [](WorldState& world) -> LayoutBox& { return Npc(world).keypad.cancel; }, 0, 343, 340,
                     [](const Press& press) { return press.world.GameUi().field78abb20 == 0; }, Canvas::Hud});
}

std::vector<ButtonCase> Buttons()
{
    std::vector<ButtonCase> cases;
    AddTheShopButtons(cases);
    AddTheAgreementButtons(cases);
    AddTheTradeAndShopButtons(cases);
    AddTheTrainerButtons(cases);
    AddTheKeypadButtons(cases);
    return cases;
}

class ShopMovedButtonTest : public ShopMovedScene, public ::testing::WithParamInterface<ButtonCase>
{
protected:
    // The left button down and up in the middle of `box`: what was sent.
    std::string PressOn(const LayoutBox& box)
    {
        const ButtonCase& button = GetParam();
        Mutable().RequestSound(NoPressSound);
        static_cast<void>(Sent());
        return SentBy(Lines(On(Gesture::Left, button.originX + box.left + box.width / 2, box.top + box.height / 2,
                               "press", button.canvas)));
    }
};

TEST_P(ShopMovedButtonTest, AMovedButtonMovesItsClick)
{
    const ButtonCase& button = GetParam();
    button.ready(*this);
    LayoutBox& box = button.box(*m_world);
    const LayoutBox original = box;
    box.left = button.movedLeft;
    box.top = button.movedTop;
    m_world->RequestSound(NoPressSound);
    const std::string before = StateOf(*m_world);

    EXPECT_EQ(PressOn(original), "");
    EXPECT_EQ(StateOf(*m_world), before);

    const std::string sent = PressOn(box);
    EXPECT_TRUE(button.pressed(Press{*m_world, sent})) << sent << " | " << StateOf(*m_world);
}

INSTANTIATE_TEST_SUITE_P(Buttons, ShopMovedButtonTest, ::testing::ValuesIn(Buttons()),
                         [](const ::testing::TestParamInfo<ButtonCase>& tested)
                         {
                             std::string name{tested.param.name};
                             std::ranges::replace(name, '-', '_');
                             return name;
                         });
} // namespace
