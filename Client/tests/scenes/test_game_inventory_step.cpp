#include "Core/Expected.h"
#include "Items/ItemsState.h"
#include "Kernel/MouseState.h"
#include "Crt/CrtRandom.h"
#include "Tables/ItemTable.h"
#include "Pathfinding/PathCell.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Network/Delivery.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Hud/GameUi.h"
#include "Items/InventoryMoves.h"
#include "Player/ItemSetState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "PersonalShop/PersonalShopLists.h"
#include "Social/SocialEvents.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "FrontEnd/SelectionInventory.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"

#include "support/Bytes.h"
#include "support/ItemFiles.h"
#include "support/RegisteredPanel.h"
#include "support/SameBytes.h"
#include "Kernel/QuickSlots.h"
#include "Movement/GameMovementState.h"
#include "Ui/GameUiContext.h"
#include "Kernel/TradeState.h"
#include "Kernel/PersonalShopState.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The open inventory's step (0x5ee1ac..0x5ee1ca, CL8 milestone 4): 0x5e4ce0 with the equipment (0x5c3d20 → 0x5bec50)
// or the grid (0x5c4110), the footer buttons and the six siblings, and the cursor item's one (0x5d8d50). The items are
// made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Kernel::WorldState;
using Client::Ui::GameUiContext;

constexpr int Own = Client::Models::OwnRecordCloseRandoms;
// The step with everything closed (test_game_ui.cpp): the skill bar, the Q, W and E chain and the IsOpen(0) tail.
constexpr int BaseStepRandoms = Own + 2 + 2;
// 0x5e4ce0 with nothing under the mouse: the shop and trade queries of the marks, the buttons and the other grids (6),
// the twelve equipment slots and the level (13 record closes), and the trade and shop siblings (2).
constexpr int InventoryStepRandoms = 8 + 13 * Own;
// 0x5c3d20 with the mouse above the grid: eleven 0x5bec50 with their record and the helm's access.
constexpr int EquipmentStepRandoms = 12 * Own;
constexpr std::int32_t WindowX = 0x1c2;

CrtRandom Advanced(CrtRandom random, int count)
{
    random.Discard(static_cast<std::uint32_t>(count));
    return random;
}

class InventoryStepTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Client::FrontEnd::ClearSelectionInventory(world, random);
        world.OwnCharacter().ClearEquipmentForEntry();
        world.Inventory().ClearForInventoryReply();
        world.Runtime().panels.inventory = 1;
        world.Runtime().hud.inventoryX = WindowX;
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y,
                                                   const Client::Items::InventoryServices* inventory = nullptr)
    {
        return Client::Hud::StepTheGameUi(GameUiContext{
            .world = world, .random = random, .input = input, .mouseX = x, .mouseY = y, .inventory = inventory});
    }

    void Click()
    {
        Client::Kernel::LatchTheLeftButton(world.Runtime().mouse, true, true);
    }

    static void ExpectCut(const Client::Core::Expected<void, std::string>& stepped, std::string_view address)
    {
        ASSERT_FALSE(stepped.HasValue());
        EXPECT_NE(stepped.Error().find(address), std::string::npos) << stepped.Error();
    }

    WorldState world;
    CrtRandom random{0x2468aceu};
    InputState input;
    // The session's personal shops, without a wire: opening the own one sends nothing.
    Client::Tests::RegisteredPanel<Client::PersonalShop::PersonalShopPanels> shops{world, random, nullptr};
};

// With nothing under the mouse: below, the grid draws nothing; above, the twelve equipment slots close their record.
// The +0x44 marks stay at 1 with a type and at 0 without one.
TEST_F(InventoryStepTest, TheQuietStepSpendsTheRandomsOfItsAccessesInLorenciaAndDevias)
{
    world.OwnCharacter().equipment[3].id = 0x0c0e;
    world.OwnCharacter().equipment[5].warning = 7;
    world.Inventory().cells[9].id = 0x1c00;
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        world.Runtime().map = map;
        CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms);
        ASSERT_TRUE(Step(100, 300).HasValue());
        EXPECT_EQ(random.State(), expected.State());
        expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms + EquipmentStepRandoms);
        ASSERT_TRUE(Step(300, 100).HasValue());
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(world.Runtime().ownRecordDepth, 0);
        EXPECT_EQ(world.OwnCharacter().equipment[3].warning, 1);
        EXPECT_EQ(world.OwnCharacter().equipment[5].warning, 0);
        EXPECT_EQ(world.Inventory().cells[9].warning, 1);
        EXPECT_EQ(world.Inventory().cells[10].warning, 0);
        EXPECT_EQ(world.Runtime().panels.inventory, 1);
    }
}

