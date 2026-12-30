#include "Core/TextCodec.h"
#include "Network/Xor32Packet.h"
#include "Events/EventChipWindow.h"
#include "Events/EventWindowFill.h"
#include "Events/EventWindowView.h"
#include "Tables/TablesState.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Events/EventsState.h"
#include "Chat/GameChat.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Monsters/NpcNames.h"
#include "Kernel/OwnInventory.h"
#include "Session/RuntimeStates.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WorldState.h"
#include "FrontEnd/SelectionInventory.h"
#include "Ui/ChatInput.h"
#include "Ui/GameDialogs.h"
#include "Ui/OldControls.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "support/RecordingTextDrawer.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "Ui/GameUiState.h"
#include "Kernel/TradeState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// CL9 milestone 11, phase 4: the window of 0x78abb00 (0x5f6550, its step 0x5e6520 and the serial number entry) against
// the ASM of c32bbd5f, with no GL trace (*static*). Text.bmd is made up; so is the name of NPC 236.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::Color;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr std::uint32_t Seed = 0x13579bdfu;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::string_view InventedNpc = "arquero inventado";

std::map<std::size_t, std::string> ChipTexts()
{
    std::map<std::size_t, std::string> texts{
        {243, "registrar rena"},   {245, "renas"},     {246, "registradas"}, {706, "muto b"},
        {818, "registrar piedra"}, {819, "piedras"},   {820, "entregadas"},  {893, "serie a"},
        {894, "serie b"},          {895, "confirmar"}, {896, "sin lugar"},   {903, "pedir numero"},
        {916, "serie c"},          {917, "serie d"},   {1002, "cerrar"},
    };
    for (std::size_t line = 0; line < 4; ++line)
    {
        texts[700 + line] = "rena " + std::to_string(line);
        texts[882 + line] = "piedra " + std::to_string(line);
    }
    texts[891] = "historia 0";
    texts[892] = "historia 1";
    texts[897] = "historia 2";
    texts[898] = "historia 3";
    texts[900] = "muto a";
    texts[901] = "muto c";
    texts[902] = "muto d";
    return texts;
}

// How many rand() there are from `from` to `to` (up to 100000).
std::uint32_t DrawsBetween(CrtRandom from, std::uint32_t to)
{
    for (std::uint32_t draws = 0; draws < 100000; ++draws)
    {
        if (from.State() == to)
            return draws;
        from.Discard(1);
    }
    ADD_FAILURE() << "más de 100.000 rand()";
    return 0;
}

std::vector<std::byte> Decoded(const Client::Protocol::Outgoing& packet)
{
    const auto plain = Client::Network::Xor32Decode(packet.packet);
    const auto bytes = plain.Bytes();
    return {bytes.begin(), bytes.end()};
}

std::vector<std::byte> Bytes(std::initializer_list<int> values)
{
    std::vector<std::byte> bytes;
    for (const int value : values)
        bytes.push_back(static_cast<std::byte>(value));
    return bytes;
}

class EventChipWindowTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Reset(0);
    }

    // A new world in `map`, with the inventory empty (0x5bc740) and open.
    void Reset(std::int32_t map)
    {
        world = std::make_unique<WorldState>();
        // The game arrives after 0x5bbe10: the chaos box has types 0xffff, not the BSS zero.
        Client::FrontEnd::ClearSelectionInventory(*world, world->States().chaosMix, random);
        world->Inventory().ClearForInventoryReply();
        world->CurrentMap() = Client::Maps::MapId{map};
        world->Panels().inventory = 1;
        sprites.Begin(Screen640);
        text.texts.clear();
        sent.clear();
    }

    Client::Session::RuntimeStates& States()
    {
        return world->States();
    }

    // The window's view as its turn of stage 18 fills it.
    Client::Events::EventChipView Fill(Client::Ui::Point mouse, bool withNames = true)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = world->Hero();
        GameHudContext context{.world = *world,
                               .random = random,
                               .ownRecordDepth = world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .sound = sound,
                               .canvas = sprites.ActiveCanvas(),
                               .measure = text,
                               .texts = &texts,
                               .worldClock = worldClock,
                               .mouse = mouse};
        context.tables = &runtime.tables;
        // 0x7681eb8 (CL9 milestone 2): NPC 236 in record 7 of the table, with a made-up name.
        Client::Monsters::NpcName& record = runtime.tables.npcNames[7];
        record = {};
        if (withNames)
        {
            record.type = 236;
            std::ranges::copy(InventedNpc, record.name.begin());
        }
        Client::Events::EventChipView view;
        const auto filled = Client::Events::FillTheChips(context, runtime.events, view);
        EXPECT_TRUE(filled.HasValue()) << filled.Error();
        return view;
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y)
    {
        const Client::Chat::GameChatContext chat{.world = *world,
                                                 .chat = world->States().chat,
                                                 .random = random,
                                                 .send = [this](Client::Protocol::Outgoing packet)
                                                 { sent.push_back(std::move(packet)); }};
        const GameUiContext context{.world = *world,
                                    .random = random,
                                    .input = input,
                                    .mouseX = x,
                                    .mouseY = y,
                                    .chat = &chat,
                                    .texts = &texts};
        Client::Ui::PanelRegistry panels(*world, random);
        return Client::Events::StepTheEventChipWindow(context, world->States().events, panels);
    }

    // The rand() state after 0x65cae0(0x4000000, 0) with the current panels.
    std::uint32_t AfterClosingTheInventory()
    {
        auto other = std::make_unique<WorldState>();
        other->Panels() = world->Panels();
        other->Cursor().count = world->Cursor().count;
        other->NpcGrids().chaosBox = world->NpcGrids().chaosBox;
        CrtRandom expected = random;
        Client::Ui::PanelRegistry panels(*other, expected);
        EXPECT_TRUE(panels.Close(Client::Ui::InventoryPanel).HasValue());
        return expected.State();
    }

    void PutItem(std::size_t cell, std::uint16_t type, std::uint32_t level)
    {
        Client::Kernel::ItemState& item = world->Inventory().cells[cell];
        item.id = type;
        item.scalar1Low = level << 3;
        item.occupied = 1;
    }

    std::unique_ptr<WorldState> world;
    CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    float worldClock = 0.0f;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Input::InputState input;
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable(ChipTexts());
    std::vector<Client::Protocol::Outgoing> sent;
};

// ----- The step (0x5e6520).

// With 4: releasing the click (0x7d366ec) over the button at 0x1e5..0x25d × 0xdc..0xf4 sends C1 04 98 01 and clears
// the release; the mouse in [0x1c2, 0x280) × [0, 0x1b1) belongs to the UI. Without a release, nothing. No rand(). In
// Lorencia and Devias.
TEST_F(EventChipWindowTest, TheMutoButtonAsksForTheNumber)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Reset(map);
        world->Panels().field78abb00 = Client::Events::MutoNumberWindow;
        const std::uint32_t before = random.State();
        ASSERT_TRUE(Step(0x1e5, 0xdc).HasValue());
        EXPECT_TRUE(sent.empty());
        EXPECT_EQ(world->GameUi().mouseOnUi, 1);

        world->Mouse().releasedClick = true;
        const auto stepped = Step(0x25c, 0xf3);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        ASSERT_EQ(sent.size(), 1u);
        EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(), Bytes({0xC1, 0x04, 0x98, 0x10})));
        EXPECT_TRUE(Client::Tests::SameBytes(Decoded(sent[0]), Bytes({0xC1, 0x04, 0x98, 0x01})));
        EXPECT_FALSE(world->Mouse().releasedClick);
        EXPECT_EQ(random.State(), before);

        // Outside the button (0xf4), the release is cleared anyway at the end (0x5e74cc).
        sent.clear();
        world->Mouse().releasedClick = true;
        world->GameUi().mouseOnUi = 0;
        ASSERT_TRUE(Step(0x1e5, 0xf4).HasValue());
        EXPECT_TRUE(sent.empty());
        EXPECT_FALSE(world->Mouse().releasedClick);
        // 0x1b1 no longer belongs to the UI.
        world->GameUi().mouseOnUi = 0;
        ASSERT_TRUE(Step(0x1e5, 0x1b1).HasValue());
        EXPECT_EQ(world->GameUi().mouseOnUi, 0);
    }
}

