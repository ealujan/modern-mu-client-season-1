#include "Hud/CommandsView.h"
#include "Hud/GameCommandsWindow.h"
#include "Kernel/MouseState.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Session/SessionContexts.h"
#include "Tables/TextTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Hud/GameUi.h"
#include "Hud/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The commands window, the D (CL8 milestone 6, 08 P-C92; 06 § HUD y ventanas, "La party y los comandos"): the step
// 0x40a450 and the drawing 0x40a650, at (0x1c2, 0) of 640 × 480. The buttons go at x 495 (0x1c2 + 95 − 50) and y 53 +
// 28 · command; 0 is neither drawn nor chosen. The texts are made up and measure 6 columns per letter. Each test runs
// in Lorencia and in Devias.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint32_t Seed = 0x5eedd00du;
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
constexpr std::int32_t ChaosCastle = 18;
constexpr std::int32_t Left = 0x1c2;
constexpr std::int32_t ButtonsLeft = Left + 45;
constexpr std::int32_t CloseX = Left + 25;
constexpr std::int32_t CloseY = 395;
constexpr std::int32_t RowTop(std::int32_t command)
{
    return 53 + 28 * command;
}

std::map<std::size_t, std::string> CommandTexts()
{
    std::map<std::size_t, std::string> texts{{938, "Comandos"},    {927, "Cerrar (D)"}, {255, "aviso cinco"},
                                             {1313, "aviso seis"}, {937, "aviso diez"}, {257, "aviso tres"},
                                             {507, "sin jefe"},    {1320, "sin grupo"}};
    constexpr std::array<std::size_t, 11> Names{943, 1124, 944, 945, 946, 1352, 1321, 1322, 947, 948, 949};
    for (std::size_t command = 0; command < Names.size(); ++command)
        texts[Names[command]] = "Orden " + std::to_string(command + 1);
    return texts;
}

class GameCommandsWindowTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    GameCommandsWindowTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Ui::CommandsWindowState& Window()
    {
        return m_world->Panels().delegated.commandsWindow;
    }

    GameUiContext UiContext(std::int32_t x, std::int32_t y)
    {
        // Each piece reads the mouse from the input on its canvas (ADR 0032).
        Client::Tests::MoveMouse(m_input, x, y);
        m_barMouse = {x, y};
        return GameUiContext{.world = *m_world, .random = m_random, .input = m_input, .mouseX = x, .mouseY = y};
    }

    // The world's states with the bar's documents as the table, at the last UiContext's mouse.
    Client::Hud::ModuleStates HudStates()
    {
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(*m_world);
        states.bar = m_bar.Ports();
        return states;
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y)
    {
        return Client::Hud::StepTheCommandsWindow(UiContext(x, y), Client::Session::HudModuleStatesOf(*m_world));
    }

    Client::Core::Expected<void, std::string> Draw(std::int32_t x, std::int32_t y)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = m_world->Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .crywolfSandOverlay = runtime.crywolf.sandOverlay,
                               .sound = m_sound,
                               .sprites = m_sprites,
                               .measure = m_text,
                               .texts = &m_texts,
                               .mouse = {.x = x, .y = y}};
        m_view.reset();
        return Client::Hud::DrawTheCommandsWindow(context, &m_ports);
    }

    // What a previous frame left: the background of 0x5f7440 without blending.
    Client::Core::Expected<void, std::string> Redraw(std::int32_t x, std::int32_t y)
    {
        m_text.texts.clear();
        m_sprites.Begin(Screen640);
        m_sprites.SetBlend(BlendMode::Opaque);
        return Draw(x, y);
    }

    void Click()
    {
        Client::Kernel::LatchTheLeftButton(m_world->Mouse(), true, true);
    }

    void Press(Client::Input::Key key)
    {
        m_input.Apply(Client::Input::InputEvent{.kind = Client::Input::InputEvent::Kind::KeyDown, .key = key});
    }

    // The window as the first drawing leaves it.
    void OpenAndPlace()
    {
        m_world->Panels().delegated.commands = 1;
        m_world->Hud().commandsX = Left;
        m_world->Hud().commandsY = 0;
    }

    // The window hands its view to the document's port, which here keeps it (the document's drawing is season1's,
    // tested in test_season1_party against the recorded quads).
    std::optional<Client::Hud::CommandsView> m_view;
    Client::Hud::CommandsPorts m_ports{.place = {},
                                       .show = [this](const Client::Hud::CommandsView& view) { m_view = view; }};
    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{Seed};
    Client::Input::InputState m_input;
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(CommandTexts());
    // The game's mouse on the Hud canvas at the last UiContext, where the bar's documents find it.
    Client::Ui::Point m_barMouse{};
    Client::Tests::OriginalBarPorts m_bar{m_barMouse};
};