// 0x5e4ce0..0x5e4d1d: the window is 190 × 433.
TEST_F(InventoryStepTest, TheMouseOverTheWindowBelongsToTheUi)
{
    ASSERT_TRUE(Step(WindowX + 0xbd, 300).HasValue());
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 1);
    ASSERT_TRUE(Step(WindowX - 1, 300).HasValue());
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 0);
}

// Q-C1337: with the Devil Square NPC open, the inventory looks at the NPC windows' corner (0x5e4e76) before its sibling
// 0x5e5920 sets it to (0x104, 0): the first step takes it at (0, 0).
TEST_F(InventoryStepTest, TheEventNpcWindowTakesTheMouseFromItsCornerAfterTheFirstStep)
{
    world.Runtime().panels.eventNpc = 1;
    ASSERT_TRUE(Step(100, 300).HasValue());
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 1);
    EXPECT_EQ(world.Runtime().ui.npcWindowX, 0x104);
    EXPECT_EQ(world.Runtime().ui.npcWindowY, 0);
    ASSERT_TRUE(Step(100, 300).HasValue());
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 0);
    ASSERT_TRUE(Step(0x104, 0x1b0 - 1).HasValue());
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 1);
    ASSERT_TRUE(Step(0x103, 300).HasValue());
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 0);
}

// The close button (x + 0x14 to x + 0x2c, y + 0x18b to y + 0x1a3) consumes the click and closes the inventory.
TEST_F(InventoryStepTest, TheCloseButtonClosesTheInventory)
{
    world.Runtime().mouse.updateTime = 4;
    Click();
    ASSERT_TRUE(Step(WindowX + 0x14, 0x18b).HasValue());
    EXPECT_EQ(world.Runtime().panels.inventory, 0);
    EXPECT_FALSE(world.Runtime().mouse.pendingClick);
    EXPECT_EQ(world.Runtime().mouse.updateTime, 0);
    EXPECT_EQ(world.Runtime().mouse.updateTimeMax, 6);
}

// 0x65cbe6→0x661b90 looks at the WORD of the 32 slots, even with +0x3c at zero. The button's real step does not close
// until the selection (0x5bbe10) sets that type back to 0xffff; it keeps the item's other bytes.
TEST_F(InventoryStepTest, TheCloseButtonWaitsForTheChaosBoxTypesToBeClearedBySelection)
{
    for (const std::size_t cell : {std::size_t{0}, std::size_t{31}})
    {
        SCOPED_TRACE(cell);
        world.Runtime().panels.inventory = 1;
        auto& item = world.Runtime().npcGrids.chaosBox[cell];
        item.id = 7;
        item.occupied = 0;
        item.scalar1Low = 0x1234;
        Click();
        auto stepped = Step(WindowX + 0x14, 0x18b);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(world.Runtime().panels.inventory, 1);
        EXPECT_EQ(item.id, 7);
        EXPECT_EQ(item.occupied, 0u);
        EXPECT_FALSE(world.Runtime().mouse.pendingClick);

        Client::FrontEnd::ClearSelectionInventory(world, random);
        EXPECT_EQ(item.id, Client::Kernel::EmptyOwnItemId);
        EXPECT_EQ(item.scalar1Low, 0x1234u);
        Click();
        stepped = Step(WindowX + 0x14, 0x18b);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(world.Runtime().panels.inventory, 0);
        EXPECT_FALSE(world.Runtime().mouse.pendingClick);
    }
}