// With 1, 2 or another that is neither 3 nor 4: the release over 0x1e5..0x25d × 0xe7..0xfd is cleared and, if 0x5583a0
// finds 0x1c15 of level 1 (with 2) or 0 (with the others), C1 05 95 goes out with 0x78abb00 − 1 and the raw place.
// Without the item, nothing. No rand(). In Lorencia and Devias.
TEST_F(EventChipWindowTest, TheChipButtonRegistersTheRenaOrTheStone)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Reset(map);
        PutItem(31, 0x1c15, 0);
        PutItem(5, 0x1c15, 1);
        const std::uint32_t before = random.State();

        world->Panels().field78abb00 = Client::Events::RenaChipWindow;
        world->Mouse().releasedClick = true;
        ASSERT_TRUE(Step(0x1e5, 0xe7).HasValue());
        ASSERT_EQ(sent.size(), 1u);
        EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(), Bytes({0xC1, 0x05, 0x95, 0x1C, 0xBF})));
        EXPECT_TRUE(Client::Tests::SameBytes(Decoded(sent[0]), Bytes({0xC1, 0x05, 0x95, 0x00, 0x1F})));
        EXPECT_FALSE(world->Mouse().releasedClick);

        world->Panels().field78abb00 = Client::Events::StoneChipWindow;
        world->Mouse().releasedClick = true;
        ASSERT_TRUE(Step(0x25c, 0xfc).HasValue());
        ASSERT_EQ(sent.size(), 2u);
        EXPECT_TRUE(Client::Tests::SameBytes(sent[1].packet.Bytes(), Bytes({0xC1, 0x05, 0x95, 0x1D, 0xA4})));
        EXPECT_TRUE(Client::Tests::SameBytes(Decoded(sent[1]), Bytes({0xC1, 0x05, 0x95, 0x01, 0x05})));

        // With 5 it looks for the level 0 Rena and sends type 4.
        world->Panels().field78abb00 = 5;
        world->Mouse().releasedClick = true;
        ASSERT_TRUE(Step(0x1e5, 0xe7).HasValue());
        ASSERT_EQ(sent.size(), 3u);
        EXPECT_TRUE(Client::Tests::SameBytes(Decoded(sent[2]), Bytes({0xC1, 0x05, 0x95, 0x04, 0x1F})));
        EXPECT_EQ(random.State(), before);

        // Without the Rena, the release is spent without sending.
        world->Inventory().cells[31].occupied = 0;
        world->Panels().field78abb00 = Client::Events::RenaChipWindow;
        world->Mouse().releasedClick = true;
        ASSERT_TRUE(Step(0x1e5, 0xe7).HasValue());
        EXPECT_EQ(sent.size(), 3u);
        EXPECT_FALSE(world->Mouse().releasedClick);
    }
}

// With 3, the confirm button at (ftol(0x1c2 + 35), ftol(corner + 290)), 120 × 22: with some free slot
// (0x558740(−1, −1)) C1 12 9D with the 12 bytes of the EDIT of [0x5763504] in three pieces of 4 and a 0; a shorter
// text leaves zeros where the original leaves the stack (P-C247). Then the left button released (0x7d36874).
TEST_F(EventChipWindowTest, TheSerialButtonSendsTheNumber)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Reset(map);
        world->Panels().field78abb00 = Client::Events::SerialNumberWindow;
        world->ChatInput().dialogEdit.text.SetText("AB12CD34EF56");
        world->Mouse().releasedClick = true;
        world->Mouse().leftHeld = true;
        const std::uint32_t before = random.State();
        const auto stepped = Step(485, 290);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        ASSERT_EQ(sent.size(), 1u);
        EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(),
                                             Bytes({0xC1, 0x12, 0x9D, 0x55, 0xAB, 0x28, 0x85, 0xF6, 0x96, 0x7A, 0xB7,
                                                    0x35, 0x7C, 0x64, 0x1B, 0x73, 0xCF, 0x04})));
        EXPECT_FALSE(world->Mouse().leftHeld);
        EXPECT_FALSE(world->Mouse().releasedClick);
        EXPECT_EQ(random.State(), before);

        world->ChatInput().dialogEdit.text.SetText("Q7X");
        world->Mouse().releasedClick = true;
        ASSERT_TRUE(Step(485 + 119, 290 + 21).HasValue());
        ASSERT_EQ(sent.size(), 2u);
        EXPECT_TRUE(Client::Tests::SameBytes(
            Decoded(sent[1]), Bytes({0xC1, 0x12, 0x9D, 'Q', '7', 'X', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})));

        // Outside the button (y + 22), nothing, and the left button stays.
        world->Mouse().releasedClick = true;
        world->Mouse().leftHeld = true;
        ASSERT_TRUE(Step(485, 290 + 22).HasValue());
        EXPECT_EQ(sent.size(), 2u);
        EXPECT_TRUE(world->Mouse().leftHeld);
    }
}

