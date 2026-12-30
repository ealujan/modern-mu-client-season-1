#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/MouseState.h"
#include "Crt/CrtRandom.h"
#include "Tables/SkillTable.h"
#include "Tables/MoveRequirements.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Input/MouseMessageState.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Outgoing.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Chat/GameChat.h"
#include "Hud/BarView.h"
#include "Hud/GameUi.h"
#include "Hud/ModuleStates.h"
#include "Ui/OldWindowRuntime.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Items/InventoryMoves.h"
#include "Player/ItemSetState.h"
#include "Kernel/OwnInventory.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/FriendWindows.h"
#include "Ui/GameCursor.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/PanelDialog.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "Session/SessionContexts.h"
#include "Ui/Widget.h"
#include "support/Bytes.h"
#include "support/ChatTexts.h"
#include "support/OriginalBarZones.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"
#include "support/UiInput.h"
#include "Chat/ChatRuntime.h"
#include "CastleSiege/CastleSiegeState.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace
{
using Client::Crt::CrtRandom;
using Client::Hud::FramePickingContext;
using Client::Input::InputEvent;
using Client::Input::InputState;
using Client::Input::Key;
using Client::Input::MouseButton;
using Client::Kernel::WorldState;
using Client::Network::Xor32Decode;
using Client::Protocol::Items::UseItem;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
using Client::Ui::GameUiContext;

// 0x5a05e5..0x5a10e2: the skill bar's own record, opened and closed in each step.
constexpr int SkillBarRandoms = 3848;
// 0x5a343e..0x5a3587: the trade (0x20) and NPC shop (0x10000) queries of the Q, W and E chain.
constexpr int SlotGateRandoms = 2;
// 0x5a5511: IsOpen(0), with everything closed or with a panel above 0x10000.
constexpr int AnyPanelRandoms = 2;
constexpr int BaseStepRandoms = SkillBarRandoms + SlotGateRandoms + AnyPanelRandoms;

CrtRandom Advanced(CrtRandom random, int count)
{
    for (int i = 0; i < count; ++i)
        static_cast<void>(random.Next());
    return random;
}

void Press(InputState& input, Key key)
{
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyDown, .key = key});
}

void Release(InputState& input, Key key)
{
    input.Apply(InputEvent{.kind = InputEvent::Kind::KeyUp, .key = key});
}

class SteppingUi
{
public:
    Client::Core::Expected<void, std::string> Step(std::int32_t x = 0, std::int32_t y = 0)
    {
        // Each piece reads the mouse from the input on its canvas (ADR 0032).
        Client::Tests::MoveMouse(input, x, y);
        barMouse = {x, y};
        GameUiContext context{
            .world = world, .random = random, .input = input, .mouseX = x, .mouseY = y, .inventory = inventory};
        context.skills = skills;
        return Client::Hud::StepTheGameUi(context, States());
    }
    // A step on a 1920 × 1080 screen with the mouse at that pixel: the scene's base context reads it over the whole
    // screen, and each piece again on its canvas.
    Client::Core::Expected<void, std::string> StepAtPixel(int x, int y)
    {
        constexpr Client::Core::PixelSize Wide{1920, 1080};
        Client::Tests::MoveMouse(input, x, y);
        const Client::Ui::Point mouse = Client::Ui::MouseInReferenceUnits(input, Wide);
        barMouse = Client::Ui::MouseInReferenceUnits(input, Client::Render::ScreenLayout::For(Wide),
                                                     Client::Render::Canvas::Hud);
        GameUiContext context{.world = world,
                              .random = random,
                              .input = input,
                              .mouseX = mouse.x,
                              .mouseY = mouse.y,
                              .screen = Wide,
                              .inventory = inventory};
        context.skills = skills;
        return Client::Hud::StepTheGameUi(context, States());
    }
    // The world's states, with the bar's documents: `ports` if there are some, otherwise the table's at the mouse.
    Client::Hud::ModuleStates States()
    {
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(world);
        states.bar = ports != nullptr ? ports : bar.Ports();
        return states;
    }
    Client::Core::Expected<void, std::string> Dialogs(std::int32_t x = 0, std::int32_t y = 0)
    {
        return Client::Hud::StepTheGameDialogs(
            GameUiContext{.world = world, .random = random, .input = input, .mouseX = x, .mouseY = y},
            Client::Session::HudModuleStatesOf(world));
    }
    void Click()
    {
        Client::Kernel::LatchTheLeftButton(world.Mouse(), true, true);
    }
    Client::Ui::GameUiState& Ui()
    {
        return world.GameUi();
    }
    Client::Ui::PanelState& Panels()
    {
        return world.Panels();
    }

    WorldState world;
    CrtRandom random;
    InputState input;
    const Client::Tables::SkillTable* skills = nullptr;
    const Client::Items::InventoryServices* inventory = nullptr;
    // The game's mouse on the Hud canvas at the last step, where the bar's documents find it.
    Client::Ui::Point barMouse{};
    Client::Tests::OriginalBarPorts bar{barMouse};
    const Client::Hud::BarPorts* ports = nullptr;
};

// A skill of the list or an order of the raven, at its place.
Client::Hud::BarSkill ShownAt(int slot, int column)
{
    Client::Hud::BarSkill skill;
    skill.slot = slot;
    skill.column = column;
    return skill;
}

// The list as the last draw showed it, `width` skills to its row.
Client::Hud::BarView TheListShown(int width, std::initializer_list<Client::Hud::BarSkill> skills)
{
    Client::Hud::BarView view;
    view.skillListOpen = true;
    view.skillListWidth = width;
    view.skillList = skills;
    return view;
}

// The raven's four orders as the last draw showed them, under the list.
Client::Hud::BarView TheRavenShown()
{
    Client::Hud::BarView view = TheListShown(0, {});
    for (int order = 0; order < 4; ++order)
        view.ravenOrders.push_back(ShownAt(0x78 + order, order));
    return view;
}

// The C1 06 26 the steps ask for (CL9 milestone 5).
struct UseSink
{
    UseSink()
    {
        services.sendUseItem = [this](const UseItem& use)
        {
            sent.push_back(use);
            return Client::Core::Expected<void, std::string>{};
        };
    }

    Client::Items::InventoryServices services;
    std::vector<UseItem> sent;
};

TEST(GameUiTest, TheBaseStepDrawsTheSkillBarTheSlotGatesAndTheAnyPanelTail)
{
    SteppingUi tested;
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms);
    const auto stepped = tested.Step();
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.world.OwnRecordDepth(), 0);
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
    EXPECT_EQ(tested.Ui().skillTooltip, -1);
}

TEST(GameUiTest, TheMouseOverTheBarBelongsToTheUi)
{
    SteppingUi tested;
    tested.Ui().mouseOnUi = 1;
    ASSERT_TRUE(tested.Step(320, 0x1af).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
    ASSERT_TRUE(tested.Step(320, 0x1b0).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
}

// ADR 0031: on a wide screen the bar is the Hud canvas's, whole and centered; the world drawn beside it, down to the
// screen's bottom, keeps the mouse. At 1080p the Hud stops at 2× on the bottom (decision 10): the bar's row 432 is
// pixel 120 + 864.
TEST(GameUiTest, OnAWideScreenTheWorldBesideTheBarKeepsTheMouse)
{
    SteppingUi tested;
    ASSERT_TRUE(tested.StepAtPixel(100, 1050).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
    ASSERT_TRUE(tested.StepAtPixel(960, 1050).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
    ASSERT_TRUE(tested.StepAtPixel(1700, 1050).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
    ASSERT_TRUE(tested.StepAtPixel(960, 983).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
    ASSERT_TRUE(tested.StepAtPixel(960, 984).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
}

// ADR 0031: on a wide screen the /move window is at the left edge, as in the original, and so is its mouse: 150 units
// of the left canvas, 337.5 pixels.
TEST(GameUiTest, OnAWideScreenTheMoveWindowTakesTheMouseAtTheLeftEdge)
{
    SteppingUi tested;
    tested.Panels().overlayMode = Client::Ui::MoveOverlayMode;
    tested.world.States().tables.moves = {Client::Tables::MoveRequirement{
        .index = 1, .name = "Campo", .nameRecord = "Campo", .searchName = {}, .level = 10, .zen = 100, .gate = 0}};
    ASSERT_TRUE(tested.StepAtPixel(100, 100).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
    ASSERT_TRUE(tested.StepAtPixel(450, 100).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
}

TEST(GameUiTest, EscapeOpensTheMenuWithTheTwoQueriesOfThePanelKey)
{
    SteppingUi tested;
    Press(tested.input, Key::Escape);
    const CrtRandom expected = Advanced(tested.random, 2);
    const auto stepped = tested.Dialogs();
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.world.Dialogs().current, Client::Ui::EscapeMenuDialog);
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});
    // The latch does not let the same Esc be read twice.
    tested.world.LastSoundId().reset();
    ASSERT_TRUE(tested.Dialogs().HasValue());
    EXPECT_EQ(tested.world.Dialogs().current, Client::Ui::EscapeMenuDialog);
    EXPECT_FALSE(tested.world.LastSoundId().has_value());
}

TEST(GameUiTest, EscapeClosesTheMenuWithoutQueries)
{
    SteppingUi tested;
    tested.world.Dialogs().current = Client::Ui::EscapeMenuDialog;
    Press(tested.input, Key::Escape);
    const auto before = tested.random.State();
    ASSERT_TRUE(tested.Dialogs().HasValue());
    EXPECT_EQ(tested.random.State(), before);
    EXPECT_EQ(tested.world.Dialogs().current, 0);
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});
}

TEST(GameUiTest, TheMenuStepsWithTheUiBlockAndKeepsTheMouse)
{
    SteppingUi tested;
    tested.world.Dialogs().current = Client::Ui::EscapeMenuDialog;
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
}

TEST(GameUiTest, TheLastMenuButtonGoesBackToTheGame)
{
    SteppingUi tested;
    tested.world.Dialogs().current = Client::Ui::EscapeMenuDialog;
    tested.world.Mouse().updateTime = 3;
    tested.Click();
    ASSERT_TRUE(tested.Dialogs(0x110, 185).HasValue());
    EXPECT_EQ(tested.world.Dialogs().current, 0);
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
    EXPECT_EQ(tested.world.Mouse().updateTime, 0);
    EXPECT_EQ(tested.world.Mouse().updateTimeMax, 6);
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});
}

TEST(GameUiTest, TheLetterIOpensTheInventory)
{
    SteppingUi tested;
    Press(tested.input, Key::I);
    // Open(0x4000000) draws 4; with the inventory above 0x10000, IsOpen(0) draws the 2 before finding it.
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms + 4);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.Panels().inventory, 1);
    // With the inventory open, 0x5ee140 runs its step (0x5e4ce0) and its six sisters (test_game_inventory_step).
    const auto again = tested.Step(320, 240);
    ASSERT_TRUE(again.HasValue()) << again.Error();
    EXPECT_EQ(tested.Panels().inventory, 1);
}

