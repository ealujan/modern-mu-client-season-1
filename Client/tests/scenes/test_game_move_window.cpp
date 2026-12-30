#include "Hud/GameMoveWindow.h"
#include "Tables/TablesState.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Session/SessionContexts.h"
#include "Tables/MoveRequirements.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Network/WireText.h"
#include "Protocol/Chat/ChatSend.h"
#include "Protocol/Outgoing.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Chat/GameChat.h"
#include "Hud/GameHud.h"
#include "Hud/ModuleStates.h"
#include "Hud/MoveWindowView.h"
#include "Ui/GameUiContext.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"
#include "support/ChatTexts.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "Ui/ChatInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The /move window (CL8 milestone 6; 06 § HUD y ventanas, "La ventana /move"): the step 0x448580 and the drawing
// 0x448fa0 (the view its document shows). With a width of 640: a 190 window, the letter step 12, lines of 14 from y 40
// and the text one pixel lower. The destinations and the texts are made up; the text measures 6 columns per letter.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::SpriteBatch;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr Client::Core::PixelSize Screen1280{1280, 1024};
constexpr Client::Core::PixelSize Screen1600{1600, 1200};
constexpr Client::Core::PixelSize Screen1920{1920, 1080};
constexpr std::uint32_t Seed = 0x5eed1234u;
// 0x40b4d0: the own record, on closing, for each destination it looks at.
constexpr std::uint32_t OwnRecordRandoms = 3848;
constexpr PackedColor Allowed{0xffffffffu};

Client::Tables::MoveRequirement Destination(std::int32_t index, std::string name, std::int32_t level, std::uint32_t zen)
{
    return Client::Tables::MoveRequirement{.index = index,
                                           .name = name,
                                           .nameRecord = std::move(name),
                                           .searchName = {},
                                           .level = level,
                                           .zen = zen,
                                           .gate = 0};
}

std::map<std::size_t, std::string> MoveTexts()
{
    std::map<std::size_t, std::string> texts = Client::Tests::ChatTexts();
    texts[933] = "Viaje";
    texts[934] = "Lugar";
    texts[935] = "Nivel";
    texts[936] = "Zen";
    texts[1002] = "Salir";
    return texts;
}

CrtRandom Advanced(std::uint32_t count)
{
    CrtRandom random(Seed);
    random.Discard(count);
    return random;
}

class GameMoveWindowTest : public ::testing::Test
{
protected:
    GameMoveWindowTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        Client::Session::RuntimeStates& runtime = m_world->States();
        m_world->Panels().overlayMode = Client::Ui::MoveOverlayMode;
        // Three destinations: the first passes; the second asks for more level; the third, more zen.
        runtime.tables.moves = {Destination(1, "Campo", 10, 100), Destination(2, "Bosque", 50, 100),
                                Destination(3, "Lago", 10, 1000)};
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.level = 20;
        own.zen = 500;
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y, bool withChat = true)
    {
        const Client::Chat::GameChatContext chat{.world = *m_world,
                                                 .chat = m_world->States().chat,
                                                 .random = m_random,
                                                 .texts = &m_texts,
                                                 .send = [this](Client::Protocol::Outgoing packet)
                                                 { m_sent.push_back(std::move(packet)); }};
        return Client::Hud::StepTheMoveWindow(GameUiContext{.world = *m_world,
                                                            .random = m_random,
                                                            .input = m_input,
                                                            .mouseX = x,
                                                            .mouseY = y,
                                                            .screen = m_screen,
                                                            .chat = withChat ? &chat : nullptr,
                                                            .texts = &m_texts},
                                              m_world->States().tables);
    }

    // The overlays with a port that keeps the move window's view (what its document shows).
    Client::Core::Expected<void, std::string> Draw(std::int32_t x, std::int32_t y)
    {
        Client::Kernel::ActorState& hero = m_world->Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = m_world->Hud(),
                               .sound = m_sound,
                               .canvas = m_sprites.ActiveCanvas(),
                               .measure = m_text,
                               .texts = m_drawnTexts,
                               .mouse = {.x = x, .y = y}};
        Client::Hud::MovePorts ports;
        ports.show = [this](const Client::Hud::MoveWindowView& view) { m_view = view; };
        auto states = Client::Session::HudModuleStatesOf(context.world);
        states.move = &ports;
        m_view.reset();
        return Client::Hud::DrawTheOverlays(context, states);
    }

    // The rows under the mouse, one flag per destination.
    [[nodiscard]] std::vector<bool> Highlighted() const
    {
        std::vector<bool> highlighted;
        for (const Client::Hud::MoveRow& row : m_view->rows)
            highlighted.push_back(row.highlighted);
        return highlighted;
    }

    void UseScreen(Client::Core::PixelSize screen)
    {
        m_screen = screen;
        m_sprites.Begin(screen);
    }

    void HoldTheButton()
    {
        m_world->Mouse().leftHeld = true;
        m_world->Mouse().pendingClick = true;
    }

    [[nodiscard]] std::int32_t Mode() const
    {
        return m_world->Panels().overlayMode;
    }

    // What the chat sends with "/mover " and the name, with the hero's name.
    [[nodiscard]] bool Said(std::string_view text) const
    {
        const Client::Kernel::ActorState& hero = m_world->Hero();
        const Client::Protocol::Outgoing expected =
            Client::Protocol::Chat::WriteChat(hero.name, Client::Network::WireText(std::string(text)));
        return m_sent.size() == 1 && std::ranges::equal(m_sent[0].packet.Bytes(), expected.packet.Bytes());
    }

    std::unique_ptr<WorldState> m_world;
    Client::Core::PixelSize m_screen = Screen640;
    CrtRandom m_random{Seed};
    Client::Input::InputState m_input;
    std::vector<Client::Protocol::Outgoing> m_sent;
    std::optional<Client::Audio::SoundId> m_sound{};
    std::optional<Client::Hud::MoveWindowView> m_view;
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(MoveTexts());
    const Client::Tables::TextTable* m_drawnTexts = &m_texts;
};