// Without free slots, 0x5e6d22 opens notice 896 and sends nothing; the left button is released anyway. More than 12
// bytes in the EDIT (which only a SetText the game does not do would put) would overwrite the step's stack: it stops.
TEST_F(EventChipWindowTest, TheSerialButtonWarnsWithAFullInventory)
{
    for (Client::Kernel::ItemState& item : world->Inventory().cells)
    {
        item.id = 0x0001;
        item.occupied = 1;
    }
    world->Panels().field78abb00 = Client::Events::SerialNumberWindow;
    world->ChatInput().dialogEdit.text.SetText("AB12");
    world->Mouse().releasedClick = true;
    world->Mouse().leftHeld = true;
    ASSERT_TRUE(Step(500, 300).HasValue());
    EXPECT_TRUE(sent.empty());
    EXPECT_EQ(world->Dialogs().current, Client::Ui::MessageBoxDialog);
    EXPECT_EQ(Client::Ui::DialogRow(world->DialogBox(), 0), "sin lugar");
    EXPECT_FALSE(world->Mouse().leftHeld);

    Reset(0);
    world->Panels().field78abb00 = Client::Events::SerialNumberWindow;
    world->ChatInput().dialogEdit.text.SetText("ABCDEFGHIJKLM");
    world->Mouse().releasedClick = true;
    const auto cut = Step(500, 300);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5e6d68"), std::string::npos) << cut.Error();
}

// 0x5e7255..0x5e74c6: the click (0x7d366d4) on the close button (0x19, 0x18b from the corner, 24 × 24) clears the
// click, sets 0x77f3b10 to 0 and 0x6c8dcc to 6, sends C1 03 97 in the clear, 0x78abb00 at 0, closes the inventory
// (with the rand() of 0x65cae0), empties the chat buffers, closes it, zeroes the zen mode, the typed zen, 0x78abacc and
// 0x77f3b6b and gives the focus to the game window; 0x553570 (with 0x6c7b8c at 1) also empties the text of the EDIT of
// [0x5763504]. In Lorencia and Devias, with each type.
TEST_F(EventChipWindowTest, TheCloseButtonLeavesTheWindow)
{
    for (const std::int32_t map : {0, 2})
    {
        for (const std::int32_t window : {1, 2, 3, 4})
        {
            SCOPED_TRACE(map * 10 + window);
            Reset(map);
            world->Panels().field78abb00 = window;
            world->Panels().field78abb04 = 9;
            world->Hud().inventoryX = 0x1c2;
            world->Hud().inventoryY = 0;
            world->SerialEntry() = window == Client::Events::SerialNumberWindow;
            Client::Ui::ChatInputState& chat = world->ChatInput();
            chat.focus = Client::Ui::ChatFocus::Dialog;
            chat.dialogEdit.text.SetText("AB12");
            chat.messageBuffer[0] = 'm';
            chat.messageLength = 1;
            world->GameUi().chatOpen = true;
            world->ChatInput().moneyField = 1;
            world->ChatInput().typedMoney = 500;
            world->Trade().field78abacc = 2;
            world->Mouse().pendingClick = true;
            world->Mouse().updateTime = 3;
            const std::uint32_t closed = AfterClosingTheInventory();

            const auto stepped = Step(0x1c2 + 0x19 + 23, 0x18b + 23);
            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            ASSERT_EQ(sent.size(), 1u);
            EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(),
                                                 Client::Protocol::Events::WriteEventWindowLeave().packet.Bytes()));
            EXPECT_EQ(random.State(), closed);
            EXPECT_EQ(world->Panels().field78abb00, 0);
            EXPECT_EQ(world->Panels().field78abb04, 0);
            EXPECT_EQ(world->Panels().inventory, 0);
            EXPECT_FALSE(world->Mouse().pendingClick);
            EXPECT_EQ(world->Mouse().updateTime, 0);
            EXPECT_EQ(world->Mouse().updateTimeMax, 6);
            EXPECT_FALSE(world->GameUi().chatOpen);
            EXPECT_FALSE(world->SerialEntry());
            EXPECT_EQ(world->ChatInput().moneyField, 0);
            EXPECT_EQ(world->ChatInput().typedMoney, 0);
            EXPECT_EQ(world->Trade().field78abacc, 0);
            EXPECT_EQ(chat.focus, Client::Ui::ChatFocus::Game);
            EXPECT_EQ(chat.messageBuffer[0], '\0');
            EXPECT_EQ(chat.messageLength, 0);
            EXPECT_EQ(chat.dialogEdit.text.Value(), "");
        }
    }
}

