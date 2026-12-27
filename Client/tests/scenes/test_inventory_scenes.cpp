#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Gui/CharacterWindows.h"
#include "Gui/InventoryWindows.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/TradeWindows.h"
#include "Gui/QuestWindows.h"
#include "Gui/SkinFiles.h"
#include "Hud/GameInventoryHud.h"
#include "Input/InputEvent.h"
#include "Hud/InventoryView.h"
#include "Kernel/WindowLayouts.h"
#include "Session/RuntimeStates.h"
#include "Input/Key.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/ItemState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/QuickSlots.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Kernel/CursorItem.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Scenes/GameScene.h"
#include "Player/ItemSetState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/BarArt.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/InventoryViews.h"
#include "support/LinesInPieces.h"
#include "support/RecordingFrameTarget.h"
#include "support/SkinDocuments.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The inventory in a game scene (inventory Task 3): its 3D items where they stood, and its clicks and helps as they
// were.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Tests::InventoryScene;
using Client::Tests::InventoryState;
using Client::Tests::ScenePress;

std::filesystem::path InventoryData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "inventory" / name;
}

constexpr std::string_view ItemsHeader =
    "inventory Task 3, Step 1: the 3D items of each state of support/InventoryScenes.h at 1024 x 768 and 1920 x 1080\n"
    "(the Right canvas's pass): the origins of the triangles in the order they are drawn, as bits, and the rand() and\n"
    "the angles after them, as the ported code of 4ee2eec7 drew them.";

constexpr std::string_view PressesHeader =
    "inventory Task 3, Step 1: each frame of the presses on the inventory (test_inventory_scenes.cpp's scripts) at\n"
    "1920 x 1080 on the Right canvas, recorded with the ported rectangles at 4ee2eec7: the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, and the inventory's probe.";

// The window's corner is (450, 0), and (260, 0) beside the character: a cell of column c and row r spans x corner + 15
// + 20c and y 200 + 20r, 20 square. The right hand's slot is (584, 89, 40 x 60) and the armor's (525, 89, 40 x 60).
constexpr float OwnCorner = 450.0f;
constexpr float BesideCorner = 260.0f;
constexpr float GridTop = 200.0f;
constexpr float CellSize = 20.0f;

ScenePress At(Gesture gesture, float x, float y, const char* note, Key key = Key{})
{
    return {gesture, Canvas::Right, {x, y}, key, note};
}

// The middle of a cell of the grid whose window is at `corner`.
ScenePress Cell(Gesture gesture, int column, int row, const char* note, float corner = OwnCorner)
{
    return At(gesture, corner + 15.0f + CellSize * (static_cast<float>(column) + 0.5f),
              GridTop + CellSize * (static_cast<float>(row) + 0.5f), note);
}

// A stretch of the script: it starts from a world of its own (the inventory open or closed), because a move waits for
// its reply, which the scene's server does not send, and the cursor keeps the item until then.
struct Stretch
{
    bool inventoryOpen = true;
    std::vector<ScenePress> presses;
};

// The window: the world, I, the window, a potion used and put in a quick slot, the close, repair and shop buttons with
// their helps and the set label.
Stretch TheWindow()
{
    return {false,
            {
                At(Gesture::Hover, 200.0f, 200.0f, "world"),
                At(Gesture::Key, 200.0f, 200.0f, "open-with-i", Key::I),
                At(Gesture::Hover, 500.0f, 250.0f, "window"),
                Cell(Gesture::Right, 0, 0, "use-the-potion"),
                Cell(Gesture::Hover, 0, 0, "over-the-potion"),
                At(Gesture::CtrlKey, 475.0f, 210.0f, "ctrl-q", Key::Q),
                At(Gesture::Hover, 482.0f, 407.0f, "close-help"),
                At(Gesture::Hover, 510.0f, 407.0f, "repair-help"),
                At(Gesture::Left, 510.0f, 407.0f, "repair-on"),
                At(Gesture::Hover, 510.0f, 407.0f, "repair-on-help"),
                At(Gesture::Left, 510.0f, 407.0f, "repair-off"),
                At(Gesture::Hover, 538.0f, 407.0f, "shop-help"),
                At(Gesture::Left, 538.0f, 407.0f, "shop-open"),
                At(Gesture::Hover, 538.0f, 407.0f, "shop-open-help"),
                At(Gesture::Left, 538.0f, 407.0f, "shop-close"),
                At(Gesture::Hover, 500.0f, 50.0f, "set-label"),
                At(Gesture::Left, 482.0f, 407.0f, "close"),
                At(Gesture::Hover, 200.0f, 200.0f, "world-again"),
            }};
}

// Picks and drops: the sword picked and dropped elsewhere, the potion picked and dropped on the ground and at (5, 5),
// and another from cell (3, 3) to (6, 2). (A drop on a slot or a pick from one needs the published hero, which the
// scene does not have.)
std::vector<Stretch> ThePicks()
{
    return {
        {true, {Cell(Gesture::Left, 2, 0, "pick-the-sword"), Cell(Gesture::Left, 4, 4, "drop-elsewhere")}},
        {true, {Cell(Gesture::Left, 0, 0, "pick-the-potion"), At(Gesture::Left, 200.0f, 250.0f, "drop-on-the-ground")}},
        {true, {Cell(Gesture::Left, 0, 0, "pick-the-potion"), Cell(Gesture::Left, 5, 5, "drop-it-at-5-5")}},
        {true, {Cell(Gesture::Left, 3, 3, "pick-the-other"), Cell(Gesture::Left, 6, 2, "drop-it-at-6-2")}},
    };
}