// Repair (x + 0x30) only from level 50, which also leaves 0x78abb10 at 1; the click toggles 0x78abb0c.
TEST_F(InventoryStepTest, TheRepairButtonWorksFromLevelFifty)
{
    world.OwnCharacter().level = 49;
    Click();
    ASSERT_TRUE(Step(WindowX + 0x30, 0x18b).HasValue());
    EXPECT_EQ(world.Runtime().panels.repairMode, 0);
    EXPECT_EQ(world.Runtime().items.field78abb10, 0);
    EXPECT_TRUE(world.Runtime().mouse.pendingClick);

    world.OwnCharacter().level = 50;
    ASSERT_TRUE(Step(WindowX + 0x30, 0x18b).HasValue());
    EXPECT_EQ(world.Runtime().panels.repairMode, 1);
    EXPECT_EQ(world.Runtime().items.field78abb10, 1);
    EXPECT_FALSE(world.Runtime().mouse.pendingClick);
}

// What belongs to other waves, or asks for Item.bmd without having it, stops with its address: a grid item under the
// mouse (0x5c420a) and the cursor item over an equipment slot (0x5bed9e) without Item.bmd. The S opens the personal
// shop (which no longer stops) and the open trade.
TEST_F(InventoryStepTest, WhatIsStillCutStopsWithItsAddress)
{
    world.Inventory().cells[0].id = 0x1c00;
    ExpectCut(Step(WindowX + 15, 200), "0x5c420a");
    world.Runtime().cursorItemCount = 1;
    ExpectCut(Step(WindowX + 15 + 39, 89 + 59), "0x5bed9e");
    world.Runtime().cursorItemCount = 0;
    // 0x40e6c0 turns on the set window.
    const auto label = Step(WindowX + 0xe, 0x16);
    ASSERT_TRUE(label.HasValue()) << label.Error();
    EXPECT_EQ(world.ItemSets().byte9304, 1);

    world.OwnCharacter().level = 6;
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::S});
    // The S opens the own shop (milestone 7, phase 4); the same step goes on with its grid (0x5e58ea, nothing under the
    // mouse) and its window (0x5ea290, phase 5), which sets its corner at (0x104, 0).
    const auto opened = Step(100, 300);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_EQ(world.Runtime().personalShop.windowX, 0x104);
    EXPECT_EQ(world.Runtime().personalShop.windowY, 0);
    EXPECT_EQ(world.Runtime().panels.personalShop, 1);
    EXPECT_EQ(world.Runtime().personalShop.mode, Client::Kernel::OwnShopView);
    world.Runtime().panels.personalShop = 0;
    world.Runtime().personalShop.mode = Client::Kernel::NoShopView;

    // The open trade (CL9 milestone 7): the mouse over its window (from 0x78a5a1c and 0x78a5a18, at 0 before the
    // drawing) belongs to the UI; an item of its grids under the mouse reads Item.bmd (0x5c420a), which this step does
    // not have: it stops there. With it, test_trade_grids.cpp. The grids, empty as the entry to the selection leaves
    // them (0x5bbe10).
    Client::Kernel::TradeState& trade = world.Runtime().trade;
    Client::Social::ClearTheTradeForSelection(trade);
    // 0x5e513a..0x5e5205: +0x44 in each cell of the two grids; the other's keeps the 99 (0x5e5172).
    trade.otherGrid[3].id = 0x1c00;
    trade.otherGrid[3].warning = Client::Kernel::ChangedFromTheCopy;
    trade.otherGrid[4].id = 0x1c00;
    trade.otherGrid[5].warning = Client::Kernel::ChangedFromTheCopy;
    trade.ownGrid[2].id = 0x1c00;
    trade.ownGrid[6].warning = 1;
    world.Runtime().panels.trade = 1;
    world.Runtime().ui.mouseOnUi = 0;
    const auto trading = Step(100, 300);
    ASSERT_TRUE(trading.HasValue()) << trading.Error();
    EXPECT_EQ(world.Runtime().ui.mouseOnUi, 1);
    EXPECT_EQ(trade.otherGrid[3].warning, Client::Kernel::ChangedFromTheCopy);
    EXPECT_EQ(trade.otherGrid[4].warning, 1);
    EXPECT_EQ(trade.otherGrid[5].warning, 0);
    EXPECT_EQ(trade.ownGrid[2].warning, 1);
    EXPECT_EQ(trade.ownGrid[6].warning, 0);
    // Cell 21 of the other's grid (column 5, row 2, from x + 15 and y + 0x46).
    trade.otherGrid[21].id = 0x1c00;
    ExpectCut(Step(15 + 5 * 20 + 5, 0x46 + 2 * 20 + 5), "0x5c420a");
}