// 0x448619..0x448633: the mouse over the window (0 < x ≤ 190, 0 < y ≤ 3 · 14 + 60) belongs to the UI. Without the
// button, each destination opens and closes the own record and nothing more.
TEST_F(GameMoveWindowTest, TheMouseOverTheWindowIsOfTheUi)
{
    Client::Ui::GameUiState& ui = m_world->GameUi();
    ASSERT_TRUE(Step(190, 102).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 1);
    ui.mouseOnUi = 0;
    ASSERT_TRUE(Step(191, 50).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 0);
    ASSERT_TRUE(Step(50, 103).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 0);
    EXPECT_EQ(m_random.State(), Advanced(3 * 3 * OwnRecordRandoms).State());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    EXPECT_TRUE(m_sent.empty());
}

// 0x4487d7..0x448f0e: with the button down on the first line (40 to 53), "/mover Campo" like the Enter chat, the window
// closed and the button and the edge off. It only opened the first one's record.
TEST_F(GameMoveWindowTest, AClickOnAnAllowedDestinationSaysIt)
{
    HoldTheButton();
    ASSERT_TRUE(Step(50, 40).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
    EXPECT_EQ(Mode(), 0);
    EXPECT_FALSE(m_world->Mouse().leftHeld);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_EQ(m_world->ChatInput().lastSaid, "/mover Campo");
    EXPECT_EQ(m_random.State(), Advanced(OwnRecordRandoms).State());
}

// The name the window shows is the data's text; what /mover sends is the record's bytes.
TEST_F(GameMoveWindowTest, TheDestinationIsSaidWithTheRecordsBytes)
{
    m_world->States().tables.moves[0].name = "Plaça";
    m_world->States().tables.moves[0].nameRecord = "Pra\xe7"
                                                   "a";
    HoldTheButton();
    ASSERT_TRUE(Step(50, 40).HasValue());
    EXPECT_TRUE(Said("/mover Pra\xe7"
                     "a"));
}

// The second line (54 to 67) asks for level 50 and the hero has 20: nothing. With class 3 or 4 it asks for 2/3 (33).
TEST_F(GameMoveWindowTest, TheLevelIsTwoThirdsForTheThirdAndFourthClasses)
{
    HoldTheButton();
    m_world->OwnCharacter().level = 33;
    ASSERT_TRUE(Step(50, 60).HasValue());
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    EXPECT_TRUE(m_world->Mouse().leftHeld);

    m_world->OwnCharacter().characterClass = 0x23;
    ASSERT_TRUE(Step(50, 60).HasValue());
    EXPECT_TRUE(Said("/mover Bosque"));
    EXPECT_EQ(Mode(), 0);
}

// The zen is compared unsigned and PK from 6 does not let the hero move; outside columns 3 to 187, neither.
TEST_F(GameMoveWindowTest, TheZenThePkAndTheEdgesKeepTheWindow)
{
    HoldTheButton();
    ASSERT_TRUE(Step(50, 70).HasValue());
    m_world->Hero().pk = 6;
    ASSERT_TRUE(Step(50, 40).HasValue());
    m_world->Hero().pk = 5;
    ASSERT_TRUE(Step(2, 40).HasValue());
    ASSERT_TRUE(Step(188, 40).HasValue());
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    ASSERT_TRUE(Step(187, 53).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
}

// 0x448f43..0x448f81: the bottom line (from 102 − 14 − 6 to 102 − 6) closes it with the button down.
TEST_F(GameMoveWindowTest, TheBottomRowClosesTheWindow)
{
    ASSERT_TRUE(Step(50, 90).HasValue());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    HoldTheButton();
    ASSERT_TRUE(Step(50, 96).HasValue());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    ASSERT_TRUE(Step(50, 82).HasValue());
    EXPECT_EQ(Mode(), 0);
    EXPECT_FALSE(m_world->Mouse().leftHeld);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_TRUE(m_sent.empty());
}

TEST_F(GameMoveWindowTest, WithoutTheChatAClickCuts)
{
    HoldTheButton();
    const auto stepped = Step(50, 40, false);
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x4487d7"), std::string::npos) << stepped.Error();
}

// 0x448fa0: a window 190 wide and 102 high with rows of 14, the first one's highlight under the mouse; the title
// centered at 95 and the columns at 45, 105 and 155; each destination at its row from 41 with its color kinds; the 1002
// on the close row from 88. The three own records, nothing drawn without the document and blending off at the end.
TEST_F(GameMoveWindowTest, TheWindowShowsItsDestinations)
{
    ASSERT_TRUE(Draw(50, 45).HasValue());
    ASSERT_TRUE(m_view.has_value());

    EXPECT_TRUE(m_view->open);
    EXPECT_EQ(m_view->width, 190);
    EXPECT_EQ(m_view->height, 102);
    EXPECT_EQ(m_view->rowHeight, 14);
    EXPECT_EQ(m_view->middle, 95);
    EXPECT_EQ(m_view->nameX, 45);
    EXPECT_EQ(m_view->levelX, 105);
    EXPECT_EQ(m_view->zenX, 155);
    EXPECT_EQ(m_view->firstRowY, 41);
    EXPECT_EQ(m_view->closeTop, 88);
    EXPECT_EQ(m_view->title, "Viaje");
    EXPECT_EQ(m_view->nameColumn, "Lugar");
    EXPECT_EQ(m_view->levelColumn, "Nivel");
    EXPECT_EQ(m_view->zenColumn, "Zen");
    EXPECT_EQ(m_view->close, "Salir");

    ASSERT_EQ(m_view->rows.size(), 3U);
    const auto row = [&](std::size_t at, std::string_view name, std::string_view level, std::string_view zen,
                         std::string_view nameKind, std::string_view levelKind, std::string_view zenKind)
    {
        const Client::Hud::MoveRow& shown = m_view->rows[at];
        EXPECT_EQ(shown.name, name);
        EXPECT_EQ(shown.level, level);
        EXPECT_EQ(shown.zen, zen);
        EXPECT_EQ(shown.nameKind, nameKind) << name;
        EXPECT_EQ(shown.levelKind, levelKind) << name;
        EXPECT_EQ(shown.zenKind, zenKind) << name;
    };
    row(0, "Campo", "10", "100", "permitido", "permitido", "permitido");
    row(1, "Bosque", "50", "100", "denegado", "falta", "denegado");
    row(2, "Lago", "10", "1000", "denegado", "denegado", "falta");
    EXPECT_EQ(Highlighted(), (std::vector<bool>{true, false, false}));

    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_TRUE(m_text.texts.empty());
    // The last text filled, the 1002: its color in the text colors and its measure (5 letters of 6 columns).
    EXPECT_EQ(m_world->Hud().textColors.text, Allowed);
    EXPECT_EQ(m_world->Hud().arrowsTextWidth, 30);
    EXPECT_EQ(m_random.State(), Advanced(3 * OwnRecordRandoms).State());
    EXPECT_EQ(m_world->Hud().dcFont, Client::Render::Text::FontKind::Normal);
}

// Without the highlight: a destination that does not pass, or someone who grabbed the mouse (0x5762eb4). The zen goes
// signed (_itoa).
TEST_F(GameMoveWindowTest, TheHighlightNeedsAnAllowedRowAndAFreeMouse)
{
    m_world->States().tables.moves[1].zen = 0x80000000u;
    ASSERT_TRUE(Draw(50, 60).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(Highlighted(), (std::vector<bool>{false, false, false}));
    EXPECT_EQ(m_view->rows[1].zen, "-2147483648");

    m_world->GameUi().capture = 1;
    m_sprites.Begin(Screen640);
    ASSERT_TRUE(Draw(50, 45).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(Highlighted(), (std::vector<bool>{false, false, false}));
}

// With no destinations, a window 60 high with the 1002 on the close row from 60 - 14; without Text.bmd, it stops.
TEST_F(GameMoveWindowTest, AnEmptyListShowsTheFrameAndTheClose)
{
    m_world->States().tables.moves.clear();
    ASSERT_TRUE(Draw(0, 0).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_TRUE(m_view->rows.empty());
    EXPECT_EQ(m_view->height, 60);
    EXPECT_EQ(m_view->closeTop, 46);
    EXPECT_EQ(m_view->close, "Salir");
    EXPECT_EQ(m_random.State(), Seed);

    m_drawnTexts = nullptr;
    const auto drawn = Draw(0, 0);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("933"), std::string::npos) << drawn.Error();
}
// Q-C1842: past the four widths the original leaves every column at 0, so nothing can be picked. On an anchored screen
// (ADR 0031) MuRet lays the window out as at 1024 on the left canvas: 150 wide, rows of 8 + 2 from y 36 (letter step
// 20 over the canvas's 1440 pixels), so a destination answers up to x 147.
TEST_F(GameMoveWindowTest, OnAWideScreenItIsLaidOutAs1024)
{
    UseScreen(Screen1920);
    HoldTheButton();
    ASSERT_TRUE(Step(148, 36).HasValue());
    EXPECT_TRUE(m_sent.empty());
    ASSERT_TRUE(Step(147, 36).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
}

// ADR 0032: 1,280 × 1,024 and 1,600 × 1,200 anchor like any size, so the window is laid out as at 1024 on the left
// canvas: 150 wide, so a destination answers up to x 147, with rows of the letter step over the canvas: 9 + 2 from y 37
// at 1,280 (step 18 of the canvas's 1,280 pixels) and 8 + 2 from y 36 at 1,600 (step 22 of 1,600).
TEST_F(GameMoveWindowTest, From1024UpItIsLaidOutAs1024)
{
    UseScreen(Screen1280);
    HoldTheButton();
    ASSERT_TRUE(Step(148, 37).HasValue());
    EXPECT_TRUE(m_sent.empty());
    ASSERT_TRUE(Step(147, 37).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));

    // The chat's brake (SayInTheChat) drops the same words said again while it runs, so the second size starts without
    // it.
    m_sent.clear();
    m_world->ChatInput().brake = 0;
    UseScreen(Screen1600);
    HoldTheButton();
    ASSERT_TRUE(Step(148, 36).HasValue());
    EXPECT_TRUE(m_sent.empty());
    ASSERT_TRUE(Step(147, 36).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
}

// The window is 150 units wide whatever the size (1024's design), and the caller's canvas does not change it: the
// document puts it on the left canvas (ADR 0031 decision 10).
TEST_F(GameMoveWindowTest, TheWindowIsLaidOutAs1024)
{
    UseScreen(Screen1280);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->width, 150);

    UseScreen(Screen1600);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->width, 150);

    UseScreen(Screen1920);
    {
        const Client::Render::CanvasScope center(m_sprites, Client::Render::Canvas::Center);
        ASSERT_TRUE(Draw(0, 0).HasValue());
    }
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->width, 150);
}
} // namespace