// A cell's edges (column 3, row 3: x 525 to 545, y 260 to 280): a press just inside picks the item, one just outside
// does not. The same for the armor's slot (x 525 to 565, y 89 to 149), hovered: just inside marks it and shows its
// help, just outside does not. On the Right canvas at 1920 x 1080 a unit is 2.25 pixels and the canvas starts at pixel
// 480; the mouse takes the pixel the point maps to, truncated, and the game's unit is that pixel back, truncated. So a
// whole unit x lands one unit lower: the x of an edge is given as the .5 that lands on its own unit (525.5 is the unit
// 525, 524.5 the unit 524). TheEdgePressesStraddleTheirEdges checks that each pair differs.
std::vector<Stretch> TheEdges()
{
    struct Edge
    {
        float x;
        float y;
        const char* note;
    };
    constexpr std::array<Edge, 8> CellEdges{{{525.5f, 270.0f, "cell-left-in"},
                                             {524.5f, 270.0f, "cell-left-out"},
                                             {544.5f, 270.0f, "cell-right-in"},
                                             {545.5f, 270.0f, "cell-right-out"},
                                             {535.0f, 260.0f, "cell-top-in"},
                                             {535.0f, 259.5f, "cell-top-out"},
                                             {535.0f, 279.5f, "cell-bottom-in"},
                                             {535.0f, 280.0f, "cell-bottom-out"}}};
    constexpr std::array<Edge, 8> SlotEdges{{{525.5f, 120.0f, "slot-left-in"},
                                             {524.5f, 120.0f, "slot-left-out"},
                                             {564.5f, 120.0f, "slot-right-in"},
                                             {565.5f, 120.0f, "slot-right-out"},
                                             {545.0f, 89.5f, "slot-top-in"},
                                             {545.0f, 88.5f, "slot-top-out"},
                                             {545.0f, 148.5f, "slot-bottom-in"},
                                             {545.0f, 149.5f, "slot-bottom-out"}}};
    std::vector<Stretch> stretches;
    for (const Edge& edge : CellEdges)
        stretches.push_back({true, {At(Gesture::Left, edge.x, edge.y, edge.note)}});
    for (const Edge& edge : SlotEdges)
    {
        // Each from the empty corner, so that the hover of the previous one does not stay.
        stretches.push_back(
            {true, {At(Gesture::Hover, 200.0f, 200.0f, "away"), At(Gesture::Hover, edge.x, edge.y, edge.note)}});
    }
    return stretches;
}

// With the character open beside it (C, the window at 260), a pick and a drop again, the help and the close button.
Stretch TheWindowBesideTheCharacter()
{
    return {true,
            {
                At(Gesture::Key, 200.0f, 200.0f, "open-the-character", Key::C),
                At(Gesture::Hover, 330.0f, 250.0f, "beside"),
                Cell(Gesture::Left, 3, 3, "pick-at-260", BesideCorner),
                Cell(Gesture::Left, 1, 5, "drop-at-260", BesideCorner),
                At(Gesture::Hover, 330.0f, 407.0f, "close-help-at-260"),
                At(Gesture::Left, BesideCorner + 32.0f, 407.0f, "close-at-260"),
                At(Gesture::Hover, 200.0f, 200.0f, "world-again"),
            }};
}

// With the vault open (its window at 260, the inventory at 450): the hovers. The right-click that moves an item there
// by itself is not played: in this scene it moved nothing (the recording of it was a no-op), and the reader it would
// pin is covered by test_grid_item_use.
std::vector<Stretch> TheVaultStretches()
{
    return {{true,
             {At(Gesture::Hover, 500.0f, 250.0f, "window"), Cell(Gesture::Hover, 2, 0, "over-the-sword"),
              At(Gesture::Hover, 482.0f, 407.0f, "close-help"), At(Gesture::Hover, 200.0f, 200.0f, "world")}}};
}

// At level 49 (just short of repair): the repair button is not there, whatever is pressed on its place.
std::vector<Stretch> TheJustBelowRepairStretches()
{
    return {{true,
             {
                 At(Gesture::Hover, 500.0f, 250.0f, "window"),
                 At(Gesture::Hover, 510.0f, 407.0f, "repair-help"),
                 At(Gesture::Left, 510.0f, 407.0f, "repair"),
                 At(Gesture::Hover, 510.0f, 407.0f, "repair-help-again"),
                 At(Gesture::Left, 482.0f, 407.0f, "close"),
             }}};
}

// At level 6 (the shop button's first level, no repair): the shop's presses and the S key.
std::vector<Stretch> TheShopLevelStretches()
{
    return {{true,
             {
                 At(Gesture::Hover, 500.0f, 250.0f, "window"),
                 At(Gesture::Hover, 538.0f, 407.0f, "shop-help"),
                 At(Gesture::Left, 538.0f, 407.0f, "shop-open"),
                 At(Gesture::Left, 538.0f, 407.0f, "shop-close"),
                 At(Gesture::Key, 500.0f, 250.0f, "s-key", Key::S),
                 At(Gesture::Left, 482.0f, 407.0f, "close"),
             }}};
}

// The chat-less window beside the character with the event chips' window open as well (ChipsScenesTest opens both: the
// C key does not open the character while the chips are open): the chips draw after the inventory and hold the shared
// corner (450), so the next frame's presses find the grid at 450 + 15 although the inventory stands at 260.
Stretch TheChipsHoldTheCorner()
{
    return {true,
            {
                At(Gesture::Hover, 330.0f, 250.0f, "beside"),
                At(Gesture::Hover, 200.0f, 200.0f, "away"),
                Cell(Gesture::Hover, 3, 3, "over-the-chips-cell"),
                Cell(Gesture::Left, 3, 3, "pick-at-the-chips-corner"),
                Cell(Gesture::Left, 6, 6, "drop-at-the-chips-corner"),
                Cell(Gesture::Hover, 3, 3, "over-the-own-cell-at-260", BesideCorner),
                At(Gesture::Hover, 200.0f, 200.0f, "world-again"),
            }};
}