// The chat log, outside its window at (−10, 0x65) with 0x10c × 0xfa from its bottom edge, stays under the mouse at
// the top left (0x45aa80): 0x5ee140 does not run the panels (0x5ee174).
TEST(GameUiTest, TheChatLogUnderTheMouseKeepsThePanelsStill)
{
    SteppingUi tested;
    Press(tested.input, Key::I);
    ASSERT_TRUE(tested.Step(320, 240).HasValue());
    ASSERT_EQ(tested.Panels().inventory, 1);
    ASSERT_TRUE(tested.Step(0, 0).HasValue());
    EXPECT_EQ(tested.Ui().hovered, Client::Ui::ChatLogId);
    EXPECT_EQ(tested.world.Hud().chatFrame.x, -10);
    EXPECT_EQ(tested.world.Hud().chatFrame.y, 0x65);
}

// In its window (0x6c7a88 at 1), the corner goes to (0xba, 0x1a4), and to x = 0 with the inventory and the character
// open (0x636f29).
TEST(GameUiTest, InItsWindowTheChatLogMovesLeftOfTheInventoryAndTheCharacter)
{
    SteppingUi tested;
    tested.Ui().chatModes.placement = 1;
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(tested.world.Hud().chatFrame.x, 0xba);
    EXPECT_EQ(tested.world.Hud().chatFrame.y, 0x1a4);
}

// The unowned click with the chat closed sets the arrows' list back to 0 (0x636ead).
TEST(GameUiTest, TheUnownedClickTakesTheArrowsFromTheChatLog)
{
    SteppingUi tested;
    tested.Ui().focusedList = Client::Ui::ChatLogId;
    tested.Click();
    ASSERT_TRUE(tested.Step(320, 240).HasValue());
    EXPECT_EQ(tested.Ui().focusedList, 0);
}

// 0x636e8c..0x636ea5: with the panels' field (0x77f3b69), the guild sign-up one (0x77f3b68) or the zen mode of the
// 0x73 and of the 0x91's price (0x77f3b6a), the unowned click leaves the arrows' list and the EDIT's focus.
TEST(GameUiTest, TheUnownedClickLeavesAnOpenDialogField)
{
    for (const int field : {0, 1, 2})
    {
        SCOPED_TRACE(field);
        const auto owned = std::make_unique<SteppingUi>();
        SteppingUi& tested = *owned;
        tested.world.ChatInput().otherInput = field == 0;
        tested.world.ChatInput().dialogFieldOn = field == 1;
        tested.world.ChatInput().moneyField = field == 2 ? 1 : 0;
        tested.world.ChatInput().focus = Client::Ui::ChatFocus::Dialog;
        tested.Ui().focusedList = Client::Ui::DialogFieldId;
        tested.Click();
        ASSERT_TRUE(tested.Step(320, 240).HasValue());
        EXPECT_EQ(tested.Ui().focusedList, Client::Ui::DialogFieldId);
        EXPECT_EQ(tested.world.ChatInput().focus, Client::Ui::ChatFocus::Dialog);
    }
}

// 0x435bd0, only in the 34: with the Crywolf results (0x723bf9 at 1), the click on the button (300, 354) × (300, 330),
// without the edges, leaves 0x723bdc at 5, and any click stays off (the button down and the edge). In Lorencia and in
// Devias the step does nothing and the results do not close (Q-C1342). The same with the contract window.
TEST(GameUiTest, TheCrywolfResultsTakeEveryClickOnlyInCrywolf)
{
    constexpr std::int32_t CrywolfMap = 34;
    for (const std::int32_t map : {0, 2, CrywolfMap})
    {
        SCOPED_TRACE(map);
        for (const auto& [x, y, pushed] :
             {std::tuple{301, 301, true}, std::tuple{353, 329, true}, std::tuple{300, 310, false},
              std::tuple{320, 330, false}, std::tuple{100, 100, false}})
        {
            SCOPED_TRACE(x);
            SCOPED_TRACE(y);
            // On the heap: with the one below there would be two WorldState on Windows' 1 MB stack.
            const auto owned = std::make_unique<SteppingUi>();
            SteppingUi& tested = *owned;
            tested.world.CurrentMap() = Client::Maps::MapId{map};
            tested.world.Crywolf().ui.byte723bf9 = 1;
            tested.Click();
            ASSERT_TRUE(tested.Step(x, y).HasValue());
            const bool crywolf = map == CrywolfMap;
            EXPECT_EQ(tested.world.Crywolf().ui.dwords723bdc[0], crywolf && pushed ? 5 : 0);
            if (crywolf)
            {
                EXPECT_FALSE(tested.world.Mouse().leftHeld);
                EXPECT_FALSE(tested.world.Mouse().pendingClick);
            }
            EXPECT_EQ(tested.world.Crywolf().ui.byte723bf9, 1);
        }
    }
    // Without the results, the click goes on.
    SteppingUi tested;
    tested.world.CurrentMap() = Client::Maps::MapId{CrywolfMap};
    tested.Click();
    ASSERT_TRUE(tested.Step(320, 310).HasValue());
    EXPECT_TRUE(tested.world.Mouse().leftHeld);
    EXPECT_EQ(tested.world.Crywolf().ui.dwords723bdc[0], 0);
    // The contract's window 1 (0x435c5c, Events/Crywolf/CrywolfContract) also keeps the click, only in the 34.
    tested.world.Crywolf().ui.byte723a44 = 1;
    tested.Click();
    ASSERT_TRUE(tested.Step(320, 310).HasValue());
    EXPECT_FALSE(tested.world.Mouse().leftHeld);
    EXPECT_EQ(tested.world.Crywolf().ui.byte723a44, 1);
    // Another click needs the button released first (0x4b3ce3).
    tested.world.CurrentMap() = Client::Maps::MapId{2};
    Client::Kernel::LatchTheLeftButton(tested.world.Mouse(), false, false);
    tested.Click();
    ASSERT_TRUE(tested.Step(320, 310).HasValue());
    EXPECT_TRUE(tested.world.Mouse().leftHeld);
}

TEST(GameUiTest, TheInventoryButtonOfTheHudTakesTheClick)
{
    SteppingUi tested;
    tested.Click();
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms + 4);
    ASSERT_TRUE(tested.Step(0x1a0, 0x1d0).HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.Panels().inventory, 1);
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
}

TEST(GameUiTest, RWithNothingOpenOpensTheOwnRecordAndAsksThreeTimes)
{
    SteppingUi tested;
    Press(tested.input, Key::R);
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms + SkillBarRandoms + 3);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.Panels().repairMode, 0);
}

TEST(GameUiTest, BWithNothingOpenAsksTheNpcShop)
{
    SteppingUi tested;
    Press(tested.input, Key::B);
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms + 1);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
}

// 0x5a35ca: without the slot's item in the inventory, 0x558110 gives −1 and the key does nothing more.
TEST(GameUiTest, TheQuickSlotKeysWithoutTheirItemDoNothing)
{
    for (const Key key : {Key::Q, Key::W, Key::E})
    {
        SteppingUi tested;
        Press(tested.input, key);
        const CrtRandom expected = Advanced(tested.random, BaseStepRandoms);
        const auto stepped = tested.Step();
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(tested.random.State(), expected.State());
    }
}

// 0x5a35e0.., 0x5a3d64.. and 0x5a44eb.. (CL9 milestone 5): with the item, 0x5af520 (the rand() of IsOpen(0x20)),
// 0x5767954 at 10, the C1 06 26 in C3 with the cell + 12, 0 and [0x78abb26], and the sound: 0x21 the apple, 0x20 the
// other potions. Until 0x5767954 goes back to 0 (the replies), the key does not send another.
TEST(GameUiTest, TheQuickSlotKeysUseTheirPotions)
{
    struct Slot
    {
        Key key;
        std::uint16_t type;
        std::int32_t sound;
    };
    constexpr std::array<Slot, 3> Slots{{{Key::Q, 0x1c00, 0x21}, {Key::W, 0x1c04, 0x20}, {Key::E, 0x1c08, 0x20}}};
    for (const Slot& slot : Slots)
    {
        SteppingUi tested;
        UseSink sink;
        tested.inventory = &sink.services;
        tested.world.Inventory().cells[9].id = slot.type;
        tested.world.Inventory().cells[9].occupied = 1;
        Press(tested.input, slot.key);
        const CrtRandom expected = Advanced(tested.random, BaseStepRandoms + 1 + 2);
        const auto stepped = tested.Step();
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(tested.random.State(), expected.State());
        ASSERT_EQ(sink.sent.size(), 1u);
        const auto packet = Client::Protocol::Items::WriteUseItem(sink.sent.front());
        EXPECT_TRUE(SameBytes(Xor32Decode(packet.packet).Bytes(), Bytes({0xc1, 0x06, 0x26, 9 + 12, 0, 0})));
        EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{slot.sound});
        EXPECT_EQ(tested.Ui().field5767954, 10);

        Release(tested.input, slot.key);
        ASSERT_TRUE(tested.Step().HasValue());
        Press(tested.input, slot.key);
        ASSERT_TRUE(tested.Step().HasValue());
        EXPECT_EQ(sink.sent.size(), 1u);
    }
}

