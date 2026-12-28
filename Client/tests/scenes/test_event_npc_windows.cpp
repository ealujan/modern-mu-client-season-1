#include "Events/EventNpcWindows.h"

#include "Events/EventWindowView.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/ItemCode.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Render/SpriteBatch.h"
#include "Kernel/ActorState.h"
#include "Chat/GameChat.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameUiContext.h"
#include "Kernel/OwnInventory.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "FrontEnd/SelectionInventory.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "Render/SpriteVertex.h"
#include "support/RecordingTextDrawer.h"
#include "support/RegisteredPanel.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "Events/EventsState.h"
#include "Ui/GameUiState.h"

#include "support/GuiParity.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// CL9 milestone 11, phase 2: the event NPC windows (0x5f58f0 and its step 0x5e5920) against the ASM of c32bbd5f, with
// no GL trace (*static*). Text.bmd is made up, with the specifiers of the original's texts.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Models::OwnRecordCloseRandoms;
using Client::Render::SpriteBatch;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr std::uint32_t Seed = 0x2468ace1u;
constexpr Client::Core::PixelSize Screen640{640, 480};

std::map<std::size_t, std::string> NpcTexts()
{
    std::map<std::size_t, std::string> texts{
        {39, "el cuadrado"},
        {645, "cuadrado %d (%d-%d)"},
        {646, "cuadrado %d (desde %d)"},
        {677, "sin invitacion"},
        {686, "muy fuerte"},
        {687, "muy debil"},
        {832, "el castillo espera a los que traen la capa"},
        {846, "el castillo"},
        {847, "puente %d (%d-%d)"},
        {848, "puente %d (desde %d)"},
        {854, "sin capa"},
    };
    for (std::size_t line = 0; line < 6; ++line)
        texts[670 + line] = "historia " + std::to_string(line);
    return texts;
}

CrtRandom Advanced(CrtRandom random, std::uint32_t count)
{
    random.Discard(count);
    return random;
}

class EventNpcWindowTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sprites.Begin(Screen640);
    }

    Client::Session::RuntimeStates& States()
    {
        return world->States();
    }

    Client::Core::Expected<void, std::string> Draw(Client::Ui::Point mouse)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = world->Hero();
        GameHudContext context{.world = *world,
                               .random = random,
                               .ownRecordDepth = world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .crywolfSandOverlay = runtime.crywolf.sandOverlay,
                               .sound = sound,
                               .sprites = sprites,
                               .measure = text,
                               .texts = &texts,
                               .mouse = mouse};
        Client::Ui::PanelRegistry panels(*world, random);
        const Client::Events::EventWindowPorts ports{
            .show = [this](Client::Events::EventWindowLayer layer, const Client::Events::EventWindowViews& views)
            {
                shownLayer = layer;
                view = *views.npc;
                return true;
            }};
        world->States().events.windowPorts = &ports;
        auto drawn = Client::Events::DrawTheEventNpcWindow(context, world->States().events, panels);
        world->States().events.windowPorts = nullptr;
        return drawn;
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
        Client::Tests::RegisteredPanel<Client::Events::EventNpcPanels> eventNpcs(
            *world, world->States().events, world->GameUi().npcLayouts,
            [this](Client::Protocol::Outgoing packet) { sent.push_back(std::move(packet)); });
        Client::Ui::PanelRegistry panels(*world, random);
        return Client::Events::StepTheEventNpcWindow(context, world->States().events, panels);
    }

    void Open(std::uint8_t kind)
    {
        // Each synthetic world has already gone through the selection (0x5bbe10), like the real game.
        Client::FrontEnd::ClearSelectionInventory(*world, world->States().chaosMix, random);
        world->Panels().eventNpc = 1;
        world->Panels().eventNpcKind = kind;
        world->Panels().inventory = 1;
    }

    void PutItem(std::size_t cell, std::uint16_t type, std::uint32_t level)
    {
        Client::Kernel::ItemState& item = world->Inventory().cells[cell];
        item.id = type;
        item.scalar1Low = level << 3;
        item.occupied = 1;
    }

    std::unique_ptr<WorldState> world = std::make_unique<WorldState>();
    CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Input::InputState input;
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable(NpcTexts());
    std::vector<Client::Protocol::Outgoing> sent;
    // What the last draw showed.
    Client::Events::EventNpcView view;
    std::optional<Client::Events::EventWindowLayer> shownLayer;
};