// 0x5e5653: with 0x77f3b69 (the chat box the Tab leaves up) the S does not reach its latch; the next step without it
// opens the shop with the same press.
TEST_F(InventoryStepTest, TheChatBoxTheTabLeavesUpKeepsTheSFromTheShop)
{
    world.OwnCharacter().level = 6;
    world.Runtime().chatInput.otherInput = true;
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::S});
    const auto kept = Step(100, 300);
    ASSERT_TRUE(kept.HasValue()) << kept.Error();
    EXPECT_EQ(world.Runtime().panels.personalShop, 0);

    world.Runtime().chatInput.otherInput = false;
    const auto opened = Step(100, 300);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_EQ(world.Runtime().panels.personalShop, 1);
}

// 0x5c2c56 → 0x5c35ad: the mouse over an occupied slot, without the click, turns on 0x78abaac (and 0x5d8d50 does not
// run), marks the slot with 2 and leaves the banner's item and its help's corner. It draws no more rand() than the
// quiet step.
TEST_F(InventoryStepTest, AnOccupiedEquipmentPlaceUnderTheMouseIsMarked)
{
    world.OwnCharacter().equipment[0].id = 0x0001;
    const CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms + EquipmentStepRandoms);
    ASSERT_TRUE(Step(WindowX + 15, 89).HasValue());
    EXPECT_EQ(world.OwnCharacter().equipment[0].warning, 2);
    EXPECT_EQ(world.Runtime().ui.field78abaac, 1);
    EXPECT_EQ(world.Runtime().ui.hoveredItem.place, Client::Ui::HoveredItem::Place::Equipment);
    EXPECT_EQ(world.Runtime().ui.skillTooltipX, WindowX + 15 + 20);
    EXPECT_EQ(world.Runtime().ui.skillTooltipY, 89);
    EXPECT_EQ(random.State(), expected.State());
}

class InventoryMovesStepTest : public InventoryStepTest
{
protected:
    void SetUp() override
    {
        InventoryStepTest::SetUp();
        services.items = &items;
        services.dressTheHero = [this]
        {
            ++dressed;
            return Client::Core::Expected<void, std::string>{};
        };
        services.systemMessage = [this](std::size_t index, std::int32_t)
        {
            messages.push_back(index);
            return Client::Core::Expected<void, std::string>{};
        };
        // A potion in cell (1, 2), with its column and its row.
        Client::Kernel::ItemState& potion = world.Inventory().cells[PotionCell];
        potion.id = Potion;
        potion.gridColumn = 1;
        potion.gridRow = 2;
        potion.occupied = 1;
    }

    static constexpr std::uint16_t Potion = 0x1c00;
    static constexpr std::uint16_t Sword = 0x0001;
    static constexpr std::uint16_t EventTicket = 0x1a1d;
    static constexpr std::size_t PotionCell = 2 * 8 + 1;
    static constexpr std::int32_t PotionX = WindowX + 15 + 20 + 5;
    static constexpr std::int32_t PotionY = 200 + 40 + 5;
    Client::Tables::ItemTable items = Client::Tests::ItemTableOf(
        {{Potion, 1, 1, 0xff}, {0x1c0d, 1, 1, 0xff}, {Sword, 1, 3, 0}, {EventTicket, 1, 1, 0xff}});
    Client::Items::InventoryServices services;
    int dressed = 0;
    std::vector<std::size_t> messages;
};