// D opens the commands (+4 of [0x6e592c]); the next step looks at the mouse from the corner no drawing has set yet,
// (0, 0). In Chaos Castle CanOpen does not allow them.
TEST_P(GameCommandsWindowTest, TheDLetterOpensTheCommands)
{
    Press(Client::Input::Key::D);
    const auto stepped = Client::Hud::StepTheGameUi(UiContext(300, 300), Client::Session::HudModuleStatesOf(*m_world));
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(m_world->Panels().delegated.commands, 1);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 0);
    // Below the chat log, which with the mouse over it does not let the panels run (0x5ee174).
    const auto again = Client::Hud::StepTheGameUi(UiContext(100, 200), Client::Session::HudModuleStatesOf(*m_world));
    ASSERT_TRUE(again.HasValue()) << again.Error();
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_EQ(m_world->Panels().delegated.commands, 1);

    // The HUD's commands button closes it.
    Click();
    ASSERT_TRUE(Client::Hud::StepTheGameUi(UiContext(8, 0x1b4), HudStates()).HasValue());
    EXPECT_EQ(m_world->Panels().delegated.commands, 0);

    auto chaosCastle = std::make_unique<WorldState>();
    chaosCastle->CurrentMap() = Client::Maps::MapId{ChaosCastle};
    Client::Input::InputState input;
    input.Apply(
        Client::Input::InputEvent{.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::D});
    CrtRandom random(Seed);
    Client::Tests::MoveMouse(input, 300, 300);
    ASSERT_TRUE(
        Client::Hud::StepTheGameUi(
            GameUiContext{.world = *chaosCastle, .random = random, .input = input, .mouseX = 300, .mouseY = 300},
            Client::Session::HudModuleStatesOf(*chaosCastle))
            .HasValue());
    EXPECT_EQ(chaosCastle->Panels().delegated.commands, 0);
}