// 0x5af520: with the warehouse open (Q, W and E do not even get there: 0x5a343e), the right click on the slot
// notifies with the 474 of type 2 and sends nothing.
TEST(GameUiTest, TheRightClickOnAQuickSlotDoesNotUseWithTheWarehouseOpen)
{
    SteppingUi tested;
    UseSink sink;
    std::vector<std::size_t> messages;
    sink.services.systemMessage = [&messages](std::size_t text, std::int32_t type)
    {
        EXPECT_EQ(type, 2);
        messages.push_back(text);
        return Client::Core::Expected<void, std::string>{};
    };
    tested.inventory = &sink.services;
    tested.world.Inventory().cells[9].id = 0x1c00;
    tested.world.Inventory().cells[9].occupied = 1;
    tested.Panels().warehouse = 1;
    tested.Ui().rightClick = true;
    const auto stepped = tested.Step(0xd0, 0x1c4);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_TRUE(sink.sent.empty());
    EXPECT_EQ(messages, std::vector<std::size_t>{474});
    EXPECT_EQ(tested.Ui().field5767954, 0);
}

// 0x5a2b93: the right click on a slot is spent even if it is empty.
TEST(GameUiTest, TheRightClickOnAnEmptyQuickSlotIsSpent)
{
    SteppingUi tested;
    tested.Ui().rightClick = true;
    const auto stepped = tested.Step(0xd0 + 0x1f, 0x1c4);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_FALSE(tested.Ui().rightClick);
}

// 0x5a2bc8..0x5a32cc (CL9 milestone 5): the right click on the slot uses its item, like Q, W and E.
TEST(GameUiTest, TheRightClickOnAQuickSlotUsesItsItem)
{
    SteppingUi tested;
    UseSink sink;
    tested.inventory = &sink.services;
    tested.world.Inventory().cells[0].id = 0x1c05;
    tested.world.Inventory().cells[0].occupied = 1;
    tested.Ui().rightClick = true;
    const auto stepped = tested.Step(0xd0 + 0x1f, 0x1c4);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(sink.sent.size(), 1u);
    EXPECT_EQ(sink.sent.front().slot, 12);
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x20});
    EXPECT_FALSE(tested.Ui().rightClick);
}

TEST(GameUiTest, ADialogClosesTheSlotGateAfterItsTwoQueries)
{
    SteppingUi tested;
    tested.world.Dialogs().current = Client::Ui::EscapeMenuDialog;
    Press(tested.input, Key::Q);
    Press(tested.input, Key::I);
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.Panels().inventory, 0);
}

// MuRet: the options panel holds the game as dialog 0x93, the one it replaces, held it: the world does not get the
// mouse (0x63705b), and neither the quick slot keys nor the panel letters act (0x5a343e, 0x5a4c6e).
TEST(GameUiTest, TheOptionsPanelKeepsTheMouseOnTheUi)
{
    SteppingUi tested;
    tested.world.Dialogs().optionsPanel = true;
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
}

TEST(GameUiTest, TheOptionsPanelClosesTheSlotGateAndTheLetters)
{
    SteppingUi tested;
    UseSink sink;
    tested.inventory = &sink.services;
    tested.world.Inventory().cells[9].id = 0x1c00;
    tested.world.Inventory().cells[9].occupied = 1;
    tested.world.Dialogs().optionsPanel = true;
    Press(tested.input, Key::Q);
    Press(tested.input, Key::I);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_TRUE(sink.sent.empty());
    EXPECT_EQ(tested.Panels().inventory, 0);
}

// 0x5ee15a: nor do the open windows step. The inventory open, a step with the panel draws what one with dialog 0x93
// did: without the inventory's own accesses.
TEST(GameUiTest, TheOptionsPanelKeepsTheOldWindowsStill)
{
    constexpr std::int32_t OldOptionsDialog = 0x93;
    const auto openTheInventory = [](SteppingUi& tested)
    {
        Press(tested.input, Key::I);
        ASSERT_TRUE(tested.Step().HasValue());
        ASSERT_EQ(tested.Panels().inventory, 1);
        Release(tested.input, Key::I);
        tested.input.ConsumeEdges();
    };
    SteppingUi withTheDialog;
    ASSERT_NO_FATAL_FAILURE(openTheInventory(withTheDialog));
    withTheDialog.world.Dialogs().current = OldOptionsDialog;
    SteppingUi withThePanel;
    ASSERT_NO_FATAL_FAILURE(openTheInventory(withThePanel));
    withThePanel.world.Dialogs().optionsPanel = true;

    ASSERT_TRUE(withTheDialog.Step(320, 240).HasValue());
    ASSERT_TRUE(withThePanel.Step(320, 240).HasValue());

    EXPECT_EQ(withThePanel.random.State(), withTheDialog.random.State());
}

TEST(GameUiTest, TheSkillBarButtonTogglesTheList)
{
    SteppingUi tested;
    tested.world.OwnCharacter().byte6a = 1;
    tested.Click();
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms);
    const auto stepped = tested.Step(0x140, 0x1c0);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    // Without skills in the record, the list does not read Skill.bmd.
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.Ui().skillListOpen, 1);
    EXPECT_EQ(tested.Ui().skillTooltipX, 0x140);
    EXPECT_EQ(tested.Ui().skillTooltipY, 0x1bc);
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
    EXPECT_EQ(tested.world.OwnRecordDepth(), 0);
}

// A made-up Skill.bmd: the skills of `hidden` with +0x31 at 1 (the ones the list does not show).
Client::Tables::SkillTable SkillsHiding(std::initializer_list<std::uint8_t> hidden)
{
    std::vector<std::byte> plain(Client::Tables::SkillTableSize);
    for (const std::uint8_t skill : hidden)
        plain[std::size_t{skill} * Client::Tables::SkillRecordSize + 0x31] = std::byte{1};
    const std::vector<std::byte> encrypted =
        Client::Tests::EncryptRecords(std::move(plain), Client::Tables::SkillRecordSize);
    return Client::Tables::SkillTable(std::span<const std::byte>(encrypted));
}

// The Skill.bmd entry that the list opens and closes at 0 (0x40f600).
constexpr int SkillEntryRandoms = 60;
// The own record that 0x59f810 opens and closes outside the bar.
constexpr int ChooseByKeyRandoms = 3848;

// 0x5a070e..0x5a1098: the open list reads the +0x31 of each skill there is (except 0x43 to 0x48), and the ones that
// do not have it at 1 go in a centered row: with +0x6a 3 and +0x6b 1, of two, from x 288.
TEST(GameUiTest, TheOpenSkillListReadsEachSkillAndCentersTheShownOnes)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({9});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 3;
    own.byte6b = 1;
    own.SetSkillAt(0, 5);
    own.SetSkillAt(1, 0x44); // 0x43 to 0x48: it does not even open it
    own.SetSkillAt(2, 9);    // escondida
    own.SetSkillAt(3, 0x11);
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheListShown(2, {ShownAt(0, 0), ShownAt(3, 1)}));
    const CrtRandom expected = Advanced(tested->random, BaseStepRandoms + 3 * SkillEntryRandoms);
    // The second visible one, the 0x11 of slot 3: x 288 + 32 = 320.
    const auto stepped = tested->Step(320 + 5, 0x172 + 5);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested->random.State(), expected.State());
    EXPECT_EQ(tested->Ui().skillTooltip, 3);
    EXPECT_EQ(tested->Ui().skillTooltipX, 320 + 0x10);
    EXPECT_EQ(tested->Ui().skillTooltipY, 0x172);
    EXPECT_EQ(tested->Ui().mouseOnUi, 1);
    EXPECT_EQ(tested->Ui().skillListOpen, 1);
    EXPECT_EQ(tested->world.OwnRecordDepth(), 0);
}

TEST(GameUiTest, TheOpenSkillListWithoutSkillBmdIsACut)
{
    auto tested = std::make_unique<SteppingUi>();
    tested->world.OwnCharacter().byte6a = 1;
    tested->world.OwnCharacter().SetSkillAt(0, 5);
    tested->Ui().skillListOpen = 1;
    const auto stepped = tested->Step();
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x5a07a3"), std::string::npos) << stepped.Error();
}

// 0x5a08c2..0x5a08f3: the click on a skill of the list gives it to the hero and closes the list with the 0x19.
TEST(GameUiTest, TheClickOnTheListChoosesTheSkillAndClosesIt)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 1;
    own.SetSkillAt(4, 0x11);
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheListShown(1, {ShownAt(4, 0)}));
    tested->Click();
    // A single one: x 320 − 16 = 304.
    const auto stepped = tested->Step(304, 0x172);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 4);
    EXPECT_EQ(tested->Ui().skillListOpen, 0);
    EXPECT_EQ(tested->world.LastSoundId(), Client::Audio::SoundId{0x19});
    EXPECT_FALSE(tested->world.Mouse().pendingClick);
    EXPECT_EQ(tested->world.Mouse().updateTimeMax, 6);
}

// The skills' list lies over the chat's window: where one of its buttons is under a skill, the skill has the click.
TEST(GameUiTest, TheClickOnTheListIsNotTheChatsUnderIt)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 1;
    own.SetSkillAt(4, 0x11);
    constexpr std::int32_t X = 310;
    constexpr std::int32_t Y = 380;
    tested->world.Hud().chatLogLayout.buttons[0] = {.left = X - 5, .top = Y - 5, .width = 16, .height = 16};
    tested->States().chat.log.buttonsShown = 1;
    const bool showsTheChat = tested->Ui().chatModes.showChat;
    tested->bar.Show(TheListShown(1, {ShownAt(4, 0)}));

    tested->Click();
    ASSERT_TRUE(tested->Step(X, Y).HasValue());
    EXPECT_NE(tested->Ui().chatModes.showChat, showsTheChat);
    EXPECT_NE(tested->world.Actors()[0].skillIndex, 4);

    tested->Ui().chatModes.showChat = showsTheChat;
    tested->Ui().skillListOpen = 1;
    tested->States().chat.log.buttonsShown = 1;
    tested->Click();
    ASSERT_TRUE(tested->Step(X, Y).HasValue());
    EXPECT_EQ(tested->Ui().chatModes.showChat, showsTheChat);
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 4);
    EXPECT_EQ(tested->States().chat.log.buttonsShown, 0);
}