// The game scene with the hero's inventory open on a 1920 x 1080 screen: a sword and potions in the grid, an armor
// worn, and the quick slots as they start.
class InventoryScenesTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        own.level = Level();
        own.zen = 12345678;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        own.ClearEquipmentForEntry();
        m_world->Inventory().ClearForInventoryReply();
        Client::Tests::PutInventoryItem(*m_world, 0, 0x1c00, 1, 1, 3);
        Client::Tests::PutInventoryItem(*m_world, 2, 0x000e, 1, 3);
        Client::Tests::PutInventoryItem(*m_world, 27, 0x1c01, 1, 1, 1);
        Client::Tests::PutInventoryItem(*m_world, 9, 0x1c08, 1, 1, 20);
        Client::Kernel::ItemState& armor = own.equipment[3];
        armor.id = 0x1003;
        armor.occupied = 1;
        armor.durability = 20;
        OpenWindows();
    }

    // The set tables, which the tooltips of the worn set items read.
    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &m_data->itemSets->options,
                                              .itemSetTables = &*m_data->itemSets};
    }

    virtual std::uint16_t Level() const
    {
        return 50;
    }

    // Which windows each stretch starts with: the inventory open, or the world's.
    virtual void OpenWindows()
    {
        m_world->Panels().inventory = 1;
    }

    // The world as TheWorld leaves it, with the windows closed and the cursor and its wait empty.
    void StartAfresh(bool inventoryOpen)
    {
        m_world->Cursor() = Client::Kernel::CursorItem{};
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->GameUi().field5767954 = 0;
        m_world->GameUi().field78abb39 = 0;
        m_world->GameUi().hoveredItem = Client::Ui::HoveredItem{};
        m_world->ItemSets().byte9304 = 0;
        TheWorld();
        if (!inventoryOpen)
            m_world->Panels().inventory = 0;
    }

    // Each stretch from a world of its own, one after the other.
    [[nodiscard]] std::vector<std::string> Played(const std::vector<Stretch>& stretches)
    {
        std::vector<std::string> lines;
        for (const Stretch& stretch : stretches)
        {
            StartAfresh(stretch.inventoryOpen);
            for (std::string& line : PlayTheScript(stretch.presses, Probe()))
                lines.push_back(std::move(line));
        }
        return lines;
    }

    // The inventory's state after each frame: the cursor, the cells, the worn items, the item under the mouse and its
    // tooltip, the repair mode, the set window, the quick slots and the corner.
    [[nodiscard]] Client::Tests::Probe Probe()
    {
        return [this](const Client::Tests::GuiScene&)
        {
            const Client::Kernel::CursorItem& cursor = m_world->Cursor();
            const Client::Ui::GameUiState& ui = m_world->GameUi();
            std::vector<std::byte> bytes;
            for (const Client::Kernel::ItemState& cell : m_world->Inventory().cells)
            {
                for (const std::uint32_t value :
                     {static_cast<std::uint32_t>(cell.id), cell.occupied, static_cast<std::uint32_t>(cell.warning),
                      static_cast<std::uint32_t>(cell.durability)})
                {
                    for (unsigned shift = 0; shift < 32; shift += 8)
                        bytes.push_back(static_cast<std::byte>((value >> shift) & 0xffu));
                }
            }
            std::string worn;
            for (const Client::Kernel::ItemState& slot : m_world->OwnCharacter().equipment)
                worn += std::format("{:04x},", slot.id);
            const auto& quick = m_world->Hud().quickSlots;
            return std::format("cursor={}:{:04x}:{} cells={:016x} worn={} hover={}:{} tip={},{} w28={}/{} repair={} "
                               "set={} quick={},{},{} "
                               "corner={},{}",
                               cursor.count, cursor.item.id, cursor.slot78a6758, Client::Tests::Fnv1a64(bytes), worn,
                               static_cast<int>(ui.hoveredItem.place), ui.hoveredItem.index, ui.skillTooltipX,
                               ui.skillTooltipY, ui.field78abb28, ui.field78abb2c,
                               static_cast<int>(m_world->Panels().repairMode),
                               static_cast<int>(m_world->ItemSets().byte9304), quick.types[0], quick.types[1],
                               quick.types[2], m_world->Hud().inventoryX, m_world->Hud().inventoryY);
        };
    }
};

// The vault open with an item in it.
class VaultScenesTest : public InventoryScenesTest
{
protected:
    void OpenWindows() override
    {
        InventoryScenesTest::OpenWindows();
        m_world->Panels().warehouse = 1;
        m_world->GameUi().npcWindowX = 0x104;
        m_world->GameUi().npcWindowY = 0;
        Client::Kernel::ItemState& item = m_world->NpcGrids().grid[0];
        item.id = 0x1c03;
        item.occupied = 1;
        item.durability = 5;
    }
};

class LowLevelScenesTest : public InventoryScenesTest
{
protected:
    std::uint16_t Level() const override
    {
        return 49;
    }
};

class ShopLevelScenesTest : public InventoryScenesTest
{
protected:
    std::uint16_t Level() const override
    {
        return 6;
    }
};

// The same hero with the skin `movida`, whose inventory document has the grid 10 units lower.
class MovedGridScenesTest : public InventoryScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

// The event chips' window (0x78abb00) and the character open with the inventory, so that the inventory stands beside
// the character (260) while the chips write the shared corner (450). They are opened here, not with the C key: the
// panel registry does not open a window while the chips are open.
class ChipsScenesTest : public InventoryScenesTest
{
protected:
    void OpenWindows() override
    {
        InventoryScenesTest::OpenWindows();
        m_world->Panels().character = 1;
        m_world->Panels().field78abb00 = 1;
    }
};

// The documents' place as a test gives it: the corner (450, 0) and a layout the test moves, and the numbers' views the
// HUD showed.
class MovedLayoutScenesTest : public InventoryScenesTest
{
protected:
    void TheWorld() override
    {
        InventoryScenesTest::TheWorld();
        m_layout = {};
        m_layout.grid.top = 210;
        m_numbers.clear();
        m_world->States().inventoryPorts = Client::Hud::InventoryPorts{
            .place = [this](const Client::Hud::InventoryView&)
            { return Client::Hud::InventoryPlace{.x = 450, .y = 0, .layout = m_layout}; },
            .show =
                [this](Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
            {
                if (layer == Client::Hud::InventoryLayer::Numbers)
                    m_numbers.push_back(view);
            }};
    }

    Client::Kernel::InventoryLayout m_layout;
    std::vector<Client::Hud::InventoryView> m_numbers;
};

// The ports move the grid 10 units down (as a skin's document could): the press on the old top row misses, the press 10
// lower picks the potion, and the numbers' grid is at the new top.
TEST_F(MovedLayoutScenesTest, AMovedLayoutMovesTheClicksAndTheNumbers)
{
    (void)Play(At(Gesture::Hover, 500.0f, 250.0f, "window"));
    EXPECT_EQ(m_world->Hud().inventoryLayout.grid.top, 210);
    ASSERT_FALSE(m_numbers.empty());
    EXPECT_EQ(m_numbers.back().gridTop, 210.0f);
    (void)Play(At(Gesture::Left, 475.0f, 205.0f, "the-old-top-row"));
    EXPECT_EQ(m_world->Cursor().count, 0);
    (void)Play(At(Gesture::Left, 475.0f, 215.0f, "the-new-top-row"));
    EXPECT_GT(m_world->Cursor().count, 0);
    EXPECT_EQ(m_world->Cursor().item.id, 0x1c00);
}

// The character is open, so the inventory stands beside it at 260, and the event chips' window holds the shared corner
// at 450: the clicks' grid is where the chips' corner puts it, not where the window stands (the recording of the same
// presses is presses-chips.txt).
TEST_F(ChipsScenesTest, AnotherWindowsCornerMovesTheInventorysPlaces)
{
    (void)Play(At(Gesture::Hover, 200.0f, 200.0f, "away"));
    ASSERT_NE(m_world->Panels().character, 0);
    ASSERT_NE(m_world->Panels().field78abb00, 0);
    ASSERT_NE(m_world->Panels().inventory, 0);
    EXPECT_EQ(m_world->Hud().inventoryX, 450);
    (void)Play(Cell(Gesture::Hover, 3, 3, "the-chips-corner"));
    EXPECT_EQ(static_cast<int>(m_world->GameUi().hoveredItem.place),
              static_cast<int>(Client::Ui::HoveredItem::Place::InventoryCell));
    EXPECT_EQ(m_world->GameUi().hoveredItem.index, 27u);
    (void)Play(At(Gesture::Hover, 200.0f, 200.0f, "away-again"));
    (void)Play(Cell(Gesture::Hover, 3, 3, "the-windows-own-corner", BesideCorner));
    EXPECT_NE(m_world->GameUi().hoveredItem.index, 27u);
}

class InventoryItemsTest : public Client::Tests::GoldenDataTest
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