// 0x40a463..0x40a495: with +4 at 1, the mouse in [x, x + 0xbe) × [y, y + 0x1b1) belongs to the UI; 0x406050 sets the
// twelve states to 1 on every step. Without +4, nothing. It draws no rand().
TEST_P(GameCommandsWindowTest, TheStepTakesTheMouseAndResetsTheStates)
{
    Client::Ui::GameUiState& ui = m_world->GameUi();
    Window().states[3] = 0;
    ASSERT_TRUE(Step(Left, 0).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 0);
    EXPECT_EQ(Window().states[3], 0) << "cerrada no corre 0x406050";

    OpenAndPlace();
    for (const auto& [x, y, inside] :
         {std::tuple{Left, 0, true}, std::tuple{Left + 0xbd, 0x1b0, true}, std::tuple{Left - 1, 10, false},
          std::tuple{Left + 0xbe, 10, false}, std::tuple{Left + 10, 0x1b1, false}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ui.mouseOnUi = 0;
        Window().states[3] = 0;
        Window().states[11] = 0xfe;
        ASSERT_TRUE(Step(x, y).HasValue());
        EXPECT_EQ(ui.mouseOnUi, inside ? 1 : 0);
        for (const std::uint8_t state : Window().states)
            EXPECT_EQ(state, Client::Ui::CommandReady);
    }
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x406097..0x4061aa: with a command and a character chosen (0x6c8e30), 0x406050 reads the four cells (their 16
// rand()) and, with someone who is not a player, leaves the target (+8) at −1; without the right click it does no
// more. Without a command, it does not even read them. The command on a player is in SocialRequestsTest
// (CommandsWindowTest).
TEST_P(GameCommandsWindowTest, AChosenCommandOnAChosenCharacterReadsTheCells)
{
    OpenAndPlace();
    m_world->SelectedTargets()[2] = 5;
    ASSERT_TRUE(Step(0, 0).HasValue());
    EXPECT_EQ(m_random.State(), Seed);
    Window().chosen = 2;
    const auto stepped = Step(0, 0);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Window().target, -1);
    EXPECT_NE(m_random.State(), Seed);
}

// 0x40a49e..0x40a51d: the click strictly inside a button (108 × 20 from (495, 53 + 28 · c)) spends it, releases the
// button and chooses the command; 0 is not chosen.
TEST_P(GameCommandsWindowTest, AClickInsideAButtonChoosesItsCommand)
{
    OpenAndPlace();
    Client::Kernel::MouseState& mouse = m_world->Mouse();
    for (const auto& [x, y] : {std::pair{ButtonsLeft, RowTop(3) + 1}, std::pair{ButtonsLeft + 108, RowTop(3) + 1},
                               std::pair{ButtonsLeft + 1, RowTop(3)}, std::pair{ButtonsLeft + 1, RowTop(3) + 20},
                               std::pair{ButtonsLeft + 1, RowTop(0) + 1}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        Click();
        ASSERT_TRUE(Step(x, y).HasValue());
        EXPECT_EQ(Window().chosen, -1);
        EXPECT_TRUE(mouse.pendingClick);
    }
    ASSERT_TRUE(Step(ButtonsLeft + 107, RowTop(3) + 19).HasValue());
    EXPECT_EQ(Window().chosen, 3);
    EXPECT_FALSE(mouse.pendingClick);
    EXPECT_FALSE(mouse.leftHeld);

    // Without the click, the mouse over another one changes nothing; with the click, the last one.
    ASSERT_TRUE(Step(ButtonsLeft + 1, RowTop(11) + 1).HasValue());
    EXPECT_EQ(Window().chosen, 3);
    Click();
    ASSERT_TRUE(Step(ButtonsLeft + 1, RowTop(11) + 1).HasValue());
    EXPECT_EQ(Window().chosen, 11);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x40a51f..0x40a5a1: the close button closes it without Close: the two sounds, 0x77f3b10 at 0, 0x6c8dcc at 6 and the
// object as the entry leaves it. The button down stays.
TEST_P(GameCommandsWindowTest, TheCloseButtonResetsTheCommands)
{
    OpenAndPlace();
    Client::Kernel::MouseState& mouse = m_world->Mouse();
    mouse.updateTime = 5;
    Window().chosen = 4;
    Window().target = 9;
    for (const auto& [x, y] : {std::pair{CloseX - 1, CloseY}, std::pair{CloseX + 24, CloseY},
                               std::pair{CloseX, CloseY - 1}, std::pair{CloseX, CloseY + 24}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        Click();
        ASSERT_TRUE(Step(x, y).HasValue());
        EXPECT_EQ(m_world->Panels().delegated.commands, 1);
    }
    ASSERT_TRUE(Step(CloseX + 23, CloseY + 23).HasValue());
    EXPECT_EQ(m_world->Panels().delegated.commands, 0);
    EXPECT_EQ(Window().chosen, -1);
    EXPECT_EQ(Window().target, -1);
    EXPECT_FALSE(mouse.pendingClick);
    EXPECT_TRUE(mouse.leftHeld);
    EXPECT_EQ(mouse.updateTime, 0);
    EXPECT_EQ(mouse.updateTimeMax, 6);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_random.State(), Seed);
}

// Before the first drawing the corner is (0, 0): the buttons go at x 45 and the close one at (25, 395).
TEST_P(GameCommandsWindowTest, BeforeTheFirstDrawTheCornerIsZero)
{
    m_world->Panels().delegated.commands = 1;
    Click();
    ASSERT_TRUE(Step(50, RowTop(2) + 5).HasValue());
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_EQ(Window().chosen, 2);
    Click();
    ASSERT_TRUE(Step(30, 400).HasValue());
    EXPECT_EQ(m_world->Panels().delegated.commands, 0);
}

// 0x40a650: the corner (0x1c2, 0), the title and the eleven names and buttons handed to the document, and at the end
// the big font and blending off. It draws no rand(), and no quad of its own: the document's are in test_season1_party.
TEST_P(GameCommandsWindowTest, TheWindowDrawsItsButtonsAndNames)
{
    m_world->Panels().delegated.commands = 1;
    ASSERT_TRUE(Redraw(0, 0).HasValue());
    EXPECT_EQ(m_world->Hud().commandsX, Left);
    EXPECT_EQ(m_world->Hud().commandsY, 0);

    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->title, "Comandos");
    for (std::int32_t command = 1; command <= 11; ++command)
    {
        SCOPED_TRACE(command);
        const auto at = static_cast<std::size_t>(command);
        EXPECT_FALSE(m_view->buttons[at].chosen);
        EXPECT_EQ(m_view->names[at].text, "Orden " + std::to_string(command));
        EXPECT_EQ(m_view->names[at].kind, "normal");
        EXPECT_FALSE(m_view->names[at].pressed);
        EXPECT_FALSE(m_view->names[at].checked);
    }
    EXPECT_FALSE(m_view->closeHelp.shown);
    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_TRUE(m_text.texts.empty());

    EXPECT_EQ(m_world->Hud().dcFont, FontKind::BigBold);
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(m_random.State(), Seed);
}

// The chosen one: its button gray, its name `elegido` and its check box marked. With the mouse over another (strictly
// inside 108 x 20) its name is `encima`, and with the click, both are pressed (gray).
TEST_P(GameCommandsWindowTest, TheChosenAndTheHoveredStandOut)
{
    m_world->Panels().delegated.commands = 1;
    Window().chosen = 4;
    ASSERT_TRUE(Redraw(ButtonsLeft + 1, RowTop(7) + 1).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_TRUE(m_view->buttons[4].chosen);
    EXPECT_FALSE(m_view->buttons[3].chosen);
    EXPECT_EQ(m_view->names[4].kind, "elegido");
    EXPECT_TRUE(m_view->names[4].checked);
    EXPECT_FALSE(m_view->names[3].checked);
    EXPECT_EQ(m_view->names[7].kind, "encima");
    EXPECT_EQ(m_view->names[6].kind, "normal");
    EXPECT_FALSE(m_view->names[4].pressed);
    EXPECT_FALSE(m_view->names[7].pressed);

    // On the edge there is no highlight; with the button down, the highlight is gray.
    ASSERT_TRUE(Redraw(ButtonsLeft, RowTop(7) + 1).HasValue());
    EXPECT_EQ(m_view->names[7].kind, "normal");
    ASSERT_TRUE(Redraw(ButtonsLeft + 1, RowTop(7) + 20).HasValue());
    EXPECT_EQ(m_view->names[7].kind, "normal");
    Click();
    ASSERT_TRUE(Redraw(ButtonsLeft + 107, RowTop(7) + 19).HasValue());
    EXPECT_EQ(m_view->names[7].kind, "encima");
    EXPECT_TRUE(m_view->names[7].pressed);
    EXPECT_TRUE(m_view->names[4].pressed);
}

// 0x40abdb..0x40ac81: the chosen one's notice by its state, black and without background in bold (the document's).
// With the state at 1 there is no notice.
TEST_P(GameCommandsWindowTest, TheChosenStateGivesItsNotice)
{
    m_world->Panels().delegated.commands = 1;
    for (const auto& [chosen, state, notice] :
         {std::tuple{5, 0, "aviso cinco"}, std::tuple{6, 0, "aviso seis"}, std::tuple{10, 0, "aviso diez"},
          std::tuple{3, 0, "aviso tres"}, std::tuple{2, 0, ""}, std::tuple{2, 0xff, "sin jefe"},
          std::tuple{9, 0xfe, "sin grupo"}, std::tuple{9, 1, ""}, std::tuple{9, 7, ""}})
    {
        SCOPED_TRACE(testing::Message() << chosen << ", " << state);
        Window().states.fill(Client::Ui::CommandReady);
        Window().chosen = chosen;
        Window().states[static_cast<std::size_t>(chosen)] = static_cast<std::uint8_t>(state);
        ASSERT_TRUE(Redraw(0, 0).HasValue());
        ASSERT_TRUE(m_view.has_value());
        const std::string_view expected = notice;
        EXPECT_EQ(m_view->noticeShown, !expected.empty());
        if (expected.empty())
        {
            EXPECT_EQ(m_world->Hud().dcFont, FontKind::BigBold);
            continue;
        }
        EXPECT_EQ(m_view->notice, expected);
        EXPECT_EQ(m_world->Hud().dcFont, FontKind::Bold);
    }
}

// 0x40a7d4..0x40a875: with the mouse over the close button, the help (text 927 with "D" through sprintf) 13 higher.
// MuRet does not use the text as a format: with a '%' or with 100 bytes or more, it stops.
TEST_P(GameCommandsWindowTest, TheCloseHelpIsTheTextWithoutAFormat)
{
    m_world->Panels().delegated.commands = 1;
    ASSERT_TRUE(Redraw(CloseX + 23, CloseY + 23).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_TRUE(m_view->closeHelp.shown);
    EXPECT_EQ(m_view->closeHelp.text, "Cerrar (D)");
    ASSERT_TRUE(Redraw(CloseX + 24, CloseY).HasValue());
    EXPECT_FALSE(m_view->closeHelp.shown);

    std::map<std::size_t, std::string> texts = CommandTexts();
    texts[927] = std::string(99, 'x');
    m_texts = Client::Tests::MakeTextTable(texts);
    ASSERT_TRUE(Redraw(CloseX, CloseY).HasValue());
    for (const std::string& help : {std::string(100, 'x'), std::string("Cerrar (%s)")})
    {
        texts[927] = help;
        m_texts = Client::Tests::MakeTextTable(texts);
        const auto drawn = Redraw(CloseX, CloseY);
        ASSERT_FALSE(drawn.HasValue());
        EXPECT_NE(drawn.Error().find("0x40a875"), std::string::npos) << drawn.Error();
    }
}

// 0x40aa80..0x40abd8: a chosen player (0x6c8e30, +0x88 at 1, not the hero, of type 0x20a or with +0x3e3) carries the
// 0x65b banner of 128 × 32 at the mouse + 5 and its name twice: in the title box (x + 0x23, y + 0x2d) in 0xff67bfdf
// and centered at (mouse x + 0x45, mouse y + 0xc) in white, both over 0x141414 and with the big font. The second's
// glColor is white if the chosen command is for them (+8) and ready, and (1, 0.2, 0.2) if not. It draws no rand().
TEST_P(GameCommandsWindowTest, TheChosenPlayerGoesNextToTheMouse)
{
    constexpr std::size_t Chosen = 5;
    constexpr std::int32_t MouseX = 200;
    constexpr std::int32_t MouseY = 150;
    Client::Kernel::ActorState& player = m_world->Actors()[Chosen];
    player.kind = 1;
    player.type = 0x20a;
    constexpr std::string_view Name = "Brezal";
    for (std::size_t letter = 0; letter < Name.size(); ++letter)
        player.name[letter] = static_cast<std::byte>(Name[letter]);
    m_world->Panels().delegated.commands = 1;
    m_world->SelectedTargets()[2] = static_cast<std::int32_t>(Chosen);

    ASSERT_TRUE(Redraw(MouseX, MouseY).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_TRUE(m_view->card.shown);
    EXPECT_FLOAT_EQ(m_view->card.left, static_cast<float>(MouseX + 5));
    EXPECT_FLOAT_EQ(m_view->card.top, static_cast<float>(MouseY + 5));
    EXPECT_EQ(m_view->card.name, Name);
    EXPECT_EQ(m_view->chosenName, Name);
    EXPECT_EQ(m_view->card.kind, "no-listo");

    // Command 3 for them and ready: white. With the state at 0 (and its notice) or for another one, red.
    Window().chosen = 3;
    Window().target = static_cast<std::int32_t>(Chosen);
    ASSERT_TRUE(Redraw(MouseX, MouseY).HasValue());
    EXPECT_EQ(m_view->card.kind, "listo");
    Window().states[3] = 0;
    ASSERT_TRUE(Redraw(MouseX, MouseY).HasValue());
    EXPECT_EQ(m_view->card.kind, "no-listo");
    EXPECT_TRUE(m_view->noticeShown);
    Window().states[3] = 1;
    Window().target = 4;
    ASSERT_TRUE(Redraw(MouseX, MouseY).HasValue());
    EXPECT_EQ(m_view->card.kind, "no-listo");

    // Another type with +0x3e3 too; without +0x3e3, a monster or the hero, nothing.
    Window().chosen = -1;
    player.type = 0x10;
    player.byte3e3 = 1;
    ASSERT_TRUE(Redraw(MouseX, MouseY).HasValue());
    EXPECT_TRUE(m_view->card.shown);
    for (const auto& [type, kind, chosen] : {std::tuple{std::uint16_t{0x10}, std::uint8_t{1}, Chosen},
                                             std::tuple{std::uint16_t{0x20a}, std::uint8_t{2}, Chosen},
                                             std::tuple{std::uint16_t{0x20a}, std::uint8_t{1}, m_world->HeroIndex()}})
    {
        SCOPED_TRACE(testing::Message() << type << ", " << int{kind} << ", " << chosen);
        player.type = type;
        player.byte3e3 = 0;
        player.kind = kind;
        Client::Kernel::ActorState& actor = m_world->Actors()[chosen];
        actor.type = type;
        actor.kind = kind;
        m_world->SelectedTargets()[2] = static_cast<std::int32_t>(chosen);
        ASSERT_TRUE(Redraw(MouseX, MouseY).HasValue());
        EXPECT_FALSE(m_view->card.shown);
    }
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x40aa8d, 0x40ab87 and 0x40abe5: a chosen one outside the 400 or a command outside the twelve reads outside its
// table.
TEST_P(GameCommandsWindowTest, AStrayChosenOrCommandCuts)
{
    m_world->Panels().delegated.commands = 1;
    m_world->SelectedTargets()[2] = static_cast<std::int32_t>(m_world->Actors().size());
    const auto outside = Redraw(0, 0);
    ASSERT_FALSE(outside.HasValue());
    EXPECT_NE(outside.Error().find("0x40aa8d"), std::string::npos) << outside.Error();

    Client::Kernel::ActorState& player = m_world->Actors()[5];
    player.kind = 1;
    player.type = 0x20a;
    m_world->SelectedTargets()[2] = 5;
    Window().target = 5;
    Window().chosen = 12;
    const auto strayForHim = Redraw(0, 0);
    ASSERT_FALSE(strayForHim.HasValue());
    EXPECT_NE(strayForHim.Error().find("0x40ab87"), std::string::npos) << strayForHim.Error();

    m_world->SelectedTargets()[2] = -1;
    const auto stray = Redraw(0, 0);
    ASSERT_FALSE(stray.HasValue());
    EXPECT_NE(stray.Error().find("0x40abe5"), std::string::npos) << stray.Error();
}

// With +4 at 0, neither the drawing nor the corner.
TEST_P(GameCommandsWindowTest, ClosedItDrawsNothing)
{
    ASSERT_TRUE(Redraw(0, 0).HasValue());
    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_EQ(m_world->Hud().commandsX, 0);
}

INSTANTIATE_TEST_SUITE_P(TwoMaps, GameCommandsWindowTest, ::testing::Values(Lorencia, Devias));
} // namespace