// The chat's window starts at x = -10 on the screen's left: the mouse that the list keeps from it is outside there too,
// or the chat would have it and the open panels would not step.
TEST(GameUiTest, TheChatOnTheLeftDoesNotHaveTheListsMouse)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 1;
    own.SetSkillAt(4, 0x11);
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheListShown(1, {ShownAt(4, 0)}));
    Client::Ui::ChatLogFrame& frame = tested->world.Hud().chatFrame;
    frame.x = -10;
    frame.y = 0x51;
    frame.width = 0x140;
    frame.height = 0x64;

    ASSERT_TRUE(tested->Step(310, 380).HasValue());

    EXPECT_EQ(tested->Ui().hovered, 0);
}

// A drag of the chat's window that passes over the open list goes on.
TEST(GameUiTest, ADragOfTheChatGoesOnOverTheList)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 1;
    own.SetSkillAt(4, 0x11);
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheListShown(1, {ShownAt(4, 0)}));
    constexpr std::int32_t X = 310;
    constexpr std::int32_t Y = 380;
    tested->world.Hud().chatLogLayout.buttons[0] = {.left = X - 5, .top = Y - 5, .width = 16, .height = 16};

    tested->States().chat.log.buttonsShown = 1;
    tested->Ui().capture = Client::Ui::ChatLogId;
    ASSERT_TRUE(tested->Step(X, Y).HasValue());
    EXPECT_EQ(tested->States().chat.log.buttonsShown, 1) << "the chat's window has the mouse";
}

// 0x5a08fd..0x5a106e: Ctrl and a digit over a skill of the list give it that key, which leaves the one that had it.
// With the record already opened by the bar, its access does not close; the digit also chooses the skill (0x59f810).
TEST(GameUiTest, CtrlAndADigitOverTheListGiveTheSkillThatKey)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 1;
    own.SetSkillAt(2, 0x11);
    auto& keys = own.skillKeys[0];
    keys.fill(0xff);
    keys[7] = 3;
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheListShown(1, {ShownAt(2, 0)}));
    Press(tested->input, Key::CtrlLeft);
    Press(tested->input, Key::Digit3);
    const CrtRandom expected = Advanced(tested->random, BaseStepRandoms + SkillEntryRandoms + ChooseByKeyRandoms);
    const auto stepped = tested->Step(304, 0x172);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested->random.State(), expected.State());
    EXPECT_EQ(keys[2], 3);
    EXPECT_EQ(keys[7], 0xff);
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 2);
}

// 0x420e90 (from 0x5a1084, with the list open and some skill): with the raven, the four buttons of its orders.
TEST(GameUiTest, TheRavenOrderButtonsSitUnderTheList)
{
    auto tested = std::make_unique<SteppingUi>();
    tested->world.Actors()[0].darkSpirit.emplace();
    tested->world.OwnCharacter().byte6a = 1;
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheRavenShown());
    tested->Click();
    ASSERT_TRUE(tested->Step(0x120 + 3, 0x14a + 3).HasValue());
    EXPECT_EQ(tested->Ui().skillTooltip, 0x79);
    EXPECT_EQ(tested->Ui().skillTooltipX, 0x130);
    EXPECT_EQ(tested->Ui().skillTooltipY, 0x14a);
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 0x79);
    EXPECT_EQ(tested->Ui().skillListOpen, 0);
}

// The step asks the hero, not the documents: their last draw still showing the orders changes nothing.
TEST(GameUiTest, WithoutTheRavenTheOrderButtonsAreNotThere)
{
    auto tested = std::make_unique<SteppingUi>();
    tested->world.OwnCharacter().byte6a = 1;
    tested->Ui().skillListOpen = 1;
    tested->bar.Show(TheRavenShown());
    ASSERT_TRUE(tested->Step(0x120 + 3, 0x14a + 3).HasValue());
    EXPECT_EQ(tested->Ui().skillTooltip, -1);
}

// Documents whose only zone under the mouse is `zone` (that item of it, when `index` is 0 or more), wherever the
// ported rectangle was: the skin moved it.
Client::Hud::BarPorts OnlyZone(std::string_view zone, int index = -1)
{
    return {.inZone = [zone, index](std::string_view asked, int askedIndex)
            { return asked == zone && (index < 0 || askedIndex == index); },
            .show = [](Client::Hud::BarLayer /*layer*/, const Client::Hud::BarView& /*view*/) {}};
}

// 0x5a03c3..0x5a05e5: the HUD buttons ask the bar's documents. With the inventory's zone where the character's
// rectangle was, a click there opens the inventory (and the character, which would need the world, is not asked).
TEST(GameUiTest, TheHudButtonsAskTheBarsZones)
{
    SteppingUi tested;
    const Client::Hud::BarPorts moved = OnlyZone("inventory");
    tested.ports = &moved;
    tested.Click();
    const auto stepped = tested.Step(0x187, 0x1d0);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested.Panels().inventory, 1);
    EXPECT_EQ(tested.Panels().character, 0);
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
}

// 0x5a066c: the skill bar's button is its zone: the tooltip and the click wherever the documents put it, the tooltip
// at the button's place.
TEST(GameUiTest, TheSkillButtonAsksTheBarsZone)
{
    SteppingUi tested;
    tested.world.OwnCharacter().byte6a = 1;
    const Client::Hud::BarPorts moved = OnlyZone("skill");
    tested.ports = &moved;
    tested.Click();
    ASSERT_TRUE(tested.Step(0, 0).HasValue());
    EXPECT_EQ(tested.Ui().skillListOpen, 1);
    EXPECT_EQ(tested.Ui().skillTooltipX, 0x140);
    EXPECT_EQ(tested.Ui().skillTooltipY, 0x1bc);
    EXPECT_EQ(tested.world.Mouse().updateTime, 0);
}

// A list over the button would have the button's tooltip over it: a document says where the tooltip hangs from.
TEST(GameUiTest, TheSkillButtonsTooltipHangsFromTheDocumentsPlace)
{
    SteppingUi tested;
    tested.world.OwnCharacter().byte6a = 1;
    Client::Hud::BarPorts moved = OnlyZone("skill");
    moved.box = [](std::string_view zone, int) -> std::optional<Client::Kernel::LayoutBox>
    {
        if (zone == Client::Hud::BarZone::SkillHelp)
            return Client::Kernel::LayoutBox{.left = 268, .top = 342, .width = 32, .height = 36};
        return Client::Kernel::LayoutBox{.left = 260, .top = 437, .width = 20, .height = 28};
    };
    tested.ports = &moved;
    ASSERT_TRUE(tested.Step(0, 0).HasValue());
    EXPECT_EQ(tested.Ui().skillTooltipX, 284);
    EXPECT_EQ(tested.Ui().skillTooltipY, 342);
}

// 0x5a070e..0x5a1098: the list asks for each skill's zone by its slot; the tooltip keeps the place the step computes.
TEST(GameUiTest, TheListAsksTheBarsZonesByTheSkillsSlot)
{
    auto tested = std::make_unique<SteppingUi>();
    const auto skills = SkillsHiding({});
    tested->skills = &skills;
    auto& own = tested->world.OwnCharacter();
    own.byte6a = 2;
    own.SetSkillAt(0, 5);
    own.SetSkillAt(3, 0x11);
    tested->Ui().skillListOpen = 1;
    const Client::Hud::BarPorts moved = OnlyZone("skillList", 3);
    tested->ports = &moved;
    ASSERT_TRUE(tested->Step(0, 0).HasValue());
    EXPECT_EQ(tested->Ui().skillTooltip, 3);
    EXPECT_EQ(tested->Ui().skillTooltipX, 320 + 0x10);
    EXPECT_EQ(tested->Ui().skillTooltipY, 0x172);
}

// 0x420e90: the raven's orders ask for their zone by their column.
TEST(GameUiTest, TheRavenOrdersAskTheBarsZonesByTheirColumn)
{
    auto tested = std::make_unique<SteppingUi>();
    tested->world.Actors()[0].darkSpirit.emplace();
    tested->world.OwnCharacter().byte6a = 1;
    tested->Ui().skillListOpen = 1;
    const Client::Hud::BarPorts moved = OnlyZone("ravenOrder", 2);
    tested->ports = &moved;
    tested->Click();
    ASSERT_TRUE(tested->Step(0, 0).HasValue());
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 0x7a);
    EXPECT_EQ(tested->Ui().skillTooltipX, 0x140 + 0x10);
    EXPECT_EQ(tested->Ui().skillTooltipY, 0x14a);
}

// A skin that moves the list's cells moves their tooltips: each hangs from the middle of its cell's top.
TEST(GameUiTest, TheTooltipHangsFromTheCellTheDocumentsPut)
{
    for (const std::string_view zone : {"skillList", "ravenOrder"})
    {
        SCOPED_TRACE(zone);
        auto tested = std::make_unique<SteppingUi>();
        const auto skills = SkillsHiding({});
        tested->skills = &skills;
        tested->world.Actors()[0].darkSpirit.emplace();
        auto& own = tested->world.OwnCharacter();
        own.byte6a = 1;
        own.SetSkillAt(2, 5);
        tested->Ui().skillListOpen = 1;
        Client::Hud::BarPorts moved = OnlyZone(zone, 2);
        moved.box = [zone](std::string_view asked, int index) -> std::optional<Client::Kernel::LayoutBox>
        {
            if (asked != zone || index != 2)
                return std::nullopt;
            return Client::Kernel::LayoutBox{.left = 418, .top = 278, .width = 32, .height = 42};
        };
        tested->ports = &moved;
        ASSERT_TRUE(tested->Step(0, 0).HasValue());
        EXPECT_EQ(tested->Ui().skillTooltip, zone == "skillList" ? 2 : 0x7a);
        EXPECT_EQ(tested->Ui().skillTooltipX, 418 + 0x10);
        EXPECT_EQ(tested->Ui().skillTooltipY, 278);
    }
}

// 0x5a2b47..0x5a32dd: the quick slots ask for their zone by their index.
TEST(GameUiTest, TheQuickSlotsAskTheBarsZonesByTheirIndex)
{
    SteppingUi tested;
    UseSink sink;
    tested.inventory = &sink.services;
    tested.world.Inventory().cells[0].id = 0x1c05;
    tested.world.Inventory().cells[0].occupied = 1;
    tested.Ui().rightClick = true;
    const Client::Hud::BarPorts moved = OnlyZone("quickSlot", 1);
    tested.ports = &moved;
    ASSERT_TRUE(tested.Step(0, 0).HasValue());
    ASSERT_EQ(sink.sent.size(), 1u);
    EXPECT_EQ(sink.sent.front().slot, 12);
    EXPECT_FALSE(tested.Ui().rightClick);
}