// The close draws the rand() of the protected reads of 0x65cae0 (the trade and the NPC shop, 0x7d531f8 and
// 0x7d53710): two with the inventory open.
TEST_F(EventChipWindowTest, TheCloseButtonDrawsTheInventoryCloseRandoms)
{
    world->Panels().field78abb00 = Client::Events::RenaChipWindow;
    world->Mouse().pendingClick = true;
    const CrtRandom before = random;
    ASSERT_TRUE(Step(0x19, 0x18b).HasValue());
    EXPECT_EQ(DrawsBetween(before, random.State()), 2u);
}

// ----- The serial number entry (0x4dd8ce..0x4dd920 and 0x56b6a9..0x56b72a).

// 0x4dd8ce..0x4dd920: the serial number zeroed, 0x553570(0) (the chosen field and the message buffer, not the
// whisper's), the chat closed, the zen mode, the typed zen and 0x78abacc at 0, the field length at 0xc, a single field
// for Tab and 0x77f3b6b at 1. 0x56b6a9..0x56b72a: the chosen field at 0, the message buffer empty (not the whisper's),
// the EDIT empty, the chat closed, the zen mode, the typed zen and 0x78abacc at 0 and 0x77f3b6b at 0, without touching
// the focus.
TEST_F(EventChipWindowTest, TheSerialEntryOpensAndCloses)
{
    Client::Ui::ChatInputState& chat = world->ChatInput();
    States().events.serial[0] = std::byte{0x41};
    world->GameUi().chatOpen = true;
    chat.messageBuffer[0] = 'm';
    chat.messageLength = 1;
    chat.whisperBuffer[0] = 'w';
    chat.fieldCount = 2;
    Client::Kernel::TradeState& trade = world->Trade();
    chat.moneyField = 1;
    chat.typedMoney = 500;
    trade.field78abacc = 2;
    Client::Events::OpenTheSerialEntry(*world, States().events);
    EXPECT_EQ(States().events.serial[0], std::byte{0});
    EXPECT_FALSE(world->GameUi().chatOpen);
    EXPECT_EQ(chat.messageBuffer[0], '\0');
    EXPECT_EQ(chat.whisperBuffer[0], 'w');
    EXPECT_EQ(chat.fieldCount, 1);
    EXPECT_EQ(chat.moneyField, 0);
    EXPECT_EQ(chat.typedMoney, 0);
    EXPECT_EQ(trade.field78abacc, 0);
    EXPECT_EQ(chat.dialogFieldLimit, 0xc);
    EXPECT_TRUE(world->SerialEntry());

    chat.dialogEdit.text.SetText("AB12");
    chat.numberField.text.SetText("1234");
    chat.focus = Client::Ui::ChatFocus::Dialog;
    chat.field = 1;
    chat.messageBuffer[0] = 'm';
    chat.whisperBuffer[0] = 'w';
    world->GameUi().chatOpen = true;
    chat.moneyField = 1;
    chat.typedMoney = 500;
    trade.field78abacc = 2;
    Client::Events::CloseTheSerialEntry(*world);
    EXPECT_EQ(chat.field, Client::Ui::MessageField);
    EXPECT_EQ(chat.messageBuffer[0], '\0');
    EXPECT_EQ(chat.whisperBuffer[0], 'w');
    EXPECT_EQ(chat.dialogEdit.text.Value(), "");
    EXPECT_EQ(chat.numberField.text.Value(), "");
    EXPECT_EQ(chat.focus, Client::Ui::ChatFocus::Dialog);
    EXPECT_FALSE(world->GameUi().chatOpen);
    EXPECT_EQ(chat.moneyField, 0);
    EXPECT_EQ(chat.typedMoney, 0);
    EXPECT_EQ(trade.field78abacc, 0);
    EXPECT_FALSE(world->SerialEntry());
}

