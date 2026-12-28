#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Data/Textures/Texture.h"
#include "Gui/CommandsWindows.h"
#include "Hud/CommandsView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PartyDocuments.h"
#include "support/PartyPieces.h"
#include "support/PartyScenes.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's commands: a button for each of the eleven, in the game's order, in four groups, and the foot with
// the player under the mouse. The game takes the clicks where the document has the buttons.
namespace Client::GameGui
{
namespace
{
using Tests::PartyPiece;
using Tests::PartyScene;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<std::string_view, 1> CommandsFiles{"comandos"};
constexpr float WindowLeft = 450.0f;
constexpr Box TheWindow{0.0f, 0.0f, 190.0f, 433.0f};
constexpr Box Foot{0.0f, 382.0f, 190.0f, 433.0f};
// The notices of the commands window (0x40abdb).
constexpr std::array<std::size_t, 6> NoticeTexts{255, 257, 507, 937, 1313, 1320};

class ExampleCommandsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // `state` drawn by the HUD into the document, and the view it ended with. The mouse is where the state has it, or
    // at `mouse`.
    [[nodiscard]] Hud::CommandsView Draw(Tests::PartyDocuments& windows, const Tests::PartyState& state,
                                         const Ui::Point* mouse = nullptr) const
    {
        PartyScene scene(m_data);
        scene.sprites.Begin(windows.screen);
        state.setUp(scene);
        if (mouse != nullptr)
            scene.mouse = *mouse;
        Hud::CommandsView seen;
        Tests::PartyPortsSet ports = windows.Ports({});
        const auto show = ports.commands.show;
        ports.commands.show = [&seen, show](const Hud::CommandsView& view)
        {
            seen = view;
            show(view);
        };
        windows.documents.list.ClearCommands();
        Tests::DrawThePiece(scene, state, &ports);
        m_layout = scene.world.Hud().commandsLayout;
        return seen;
    }

    [[nodiscard]] static Tests::PartyState StateOf(std::string_view name)
    {
        const auto state = std::ranges::find(Tests::PartyStates, name, &Tests::PartyState::name);
        EXPECT_NE(state, Tests::PartyStates.end()) << name;
        return state == Tests::PartyStates.end() ? Tests::PartyState{} : *state;
    }

    // `view` drawn by the document, with its places.
    [[nodiscard]] DrawnWindow Draw(Tests::PartyDocuments& windows, const Hud::CommandsView& view) const
    {
        const Render::CanvasTransform right = Tests::CanvasFor(windows.screen, Render::Canvas::Right);
        const auto place = windows.commands->Place(view, right);
        EXPECT_TRUE(place.has_value());
        m_layout = place.value_or(Hud::CommandsPlace{}).layout;
        windows.commands->Show(view, right);
        windows.documents.list.ClearCommands();
        windows.commands->Draw(right, windows.documents.list);
        return Read(windows);
    }

    [[nodiscard]] DrawnWindow Read(Tests::PartyDocuments& windows) const
    {
        return ReadTheList(windows.documents, Tests::CanvasFor(windows.screen, Render::Canvas::Right),
                           {WindowLeft, 0.0f}, m_exampleArt);
    }

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
    // The layout of the last Draw.
    mutable Kernel::CommandsLayout m_layout;
};

// How many texts the document has for `view`: the title, the eleven names, the close button's help, and either the
// skin's hint or the player under the mouse with their card, and what follows: the notice or, when the command is for
// them, how to send it.
std::size_t TextCount(const Hud::CommandsView& view)
{
    std::size_t count = 1 + (Kernel::CommandButtonCount - 1) + (view.closeHelp.shown ? 1 : 0);
    if (view.card.shown)
        count += 2;
    if (view.noticeShown || !view.card.shown || view.card.kind == "listo")
        ++count;
    return count;
}

TEST_F(ExampleCommandsTest, EveryStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Tests::PartyScreens)
    {
        Tests::PartyDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (const Tests::PartyState& state : Tests::PartyStates)
        {
            if (state.piece != PartyPiece::Commands)
                continue;
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));

            const Hud::CommandsView view = Draw(windows, state);
            const DrawnWindow drawn = Read(windows);

            EXPECT_EQ(drawn.texts.size(), TextCount(view));
            EXPECT_NE(ArtOn(drawn, BoxOf(m_layout.close)), nullptr);
        }
        ExpectTheExamplesOwnFiles(*windows.documents.host, CommandsFiles);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

// The cross and the eleven buttons, apart, in the window and in the game's order, each with its name on it.
TEST_F(ExampleCommandsTest, EachPressHasItsOwnPlaceInTheWindow)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    static_cast<void>(Draw(windows, StateOf("no-choice")));
    const DrawnWindow window = Read(windows);

    std::vector<Box> places{BoxOf(m_layout.close)};
    for (std::size_t command = 1; command < m_layout.buttons.size(); ++command)
    {
        const Box button = BoxOf(m_layout.buttons[command]);
        EXPECT_GE(button.top, places.back().bottom) << command;
        EXPECT_NE(ArtOn(window, button), nullptr) << command;
        EXPECT_EQ(TextsIn(window, button).size(), 1u) << command;
        places.push_back(button);
    }
    ExpectApartInside(places, TheWindow);
}