// 0x5c41f4..0x5c4b3b without the click: mark 2, the banner's item (the cell + 12) and the help's corner. Ctrl with W
// puts the type and the level in quick slot 1.
TEST_F(InventoryMovesStepTest, AGridItemUnderTheMouseIsMarkedAndCtrlPutsItInAQuickSlot)
{
    world.Inventory().cells[PotionCell].scalar1Low = 2u << 3;
    const CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms);
    ASSERT_TRUE(Step(PotionX, PotionY, &services).HasValue());
    EXPECT_EQ(world.Inventory().cells[PotionCell].warning, 2);
    EXPECT_EQ(world.Runtime().ui.hoveredItem.index, PotionCell);
    EXPECT_EQ(world.Runtime().items.hoveredCopy.id, Potion);
    EXPECT_EQ(world.Runtime().ui.field78abb2c, static_cast<std::int32_t>(PotionCell) + 12);
    EXPECT_EQ(world.Runtime().ui.skillTooltipX, WindowX + 15 + 10 + 20);
    EXPECT_EQ(world.Runtime().ui.skillTooltipY, 200 + 40);
    EXPECT_EQ(random.State(), expected.State());

    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::CtrlLeft});
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::W});
    ASSERT_TRUE(Step(PotionX, PotionY, &services).HasValue());
    EXPECT_EQ(world.Runtime().hud.quickSlots.types[1], Potion);
    EXPECT_EQ(world.Runtime().hud.quickSlots.levels[1], 2);
}

// With the click, 0x5c4110 picks it up and exits, with the rand() of IsOpen(0x20) and the sound 0x1d; in the same step,
// 0x5d8d50 sees it in the cursor without a click (another IsOpen(0x20)). With the inventory closed, Esc opens the menu
// and puts it back in its place (0x623f42).
TEST_F(InventoryMovesStepTest, AClickPicksTheItemUpAndEscapePutsItBack)
{
    const CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms + 2);
    Click();
    ASSERT_TRUE(Step(PotionX, PotionY, &services).HasValue());
    EXPECT_EQ(world.Runtime().cursorItemCount, 1);
    EXPECT_EQ(world.Runtime().cursorItem.id, Potion);
    EXPECT_EQ(world.Runtime().slot78a6758, static_cast<std::int32_t>(PotionCell) + 12);
    EXPECT_EQ(world.Inventory().cells[PotionCell].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(world.Runtime().lastSoundId, Client::Audio::SoundId{0x1d});
    EXPECT_FALSE(world.Runtime().mouse.pendingClick);
    EXPECT_EQ(random.State(), expected.State());

    world.Runtime().panels.inventory = 0;
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::Escape});
    ASSERT_TRUE(Client::Hud::StepTheGameDialogs(GameUiContext{.world = world,
                                                              .random = random,
                                                              .input = input,
                                                              .mouseX = PotionX,
                                                              .mouseY = PotionY,
                                                              .inventory = &services})
                    .HasValue());
    EXPECT_EQ(world.Runtime().cursorItemCount, 0);
    EXPECT_EQ(world.Inventory().cells[PotionCell].id, Potion);
    EXPECT_EQ(world.Inventory().cells[PotionCell].occupied, 1u);
    EXPECT_EQ(dressed, 1);
}

// 0x5c2c65..0x5c2c79: while the gate request waits (0x576794c), the click on a worn item takes nothing off; without it,
// 0x5c2dd5.. moves the item to the cursor.
TEST_F(InventoryMovesStepTest, AWornItemStaysOnWhileTheGateRequestWaits)
{
    world.OwnCharacter().equipment[0].id = Sword;
    world.OwnCharacter().equipment[0].occupied = 1;
    world.Runtime().movement.gateRequestBlocked = 1;
    Click();
    ASSERT_TRUE(Step(WindowX + 15, 89, &services).HasValue());
    EXPECT_EQ(world.Runtime().cursorItemCount, 0);
    EXPECT_EQ(world.OwnCharacter().equipment[0].id, Sword);
    EXPECT_EQ(dressed, 0);

    world.Runtime().movement.gateRequestBlocked = 0;
    Click();
    const auto stepped = Step(WindowX + 15, 89, &services);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(world.Runtime().cursorItemCount, 1);
    EXPECT_EQ(world.Runtime().cursorItem.id, Sword);
    EXPECT_EQ(world.OwnCharacter().equipment[0].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(dressed, 1);
}

// 0x5c8e37, the right click on the bottom cell of a sword: the copy goes to the cursor and, without the warehouse or
// 0x7d368a1, the cursor stays at zeros: the sword stays in the grid, with no extra rand().
TEST_F(InventoryMovesStepTest, TheRightClickOnASwordLeavesItInTheGrid)
{
    for (std::size_t row = 4; row < 7; ++row)
    {
        Client::Kernel::ItemState& part = world.Inventory().cells[row * 8 + 5];
        part.id = Sword;
        part.gridColumn = 5;
        part.gridRow = 4;
        part.occupied = row == 4 ? 1u : 0u;
    }
    world.Runtime().ui.rightClick = true;
    const CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms);
    const auto stepped = Step(WindowX + 15 + 5 * 20 + 5, 200 + 6 * 20 + 5, &services);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_FALSE(world.Runtime().ui.rightClick);
    EXPECT_EQ(world.Runtime().cursorItemCount, 0);
    EXPECT_EQ(world.Runtime().cursorItem.id, 0);
    EXPECT_EQ(world.Runtime().cursorGrid, Client::Kernel::CursorGrid::Inventory);
    EXPECT_EQ(world.Inventory().cells[4 * 8 + 5].id, Sword);
    EXPECT_EQ(world.Inventory().cells[6 * 8 + 5].id, Sword);
}