// Subclass 0x467b10 with +0x4c at 2: digits and letters, lowercase to uppercase; nothing else.
TEST(EventChipEditTest, TheEditFilterTakesDigitsAndLetters)
{
    using Client::Ui::FilteredByTheEdit;
    EXPECT_EQ(FilteredByTheEdit(2, 'a'), std::optional<char>('A'));
    EXPECT_EQ(FilteredByTheEdit(2, 'Z'), std::optional<char>('Z'));
    EXPECT_EQ(FilteredByTheEdit(2, '7'), std::optional<char>('7'));
    EXPECT_EQ(FilteredByTheEdit(2, '-'), std::nullopt);
    EXPECT_EQ(FilteredByTheEdit(2, static_cast<char>(0xb0)), std::nullopt);
    EXPECT_EQ(FilteredByTheEdit(1, 'a'), std::nullopt);
    EXPECT_EQ(FilteredByTheEdit(1, '3'), std::optional<char>('3'));
    EXPECT_EQ(FilteredByTheEdit(0, '-'), std::optional<char>('-'));
    EXPECT_EQ(FilteredByTheEdit(0, static_cast<char>(0x1b)), std::nullopt);
    EXPECT_EQ(FilteredByTheEdit(2, static_cast<char>(0x1a)), std::nullopt);

    Client::Ui::OldEdit edit;
    edit.filter = Client::Ui::UppercaseLettersAndDigitsEdit;
    edit.text.SetLimit(12);
    Client::Ui::TypeInTheEdit(edit, "ab-12 cd34ef56gh");
    EXPECT_EQ(edit.text.Value(), "AB12CD34EF56");
}

// ----- The view (0x5f6550): what the window's document shows. Where each thing stands, in which font and colour and
// over which art is the document's, compared with the recorded drawing in test_season1_events.

// 0x5f65df: the title is NPC 236 of the NpcName(%s).txt table (0x54ebb0). Without a record of that type, 0x54ebb0
// gives NULL and 0x554180 does not draw the title, like the quests' (0x41be9e): the window goes on the same, without
// stopping. In Lorencia and Devias.
TEST_F(EventChipWindowTest, WithoutTheNpcInTheTableThereIsNoTitle)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Reset(map);
        world->Panels().field78abb00 = Client::Events::RenaChipWindow;
        const Client::Events::EventChipView view = Fill({0, 0}, false);
        EXPECT_EQ(view.title, "");
        EXPECT_EQ(view.buttonText, "registrar rena");
    }
}

// With 1: the corner at (0x1c2, 0), the title, text 243 on a button that is free (there are Renas), the four texts
// 700..703, label 245 with "x2" of the two level 0 Renas and 246 with "x7" of 0x78abb04. No rand(). In Lorencia and
// Devias.
TEST_F(EventChipWindowTest, TheRenaWindowShowsItsCounts)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Reset(map);
        PutItem(3, 0x1c15, 0);
        PutItem(4, 0x1c15, 0);
        PutItem(5, 0x1c15, 1);
        world->Panels().field78abb00 = Client::Events::RenaChipWindow;
        world->Panels().field78abb04 = 7;
        const std::uint32_t before = random.State();
        const Client::Events::EventChipView view = Fill({0, 0});
        EXPECT_EQ(random.State(), before);
        EXPECT_EQ(world->Hud().inventoryX, 0x1c2);
        EXPECT_EQ(world->Hud().inventoryY, 0);
        EXPECT_EQ(view.x, 0x1c2);
        EXPECT_EQ(view.y, 0);
        EXPECT_EQ(view.type, "rena");
        EXPECT_EQ(view.title, InventedNpc);
        EXPECT_EQ(view.button, "normal");
        EXPECT_EQ(view.buttonText, "registrar rena");
        EXPECT_EQ(view.texts,
                  (std::vector<std::string>{"rena 0", "rena 1", "rena 2", "rena 3", "renas", "registradas"}));
        EXPECT_EQ(view.counts, (std::array<std::string, 2>{"x2", "x7"}));
        EXPECT_FALSE(view.field.has_value());
    }
}

// With 2 and no level 1 stones: the button says so, with text 818, and "x0".
TEST_F(EventChipWindowTest, TheStoneWindowWithoutStonesSaysSo)
{
    PutItem(3, 0x1c15, 0);
    world->Panels().field78abb00 = Client::Events::StoneChipWindow;
    const Client::Events::EventChipView view = Fill({0, 0});
    EXPECT_EQ(view.type, "piedra");
    EXPECT_EQ(view.button, "sin-fichas");
    EXPECT_EQ(view.buttonText, "registrar piedra");
    ASSERT_EQ(view.texts.size(), 6u);
    EXPECT_EQ(view.texts[0], "piedra 0");
    EXPECT_EQ(view.texts[4], "piedras");
    EXPECT_EQ(view.counts[0], "x0");
}