// 0x5583a0: from column 7 to 0 and, in each, from row 7 to 0; with +0x3c at 0 or with another level it does not count.
TEST_F(EventNpcWindowTest, FindsTheInventoryItemFromTheLastColumn)
{
    const Client::Kernel::OwnInventory& inventory = world->Inventory();
    EXPECT_EQ(Client::Events::FindInventoryItem(inventory, Client::Tables::ItemCodes::DevilsInvitation, 0), -1);
    PutItem(9, 0x1c13, 0);  // row 1, column 1
    PutItem(17, 0x1c13, 0); // row 2, column 1
    PutItem(2, 0x1c13, 3);  // row 0, column 2
    EXPECT_EQ(Client::Events::FindInventoryItem(inventory, Client::Tables::ItemCodes::DevilsInvitation, 0), 17);
    EXPECT_EQ(Client::Events::FindInventoryItem(inventory, Client::Tables::ItemCodes::DevilsInvitation, -1), 2);
    EXPECT_EQ(Client::Events::FindInventoryItem(inventory, Client::Tables::ItemCodes::DevilsInvitation, 3), 2);
    world->Inventory().cells[2].occupied = 0;
    EXPECT_EQ(Client::Events::FindInventoryItem(inventory, Client::Tables::ItemCodes::DevilsInvitation, 3), -1);
    EXPECT_EQ(Client::Events::FindInventoryItem(inventory, Client::Tables::ItemCodes::InvisibilityCloak, -1), -1);
}

// Devil Square (0x1000): the six squares, the one under the mouse lit, with the table of the own record's class (opened
// and closed per row: 6 × 3848 rand()), the title and the six bottom texts. Writes the corner and the levels the step
// reads. In Lorencia and Devias. Its document draws the view (test_season1_events).
TEST_F(EventNpcWindowTest, TheDevilSquareWindowShowsItsSquares)
{
    struct Case
    {
        std::int32_t map;
        std::uint8_t characterClass;
        std::array<std::string_view, 6> rows;
    };
    const std::array<Case, 2> cases{{{0,
                                      0,
                                      {"cuadrado 1 (15-130)", "cuadrado 2 (131-180)", "cuadrado 3 (181-230)",
                                       "cuadrado 4 (231-400)", "cuadrado 5 (281-330)", "cuadrado 6 (331-400)"}},
                                     {2,
                                      3,
                                      {"cuadrado 1 (15-110)", "cuadrado 2 (111-160)", "cuadrado 3 (161-210)",
                                       "cuadrado 4 (211-400)", "cuadrado 5 (261-310)", "cuadrado 6 (311-400)"}}}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(probe.map);
        world = std::make_unique<WorldState>();
        sprites.Begin(Screen640);
        world->CurrentMap() = Client::Maps::MapId{probe.map};
        world->OwnCharacter().characterClass = probe.characterClass;
        Open(0);
        const CrtRandom expected = Advanced(random, 6u * OwnRecordCloseRandoms);
        const auto drawn = Draw({300, 232});
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

        EXPECT_EQ(shownLayer, Client::Events::EventWindowLayer::DevilSquare);
        ASSERT_EQ(view.rows.size(), 6u);
        for (std::size_t row = 0; row < 6; ++row)
        {
            SCOPED_TRACE(row);
            EXPECT_EQ(view.rows[row].text.text, probe.rows[row]);
            EXPECT_TRUE(view.rows[row].text.boxed);
            EXPECT_EQ(view.rows[row].kind, row == 1 ? "encima" : "normal");
        }
        EXPECT_EQ(view.title, "el cuadrado");
        ASSERT_EQ(view.story.size(), 6u);
        for (std::size_t line = 0; line < 6; ++line)
            EXPECT_EQ(view.story[line], "historia " + std::to_string(line));
        // The draw itself writes no 2D, and leaves the batch white and opaque.
        EXPECT_TRUE(sprites.Vertices().empty());
        EXPECT_TRUE(text.texts.empty());
        const Client::Tests::BatchHandOff left = Client::Tests::HandOffOf(sprites);
        EXPECT_EQ(left.color, (Client::Render::Color{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f}));
        EXPECT_EQ(left.blend, Client::Render::BlendMode::Opaque);
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(world->GameUi().npcWindowX, 0x104);
        EXPECT_EQ(States().events.devilSquareLevels[3][0], probe.characterClass == 3 ? 211 : 231);
        EXPECT_EQ(States().events.devilSquareLevels[3][1], 400);
    }
}