// 0x5c67e9..0x5c6c25: the right click on the 0x1a1d queries the panels and sends C1 04 91 04 with XOR32, in clear,
// with no send rand(). It copies the item and its slot +12 for the answer; it does not start the wait of the 26 or
// close windows. The two protected queries (NPC shop and trade) add two rand() to the inventory's normal step.
TEST_F(InventoryMovesStepTest, TheRightClickOnThe1a1dRequestsTheEventAndKeepsTheTicket)
{
    std::vector<Client::Protocol::Outgoing> sent;
    services.sendGamePacket = [&sent](Client::Protocol::Outgoing packet) { sent.push_back(std::move(packet)); };
    Client::Kernel::ItemState& ticket = world.Inventory().cells[PotionCell];
    ticket.id = EventTicket;
    ticket.scalar1Low = 0x12345678u;
    auto& runtime = world.Runtime();
    runtime.items.dialogItem.id = 0x4321;
    runtime.slot78a6758 = 99;
    runtime.lastSoundId = Client::Audio::SoundId{-1};
    runtime.ui.rightClick = true;
    constexpr int TicketPanelRandoms = 2;
    const CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms + TicketPanelRandoms);

    const auto stepped = Step(PotionX, PotionY, &services);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0].delivery, Client::Network::Delivery::Clear);
    EXPECT_TRUE(Client::Tests::SameBytes(Client::Network::Xor32Decode(sent[0].packet).Bytes(),
                                         Client::Tests::Bytes({0xc1, 0x04, 0x91, 0x04})));
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_FALSE(runtime.ui.rightClick);
    EXPECT_EQ(runtime.slot78a6758, static_cast<std::int32_t>(PotionCell) + 12);
    EXPECT_EQ(runtime.items.dialogItem.id, EventTicket);
    EXPECT_EQ(runtime.items.dialogItem.scalar1Low, ticket.scalar1Low);
    EXPECT_EQ(runtime.items.dialogItem.gridColumn, 1);
    EXPECT_EQ(runtime.items.dialogItem.gridRow, 2);
    EXPECT_EQ(ticket.id, EventTicket);
    EXPECT_EQ(ticket.occupied, 1u);
    EXPECT_EQ(runtime.cursorItemCount, 0);
    EXPECT_EQ(runtime.ui.field5767954, 0);
    EXPECT_EQ(runtime.panels.inventory, 1);
    EXPECT_EQ(runtime.dialogs.current, 0);
    EXPECT_EQ(runtime.dialogs.pending, 0);
    EXPECT_EQ(runtime.lastSoundId, Client::Audio::SoundId{-1});
    EXPECT_TRUE(messages.empty());

    // 0x5c4132..0x5c413c: the wait does keep the grid's caller from reaching the item.
    sent.clear();
    runtime.ui.field5767954 = 4;
    runtime.ui.rightClick = true;
    runtime.items.dialogItem.id = 0x4321;
    runtime.slot78a6758 = 99;
    const CrtRandom waiting = Advanced(random, BaseStepRandoms + InventoryStepRandoms);
    ASSERT_TRUE(Step(PotionX, PotionY, &services).HasValue());
    EXPECT_EQ(random.State(), waiting.State());
    EXPECT_TRUE(sent.empty());
    EXPECT_TRUE(runtime.ui.rightClick);
    EXPECT_EQ(runtime.ui.field5767954, 4);
    EXPECT_EQ(runtime.items.dialogItem.id, 0x4321);
    EXPECT_EQ(runtime.slot78a6758, 99);
}

