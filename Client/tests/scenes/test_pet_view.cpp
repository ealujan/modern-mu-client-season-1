#include "Chat/GameChat.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"
#include "Crt/CrtRandom.h"
#include "Crt/SprintfFormat.h"
#include "Hud/GameUi.h"
#include "Input/InputState.h"
#include "Items/InventoryMoves.h"
#include "Kernel/MouseState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Math/X87.h"
#include "Pets/GamePetWindow.h"
#include "Pets/PetDrawing.h"
#include "Pets/PetView.h"
#include "Pets/PetWindowState.h"
#include "Protocol/Outgoing.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/CharacterScenes.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RegisteredPanel.h"
#include "support/ScopedInterfaceScale.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The pet window's and the raven's label's view (character family Task 5): what their turn reads of the game as plain
// data, drawn by the ported PetDrawing as recorded before the split, and the window's step on the layout.
namespace
{
using Client::Crt::Sprintf;
using Client::Kernel::PetLayout;
using Client::Pets::PetContent;
using Client::Pets::PetLayer;
using Client::Pets::PetPorts;
using Client::Pets::PetView;
using Client::Tests::CharacterScene;
using Client::Tests::FamilyState;
using Client::Tests::FamilyWindow;
using Client::Tests::RecordedCase;
namespace Texts = Client::Tables::Texts;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "pet" / name;
}

FamilyState StateOf(std::string_view name)
{
    for (FamilyState& state : Client::Tests::PetStates())
    {
        if (state.name == name)
            return std::move(state);
    }
    ADD_FAILURE() << "no state " << name;
    return {};
}

// The window's turn of the frame, on the Right canvas, with the ports the scene's pet window holds.
Client::Core::Expected<void, std::string> DrawTheTurn(CharacterScene& scene)
{
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);
    const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
    return Client::Pets::DrawThePetWindow(context, panels, scene.world.States().petWindow);
}

struct Seen
{
    PetView window;
    PetView raven;
    std::vector<PetLayer> layers;
};

class PetViewTest : public Client::Tests::GoldenDataTest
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

    // The views the turn hands to its documents in `state`, with `setUp` applied over it.
    Seen SeenIn(std::string_view state, const Client::Tests::SceneSetUp& setUp = {}) const
    {
        CharacterScene scene(m_data);
        scene.sprites.Begin({1920, 1080});
        StateOf(state).setUp(scene);
        if (setUp)
            setUp(scene);
        Seen seen;
        scene.world.States().petWindow.ports =
            PetPorts{.show = [&seen](PetLayer layer, const PetView& view) -> std::optional<PetLayout>
                     {
                         seen.layers.push_back(layer);
                         (layer == PetLayer::Window ? seen.window : seen.raven) = view;
                         return std::nullopt;
                     }};
        const auto drawn = DrawTheTurn(scene);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    // Text.bmd's text `index` with `values`, as the window composes it.
    template <typename... Values> std::string Composed(std::size_t index, Values... values) const
    {
        const std::string format(Client::Ui::TextAt(&*m_data.text, index).value_or("?"));
        return Client::Core::DecodeWindows1252(Sprintf(format, values...));
    }

    std::string Text(std::size_t index) const
    {
        return Client::Core::DecodeWindows1252(std::string(Client::Ui::TextAt(&*m_data.text, index).value_or("?")));
    }

    Client::Tables::GameData m_data;
};

void ExpectTheLineTops(const PetView& view, const std::vector<std::int32_t>& tops)
{
    ASSERT_EQ(view.lines.size(), tops.size());
    for (std::size_t line = 0; line < tops.size(); ++line)
    {
        EXPECT_EQ(view.lines[line].top, tops[line]) << line;
        EXPECT_FALSE(view.lines[line].text.empty()) << line;
    }
}