// With an item on the cursor (0x7879fbc), no button lights up.
TEST_F(EventNpcWindowTest, TheDevilSquareWindowWithAnItem)
{
    Open(0);
    world->Cursor().count = 1;
    ASSERT_TRUE(Draw({300, 232}).HasValue());
    ASSERT_EQ(view.rows.size(), 6u);
    for (const Client::Events::EventRowView& row : view.rows)
        EXPECT_EQ(row.kind, "normal");
}

// Blood Castle (0x4000): seven bridges, those not of the own record's level (100) closed and the one under the mouse
// lit; the table by the hero's class (+0x1d4), seven accesses to the own record, the title and 832 in lines of under 26
// bytes.
TEST_F(EventNpcWindowTest, TheBloodCastleWindowShowsItsBridges)
{
    for (const std::uint8_t characterClass : {std::uint8_t{0}, std::uint8_t{4}})
    {
        SCOPED_TRACE(static_cast<int>(characterClass));
        world = std::make_unique<WorldState>();
        sprites.Begin(Screen640);
        world->CurrentMap() = Client::Maps::MapId{2};
        world->Hero().characterClass = characterClass;
        world->OwnCharacter().level = 100;
        Open(1);
        const CrtRandom expected = Advanced(random, 7u * OwnRecordCloseRandoms);
        // The mouse on the second bridge (170 + 35 ≤ 210 < 235).
        const auto drawn = Draw({300, 210});
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

        EXPECT_EQ(shownLayer, Client::Events::EventWindowLayer::BloodCastle);
        ASSERT_EQ(view.rows.size(), 7u);
        // With class 0, 100 belongs to bridge 2 (81-130); with class 4, too (61-110).
        for (std::size_t row = 0; row < 7; ++row)
        {
            SCOPED_TRACE(row);
            EXPECT_EQ(view.rows[row].kind, row == 1 ? "encima" : "cerrada");
        }
        EXPECT_EQ(view.rows[0].text.text, characterClass == 0 ? "puente 1 (15-80)" : "puente 1 (10-60)");
        EXPECT_EQ(view.rows[6].text.text, characterClass == 0 ? "puente 7 (331-400)" : "puente 7 (311-400)");
        EXPECT_EQ(view.title, "el castillo");
        EXPECT_EQ(view.story, Client::Ui::SplitIntoLines(NpcTexts()[832], 7, 0x1a));
        EXPECT_EQ(random.State(), expected.State());
    }
}

// The Devil Square step: the click on a square (285 ≤ x < 425), with the own record open (3848 rand() when closing it),
// the level against the one the drawing left and the invitation of level 0 or of the square: C1 05 90 with the place +
// 0x18. Without a click, nothing.
TEST_F(EventNpcWindowTest, TheDevilSquareStepSendsTheEntry)
{
    Open(0);
    world->OwnCharacter().level = 150;
    States().events.devilSquareLevels[1] = {131, 180};
    PutItem(20, 0x1c13, 2);
    ASSERT_TRUE(Step(300, 232).HasValue());
    EXPECT_TRUE(sent.empty());

    world->Mouse().pendingClick = true;
    const CrtRandom expected = Advanced(random, OwnRecordCloseRandoms);
    const auto stepped = Step(300, 232);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_FALSE(world->Mouse().pendingClick);
    ASSERT_EQ(sent.size(), 1u);
    const Client::Protocol::Outgoing entry = Client::Protocol::Events::WriteDevilSquareEntry(1, 20 + 0x18);
    EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(), entry.packet.Bytes()));
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(world->GameUi().npcWindowX, 0x104);
}