// 0x59f810: the digit chooses the first of the 64 skills with that key in the selected one's slot, with the record
// opened and closed.
TEST(GameUiTest, TheDigitsChooseTheSkillWithThatKey)
{
    auto tested = std::make_unique<SteppingUi>();
    auto& own = tested->world.OwnCharacter();
    own.SetSkillAt(1, 0x45); // from 0x43 to 0x48: no
    own.SetSkillAt(3, 0x11);
    auto& keys = own.skillKeys[2];
    keys.fill(0xff);
    keys[1] = 2;
    keys[3] = 2;
    keys[5] = 2; // no skill
    Press(tested->input, Key::Digit2);
    const CrtRandom expected = Advanced(tested->random, BaseStepRandoms + ChooseByKeyRandoms);
    Client::Tests::MoveMouse(tested->input, 320, 100);
    GameUiContext context{
        .world = tested->world, .random = tested->random, .input = tested->input, .mouseX = 320, .mouseY = 100};
    context.chosenSlot = std::uint8_t{2};
    const auto stepped = Client::Hud::StepTheGameUi(context, Client::Session::HudModuleStatesOf(context.world));
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested->random.State(), expected.State());
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 3);
}

// 0x59f9c3: without a skill with the key, the first raven order (0x78 to 0x7b) that has it.
TEST(GameUiTest, WithoutASkillTheDigitChoosesTheRavenOrder)
{
    auto tested = std::make_unique<SteppingUi>();
    auto& keys = tested->world.OwnCharacter().skillKeys[0];
    keys.fill(0xff);
    keys[0x7a] = 0;
    Press(tested->input, Key::Digit0);
    ASSERT_TRUE(tested->Step(320, 100).HasValue());
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 0x7a);
}

// 0x59f91e..0x59f958: in each slot not chosen, with the automatic attack and the hero's skill 6 or 0xf, the targets
// 0x6c8e30 and 0x6c8e38 go back to −1, except in maps 6 and 18 to 23.
TEST(GameUiTest, TheDigitsDropTheAutoTargetsOutsideTheArenaMaps)
{
    for (const auto& [map, dropped] : {std::pair{0, true}, std::pair{2, true}, std::pair{6, false},
                                       std::pair{0x12, false}, std::pair{0x17, false}, std::pair{0x18, true}})
    {
        auto tested = std::make_unique<SteppingUi>();
        tested->world.CurrentMap() = Client::Maps::MapId{static_cast<std::int32_t>(map)};
        tested->Ui().autoAttack = true;
        tested->world.OwnCharacter().SetSkillAt(0, 6);
        tested->world.OwnCharacter().skillKeys[0].fill(0xff);
        tested->world.SelectedTargets() = {1, 2, 3, 4, 5};
        Press(tested->input, Key::Digit4);
        ASSERT_TRUE(tested->Step(320, 100).HasValue()) << map;
        EXPECT_EQ(tested->world.SelectedTargets()[2], dropped ? -1 : 3) << map;
        EXPECT_EQ(tested->world.SelectedTargets()[4], dropped ? -1 : 5) << map;
        EXPECT_EQ(tested->world.SelectedTargets()[0], 1) << map;
    }
}

// 0x420e30: the Dark Lord with Shift and 1 to 4 chooses the raven order, and then the digits choose no skill.
TEST(GameUiTest, TheDarkLordShiftDigitsChooseTheRavenOrder)
{
    auto tested = std::make_unique<SteppingUi>();
    tested->world.Actors()[0].characterClass = 4;
    Press(tested->input, Key::ShiftLeft);
    Press(tested->input, Key::Digit3);
    const CrtRandom expected = Advanced(tested->random, BaseStepRandoms);
    ASSERT_TRUE(tested->Step(320, 100).HasValue());
    EXPECT_EQ(tested->random.State(), expected.State());
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 0x7a);

    // Another class: the Shift does not count and the 3 goes to 0x59f810.
    auto other = std::make_unique<SteppingUi>();
    other->world.Actors()[0].characterClass = 1;
    Press(other->input, Key::ShiftLeft);
    Press(other->input, Key::Digit3);
    const CrtRandom chosen = Advanced(other->random, BaseStepRandoms + ChooseByKeyRandoms);
    ASSERT_TRUE(other->Step(320, 100).HasValue());
    EXPECT_EQ(other->random.State(), chosen.State());
}

// 0x5a1115..0x5a111c: with a skill charging (0x7d368a4 other than 0), neither the digits (0x59f810, without opening
// the own record) nor the Dark Lord's Shift (0x420e30) change the skill.
TEST(GameUiTest, TheDigitsDoNotChooseWhileASkillCharges)
{
    for (const std::uint8_t heroClass : {std::uint8_t{1}, std::uint8_t{4}})
    {
        SCOPED_TRACE(int{heroClass});
        auto tested = std::make_unique<SteppingUi>();
        tested->world.Actors()[0].characterClass = heroClass;
        tested->world.Actors()[0].skillIndex = 1;
        auto& own = tested->world.OwnCharacter();
        own.SetSkillAt(3, 0x11);
        auto& keys = own.skillKeys[0];
        keys.fill(0xff);
        keys[3] = 3;
        tested->Ui().rightHoldFrames = 5;
        Press(tested->input, Key::ShiftLeft);
        Press(tested->input, Key::Digit3);
        const CrtRandom expected = Advanced(tested->random, BaseStepRandoms);
        ASSERT_TRUE(tested->Step(320, 100).HasValue());
        EXPECT_EQ(tested->random.State(), expected.State());
        EXPECT_EQ(tested->world.Actors()[0].skillIndex, 1);
        EXPECT_EQ(tested->Ui().rightHoldFrames, 5);
    }
}

// 0x5a10e7..0x5a10f9: with the zen dialog (0x73) open, what is typed belongs to the EDIT of [0x5763504] and the
// digits choose no skill, without looking at the focus.
TEST(GameUiTest, TheDigitsDoNotChooseWithTheMoneyDialog)
{
    auto tested = std::make_unique<SteppingUi>();
    auto& own = tested->world.OwnCharacter();
    own.SetSkillAt(3, 0x11);
    auto& keys = own.skillKeys[0];
    keys.fill(0xff);
    keys[3] = 3;
    tested->world.Dialogs().current = 0x73;
    Press(tested->input, Key::Digit3);
    const CrtRandom expected = Advanced(tested->random, BaseStepRandoms);
    const auto stepped = tested->Step(320, 100);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested->random.State(), expected.State());
    EXPECT_EQ(tested->world.Actors()[0].skillIndex, 0);
}

TEST(GameUiTest, TheSiegePanelTogglesWithTabAndTakesTheMouse)
{
    SteppingUi tested;
    auto& runtime = tested.world.States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    ASSERT_TRUE(tested.Step(0x1ea, 0x104).HasValue());
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
    Press(tested.input, Key::Tab);
    ASSERT_TRUE(tested.Step(0x1ea, 0x104).HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 0);
    EXPECT_EQ(tested.Ui().mouseOnUi, 0);
    // With Tab down, the latch does not read it again.
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 0);
    Release(tested.input, Key::Tab);
    ASSERT_TRUE(tested.Step().HasValue());
    Press(tested.input, Key::Tab);
    ASSERT_TRUE(tested.Step().HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 1);
}

// 0x40f6df → 0x6578e0: an active field or any focus outside the game prevents even querying 0x553520(Tab).
TEST(GameUiTest, TheSiegeTabWaitsForTheCanonicalTextInputGateWithoutConsumingItsLatch)
{
    for (int blocked = 0; blocked < 8; ++blocked)
    {
        auto tested = std::make_unique<SteppingUi>();
        auto& runtime = tested->world.States();
        runtime.castleSiege.siegePanelKind = std::uint8_t{0};
        auto& field = tested->world.Panels().delegated.panelDialog;
        if (blocked == 0)
            tested->world.GameUi().chatOpen = true;
        else if (blocked == 1)
            tested->world.ChatInput().dialogFieldOn = true;
        else if (blocked == 2)
        {
            field.opened = 1;
            field.flags = Client::Ui::PanelDialogTextField;
        }
        else
        {
            constexpr std::array Focuses{Client::Ui::ChatFocus::Message, Client::Ui::ChatFocus::Whisper,
                                         Client::Ui::ChatFocus::OldWindow, Client::Ui::ChatFocus::Dialog,
                                         Client::Ui::ChatFocus::NumberField};
            tested->world.ChatInput().focus = Focuses[static_cast<std::size_t>(blocked - 3)];
        }
        Press(tested->input, Key::Tab);
        GameUiContext context{.world = tested->world, .random = tested->random, .input = tested->input};
        EXPECT_TRUE(Client::Ui::GameTextInputBusy(tested->world));
        ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(context, runtime.castleSiege).HasValue());
        EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 1);
        EXPECT_EQ(tested->world.GameUi().keyLatches[9], 0);

        tested->world.GameUi().chatOpen = false;
        tested->world.ChatInput().dialogFieldOn = false;
        tested->world.ChatInput().focus = Client::Ui::ChatFocus::Game;
        field.opened = 0;
        EXPECT_FALSE(Client::Ui::GameTextInputBusy(tested->world));
        ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(context, runtime.castleSiege).HasValue());
        EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 0);
        EXPECT_EQ(tested->world.GameUi().keyLatches[9], 1);
        ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(context, runtime.castleSiege).HasValue());
        EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 0);
    }
}

TEST(GameUiTest, APanelDialogWithoutTextStillAllowsTheSiegeTab)
{
    auto tested = std::make_unique<SteppingUi>();
    auto& runtime = tested->world.States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    tested->world.Panels().delegated.panelDialog.opened = 1;
    tested->world.Panels().delegated.panelDialog.flags = Client::Ui::PanelDialogTimed;
    Press(tested->input, Key::Tab);
    EXPECT_FALSE(Client::Ui::GameTextInputBusy(tested->world));
    ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(
                    {.world = tested->world, .random = tested->random, .input = tested->input}, runtime.castleSiege)
                    .HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 0);
}