    // The corner the frame holds at the 3D items: the window's, or the event chips' (0x1c2).
    static void HoldTheCorner(InventoryScene& scene, bool chips)
    {
        const bool beside = scene.world.Panels().character != 0 || scene.world.Panels().party != 0;
        scene.world.Hud().inventoryX = beside && !chips ? 0x104 : 0x1c2;
        scene.world.Hud().inventoryY = 0;
    }

    // The layout the documents give the window of each state on `screen`, in the order of InventoryStates (the
    // documents of one screen at a time: RmlUi has one state per process).
    std::vector<Client::Kernel::InventoryLayout> DocumentLayoutsOn(Client::Core::PixelSize screen)
    {
        Client::Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<Client::GameGui::InventoryWindows>();
        EXPECT_NE(windows, nullptr);
        std::vector<Client::Kernel::InventoryLayout> layouts;
        if (windows == nullptr)
            return layouts;
        const Client::Render::CanvasTransform right =
            Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
        for (const InventoryState& state : Client::Tests::InventoryStates)
        {
            const Client::Hud::InventoryView view =
                Client::Tests::InventoryViewOf(m_data, state, screen, Client::Hud::InventoryLayer::Window);
            const auto place = windows->Place(view, right);
            EXPECT_TRUE(place.has_value());
            layouts.push_back(place.value_or(Client::Hud::InventoryPlace{}).layout);
        }
        return layouts;
    }

    // The same with the layout the frame holds.
    std::vector<std::string> ItemsOfTheLayout(const InventoryState& state, Client::Core::PixelSize screen,
                                              const Client::Kernel::InventoryLayout& layout)
    {
        InventoryScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        HoldTheCorner(scene, state.chips);
        scene.world.Hud().inventoryLayout = layout;
        Client::Tests::UiItemsRig rig;
        rig.models.Begin(Client::Render::Pass3D{});
        Client::Items::UiItemResources resources = rig.Resources(scene, screen);
        {
            Client::Ui::PanelRegistry panels(scene.world, scene.random);
            Client::Ui::GameHudContext context = Client::Tests::InventoryContextOf(scene);
            context.uiItems = &resources;
            const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
            const auto drawn = Client::Hud::DrawTheGridItems(context, panels);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        }
        Client::Items::CloseUiItemPass(resources);
        std::vector<std::string> lines{std::format("case {} {}x{}", state.name, screen.width, screen.height)};
        for (const glm::vec3& origin : rig.TriangleOrigins())
            lines.push_back(std::format("origin {:08x} {:08x} {:08x}", std::bit_cast<std::uint32_t>(origin.x),
                                        std::bit_cast<std::uint32_t>(origin.y),
                                        std::bit_cast<std::uint32_t>(origin.z)));
        const glm::vec3 angles = scene.world.Hud().uiItemAngles;
        lines.push_back(std::format("after rand={:08x} angles {:08x} {:08x} {:08x}", scene.random.State(),
                                    std::bit_cast<std::uint32_t>(angles.x), std::bit_cast<std::uint32_t>(angles.y),
                                    std::bit_cast<std::uint32_t>(angles.z)));
        return lines;
    }

    std::vector<glm::vec3> OriginsOf(const std::function<void(InventoryScene&)>& setUp,
                                     const std::function<void(Client::Kernel::InventoryLayout&)>& layout);

    // What `layer` of `state` leaves in the batch with the documents drawing it, as the scene's port does: shown, the
    // batch's sprites flushed (restarted) and the document drawn.
    Client::Tests::BatchHandOff LeftBy(const InventoryState& state, Client::Core::PixelSize screen,
                                       Client::Hud::InventoryLayer layer)
    {
        Client::Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<Client::GameGui::InventoryWindows>();
        EXPECT_NE(windows, nullptr);
        const Client::Render::CanvasTransform right =
            Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
        const auto shown = [&](const Client::Hud::InventoryView& view, Client::Render::SpriteBatch& sprites)
        {
            if (windows == nullptr)
                return;
            windows->Show(layer, view, right);
            sprites.Restart();
            windows->Draw(layer, right, documents.list);
        };
        return Client::Tests::InventoryStageOf(m_data, state, screen, layer, shown).leaves;
    }

    std::vector<std::string> ItemsEverywhere(bool withTheDocuments = false)
    {
        std::vector<std::vector<Client::Kernel::InventoryLayout>> layouts;
        for (const Client::Core::PixelSize screen : Client::Tests::InventoryScreens)
        {
            layouts.push_back(
                withTheDocuments ? DocumentLayoutsOn(screen)
                                 : std::vector<Client::Kernel::InventoryLayout>(Client::Tests::InventoryStates.size()));
            EXPECT_EQ(layouts.back().size(), Client::Tests::InventoryStates.size());
        }
        std::vector<std::string> lines;
        for (std::size_t state = 0; state < Client::Tests::InventoryStates.size(); ++state)
        {
            for (std::size_t screen = 0; screen < Client::Tests::InventoryScreens.size(); ++screen)
            {
                if (state >= layouts[screen].size())
                    continue;
                for (std::string& line :
                     ItemsOfTheLayout(Client::Tests::InventoryStates[state], Client::Tests::InventoryScreens[screen],
                                      layouts[screen][state]))
                    lines.push_back(std::move(line));
            }
        }
        return lines;
    }

    Client::Tables::GameData m_data;
};

// Each state's 3D items go where the ported code put them: the same origins in the same order, the same rand() and the
// same angles, at both sizes.
TEST_F(InventoryItemsTest, TheItemsStandWhereTheyStood)
{
    const std::vector<std::string> played = ItemsEverywhere();
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteLines(InventoryData("items.txt"), played, ItemsHeader);
        Client::Tests::FailBecauseRecorded(InventoryData("items.txt"));
        return;
    }
    const std::vector<std::string> recorded = Client::Tests::ReadLines(InventoryData("items.txt"));
    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t line = 0; line < played.size(); ++line)
        EXPECT_EQ(played[line], recorded[line]) << "line " << line;
}