// Outside the level, 0x65cae0(0x4000000, 0) closes the inventory and with it panel 0x1000, which sends C1 03 31
// (0x658a04), and warns with 686 (too high) or 687 (too low). Without an invitation, 677; with an item on the cursor,
// the click is spent with nothing else.
TEST_F(EventNpcWindowTest, TheDevilSquareStepWarns)
{
    for (const auto& [level, warning] : {std::pair<std::uint16_t, std::string_view>{std::uint16_t{200}, "muy fuerte"},
                                         std::pair<std::uint16_t, std::string_view>{std::uint16_t{100}, "muy debil"}})
    {
        SCOPED_TRACE(level);
        world = std::make_unique<WorldState>();
        sent.clear();
        Open(0);
        world->OwnCharacter().level = level;
        States().events.devilSquareLevels[1] = {131, 180};
        world->Mouse().pendingClick = true;
        const auto stepped = Step(300, 232);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        ASSERT_EQ(sent.size(), 1u);
        EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(),
                                             Client::Protocol::Session::WriteWindowClose().packet.Bytes()));
        EXPECT_EQ(world->Panels().eventNpc, 0);
        EXPECT_EQ(world->Panels().inventory, 0);
        EXPECT_EQ(world->Dialogs().current, Client::Ui::MessageBoxDialog);
        EXPECT_EQ(std::string_view(world->DialogBox().rows.data()), warning);
    }
    sent.clear();
    world = std::make_unique<WorldState>();
    Open(0);
    world->OwnCharacter().level = 150;
    States().events.devilSquareLevels[1] = {131, 180};
    world->Mouse().pendingClick = true;
    const auto stepped = Step(300, 232);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_TRUE(sent.empty());
    EXPECT_EQ(world->Dialogs().current, Client::Ui::MessageBoxDialog);
    EXPECT_EQ(std::string_view(world->DialogBox().rows.data()), "sin invitacion");

    world = std::make_unique<WorldState>();
    Open(0);
    world->Cursor().count = 1;
    world->Mouse().pendingClick = true;
    ASSERT_TRUE(Step(300, 232).HasValue());
    EXPECT_FALSE(world->Mouse().pendingClick);
    EXPECT_EQ(world->Dialogs().current, 0);
}

// The Blood Castle step: each bridge opens and closes the own record up to the chosen one; a bridge not of the level
// does not take the click. The bridge's cloak 0x1a12, and for 7 also the level 6 one: C1 05 9A with the place + 12.
// Without a cloak, 854.
TEST_F(EventNpcWindowTest, TheBloodCastleStepSendsTheEntry)
{
    Open(1);
    world->OwnCharacter().level = 100;
    PutItem(5, 0x1a12, 2);
    world->Mouse().pendingClick = true;
    // Bridge 1 (15-80) is not of the level: the seven accesses and the click goes on.
    CrtRandom expected = Advanced(random, 7u * OwnRecordCloseRandoms);
    ASSERT_TRUE(Step(300, 180).HasValue());
    EXPECT_TRUE(world->Mouse().pendingClick);
    EXPECT_TRUE(sent.empty());
    EXPECT_EQ(random.State(), expected.State());

    expected = Advanced(random, 2u * OwnRecordCloseRandoms);
    ASSERT_TRUE(Step(300, 210).HasValue());
    EXPECT_FALSE(world->Mouse().pendingClick);
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(),
                                         Client::Protocol::Events::WriteBloodCastleEntry(2, 5 + 12).packet.Bytes()));
    EXPECT_EQ(random.State(), expected.State());

    sent.clear();
    world->OwnCharacter().level = 350;
    PutItem(5, 0x1a12, 6);
    world->Mouse().pendingClick = true;
    ASSERT_TRUE(Step(300, 170 + 6 * 35 + 1).HasValue());
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(),
                                         Client::Protocol::Events::WriteBloodCastleEntry(7, 5 + 12).packet.Bytes()));

    sent.clear();
    world->Inventory().cells[5].occupied = 0;
    world->Mouse().pendingClick = true;
    ASSERT_TRUE(Step(300, 170 + 6 * 35 + 1).HasValue());
    EXPECT_TRUE(sent.empty());
    EXPECT_EQ(std::string_view(world->DialogBox().rows.data()), "sin capa");
}
} // namespace