TEST(GameUiTest, TheSiegePanelPagesAndFades)
{
    SteppingUi tested;
    auto& runtime = tested.world.States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    const auto& panel = runtime.castleSiege.siegePanel;
    tested.Click();
    ASSERT_TRUE(tested.Step(panel.x + 130, panel.y + 20).HasValue());
    EXPECT_EQ(panel.page, 2);
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
    tested.Click();
    ASSERT_TRUE(tested.Step(panel.x + 130, panel.y + 20).HasValue());
    EXPECT_EQ(panel.page, 1);
    // The alpha: 1 + 0.1f stays below 1.1f on the x87 (1.1000000015 against 1.1000000238) and is stored as 1.1f; the
    // next sum passes and goes back to 0.5.
    tested.Click();
    ASSERT_TRUE(tested.Step(panel.x + 10, panel.y + 30).HasValue());
    EXPECT_EQ(panel.alpha, 1.1f);
    tested.Click();
    ASSERT_TRUE(tested.Step(panel.x + 10, panel.y + 30).HasValue());
    EXPECT_EQ(panel.alpha, 0.5f);
    tested.Click();
    ASSERT_TRUE(tested.Step(panel.x + 10, panel.y + 30).HasValue());
    EXPECT_EQ(panel.alpha, 0.6f);
    // Outside both, the click goes on.
    tested.Click();
    ASSERT_TRUE(tested.Step(panel.x + 60, panel.y + 100).HasValue());
    EXPECT_TRUE(tested.world.Mouse().pendingClick);
}

TEST(GameUiTest, TheClickLatchKeepsTheEdgeUntilSomeoneUsesIt)
{
    Client::Kernel::MouseState state;
    Client::Kernel::LatchTheLeftButton(state, true, true);
    EXPECT_TRUE(state.pendingClick);
    EXPECT_TRUE(state.leftHeld);
    state.pendingClick = false;
    state.leftHeld = false;
    // The same button down, without another WM_LBUTTONDOWN: nothing comes back.
    Client::Kernel::LatchTheLeftButton(state, false, true);
    EXPECT_FALSE(state.pendingClick);
    EXPECT_FALSE(state.leftHeld);
    Client::Kernel::LatchTheLeftButton(state, false, false);
    EXPECT_FALSE(state.leftHeld);
}

// The consumer turned 0x7d36874 off; WM_LBUTTONUP followed by DOWN turns it on again, even if read in the same pump.
TEST(GameUiTest, AnUpDownBatchRearmsAHeldFlagConsumedByTheUi)
{
    Client::Input::InputState input;
    Client::Kernel::MouseState state;
    input.Apply({.kind = Client::Input::InputEvent::Kind::ButtonDown, .button = Client::Input::MouseButton::Left});
    Client::Kernel::LatchTheLeftButton(state, input.MouseMessages().leftPress, input.MouseMessages().leftDown);
    ASSERT_TRUE(state.leftHeld);
    ASSERT_TRUE(state.previousLeftDown);
    state.leftHeld = false;
    state.pendingClick = false;
    input.ConsumeEdges();
    input.Apply({.kind = Client::Input::InputEvent::Kind::ButtonUp, .button = Client::Input::MouseButton::Left});
    input.Apply({.kind = Client::Input::InputEvent::Kind::ButtonDown, .button = Client::Input::MouseButton::Left});
    ASSERT_TRUE(input.MouseMessages().leftPress);
    ASSERT_TRUE(input.MouseMessages().leftDown);

    Client::Kernel::LatchTheLeftButton(state, input.MouseMessages().leftPress, input.MouseMessages().leftDown);

    EXPECT_TRUE(state.leftHeld);
    EXPECT_TRUE(state.pendingClick);
}

// WM_LBUTTONUP turns off the edge (0x4b3ce3): unused, it is lost on release, and pressed and released in the same
// step it does not stay.
TEST(GameUiTest, TheReleasedButtonDropsTheEdge)
{
    Client::Kernel::MouseState state;
    Client::Kernel::LatchTheLeftButton(state, true, true);
    Client::Kernel::LatchTheLeftButton(state, false, false);
    EXPECT_FALSE(state.pendingClick);
    Client::Kernel::LatchTheLeftButton(state, true, false);
    EXPECT_FALSE(state.pendingClick);
    EXPECT_FALSE(state.leftHeld);
}

// WM_LBUTTONDBLCLK (0x4b4444..0x4b47b6) does not set 0x7d36874, which only WM_LBUTTONDOWN (0x4b3961) and
// WM_LBUTTONUP (0x4b3cf1) write: the second press of a double click, held several steps, leaves the button up for the
// game until the next WM_LBUTTONDOWN. In the same step as the first click and its release, it does not stay either.
TEST(GameUiTest, AHeldDoubleClickLeavesTheButtonUp)
{
    using Client::Input::InputEvent;
    using Client::Input::MouseButton;
    Client::Input::InputState input;
    Client::Kernel::MouseState state;
    const auto latch = [&input](Client::Kernel::MouseState& latched)
    {
        Client::Kernel::LatchTheLeftButton(latched, input.MouseMessages().leftPress, input.MouseMessages().leftDown);
        input.ConsumeEdges();
    };
    input.Apply({.kind = InputEvent::Kind::ButtonDown, .button = MouseButton::Left});
    latch(state);
    EXPECT_TRUE(state.leftHeld);
    state.pendingClick = false;
    input.Apply({.kind = InputEvent::Kind::ButtonUp, .button = MouseButton::Left});
    latch(state);
    input.Apply({.kind = InputEvent::Kind::ButtonDoubleClick, .button = MouseButton::Left});
    latch(state);
    EXPECT_FALSE(state.leftHeld);
    EXPECT_FALSE(state.pendingClick);
    for (int step = 0; step < 3; ++step)
    {
        latch(state);
        EXPECT_FALSE(state.leftHeld);
        EXPECT_FALSE(state.pendingClick);
    }
    input.Apply({.kind = InputEvent::Kind::ButtonUp, .button = MouseButton::Left});
    latch(state);
    input.Apply({.kind = InputEvent::Kind::ButtonDown, .button = MouseButton::Left});
    latch(state);
    EXPECT_TRUE(state.leftHeld);
    EXPECT_TRUE(state.pendingClick);

    // Down, up and the double in one step: WM_LBUTTONUP turned it off and WM_LBUTTONDBLCLK does not turn it on.
    Client::Input::InputState batch;
    batch.Apply({.kind = InputEvent::Kind::ButtonDown, .button = MouseButton::Left});
    batch.Apply({.kind = InputEvent::Kind::ButtonUp, .button = MouseButton::Left});
    batch.Apply({.kind = InputEvent::Kind::ButtonDoubleClick, .button = MouseButton::Left});
    Client::Kernel::MouseState fast;
    Client::Kernel::LatchTheLeftButton(fast, batch.MouseMessages().leftPress, batch.MouseMessages().leftDown);
    EXPECT_FALSE(fast.leftHeld);
    EXPECT_FALSE(fast.pendingClick);
}

// 0x7d366ec: WM_LBUTTONUP sets it with the mouse at that moment and it lasts while the mouse does not move;
// WM_LBUTTONDOWN clears it (0x4b3cea, 0x4b344d and 0x4b3947).
TEST(GameUiTest, TheReleaseLatchLastsWhileTheMouseStaysStill)
{
    Client::Kernel::MouseState state;
    // Pressed and released in the same step: the last message is the release.
    Client::Kernel::LatchTheLeftRelease(state, true, true, false, 10, 20);
    EXPECT_TRUE(state.releasedClick);
    EXPECT_EQ(state.releaseX, 10);
    EXPECT_EQ(state.releaseY, 20);
    Client::Kernel::LatchTheLeftRelease(state, false, false, false, 10, 20);
    EXPECT_TRUE(state.releasedClick);
    Client::Kernel::LatchTheLeftRelease(state, false, false, false, 11, 20);
    EXPECT_FALSE(state.releasedClick);
    Client::Kernel::LatchTheLeftRelease(state, false, true, false, 5, 5);
    EXPECT_TRUE(state.releasedClick);
    Client::Kernel::LatchTheLeftRelease(state, true, false, true, 5, 5);
    EXPECT_FALSE(state.releasedClick);
    // Released and pressed again: the last one is the press.
    Client::Kernel::LatchTheLeftRelease(state, true, true, true, 5, 5);
    EXPECT_FALSE(state.releasedClick);
}

class PickingFrame
{
public:
    Client::Core::Expected<void, std::string> Pick(bool alt = false)
    {
        return Client::Hud::PickInTheFrame(FramePickingContext{.world = world,
                                                               .random = random,
                                                               .ownRecordDepth = world.OwnRecordDepth(),
                                                               .targets = world.SelectedTargets(),
                                                               .altDown = alt,
                                                               .cameraPosition = {}});
    }
    WorldState world;
    CrtRandom random;
};

TEST(GameUiTest, ThePickingOfTheWizardAndTheElfReadsTheOwnRecord)
{
    for (const std::uint8_t heroClass : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{1}, std::uint8_t{3}})
    {
        PickingFrame tested;
        tested.world.Hero().characterClass = heroClass;
        const int draws = heroClass == 0 || heroClass == 2 ? SkillBarRandoms : 0;
        const CrtRandom expected = Advanced(tested.random, draws);
        ASSERT_TRUE(tested.Pick().HasValue());
        EXPECT_EQ(tested.random.State(), expected.State()) << int{heroClass};
        EXPECT_EQ(tested.world.SelectedTargets(), (std::array<std::int32_t, 5>{-1, -1, -1, -1, -1}));
    }
}

TEST(GameUiTest, ThePickingSkipsTheOwnRecordWithTheUiOrAlt)
{
    PickingFrame tested;
    tested.world.GameUi().mouseOnUi = 1;
    auto before = tested.random.State();
    ASSERT_TRUE(tested.Pick().HasValue());
    EXPECT_EQ(tested.random.State(), before);
    tested.world.GameUi().mouseOnUi = 0;
    before = tested.random.State();
    ASSERT_TRUE(tested.Pick(true).HasValue());
    EXPECT_EQ(tested.random.State(), before);
}