// The same items with the layout the documents give: in the documents' cells, the same origins, rand() and angles.
TEST_F(InventoryItemsTest, TheItemsStandInTheDocumentsCells)
{
    const std::vector<std::string> played = ItemsEverywhere(true);
    const std::vector<std::string> recorded = Client::Tests::ReadLines(InventoryData("items.txt"));
    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t line = 0; line < played.size(); ++line)
        EXPECT_EQ(played[line], recorded[line]) << "line " << line;
}

// The origins of the 3D triangles of a scene of the empty inventory with `setUp` applied, the corner held at the
// window's own and the layout changed by `layout`, on 1024 x 768.
std::vector<glm::vec3>
InventoryItemsTest::OriginsOf(const std::function<void(InventoryScene&)>& setUp,
                              const std::function<void(Client::Kernel::InventoryLayout&)>& layout)
{
    constexpr Client::Core::PixelSize Screen{1024, 768};
    InventoryScene scene(m_data);
    scene.sprites.Begin(Screen);
    Client::Tests::TheEmptyInventory(scene);
    setUp(scene);
    HoldTheCorner(scene, false);
    layout(scene.world.Hud().inventoryLayout);
    Client::Tests::UiItemsRig rig;
    rig.models.Begin(Client::Render::Pass3D{});
    Client::Items::UiItemResources resources = rig.Resources(scene, Screen);
    {
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::InventoryContextOf(scene);
        context.uiItems = &resources;
        const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
        const auto drawn = Client::Hud::DrawTheGridItems(context, panels);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    }
    Client::Items::CloseUiItemPass(resources);
    return rig.TriangleOrigins();
}

void ExpectSameOrigins(const std::vector<glm::vec3>& left, const std::vector<glm::vec3>& right)
{
    ASSERT_EQ(left.size(), right.size());
    ASSERT_FALSE(left.empty());
    for (std::size_t index = 0; index < left.size(); ++index)
        EXPECT_EQ(left[index], right[index]) << index;
}

// The grid's 3D items stand at the corner plus the layout's grid: an item in row 0 under a grid 20 lower stands where
// the item of row 1 stood under the default one, and the same 20 to the right is the next column.
TEST_F(InventoryItemsTest, TheGridItemsFollowAMovedLayout)
{
    const auto none = [](Client::Kernel::InventoryLayout&) {};
    const auto potionAt = [](std::size_t cell)
    { return [cell](InventoryScene& scene) { Client::Tests::PutInventoryItem(scene.world, cell, 0x1c00, 1, 1, 3); }; };
    const std::vector<glm::vec3> home = OriginsOf(potionAt(0), none);
    const std::vector<glm::vec3> nextRow = OriginsOf(potionAt(8), none);
    const std::vector<glm::vec3> nextColumn = OriginsOf(potionAt(1), none);
    EXPECT_NE(home, nextRow);
    EXPECT_NE(home, nextColumn);
    ExpectSameOrigins(OriginsOf(potionAt(0), [](Client::Kernel::InventoryLayout& layout) { layout.grid.top += 20; }),
                      nextRow);
    ExpectSameOrigins(OriginsOf(potionAt(0), [](Client::Kernel::InventoryLayout& layout) { layout.grid.left += 20; }),
                      nextColumn);
}

// An equipment slot's 3D item moves with its box: 20 units to the right is the same shift as the grid's.
TEST_F(InventoryItemsTest, AnEquipmentItemFollowsItsBox)
{
    const auto armor = [](InventoryScene& scene)
    {
        Client::Kernel::ItemState& worn = scene.world.OwnCharacter().equipment[3];
        worn.id = 0x1003;
        worn.occupied = 1;
        worn.durability = 20;
    };
    const auto potion = [](InventoryScene& scene) { Client::Tests::PutInventoryItem(scene.world, 0, 0x1c00, 1, 1, 3); };
    const auto none = [](Client::Kernel::InventoryLayout&) {};
    const auto right20 = [](Client::Kernel::InventoryLayout& layout) { layout.equipment[3].left += 20; };
    const auto gridRight20 = [](Client::Kernel::InventoryLayout& layout) { layout.grid.left += 20; };
    const std::vector<glm::vec3> worn = OriginsOf(armor, none);
    const std::vector<glm::vec3> moved = OriginsOf(armor, right20);
    ASSERT_EQ(worn.size(), moved.size());
    ASSERT_FALSE(worn.empty());
    const std::vector<glm::vec3> grid = OriginsOf(potion, none);
    const std::vector<glm::vec3> gridMoved = OriginsOf(potion, gridRight20);
    const glm::vec3 shift = moved.front() - worn.front();
    const glm::vec3 gridShift = gridMoved.front() - grid.front();
    EXPECT_GT(glm::length(shift), 0.0f);
    EXPECT_NEAR(shift.x, gridShift.x, 1e-3f);
    EXPECT_NEAR(shift.y, gridShift.y, 1e-3f);
    EXPECT_NEAR(shift.z, gridShift.z, 1e-3f);
}

void ExpectNoDifference(const std::vector<std::string>& differ)
{
    for (const std::string& frame : differ)
        ADD_FAILURE() << frame;
}

std::vector<Stretch> TheStretches()
{
    std::vector<Stretch> stretches{TheWindow()};
    for (Stretch& stretch : ThePicks())
        stretches.push_back(std::move(stretch));
    for (Stretch& stretch : TheEdges())
        stretches.push_back(std::move(stretch));
    stretches.push_back(TheWindowBesideTheCharacter());
    return stretches;
}