TEST_F(PetViewTest, TheViewHoldsWhatTheWindowDraws)
{
    const Seen seen = SeenIn("caballo-sin-cetro");
    EXPECT_EQ(seen.layers, (std::vector<PetLayer>{PetLayer::Window, PetLayer::Raven}));
    const PetView& horse = seen.window;
    EXPECT_TRUE(horse.characterOpen);
    EXPECT_TRUE(horse.windowOpen);
    EXPECT_FALSE(horse.buttonHelp.shown);
    EXPECT_FALSE(horse.closeHelp.shown);
    EXPECT_EQ(horse.tab, 0);
    EXPECT_EQ(horse.title, Text(1217));
    EXPECT_EQ(horse.horseName, Text(Texts::DarkHorseText));
    EXPECT_EQ(horse.content, PetContent::Horse);
    EXPECT_EQ(horse.name, Text(Texts::DarkHorseText));
    EXPECT_EQ(horse.level, Composed(Texts::LevelValueText, 10u));
    ExpectTheLineTops(horse, {120, 150, 165, 180, 195});
    EXPECT_EQ(horse.lines[0].text, Composed(Texts::LifeAndMaximumText, 128u, 255u));
    EXPECT_EQ(horse.lines[1].text, Composed(Texts::ExperienceText, 1500u, 9000u));
    EXPECT_FALSE(horse.lines.back().lacking);
    EXPECT_EQ(horse.durabilityTop, 135.0f);
    EXPECT_EQ(horse.durabilityWidth, Client::Math::F32(128.0 * static_cast<double>(1.0f / 255.0f) * 143.0));
    EXPECT_FALSE(horse.commandsShown);
    EXPECT_EQ(horse.commandHelp, -1);
    EXPECT_FALSE(horse.ravenShown);

    const Seen scepter = SeenIn("caballo-con-cetro");
    ExpectTheLineTops(scepter.window, {120, 150, 165, 180, 195, 210});
    EXPECT_EQ(scepter.window.lines[2].text, Composed(Texts::PetAttackIncreaseText, 30u));

    EXPECT_TRUE(SeenIn("caballo-liderazgo-falta").window.lines.back().lacking);
    EXPECT_EQ(SeenIn("caballo-ausente").window.content, PetContent::NoHorse);
    EXPECT_EQ(SeenIn("caballo-ausente").window.missing,
              Composed(1233, Client::Core::EncodeWindows1252Xp(Text(Texts::DarkHorseText)).value_or("").c_str()));
    EXPECT_EQ(SeenIn("cuervo-sin-cuervo").window.content, PetContent::NoRaven);
    EXPECT_EQ(SeenIn("cuervo-sin-cuervo").window.missing, Text(1169));
}

TEST_F(PetViewTest, TheViewHoldsTheRavensCommandsAndLabel)
{
    const Seen seen = SeenIn("cuervo");
    const PetView& raven = seen.window;
    EXPECT_EQ(raven.content, PetContent::Raven);
    EXPECT_EQ(raven.name, Text(Texts::DarkRavenText));
    ExpectTheLineTops(raven, {120, 150, 165, 180, 195});
    EXPECT_TRUE(raven.commandsShown);
    EXPECT_EQ(raven.commandsTitle, Text(1218));
    for (std::size_t command = 0; command < raven.commands.size(); ++command)
        EXPECT_EQ(raven.commands[command], Text(Texts::BasicActionText + command)) << command;

    const PetView help = SeenIn("cuervo-ayuda-2").window;
    EXPECT_EQ(help.commandHelp, 2);
    EXPECT_EQ(help.commandHelpText, Text(Texts::FollowAroundTheCharacterText + 2));

    const PetView label = SeenIn("etiqueta-640").raven;
    EXPECT_FALSE(label.characterOpen);
    EXPECT_FALSE(label.windowOpen);
    EXPECT_TRUE(label.ravenShown);
    EXPECT_EQ(label.ravenName, Text(Texts::DarkRavenText));
    // 640 - 50 - 60 - 15, and the name ends 50 to its right; the icon at 640 - 20 - 60 - 65.
    EXPECT_EQ(label.ravenLeft, 515.0f);
    EXPECT_EQ(label.ravenNameEnd, 565);
    EXPECT_EQ(label.orderLeft, 495.0f);
    EXPECT_EQ(label.orderU, 6.0f / 256.0f);
    EXPECT_EQ(label.orderV, 3.0f / 256.0f);
    EXPECT_EQ(label.gaugeFill, 20);
    EXPECT_FALSE(label.orderHelp.shown);

    const PetView ordered = SeenIn("etiqueta-orden-3").raven;
    EXPECT_EQ(ordered.orderU, (3.0f * 32.0f + 6.0f) / 256.0f);
    EXPECT_TRUE(ordered.orderHelp.shown);
    EXPECT_EQ(ordered.orderHelp.text, Text(Texts::BasicActionText + 3));

    const PetView button = SeenIn("boton-cerrado-ayuda").window;
    EXPECT_FALSE(button.windowOpen);
    EXPECT_TRUE(button.buttonHelp.shown);
    EXPECT_EQ(button.buttonHelp.text, Text(1217));
    EXPECT_TRUE(SeenIn("caballo-cierre-ayuda").window.closeHelp.shown);
}