TEST(GameUiTest, ThePickingAsksTheWorldWidthWithThePartyClosed)
{
    PickingFrame tested;
    tested.world.Hero().characterClass = 1;
    tested.world.Panels().inventory = 1;
    const CrtRandom expected = Advanced(tested.random, 2);
    ASSERT_TRUE(tested.Pick().HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
}

// 0x40e6c0: the mouse over the inventory's set label turns on the set window (+0x9304) and spends the click, without
// looking at it (Q-C472).
TEST(GameUiTest, TheMouseOverTheSetLabelOpensTheSetWindow)
{
    SteppingUi tested;
    tested.Panels().inventory = 1;
    tested.world.Hud().inventoryX = 0x1c2;
    tested.Click();
    const auto stepped = tested.Step(0x1c2 + 0x20, 0x20);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(tested.world.ItemSets().byte9304, 1);
    EXPECT_FALSE(tested.world.Mouse().pendingClick);
    EXPECT_EQ(tested.world.Mouse().updateTimeMax, 6);

    tested.world.ItemSets().byte9304 = 0;
    ASSERT_TRUE(tested.Step(0x1c2 + 0xb0, 0x20).HasValue());
    EXPECT_EQ(tested.world.ItemSets().byte9304, 0);
}

// 0x5a00a1..0x5a0124: PgUp and PgDn scroll the log as many lines as it shows.
TEST(GameUiTest, PageUpAndPageDownScrollTheChatLog)
{
    SteppingUi tested;
    auto& log = tested.world.States().chat.log;
    tested.Ui().chatModes.placement = 1;
    for (int i = 0; i < 20; ++i)
        log.entries.push_back(Client::Ui::ChatEntry{.name = "", .text = "x", .type = 0});
    Press(tested.input, Key::PageUp);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(log.scroll, log.rows);
    Release(tested.input, Key::PageUp);
    Press(tested.input, Key::PageDown);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(log.scroll, 0);
}

// A window whose step does nothing.
class QuietPanel final : public Client::Ui::IPanel
{
public:
    [[nodiscard]] Client::Core::Expected<void, std::string> Step(Client::Ui::PanelId /*id*/,
                                                                 const GameUiContext& /*frame*/) override
    {
        return {};
    }
};

// The castle registration's list, open, has PgUp and PgDn: the chat log stays where it was (Q-C1847).
TEST(GameUiTest, AnOpenListKeepsPageUpFromTheChatLog)
{
    SteppingUi tested;
    QuietPanel window;
    tested.world.PanelTable().Register(Client::Ui::CastleSiegePanel, window);
    auto& log = tested.world.States().chat.log;
    tested.Ui().chatModes.placement = 1;
    for (int i = 0; i < 20; ++i)
        log.entries.push_back(Client::Ui::ChatEntry{.name = "", .text = "x", .type = 0});
    tested.Panels().delegated.castleSiege = 1;
    auto& registration = tested.world.States().castleSiege.registration;
    registration.tab = 2;
    registration.state = 5;
    Press(tested.input, Key::PageUp);
    const auto withTheList = tested.Step(320, 100);
    ASSERT_TRUE(withTheList.HasValue()) << withTheList.Error();
    EXPECT_EQ(log.scroll, 0);

    // Its first tab has no list, and the chat has the keys again.
    Release(tested.input, Key::PageUp);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    registration.tab = 0;
    Press(tested.input, Key::PageUp);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(log.scroll, log.rows);

    // With the player writing in the chat, the chat keeps them though the list is open.
    Release(tested.input, Key::PageUp);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    registration.tab = 2;
    Client::Ui::ShowTheChatFields(tested.world.ChatInput(), 0);
    log.scroll = 0;
    Press(tested.input, Key::PageUp);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(log.scroll, log.rows);
}

// 0x5a0124..0x5a03c3: with the focus on the message EDIT, up brings the last thing said; with the focus on the game,
// it moves the whisper name.
TEST(GameUiTest, TheArrowsWalkTheHistoryOrTheWhisperNames)
{
    SteppingUi tested;
    auto& input = tested.world.ChatInput();
    Client::Ui::ShowTheChatFields(input, 0);
    Client::Ui::RememberTheMessage(input, "dicho");
    Press(tested.input, Key::Up);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(input.message.text.Value(), "dicho");
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});

    Release(tested.input, Key::Up);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    Client::Ui::ShowTheChatFields(input, 3);
    Press(tested.input, Key::Up);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(input.whisperNameAt, Client::Ui::FirstWhisperNameSlot - 1);
}

// With the chat open, the digits belong to the EDIT and do not choose the skill.
TEST(GameUiTest, TheDigitsWithTheChatOpenDoNotPickASkill)
{
    SteppingUi tested;
    tested.Ui().chatOpen = true;
    Client::Ui::ShowTheChatFields(tested.world.ChatInput(), 0);
    Press(tested.input, Key::Digit1);
    const auto stepped = tested.Step(320, 100);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
}

// 0x468dab..0x468eb7 (P-C86, Q-C1009): the click on the arrow at the right edge of the chat field plays the 0x19 on
// its first step only; held, the counter climbs, and without the click it goes back to 0. The field's middle is silent.
TEST(GameUiTest, TheChatFieldsArrowSoundsOnTheFirstStepOfTheClick)
{
    SteppingUi tested;
    tested.Ui().chatOpen = true;
    Client::Ui::ChatInputState& input = tested.world.ChatInput();
    Client::Ui::ShowTheChatFields(input, 0);
    // The message EDIT at (0xc1, 0x1a6), 0xb4 × 0xe: its upper arrow from (0x166, 0x1a2), 13 × 13.
    constexpr std::int32_t ArrowX = 0x168;
    constexpr std::int32_t ArrowY = 0x1a9;
    tested.Click();
    ASSERT_TRUE(tested.Step(ArrowX, ArrowY).HasValue());
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});
    EXPECT_EQ(input.message.arrowRepeat, 1);

    tested.world.LastSoundId().reset();
    ASSERT_TRUE(tested.Step(ArrowX, ArrowY).HasValue());
    EXPECT_FALSE(tested.world.LastSoundId().has_value());
    EXPECT_EQ(input.message.arrowRepeat, 2);

    Client::Kernel::LatchTheLeftButton(tested.world.Mouse(), false, false);
    ASSERT_TRUE(tested.Step(ArrowX, ArrowY).HasValue());
    EXPECT_EQ(input.message.arrowRepeat, 0);

    tested.Click();
    ASSERT_TRUE(tested.Step(0x100, ArrowY).HasValue());
    EXPECT_FALSE(tested.world.LastSoundId().has_value());
    EXPECT_EQ(input.message.arrowRepeat, 0);
}

// 0x5ac8d0: F2 changes the log's normal chat, F3 the whisper mode and F4 the log's size and corner, each with 0x19.
TEST(GameUiTest, TheFunctionKeysChangeTheChatModes)
{
    SteppingUi tested;
    const auto keys = [&tested]
    {
        return Client::Hud::StepTheFunctionKeys(
            GameUiContext{
                .world = tested.world, .random = tested.random, .input = tested.input, .mouseX = 320, .mouseY = 100},
            Client::Session::HudModuleStatesOf(tested.world));
    };
    ASSERT_TRUE(keys().HasValue());
    EXPECT_FALSE(tested.world.LastSoundId().has_value());

    Press(tested.input, Key::F2);
    ASSERT_TRUE(keys().HasValue());
    EXPECT_FALSE(tested.Ui().chatModes.showChat);
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});

    Press(tested.input, Key::F3);
    ASSERT_TRUE(keys().HasValue());
    EXPECT_FALSE(tested.world.ChatInput().whisperMode);
    // The latch: the F2 that is still down does not change again.
    EXPECT_FALSE(tested.Ui().chatModes.showChat);

    Press(tested.input, Key::F4);
    ASSERT_TRUE(keys().HasValue());
    EXPECT_EQ(tested.Ui().chatModes.placement, 1);
    EXPECT_EQ(tested.world.States().chat.log.rows, 3);
    EXPECT_EQ(tested.world.Hud().chatFrame.x, 0xba);
    EXPECT_EQ(tested.world.Hud().chatFrame.y, 0x1a4);
}

// 0x5ac9ce..0x5aca42: F1 goes from 0 to 1, to 2 and back to 0, and from 3 (the item's help) or 4 (the /move window) to
// 0; it turns off the set label (+0x9305) and asks for the 0x19. Held down it does not go again.
TEST(GameUiTest, TheF1KeyWalksTheHelps)
{
    SteppingUi tested;
    std::int32_t& mode = tested.world.Panels().overlayMode;
    const auto keys = [&tested]
    {
        return Client::Hud::StepTheFunctionKeys(
            GameUiContext{
                .world = tested.world, .random = tested.random, .input = tested.input, .mouseX = 320, .mouseY = 100},
            Client::Session::HudModuleStatesOf(tested.world));
    };
    const auto f1 = [&]
    {
        Press(tested.input, Key::F1);
        const bool pressed = keys().HasValue();
        Release(tested.input, Key::F1);
        return pressed && keys().HasValue();
    };
    tested.world.ItemSets().byte9305 = 5;
    ASSERT_TRUE(f1());
    EXPECT_EQ(mode, 1);
    EXPECT_EQ(tested.world.ItemSets().byte9305, 0);
    EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});
    ASSERT_TRUE(f1());
    EXPECT_EQ(mode, 2);
    ASSERT_TRUE(f1());
    EXPECT_EQ(mode, 0);
    mode = 3;
    ASSERT_TRUE(f1());
    EXPECT_EQ(mode, 0);
    mode = 4;
    ASSERT_TRUE(f1());
    EXPECT_EQ(mode, 0);

    Press(tested.input, Key::F1);
    ASSERT_TRUE(keys().HasValue());
    ASSERT_TRUE(keys().HasValue());
    EXPECT_EQ(mode, 1);
}

// 0x637cff: Print Screen is not one of the game's keys, but of what runs after any scene's step
// (Scenes::Screenshots): the function keys do not touch its latch.
TEST(GameUiTest, TheFunctionKeysLeaveThePrintScreenKey)
{
    SteppingUi tested;
    Press(tested.input, Key::PrintScreen);
    const auto keys = Client::Hud::StepTheFunctionKeys(
        GameUiContext{
            .world = tested.world, .random = tested.random, .input = tested.input, .mouseX = 320, .mouseY = 100},
        Client::Session::HudModuleStatesOf(tested.world));
    ASSERT_TRUE(keys.HasValue()) << keys.Error();
    EXPECT_EQ(tested.Ui().keyLatches[0x2c], 0);
}