// Inventory Task 4: the documents draw the window and its numbers at their two points of the frame, each at a 2D end
// (the batch drawn before it), and the batch draws none of the art the window and its numbers had.
TEST_F(InventoryScenesTest, TheInventoryIsDrawnAtItsTwoPoints)
{
    StartAfresh(true);
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const std::size_t frame = m_target.frames.size() - 1;
    const auto& events = m_target.frames[frame].events;
    std::vector<GuiPoint> drawn;
    std::copy_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                 std::back_inserter(drawn),
                 [frame](const GuiPoint& point) { return point.frame == frame && point.drew; });
    // The hero's warnings (stage 9) flush first, with the worn armour's row.
    ASSERT_FALSE(drawn.empty());
    ASSERT_EQ(drawn.front().texts, std::vector<std::string>{"Legendary Armor (20/42)"});
    drawn.erase(drawn.begin());
    // The cursor's document, drawn before the dialog item and after it.
    ASSERT_EQ(TakeOutTheCursor(drawn), 2u);
    // Then the bar's four layers and the inventory's two: the window (stage 18) is the first of them and the numbers
    // (stage 28) the last.
    ASSERT_EQ(drawn.size(), Client::GameGui::BarDocuments.size() + Client::GameGui::InventoryDocuments.size());
    for (const GuiPoint& point : {drawn.front(), drawn.back()})
    {
        ASSERT_GT(point.events, 0u);
        EXPECT_EQ(events[point.events - 1].kind, Client::Tests::FrameEvent::Kind::Flush);
    }
    EXPECT_LT(drawn.front().events, drawn.back().events);
    // The window is the point with its hundreds of vertices, and the numbers' the one with a few.
    EXPECT_GT(drawn.front().vertices, 400u);
    EXPECT_GT(drawn.back().vertices, 0u);
    EXPECT_TRUE(std::ranges::none_of(events,
                                     [](const Client::Tests::FrameEvent& event)
                                     {
                                         return event.kind == Client::Tests::FrameEvent::Kind::Quad &&
                                                event.texture.has_value() &&
                                                std::ranges::find(Client::Tests::InventoryArtSlots,
                                                                  event.texture->value) !=
                                                    Client::Tests::InventoryArtSlots.end();
                                     }));
}

// The vertices of the inventory's 3D items of a frame: the models event with the UI pass's identity view whose viewport
// is the Right canvas's (the quick slots' pass has the whole screen's, the character's and the shop's others).
const Client::Tests::FrameEvent* GridItemsOf(const Client::Tests::RecordedFrame& frame,
                                             const Client::Render::CanvasTransform& right)
{
    const Client::Tests::FrameEvent* found = nullptr;
    std::size_t passes = 0;
    for (const Client::Tests::FrameEvent& event : frame.events)
    {
        if (event.kind != Client::Tests::FrameEvent::Kind::Models || !event.pass.has_value() ||
            event.pass->view != glm::mat4(1.0f) || event.pass->viewport.x != static_cast<int>(right.X(0.0f)) ||
            event.modelVertices.empty())
            continue;
        found = &event;
        ++passes;
    }
    EXPECT_EQ(passes, 1u);
    return found;
}

// The positions of an event's vertices, to keep past the frames the target goes on recording.
std::vector<glm::vec3> PositionsOf(const Client::Tests::FrameEvent* event)
{
    std::vector<glm::vec3> positions;
    if (event == nullptr)
        return positions;
    std::ranges::transform(event->modelVertices, std::back_inserter(positions),
                           [](const Client::Render::ModelVertex& vertex) { return vertex.position; });
    return positions;
}

// With the party's neighbor, the trade window and the shop open together (the HUD draws what is open, in
// WindowsInDrawOrder): the window comes after the character's drawing and before the trade's document, and the numbers
// after the 3D items' pass, the frame's last GUI point.
TEST_F(InventoryScenesTest, TheInventoryIsDrawnBetweenItsNeighborsInTheFrame)
{
    StartAfresh(true);
    m_world->Panels().character = 1;
    m_world->Panels().trade = 1;
    m_world->Panels().npcShop = 1;
    Run("settle");
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const std::size_t frame = m_target.frames.size() - 1;
    const Client::Tests::RecordedFrame& recorded = m_target.frames[frame];
    std::vector<GuiPoint> drawn;
    std::copy_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                 std::back_inserter(drawn),
                 [frame](const GuiPoint& point) { return point.frame == frame && point.drew; });
    ASSERT_EQ(TakeOutTheCursor(drawn), 2u);
    // With the character open, the pet and quest buttons' documents have their points too.
    ASSERT_EQ(drawn.size(), 1 + Client::GameGui::CharacterDocuments.size() + Client::GameGui::QuestDocuments.size() +
                                Client::GameGui::BarDocuments.size() + Client::GameGui::InventoryDocuments.size() +
                                Client::GameGui::TradeDocuments.size() + Client::GameGui::NpcShopDocuments.size());
    const GuiPoint& character = drawn.front();
    EXPECT_NE(std::ranges::find(character.texts, "Level: 50"), character.texts.end());
    const std::size_t window = drawn[1].events;
    const std::size_t numbers = drawn.back().events;

    const auto tradeTitle = Client::Ui::TextOrError(&*m_data->text, 226, "the trade title");
    ASSERT_TRUE(tradeTitle.HasValue());
    const auto pointWith = [&drawn](std::string_view text)
    {
        return std::ranges::find_if(drawn, [text](const GuiPoint& point)
                                    { return std::ranges::find(point.texts, text) != point.texts.end(); });
    };
    const auto trade = pointWith(tradeTitle.Value());
    ASSERT_NE(trade, drawn.end());
    const auto inventoryTitle = Client::Ui::TextOrError(&*m_data->text, 223, "the inventory title");
    ASSERT_TRUE(inventoryTitle.HasValue());
    const auto inventory = pointWith(inventoryTitle.Value());
    ASSERT_NE(inventory, drawn.end());
    EXPECT_LE(character.events, window);
    EXPECT_LT(inventory, trade);

    const Client::Render::CanvasTransform right = Client::Render::ScreenLayout::For(Screen()).Transform(Canvas::Right);
    const Client::Tests::FrameEvent* items = GridItemsOf(recorded, right);
    ASSERT_NE(items, nullptr);
    const std::size_t itemsAt = static_cast<std::size_t>(items - recorded.events.data());
    EXPECT_LT(window, itemsAt);
    EXPECT_LT(itemsAt, numbers);
    // The shop's document draws at its turn of stage 18, after the trade's.
    const auto shop = pointWith("Comerciante");
    ASSERT_NE(shop, drawn.end());
    EXPECT_LT(trade, shop);
    // The cursor's document comes after the numbers' and ends the frame.
    ASSERT_GT(recorded.events.size(), numbers + 1);
    EXPECT_EQ(recorded.events.back().kind, Client::Tests::FrameEvent::Kind::GuiFlush);
}