// The view alone draws the window: every state at both sizes gives the quads, the hand-off and what is left behind
// that were recorded before the split.
TEST_F(PetViewTest, TheSplitDrawsTheSamePet)
{
    ASSERT_FALSE(Client::Tests::RecordingGuiData()) << "test_character_family_scenes records";
    std::vector<RecordedCase> drawn;
    std::vector<std::string> after;
    for (const FamilyState& state : Client::Tests::PetStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
        {
            const Client::Tests::FamilyDraw throughThePort =
                [](CharacterScene& scene) -> Client::Core::Expected<void, std::string>
            {
                scene.world.States().petWindow.ports =
                    PetPorts{.show = [&scene](PetLayer layer, const PetView& view) -> std::optional<PetLayout>
                             {
                                 if (layer == PetLayer::Window)
                                     Client::Pets::DrawThePetWindowFrom(view, scene.sprites, scene.text);
                                 else
                                     Client::Pets::DrawTheRavenLabelFrom(view, scene.sprites, scene.text);
                                 return std::nullopt;
                             }};
                return DrawTheTurn(scene);
            };
            Client::Tests::FamilyDrawn result = Client::Tests::DrawnFamilyState(m_data, state, screen, throughThePort);
            ASSERT_TRUE(result.drawn) << state.name << ": " << result.error;
            drawn.push_back(std::move(result.quads));
            after.push_back(std::move(result.after));
        }
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    std::erase_if(handOffs, [](const RecordedCase& recorded)
                  { return recorded.name.starts_with("in ") || recorded.name.starts_with("out "); });
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), after))
        ADD_FAILURE() << differ;
}

TEST_F(PetViewTest, TextsComeComposedInUtf8)
{
    const PetView view = SeenIn("caballo-sin-cetro",
                                [](CharacterScene& scene)
                                {
                                    scene.ownTexts = Client::Tests::TextsWith(
                                        scene.data, {{Client::Tables::Texts::DarkHorseText, "Caballo \xf1\xe9"}});
                                })
                             .window;

    EXPECT_EQ(view.horseName, "Caballo \xc3\xb1\xc3\xa9");
    EXPECT_EQ(view.name, "Caballo \xc3\xb1\xc3\xa9");
}

// The window's layer is drawn on the Right canvas and the label's on the RightTop one, whose row 0 is the screen's.
TEST_F(PetViewTest, TheLabelStaysOnTheScreensTopAt75Percent)
{
    const FamilyState state = StateOf("etiqueta-75");
    const Client::Tests::ScopedInterfaceScale scale(state.interfacePercent);
    CharacterScene scene(m_data);
    scene.sprites.Begin({1920, 1080});
    state.setUp(scene);
    std::vector<Client::Render::CanvasTransform> canvases;
    scene.world.States().petWindow.ports = PetPorts{.show = [&](PetLayer, const PetView&) -> std::optional<PetLayout>
                                                    {
                                                        canvases.push_back(scene.sprites.ActiveCanvas());
                                                        return std::nullopt;
                                                    }};

    ASSERT_TRUE(DrawTheTurn(scene).HasValue());

    ASSERT_EQ(canvases.size(), 2u);
    EXPECT_EQ(canvases[0].canvas, Client::Render::Canvas::Right);
    EXPECT_EQ(canvases[1].canvas, Client::Render::Canvas::RightTop);
    EXPECT_GT(canvases[0].offsetY, 0);
    EXPECT_EQ(canvases[1].offsetY, 0);
}

// The layout the window's zones give is the one the next turn and the step read; without zones it stays, and the
// label gives none.
TEST_F(PetViewTest, TheDocumentsLayoutIsKept)
{
    CharacterScene scene(m_data);
    scene.sprites.Begin({640, 480});
    StateOf("cuervo").setUp(scene);
    PetLayout moved;
    moved.close.left = 30;
    bool answers = true;
    scene.world.States().petWindow.ports =
        PetPorts{.show = [&](PetLayer layer, const PetView&) -> std::optional<PetLayout>
                 { return answers && layer == PetLayer::Window ? std::optional(moved) : std::nullopt; }};

    ASSERT_TRUE(DrawTheTurn(scene).HasValue());
    EXPECT_EQ(scene.world.States().petWindow.layout, moved);
    answers = false;
    ASSERT_TRUE(DrawTheTurn(scene).HasValue());
    EXPECT_EQ(scene.world.States().petWindow.layout, moved);
}

// What 0x723911 and the tab hold after one UI step with a left click.
struct AfterTheClick
{
    std::uint8_t window = 0;
    std::uint8_t tab = 0;
};