// 0x5d8d50 with the item in the cursor and the click outside the grids: it consumes the click (MouseUpdateTime at 0
// and its maximum at 6) and drops it on the floor. The potion is dropped (CL9 milestone 5): without terrain under the
// mouse (0x5dfdfc) it stays in the cursor; a Jewel of Bless comes back with notice 269.
TEST_F(InventoryMovesStepTest, AClickOutsideTheGridsDropsTheCursorItem)
{
    Click();
    ASSERT_TRUE(Step(PotionX, PotionY, &services).HasValue());
    world.Runtime().panels.inventory = 0;
    Click();
    world.Runtime().mouse.updateTime = 4;
    services.pickTheGround = []
    { return Client::Core::Expected<std::optional<Client::Pathfinding::PathCell>, std::string>(std::nullopt); };
    const auto dropped = Step(100, 300, &services);
    ASSERT_TRUE(dropped.HasValue()) << dropped.Error();
    EXPECT_EQ(world.Runtime().cursorItemCount, 1);
    EXPECT_FALSE(world.Runtime().mouse.pendingClick);
    EXPECT_EQ(world.Runtime().mouse.updateTime, 0);
    EXPECT_EQ(world.Runtime().mouse.updateTimeMax, 6);

    world.Runtime().cursorItem.id = 0x1c0d;
    Click();
    ASSERT_TRUE(Step(100, 300, &services).HasValue());
    EXPECT_EQ(messages, std::vector<std::size_t>{269});
    EXPECT_EQ(world.Runtime().cursorItemCount, 0);
    EXPECT_EQ(world.Inventory().cells[PotionCell].id, 0x1c0d);
}
} // namespace

// 0x5c4472..0x5c4a89, with repair mode: the click on a repairable item sends the C1 05 34 with its corner's slot (row ·
// 8 + column + 12) and 0x78abb10, with the XOR32 and in C3 (the two send rand()), and spends the click. The potion
// (0x1c00 onwards) is not repaired: it sends nothing.
TEST_F(InventoryMovesStepTest, RepairModeSendsTheItemsPlaceByteByByte)
{
    std::vector<Client::Protocol::Outgoing> sent;
    const auto step = [this, &sent]
    {
        return Client::Hud::StepTheGameUi(GameUiContext{.world = world,
                                                        .random = random,
                                                        .input = input,
                                                        .mouseX = PotionX,
                                                        .mouseY = PotionY,
                                                        .inventory = &services,
                                                        .sendNpcWindow = [&sent](Client::Protocol::Outgoing packet)
                                                        {
                                                            sent.push_back(std::move(packet));
                                                            return Client::Core::Expected<void, std::string>{};
                                                        }});
    };
    world.Runtime().panels.repairMode = 1;
    Click();
    ASSERT_TRUE(step().HasValue());
    EXPECT_TRUE(sent.empty());

    world.Inventory().cells[PotionCell].id = 0x0001;
    world.Runtime().items.field78abb10 = 1;
    world.Runtime().mouse.pendingClick = true;
    const CrtRandom expected = Advanced(random, BaseStepRandoms + InventoryStepRandoms + 2);
    const auto stepped = step();
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_FALSE(world.Runtime().mouse.pendingClick);
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0].delivery, Client::Network::Delivery::Encrypted);
    EXPECT_TRUE(Client::Tests::SameBytes(Client::Network::Xor32Decode(sent[0].packet).Bytes(),
                                         Client::Tests::Bytes({0xc1, 0x05, 0x34, 2 * 8 + 1 + 12, 0x01})));
}