// The whole way of a hover: the game looks for the mouse in the places that the document has.
TEST_F(ExampleCommandsTest, TheMouseOnAButtonLightsItsCommand)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Tests::PartyState quiet = StateOf("no-choice");
    static_cast<void>(Draw(windows, quiet));
    const Kernel::CommandsLayout layout = m_layout;
    const DrawnWindow before = Read(windows);
    for (std::size_t command = 1; command < layout.buttons.size(); ++command)
    {
        SCOPED_TRACE(command);
        const Box button = BoxOf(layout.buttons[command]);
        const glm::vec2 middle = MiddleOf(button);
        const Ui::Point mouse{static_cast<std::int32_t>(WindowLeft + middle.x), static_cast<std::int32_t>(middle.y)};

        const Hud::CommandsView view = Draw(windows, quiet, &mouse);
        const DrawnWindow now = Read(windows);

        for (std::size_t other = 1; other < view.names.size(); ++other)
            EXPECT_EQ(view.names[other].kind, other == command ? "encima" : "normal") << other;
        ASSERT_NE(ArtOn(now, button), nullptr);
        EXPECT_NE(ArtOn(now, button)->texture->value, ArtOn(before, button)->texture->value);
    }
}

TEST_F(ExampleCommandsTest, NoTextLeavesTheWindowNorIsCutNorIsOverAnother)
{
    Tests::GuiSkins unlimited;
    unlimited.Append("comandos.rcss", ".letra { overflow: visible; text-overflow: clip; }");
    const auto expectWhole = [&](Core::PixelSize screen)
    {
        std::vector<Hud::CommandsView> views;
        std::vector<DrawnWindow> limited;
        // One host at a time: the process has one RmlUi.
        {
            Tests::PartyDocuments windows(screen, nullptr, std::string(Example));
            ASSERT_TRUE(windows.Opened());
            // The game's own names, the widest name of a player and each notice.
            Hud::CommandsView view = Draw(windows, StateOf("no-choice"));
            view.closeHelp = {.shown = true, .text = "Cerrar (D)"};
            views.push_back(view);
            view.chosenName = "WWWWWWWWWW";
            view.card = {.shown = true, .left = 200.0f, .top = 200.0f, .name = view.chosenName, .kind = "listo"};
            views.push_back(view);
            view.noticeShown = true;
            for (const std::size_t text : NoticeTexts)
            {
                const auto notice = m_data.text->Text(text);
                ASSERT_TRUE(notice.has_value()) << text;
                view.notice = Core::DecodeWindows1252(*notice);
                views.push_back(view);
            }
            // The card is at the mouse, out of the window.
            for (Hud::CommandsView& each : views)
            {
                each.card.left = WindowLeft;
                limited.push_back(Draw(windows, each));
            }
        }
        Tests::PartyDocuments windows(screen, &unlimited, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (std::size_t view = 0; view < views.size(); ++view)
        {
            SCOPED_TRACE(view);
            ExpectTextsApart(limited[view]);
            ExpectWholeTexts(limited[view], Draw(windows, views[view]), TheWindow);
        }
    };
    for (const Core::PixelSize screen : Tests::PartyScreens)
        expectWhole(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}

// The chosen command has its own art, its name's color and a dot; no other changes.
TEST_F(ExampleCommandsTest, TheChosenCommandStandsOut)
{
    constexpr std::size_t Chosen = 3;
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    static_cast<void>(Draw(windows, StateOf("no-choice")));
    const DrawnWindow before = Read(windows);
    static_cast<void>(Draw(windows, StateOf("command-3")));
    const DrawnWindow now = Read(windows);
    const auto dotsIn = [](const DrawnWindow& window, const Box& button)
    {
        return std::ranges::count_if(window.art, [&button](const DrawnPiece& piece)
                                     { return IsInside(piece.box, button, 0.0f) && piece.box.Width() < 6.0f; });
    };
    for (std::size_t command = 1; command < m_layout.buttons.size(); ++command)
    {
        SCOPED_TRACE(command);
        const Box button = BoxOf(m_layout.buttons[command]);
        const std::vector<DrawnPiece> was = TextsIn(before, button);
        const std::vector<DrawnPiece> is = TextsIn(now, button);
        ASSERT_EQ(was.size(), 1u);
        ASSERT_EQ(is.size(), 1u);
        EXPECT_EQ(was.front().color != is.front().color, command == Chosen);
        EXPECT_EQ(dotsIn(before, button), 0);
        EXPECT_EQ(dotsIn(now, button), command == Chosen ? 1 : 0);
    }
}

// The player under the mouse is in the foot and at the mouse, in another color while the command is not for them.
TEST_F(ExampleCommandsTest, ThePlayerUnderTheMouseIsInTheFoot)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    static_cast<void>(Draw(windows, StateOf("card-ready")));
    const std::vector<DrawnPiece> ready = TextsIn(Read(windows), Foot);
    static_cast<void>(Draw(windows, StateOf("card-not-ready")));
    const std::vector<DrawnPiece> notReady = TextsIn(Read(windows), Foot);
    static_cast<void>(Draw(windows, StateOf("notice-with-the-card")));
    const std::vector<DrawnPiece> notice = TextsIn(Read(windows), Foot);

    ASSERT_EQ(ready.size(), 2u);
    ASSERT_EQ(notReady.size(), 1u);
    ASSERT_EQ(notice.size(), 2u);
    EXPECT_NE(ready.front().color, notReady.front().color);
    EXPECT_EQ(notice.front().color, notReady.front().color);
}
} // namespace
} // namespace Client::GameGui