class TypedLetters final : public Client::Render::Text::ITextMeasure
{
public:
    [[nodiscard]] Client::Render::Text::TextExtent Measure(Client::Render::Text::FontKind /*font*/,
                                                           std::string_view text) const override
    {
        return {static_cast<int>(text.size()) * 6, 13};
    }
};

// 0x5a116f..0x5a2b47: Alt and a digit say the macro and brake the others until 0x77f3b74 goes back to 0. Without the
// chat input, the error.
TEST(GameUiTest, AltAndADigitSayTheMacro)
{
    SteppingUi tested;
    tested.world.ChatInput().macros[0] = "uno";
    Press(tested.input, Key::AltLeft);
    Press(tested.input, Key::Digit1);
    const auto alone = tested.Step(320, 100);
    ASSERT_FALSE(alone.HasValue());
    EXPECT_NE(alone.Error().find("0x5a11cb"), std::string::npos);

    const auto texts = Client::Tests::MakeTextTable(Client::Tests::ChatTexts());
    const TypedLetters letters;
    std::vector<Client::Protocol::Outgoing> sent;
    const Client::Chat::GameChatContext chat{.world = tested.world,
                                             .chat = tested.world.States().chat,
                                             .random = tested.random,
                                             .texts = &texts,
                                             .measure = &letters,
                                             .send = [&sent](Client::Protocol::Outgoing packet)
                                             { sent.push_back(std::move(packet)); }};
    const auto step = [&]
    {
        Client::Tests::MoveMouse(tested.input, 320, 100);
        return Client::Hud::StepTheGameUi(GameUiContext{.world = tested.world,
                                                        .random = tested.random,
                                                        .input = tested.input,
                                                        .mouseX = 320,
                                                        .mouseY = 100,
                                                        .chat = &chat},
                                          Client::Session::HudModuleStatesOf(tested.world));
    };
    const auto said = step();
    ASSERT_TRUE(said.HasValue()) << said.Error();
    EXPECT_EQ(sent.size(), 1u);
    EXPECT_EQ(tested.world.Hud().macroTime, Client::Ui::MacroLockSteps);
    ASSERT_TRUE(step().HasValue());
    EXPECT_EQ(sent.size(), 1u);
}

// A message box (0x48ee60 case 9) in the game's manager, opened by hand: in CL8 nobody opens it.
std::int32_t OpenABox(WorldState& world, std::int32_t x, std::int32_t y)
{
    const TypedLetters letters;
    const auto opened = Client::Ui::CreateTheOldWindow(
        world.OldWindows(),
        Client::Ui::OldWindowRequest{.kind = Client::Ui::QuestionCase,
                                     .x = x,
                                     .y = y,
                                     .data = "Seguro?",
                                     .aux = 0,
                                     .flags = Client::Ui::KeepPlaceFlag},
        Client::Ui::OldWindowTexts{.notice = "Aviso", .question = "Pregunta", .yes = "Si", .no = "No"},
        Client::Ui::OldWindowMeasure{
            .measure = letters, .dcFont = Client::Render::Text::FontKind::Normal, .screen = {640, 480}});
    EXPECT_TRUE(opened.HasValue()) << opened.Error();
    return opened.HasValue() ? opened.Value() : 0;
}

// The real friends window (0x491080 from the level, CL9 milestone 9): panel 1 open means it is there.
void OpenTheFriendsWindowIn(WorldState& world)
{
    const TypedLetters letters;
    const Client::Ui::OldWindowTexts texts{.notice = "Aviso", .question = "Pregunta", .yes = "Si", .no = "No"};
    const Client::Ui::OldWindowMeasure measure{
        .measure = letters, .dcFont = Client::Render::Text::FontKind::Normal, .screen = {640, 480}};
    const Client::Ui::OldWindowStepView view{.texts = &texts, .measure = &measure};
    const auto opened =
        Client::Ui::OpenTheFriendsWindow(world.OldWindows(), Client::Ui::FriendsWindowX, Client::Ui::FriendsWindowY,
                                         Client::Ui::OldWindowGlobalsOf(world), view);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
}

// 0x636e3c..0x636e5a: the window list and the old windows take the mouse before the chat log; over a box, the click
// is not the game's (0x636e5d) and the manager's focus stays.
TEST(GameUiTest, TheOldWindowsTakeTheMouseBeforeTheChatLog)
{
    SteppingUi tested;
    // The first step leaves the log in its corner (0x45a9d0(−10, 0x65)).
    ASSERT_TRUE(tested.Step(320, 240).HasValue());
    ASSERT_TRUE(tested.Step(2, 30).HasValue());
    ASSERT_EQ(tested.Ui().hovered, Client::Ui::ChatLogId);

    const std::int32_t box = OpenABox(tested.world, 0, 0);
    tested.Click();
    ASSERT_TRUE(tested.Step(2, 30).HasValue());
    EXPECT_EQ(tested.Ui().hovered, box);
    EXPECT_EQ(tested.Ui().mouseOnUi, 1);
    EXPECT_EQ(tested.world.OldWindows().focus, box);
}

// Outside the windows, the click takes their focus away and, with the chat closed, gives the keyboard to the game
// (0x636e87..0x636ed1).
TEST(GameUiTest, TheUnownedClickTakesTheFocusFromTheOldWindows)
{
    SteppingUi tested;
    const std::int32_t box = OpenABox(tested.world, 0, 0);
    tested.world.OldWindows().focus = box;
    tested.world.ChatInput().focus = Client::Ui::ChatFocus::Message;
    tested.Click();
    ASSERT_TRUE(tested.Step(320, 240).HasValue());
    EXPECT_EQ(tested.world.OldWindows().focus, 0);
    EXPECT_EQ(tested.world.ChatInput().focus, Client::Ui::ChatFocus::Game);
}

// Q-C446: 0x623e70 reads Esc with the friends window (panel 1) closed, and opens the menu; with it open, it reaches
// 0x490490 and closes the top box.
TEST(GameUiTest, EscapeReachesTheOldWindowsOnlyWithTheFriendsWindowOpen)
{
    for (const bool friendsOpen : {false, true})
    {
        SCOPED_TRACE(friendsOpen);
        // On the heap: the WorldState takes about 867 KB and, with milestone 10's friends window, the step does not fit
        // in Windows' 1 MB stack.
        const auto owned = std::make_unique<SteppingUi>();
        SteppingUi& tested = *owned;
        if (friendsOpen)
            OpenTheFriendsWindowIn(tested.world);
        const std::int32_t box = OpenABox(tested.world, 300, 0);
        Press(tested.input, Key::Escape);
        const auto dialogs = tested.Dialogs(639, 300);
        ASSERT_TRUE(dialogs.HasValue()) << dialogs.Error();
        // The friends one measures its state button's text in each step (0x4a3030).
        const TypedLetters letters;
        Client::Tests::MoveMouse(tested.input, 639, 300);
        const auto stepped = Client::Hud::StepTheGameUi(GameUiContext{.world = tested.world,
                                                                      .random = tested.random,
                                                                      .input = tested.input,
                                                                      .mouseX = 639,
                                                                      .mouseY = 300,
                                                                      .measure = &letters},
                                                        Client::Session::HudModuleStatesOf(tested.world));
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(tested.world.OldWindows().windows.contains(box), !friendsOpen);
        EXPECT_EQ(tested.world.Dialogs().current == Client::Ui::EscapeMenuDialog, !friendsOpen);
        EXPECT_EQ(tested.world.LastSoundId(), Client::Audio::SoundId{0x19});
    }
}

// 0x490538..0x490548: F5 is only read with the keyboard in the game window.
TEST(GameUiTest, F5IsReadOnlyWithTheKeyboardInTheGame)
{
    SteppingUi tested;
    Press(tested.input, Key::F5);
    tested.world.ChatInput().focus = Client::Ui::ChatFocus::Message;
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(tested.Ui().keyLatches[0x74], 0);
    tested.world.ChatInput().focus = Client::Ui::ChatFocus::Game;
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(tested.Ui().keyLatches[0x74], 1);
}

// Q-C573: in CL8's game there are no old windows, and the first F6 leaves 0x490490 without F6 forever; it does not
// hide a box opened later either.
TEST(GameUiTest, TheFirstF6LeavesF6Stuck)
{
    SteppingUi tested;
    const CrtRandom expected = Advanced(tested.random, BaseStepRandoms);
    Press(tested.input, Key::F6);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(tested.random.State(), expected.State());
    EXPECT_EQ(tested.world.OldWindows().hiddenByF6, 1);
    Release(tested.input, Key::F6);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());

    const std::int32_t box = OpenABox(tested.world, 300, 0);
    Press(tested.input, Key::F6);
    ASSERT_TRUE(tested.Step(320, 100).HasValue());
    EXPECT_EQ(tested.world.OldWindows().windows.at(box).base.state, Client::Ui::ShownWindow);
    EXPECT_EQ(tested.Ui().keyLatches[0x75], 1);
}

// 0x59ee4b..0x59ef10: the selected monster (+0x88 at 2) stays with the automatic attack; in map 6, not, and it also
// drops 0x6c8e38. The other cases, CharacterPickingTest.
TEST(GameUiTest, ThePreviousMonsterStaysOutsideTheMapSix)
{
    PickingFrame tested;
    tested.world.Actors()[5].kind = 2;
    tested.world.SelectedTargets()[2] = 5;
    tested.world.SelectedTargets()[4] = 5;
    ASSERT_TRUE(tested.Pick().HasValue());
    EXPECT_EQ(tested.world.SelectedTargets()[2], 5);
    EXPECT_EQ(tested.world.SelectedTargets()[4], 5);
    tested.world.CurrentMap() = Client::Maps::MapId{6};
    ASSERT_TRUE(tested.Pick().HasValue());
    EXPECT_EQ(tested.world.SelectedTargets()[2], -1);
    EXPECT_EQ(tested.world.SelectedTargets()[4], -1);
}
} // namespace