// The character opens in the frame C is pressed, with the mouse over where the close button stands at 260: that frame's
// window, its close help and its 3D items are already at 260 (the corner stage 18 wrote), and its clicks from the next
// frame, as with the ported rectangles.
TEST_F(InventoryScenesTest, TheWindowMovesTheFrameItsNeighborOpens)
{
    StartAfresh(true);
    MoveTo(BesideCorner + 32.0f, 407.0f, Canvas::Right);
    Run("hover");
    Run("hover again");
    const std::size_t before = m_guiPoints.size();
    EXPECT_EQ(m_world->Hud().inventoryX, 0x1c2);
    const Client::Render::CanvasTransform rightCanvas =
        Client::Render::ScreenLayout::For(Screen()).Transform(Canvas::Right);
    const std::vector<glm::vec3> itemsAt450 = PositionsOf(GridItemsOf(m_target.frames.back(), rightCanvas));
    ASSERT_FALSE(itemsAt450.empty());

    Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Key::C});
    const std::string frame = FrameLine("c", Probe());

    EXPECT_EQ(m_world->Hud().inventoryX, 0x104);
    const auto closeHelp = Client::Ui::TextOrError(&*m_data->text, 225, "the close help");
    ASSERT_TRUE(closeHelp.HasValue());
    EXPECT_NE(frame.find(Client::Tests::Escaped(closeHelp.Value())), std::string::npos) << frame;
    const Client::Render::CanvasTransform right = Client::Render::ScreenLayout::For(Screen()).Transform(Canvas::Right);
    std::size_t windows = 0;
    for (std::size_t point = before; point < m_guiPoints.size(); ++point)
    {
        // The window is the point that draws a thousand vertices or so; its first is the background at the corner.
        if (m_guiPoints[point].vertices < 400)
            continue;
        ++windows;
        EXPECT_EQ(m_guiPoints[point].firstX, right.X(BesideCorner));
    }
    EXPECT_EQ(windows, 1u);
    // The 3D items of that frame are at 260 too: not where the frame before had them (at 450), and where the next
    // frame, with the window settled at 260, has them.
    const std::vector<glm::vec3> itemsInC = PositionsOf(GridItemsOf(m_target.frames.back(), rightCanvas));
    ASSERT_EQ(itemsInC.size(), itemsAt450.size());
    EXPECT_NE(itemsInC, itemsAt450);

    Send({.kind = Client::Input::InputEvent::Kind::KeyUp, .key = Key::C});
    Run("release");
    EXPECT_EQ(itemsInC, PositionsOf(GridItemsOf(m_target.frames.back(), rightCanvas)));
    const std::vector<std::string> picked = PlayTheScript(
        std::vector<ScenePress>{Cell(Gesture::Left, 2, 0, "pick-the-sword-at-260", BesideCorner)}, Probe());
    EXPECT_NE(picked.back().find("cursor=1:"), std::string::npos) << picked.back();
}

// Another window (the event chips, the window 0x2000) holds the corner between the inventory's draw and the next step:
// the press lands where the corner and the layout say, as with the ported constants.
TEST_F(InventoryScenesTest, AnotherWindowsCornerMovesTheInventorysPlaces)
{
    StartAfresh(true);
    Run("settle");
    constexpr std::int32_t OtherCorner = 0x104;
    m_world->Hud().inventoryX = OtherCorner;

    MoveTo(OtherCorner + 15.0f + CellSize * 2.5f, GridTop + CellSize * 0.5f, Canvas::Right);
    Run("move");
    Button(Client::Input::MouseButton::Left, true);
    m_world->Hud().inventoryX = OtherCorner;
    const std::string pressed = FrameLine("down", Probe());

    EXPECT_NE(pressed.find("cursor=1:000e"), std::string::npos) << pressed;
}

// The skin `movida` has the grid 10 units lower: a press on the old row of the sword does not pick it, one 10 lower
// does, and the layout the frame holds says so.
TEST_F(MovedGridScenesTest, AMovedGridMovesItsClicksAndItsItems)
{
    StartAfresh(true);
    Run("settle");
    EXPECT_EQ(m_world->Hud().inventoryLayout.grid.top, 210);

    const std::vector<std::string> old = PlayTheScript(
        std::vector<ScenePress>{At(Gesture::Left, OwnCorner + 15.0f + CellSize * 2.5f, GridTop + 2.0f, "old-top-edge")},
        Probe());
    EXPECT_NE(old.back().find("cursor=0:"), std::string::npos) << old.back();

    const std::vector<std::string> moved = PlayTheScript(
        std::vector<ScenePress>{At(Gesture::Left, OwnCorner + 15.0f + CellSize * 2.5f, GridTop + 12.0f, "new-top")},
        Probe());
    EXPECT_NE(moved.back().find("cursor=1:000e"), std::string::npos) << moved.back();
}