// One UI step with a left click at `at`, with the pet window beside the character (0x723911 at `pet`) and its layout as
// `move` leaves it. The moved boxes go up to row 100: clear of the chat log, which holds the mouse near the bar.
AfterTheClick ClickTheLayout(const Client::Tables::GameData& data, Client::Ui::Point at, std::uint8_t pet,
                             const std::function<void(PetLayout&)>& move)
{
    Client::Kernel::WorldState world;
    Client::Crt::CrtRandom random{CharacterScene::Seed};
    Client::Tests::ThePetWindow(world);
    world.Panels().delegated.pet = pet;
    move(world.States().petWindow.layout);
    const Client::Chat::GameChatContext chat{.world = world,
                                             .chat = world.States().chat,
                                             .random = random,
                                             .send = [](const Client::Protocol::Outgoing&) {}};
    const Client::Items::InventoryServices inventory{.items = &data.items->table};
    const Client::Tests::RegisteredPanel<Client::Hud::HudPanels> panels(
        world, Client::Session::HudModuleStatesOf(world), random, &data.items->table, nullptr);
    Client::Input::InputState input;
    Client::Tests::MoveMouse(input, at.x, at.y);
    Client::Kernel::LatchTheLeftButton(world.Mouse(), true, true);
    const auto stepped = Client::Hud::StepTheGameUi(Client::Ui::GameUiContext{.world = world,
                                                                              .random = random,
                                                                              .input = input,
                                                                              .mouseX = at.x,
                                                                              .mouseY = at.y,
                                                                              .chat = &chat,
                                                                              .inventory = &inventory},
                                                    Client::Session::HudModuleStatesOf(world));
    EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
    return {.window = world.Panels().delegated.pet, .tab = world.States().petWindow.tab};
}

TEST_F(PetViewTest, AMovedCloseMovesItsClick)
{
    // The original closes from x + 20 = 280; the moved box starts at 290.
    const auto move = [](PetLayout& layout)
    {
        layout.close.left += 10;
        layout.close.top = 100;
    };
    EXPECT_EQ(ClickTheLayout(m_data, {280, 110}, 2, move).window, 2);
    EXPECT_NE(ClickTheLayout(m_data, {290, 110}, 2, move).window, 2);
}

TEST_F(PetViewTest, AMovedTabAndButtonMoveTheirClicks)
{
    // The raven's tab 115 units right and at row 100, from the window's corner at 260: 390 to 438.
    const auto tab = [](PetLayout& layout) { layout.tabs[1] = {.left = 130, .top = 100, .width = 49, .height = 16}; };
    EXPECT_EQ(ClickTheLayout(m_data, {390, 105}, 2, tab).tab, 1);
    EXPECT_EQ(ClickTheLayout(m_data, {330, 70}, 2, tab).tab, 0);
    // The button, a screen place, at (300, 100): it closes the open window there, and no longer at its old place.
    const auto button = [](PetLayout& layout)
    {
        layout.button.left = 300;
        layout.button.top = 100;
    };
    EXPECT_NE(ClickTheLayout(m_data, {310, 110}, 2, button).window, 2);
    EXPECT_EQ(ClickTheLayout(m_data, {545, 405}, 2, button).window, 2);
}

// The fill's own mouse tests read the layout: the button's help, the close button's (width and height, as its click)
// and the command's.
TEST_F(PetViewTest, MovedBoxesMoveTheirHelps)
{
    const auto helpsAt = [this](Client::Ui::Point at)
    {
        return SeenIn("cuervo",
                      [at](CharacterScene& scene)
                      {
                          PetLayout& layout = scene.world.States().petWindow.layout;
                          layout.button.left = 300;
                          layout.button.top = 200;
                          layout.close.left = 30;
                          layout.close.top = 100;
                          layout.close.height = 10;
                          layout.commands[2].left = 100;
                          layout.commands[2].top = 150;
                          scene.mouse = at;
                      })
            .window;
    };
    EXPECT_TRUE(helpsAt({310, 210}).buttonHelp.shown);
    EXPECT_FALSE(helpsAt({545, 405}).buttonHelp.shown);
    // The close art is 5 right of its box: from 295, rows 100 to 109.
    EXPECT_TRUE(helpsAt({297, 105}).closeHelp.shown);
    EXPECT_FALSE(helpsAt({297, 115}).closeHelp.shown);
    EXPECT_EQ(helpsAt({365, 155}).commandHelp, 2);
    EXPECT_EQ(helpsAt({290, 325}).commandHelp, -1);
}

// The column's tops are from the window's corner: a lower corner does not move them.
TEST_F(PetViewTest, TheColumnsTopsAreFromTheWindowsCorner)
{
    const PetView lowered = SeenIn("caballo-sin-cetro",
                                   [](CharacterScene& scene) { scene.world.States().petWindow.layout.window.top = 30; })
                                .window;

    ExpectTheLineTops(lowered, {120, 150, 165, 180, 195});
    EXPECT_EQ(lowered.durabilityTop, 135.0f);
}
} // namespace