// With the button pressed (0x7d366d4) under the mouse and the release (0x7d366ec), the window's turn clears the click
// and the left button.
TEST_F(EventChipWindowTest, ThePressedButtonTakesTheClick)
{
    world->Panels().field78abb00 = Client::Events::MutoNumberWindow;
    world->Mouse().pendingClick = true;
    world->Mouse().releasedClick = true;
    world->Mouse().leftHeld = true;
    EXPECT_EQ(Fill({0x1e5, 0xdc}).button, "apretado");
    EXPECT_FALSE(world->Mouse().pendingClick);
    EXPECT_FALSE(world->Mouse().leftHeld);
}

// With 3: texts 893, 916, 917 and 894 above the entry, the EDIT of [0x5763504] reconfigured (filter 2, background 0,
// limit 12, 150 x 14 at (495, 265)) with the focus, button 895, texts 891, 892, 897 and 898 and the 9D result. No
// counts.
TEST_F(EventChipWindowTest, TheSerialWindowShowsTheEntry)
{
    world->Panels().field78abb00 = Client::Events::SerialNumberWindow;
    const std::string_view result = "R3SULT0";
    for (std::size_t at = 0; at < result.size(); ++at)
        States().events.serial[at] = static_cast<std::byte>(result[at]);
    const std::uint32_t before = random.State();
    const Client::Events::EventChipView view = Fill({0, 0});
    EXPECT_EQ(random.State(), before);
    const Client::Ui::OldEdit& edit = world->ChatInput().dialogEdit;
    EXPECT_EQ(world->ChatInput().focus, Client::Ui::ChatFocus::Dialog);
    EXPECT_EQ(world->GameUi().focusedList, Client::Ui::DialogFieldId);
    EXPECT_EQ(edit.filter, Client::Ui::UppercaseLettersAndDigitsEdit);
    EXPECT_EQ(edit.backgroundColor, PackedColor{});
    EXPECT_EQ(edit.base.x, 495);
    EXPECT_EQ(edit.base.y, 265);
    EXPECT_EQ(edit.base.width, 150);
    EXPECT_EQ(edit.base.height, 14);

    EXPECT_EQ(view.type, "serie");
    EXPECT_EQ(view.title, InventedNpc);
    EXPECT_EQ(view.serialTexts, (std::array<std::string, 4>{"serie a", "serie c", "serie d", "serie b"}));
    EXPECT_TRUE(view.field.has_value());
    EXPECT_EQ(view.confirm, "normal");
    EXPECT_EQ(view.confirmText, "confirmar");
    EXPECT_EQ(view.texts, (std::vector<std::string>{"historia 0", "historia 1", "historia 2", "historia 3"}));
    EXPECT_EQ(view.result, "R3SULT0");
    EXPECT_EQ(view.counts, (std::array<std::string, 2>{}));
}

TEST_F(EventChipWindowTest, TheSerialsResultIsReadInTheServersEncoding)
{
    world->Panels().field78abb00 = Client::Events::SerialNumberWindow;
    world->Encodings().server = Client::Core::TextEncoding::Windows1251;
    States().events.serial[0] = std::byte{0xc6};
    EXPECT_EQ(Fill({0, 0}).result, "Ж");
}

// With 4: button 903, texts 900, 706, 901 and 902 and the two counts without labels.
TEST_F(EventChipWindowTest, TheMutoWindowShowsItsButton)
{
    world->Panels().field78abb00 = Client::Events::MutoNumberWindow;
    world->Panels().field78abb04 = 3;
    const Client::Events::EventChipView view = Fill({0, 0});
    EXPECT_EQ(view.type, "muto");
    EXPECT_EQ(view.title, InventedNpc);
    EXPECT_EQ(view.buttonText, "pedir numero");
    EXPECT_EQ(view.texts, (std::vector<std::string>{"muto a", "muto b", "muto c", "muto d"}));
    EXPECT_EQ(view.counts, (std::array<std::string, 2>{"x0", "x3"}));
}
} // namespace