// With the grid 10 lower the 3D items and the numbers follow it: the items' origins are those of the default layout
// with the grid's top at 210, and the numbers' document starts 10 units lower.
TEST_F(InventoryItemsTest, AMovedGridMovesItsItemsAndItsNumbers)
{
    constexpr Client::Core::PixelSize Screen = Client::Tests::InventoryScreens[0];
    const auto state =
        std::ranges::find(Client::Tests::InventoryStates, std::string_view{"busy"}, &InventoryState::name);
    ASSERT_NE(state, Client::Tests::InventoryStates.end());
    const Client::Render::CanvasTransform right = Client::Render::ScreenLayout::For(Screen).Transform(Canvas::Right);
    const Client::Hud::InventoryView window =
        Client::Tests::InventoryViewOf(m_data, *state, Screen, Client::Hud::InventoryLayer::Window);
    const Client::Hud::InventoryView numbers =
        Client::Tests::InventoryViewOf(m_data, *state, Screen, Client::Hud::InventoryLayer::Numbers);
    const auto none = [](std::optional<Client::Render::TextureSlot>) { return std::string(); };
    // The grid's top and the numbers' quads with one skin's documents (the skin `movida` has the grid 10 lower).
    const auto with = [&](std::string skin, std::vector<Client::Tests::DrawnVertex>& drawn)
    {
        Client::Tests::GuiSkins skins;
        Client::Tests::SkinDocuments documents(Screen, Client::Tests::SkinDocuments::FakeLetters, &skins, skin);
        const auto windows = documents.OpenWindows<Client::GameGui::InventoryWindows>();
        EXPECT_NE(windows, nullptr);
        const auto place = windows->Place(window, right);
        EXPECT_TRUE(place.has_value());
        windows->Show(Client::Hud::InventoryLayer::Numbers, numbers, right);
        documents.list.ClearCommands();
        windows->Draw(Client::Hud::InventoryLayer::Numbers, right, documents.list);
        drawn = Client::Tests::VerticesOf(documents.list, none);
        return place.value_or(Client::Hud::InventoryPlace{}).layout;
    };
    std::vector<Client::Tests::DrawnVertex> movedVertices;
    std::vector<Client::Tests::DrawnVertex> plainVertices;
    const Client::Kernel::InventoryLayout moved = with("movida", movedVertices);
    const Client::Kernel::InventoryLayout plain = with(std::string(Client::Gui::Season1Skin), plainVertices);

    EXPECT_EQ(moved.grid.top, 210);
    EXPECT_EQ(plain.grid.top, 200);
    // The numbers' document follows `gridTop`, which the HUD fills from the layout the frame holds: the same view
    // draws the same quads in both skins, and the HUD's own gridTop (the layout's) is what moves them.
    EXPECT_EQ(movedVertices, plainVertices);
    // The items: the layout the documents give puts the cells 10 units lower than the default's.
    Client::Kernel::InventoryLayout lower;
    lower.grid.top = 210;
    EXPECT_EQ(ItemsOfTheLayout(*state, Screen, moved), ItemsOfTheLayout(*state, Screen, lower));
    EXPECT_NE(ItemsOfTheLayout(*state, Screen, moved), ItemsOfTheLayout(*state, Screen, {}));

    // The numbers end to end: stage 28 with the layout the frame holds (the grid 10 lower) fills a view 10 units lower
    // and the document draws every quad 10 units lower than with the default layout.
    const InventoryState lowered{.name = "busy-lowered",
                                 .setUp = [](InventoryScene& scene)
                                 {
                                     Client::Tests::TheBusyInventory(scene);
                                     scene.world.Hud().inventoryLayout.grid.top = 210;
                                 }};
    const Client::Hud::InventoryView lowerNumbers =
        Client::Tests::InventoryViewOf(m_data, lowered, Screen, Client::Hud::InventoryLayer::Numbers);
    EXPECT_EQ(lowerNumbers.gridTop, numbers.gridTop + 10.0f);
    const auto drawNumbers = [&](const Client::Hud::InventoryView& view)
    {
        Client::Tests::SkinDocuments documents(Screen);
        const auto windows = documents.OpenWindows<Client::GameGui::InventoryWindows>();
        EXPECT_NE(windows, nullptr);
        windows->Show(Client::Hud::InventoryLayer::Numbers, view, right);
        documents.list.ClearCommands();
        windows->Draw(Client::Hud::InventoryLayer::Numbers, right, documents.list);
        return Client::Tests::VerticesOf(documents.list, none);
    };
    const std::vector<Client::Tests::DrawnVertex> plainNumbers = drawNumbers(numbers);
    const std::vector<Client::Tests::DrawnVertex> lowerNumbersDrawn = drawNumbers(lowerNumbers);
    ASSERT_EQ(plainNumbers.size(), lowerNumbersDrawn.size());
    ASSERT_FALSE(plainNumbers.empty());
    const float shift = right.Y(10.0f) - right.Y(0.0f);
    for (std::size_t index = 0; index < plainNumbers.size(); ++index)
    {
        EXPECT_EQ(lowerNumbersDrawn[index].bits[0], plainNumbers[index].bits[0]) << index;
        // The GUI's y runs from the bottom: lower on the screen is a smaller y.
        EXPECT_NEAR(std::bit_cast<float>(plainNumbers[index].bits[1]) -
                        std::bit_cast<float>(lowerNumbersDrawn[index].bits[1]),
                    shift, 1e-3f)
            << index;
    }
}

// After stages 18 and 28 with the documents drawing them, the batch is what the ported window and numbers left for the
// next ported piece (the trade window, the shop's numbers): data/inventory/handoff.txt, at both sizes.
TEST_F(InventoryItemsTest, TheNextPortedPieceGetsTheSameState)
{
    const std::vector<Client::Tests::RecordedCase> recorded =
        Client::Tests::ReadRecordedCases(InventoryData("handoff.txt"));
    ASSERT_FALSE(recorded.empty());
    std::size_t index = 0;
    for (const InventoryState& state : Client::Tests::InventoryStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::InventoryScreens)
        {
            for (const Client::Hud::InventoryLayer layer :
                 {Client::Hud::InventoryLayer::Window, Client::Hud::InventoryLayer::Numbers})
            {
                ASSERT_LT(index, recorded.size());
                SCOPED_TRACE(recorded[index].name);
                EXPECT_EQ(LeftBy(state, screen, layer), recorded[index].handOff);
                ++index;
            }
        }
    }
    EXPECT_EQ(index, recorded.size());
}

// The hero's window, helps, picks and drops, the edges of a cell and of a slot, and the window beside the character:
// every frame as it was recorded with the ported rectangles.
TEST_F(InventoryScenesTest, ThePressesDoWhatTheyDid)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(InventoryData("presses.txt"), Played(TheStretches()), PressesHeader));
}

// What a frame's line says after the step and the draw, from its probe on: the cursor, the cells, the worn items and
// the hover.
std::string ProbeOf(const std::string& line)
{
    const std::size_t at = line.rfind(" | ");
    return at == std::string::npos ? line : line.substr(at);
}

// Each pair of edge presses (in, then out) ends in a different state: the one picks or hovers, the other does not.
TEST_F(InventoryScenesTest, TheEdgePressesStraddleTheirEdges)
{
    const std::vector<Stretch> edges = TheEdges();
    ASSERT_EQ(edges.size() % 2, 0u);
    for (std::size_t pair = 0; pair < edges.size(); pair += 2)
    {
        const std::vector<std::string> inside = Played({edges[pair]});
        const std::vector<std::string> outside = Played({edges[pair + 1]});
        ASSERT_FALSE(inside.empty());
        ASSERT_FALSE(outside.empty());
        EXPECT_NE(ProbeOf(inside.back()), ProbeOf(outside.back()))
            << edges[pair].presses.back().note << " and " << edges[pair + 1].presses.back().note;
    }
}

// The vault open: the automatic moves.
TEST_F(VaultScenesTest, ThePressesDoWhatTheyDid)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(InventoryData("presses-vault.txt"), Played(TheVaultStretches()), PressesHeader));
}

// Level 49: the shop and the S key, and no repair.
TEST_F(LowLevelScenesTest, ThePressesDoWhatTheyDid)
{
    ExpectNoDifference(Client::Tests::CompareOrRecord(InventoryData("presses-level-49.txt"),
                                                      Played(TheJustBelowRepairStretches()), PressesHeader));
}

// Level 6: the shop button's first level, with no repair.
TEST_F(ShopLevelScenesTest, ThePressesDoWhatTheyDid)
{
    // The personal shop's texts are read back from its document.
    const std::filesystem::path path = InventoryData("presses-level-6.txt");
    ExpectNoDifference(Client::Tests::CompareOrRecord(
        path, Client::Tests::JoinedAsRecorded(path, Played(TheShopLevelStretches())), PressesHeader));
}

// The event chips hold the corner.
TEST_F(ChipsScenesTest, ThePressesDoWhatTheyDid)
{
    ExpectNoDifference(Client::Tests::CompareOrRecord(InventoryData("presses-chips.txt"),
                                                      Played({TheChipsHoldTheCorner()}), PressesHeader));
}
} // namespace
