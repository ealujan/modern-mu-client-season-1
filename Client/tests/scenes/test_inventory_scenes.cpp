#include "Core/PixelSize.h"
#include "Hud/GameInventoryHud.h"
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
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Kernel/CursorItem.h"
#include "Render/Pass3D.h"
#include "Scenes/GameScene.h"
#include "Player/ItemSetState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"

#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <string>
#include <span>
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

    // The state's 3D items on `screen`: a line per triangle, and the rand() and the angles at the end.
    std::vector<std::string> ItemsOf(const InventoryState& state, Client::Core::PixelSize screen)
    {
        InventoryScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        HoldTheCorner(scene, state.chips);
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

    std::vector<std::string> ItemsEverywhere()
    {
        std::vector<std::string> lines;
        for (const InventoryState& state : Client::Tests::InventoryStates)
        {
            for (const Client::Core::PixelSize screen : Client::Tests::InventoryScreens)
            {
                for (std::string& line : ItemsOf(state, screen))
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
    ExpectNoDifference(Client::Tests::CompareOrRecord(InventoryData("presses-level-6.txt"),
                                                      Played(TheShopLevelStretches()), PressesHeader));
}

// The event chips hold the corner.
TEST_F(ChipsScenesTest, ThePressesDoWhatTheyDid)
{
    ExpectNoDifference(Client::Tests::CompareOrRecord(InventoryData("presses-chips.txt"),
                                                      Played({TheChipsHoldTheCorner()}), PressesHeader));
}
} // namespace
