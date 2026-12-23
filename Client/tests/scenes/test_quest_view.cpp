#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Input/InputState.h"
#include "Kernel/MouseState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Quests/QuestDrawing.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Quests/QuestWindow.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/ZenText.h"
#include "support/CharacterScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <ios>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The quest window's view (character family Task 6): what its turn reads of the game as plain data, drawn by the ported
// QuestDrawing as recorded before the split, and its step and 3D items on the layout.
namespace
{
using Client::Crt::Sprintf;
using Client::Kernel::QuestLayout;
using Client::Quests::FinishKind;
using Client::Quests::QuestPorts;
using Client::Quests::QuestView;
using Client::Tests::CharacterScene;
using Client::Tests::FamilyState;
using Client::Tests::RecordedCase;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "quest" / name;
}

FamilyState StateOf(std::string_view name)
{
    for (FamilyState& state : Client::Tests::QuestStates())
    {
        if (state.name == name)
            return std::move(state);
    }
    ADD_FAILURE() << "no state " << name;
    return {};
}

// The window's turn of the frame, on the Right canvas, with the ports the scene's quest holds.
Client::Core::Expected<void, std::string> DrawTheTurn(CharacterScene& scene)
{
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);
    const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
    return Client::Quests::DrawTheQuestWindow(context, panels, scene.world.States().quest, scene.world.States().tables);
}

class QuestViewTest : public Client::Tests::GoldenDataTest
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

    // The view the turn hands to its document in `state`, with `setUp` applied over it.
    QuestView SeenIn(std::string_view state, const Client::Tests::SceneSetUp& setUp = {}) const
    {
        CharacterScene scene(m_data);
        scene.sprites.Begin({1920, 1080});
        StateOf(state).setUp(scene);
        if (setUp)
            setUp(scene);
        QuestView seen;
        int shown = 0;
        scene.world.States().quest.ports = QuestPorts{.show = [&](const QuestView& view) -> std::optional<QuestLayout>
                                                      {
                                                          ++shown;
                                                          seen = view;
                                                          return std::nullopt;
                                                      }};
        const auto drawn = DrawTheTurn(scene);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(shown, 1);
        return seen;
    }

    std::string Text(std::size_t index) const
    {
        return Client::Core::DecodeWindows1252(std::string(Client::Ui::TextAt(&*m_data.text, index).value_or("?")));
    }

    Client::Tables::GameData m_data;
};

TEST_F(QuestViewTest, TheViewHoldsWhatTheWindowDraws)
{
    const QuestView dialog = SeenIn("solo-en-curso-completa");
    EXPECT_EQ(dialog.window, Client::Quests::QuestDialogWindow);
    EXPECT_FALSE(dialog.beside);
    EXPECT_TRUE(dialog.titleShown);
    EXPECT_EQ(dialog.title, "Sevina");
    EXPECT_TRUE(dialog.questNameShown);
    EXPECT_EQ(dialog.questName, "Mision 11");
    ASSERT_EQ(dialog.lines.size(), 2u);
    EXPECT_EQ(dialog.linesTop, 93);
    ASSERT_EQ(dialog.answers.size(), 2u);
    EXPECT_EQ(dialog.answers[0].text, "1) Acepto");
    EXPECT_EQ(dialog.answers[0].top, 129);
    EXPECT_EQ(dialog.answers[1].top, 147);
    EXPECT_TRUE(dialog.finishShown);
    EXPECT_EQ(dialog.finish, FinishKind::Normal);
    EXPECT_EQ(dialog.finishLabel, Text(699));
    ASSERT_EQ(dialog.askedItems.size(), 2u);
    EXPECT_FALSE(dialog.askedItems[0].missing);
    EXPECT_FALSE(dialog.zenShown);
    EXPECT_FALSE(dialog.closeHelp.shown);
    EXPECT_FALSE(dialog.buttonShown);

    EXPECT_EQ(SeenIn("solo-terminar-apretado").finish, FinishKind::Pressed);
    EXPECT_EQ(SeenIn("solo-en-curso-falta-uno").finish, FinishKind::Missing);

    const QuestView zen = SeenIn("solo-disponible-zen-123456");
    EXPECT_TRUE(zen.zenShown);
    EXPECT_FALSE(zen.finishShown);
    EXPECT_EQ(zen.zenLabel, Text(198));
    EXPECT_EQ(zen.zenAmount, Client::Ui::FormatZen(123456));
    EXPECT_EQ(zen.zenKind, Client::Ui::ZenKindOf(123456));
    ASSERT_FALSE(zen.answers.empty());
    EXPECT_EQ(zen.answers[0].top, 250);

    const QuestView special = SeenIn("solo-npc-especial");
    EXPECT_EQ(special.title, "Elisa");
    EXPECT_FALSE(special.questNameShown);
    EXPECT_FALSE(SeenIn("solo-npc-sin-nombre").titleShown);
    EXPECT_TRUE(SeenIn("solo-respuesta-2-encima").answers[2].hovered);

    const QuestView list = SeenIn("junto-lista-1");
    EXPECT_EQ(list.window, Client::Quests::QuestListWindow);
    EXPECT_TRUE(list.beside);
    EXPECT_EQ(list.tab, 0);
    for (std::size_t tab = 0; tab < list.tabNames.size(); ++tab)
        EXPECT_EQ(list.tabNames[tab], Text(1140 + tab)) << tab;
    EXPECT_EQ(list.title, "Quest");
    EXPECT_EQ(list.state, Text(931));
    EXPECT_TRUE(list.buttonShown);
    EXPECT_TRUE(list.buttonOpen);

    const QuestView third = SeenIn("solo-lista-pestania-2");
    EXPECT_EQ(third.title, Text(1146));
    EXPECT_FALSE(third.questNameShown);
    ASSERT_EQ(third.thirdTabLines.size(), 3u);
    EXPECT_EQ(third.thirdTabCount, Client::Core::DecodeWindows1252(
                                       Sprintf(std::string(Client::Ui::TextAt(&*m_data.text, 868).value_or("?")), 3)));

    const QuestView button = SeenIn("boton-cerrado-ayuda");
    EXPECT_EQ(button.window, 0);
    EXPECT_TRUE(button.buttonShown);
    EXPECT_FALSE(button.buttonOpen);
    EXPECT_TRUE(button.buttonHelp.shown);
    EXPECT_EQ(button.buttonHelp.text, Text(1140) + "(T)");
    EXPECT_TRUE(SeenIn("solo-cierre-ayuda").closeHelp.shown);
}

// The view and the corner alone draw the window: every state at both sizes gives the quads, the hand-off and what is
// left behind that were recorded before the split.
TEST_F(QuestViewTest, TheSplitDrawsTheSameQuest)
{
    ASSERT_FALSE(Client::Tests::RecordingGuiData()) << "test_character_family_scenes records";
    std::vector<RecordedCase> drawn;
    std::vector<std::string> after;
    for (const FamilyState& state : Client::Tests::QuestStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
        {
            const Client::Tests::FamilyDraw throughThePort =
                [](CharacterScene& scene) -> Client::Core::Expected<void, std::string>
            {
                scene.world.States().quest.ports = QuestPorts{
                    .show = [&scene](const QuestView& view) -> std::optional<QuestLayout>
                    {
                        const Client::Quests::QuestState& quest = scene.world.States().quest;
                        Client::Quests::DrawTheQuestWindowFrom(view, quest.x, quest.y, scene.sprites, scene.text);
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

// With one item missing the label keeps the colour of the last name, missing or not.
TEST_F(QuestViewTest, TheFinishLabelTakesTheLastItemsColour)
{
    // Quest 11 asks for one item 14-23 and two 14-24; only the two are there.
    const QuestView first =
        SeenIn("solo-en-curso-falta-uno",
               [](CharacterScene& scene)
               {
                   Client::Tests::TheQuestDialog(scene, 11, Client::Quests::QuestInProgress, 2, 2, false);
                   scene.world.Inventory() = {};
                   Client::Tests::PutInventoryItem(scene.world, 8, 14 * 512 + 24);
                   Client::Tests::PutInventoryItem(scene.world, 9, 14 * 512 + 24);
               });
    ASSERT_EQ(first.askedItems.size(), 2u);
    EXPECT_TRUE(first.askedItems[0].missing);
    EXPECT_FALSE(first.askedItems[1].missing);
    EXPECT_EQ(first.finish, FinishKind::Missing);
    EXPECT_FALSE(first.finishLabelMissing);

    const QuestView last = SeenIn("solo-en-curso-falta-uno");
    ASSERT_EQ(last.askedItems.size(), 2u);
    EXPECT_TRUE(last.askedItems[1].missing);
    EXPECT_TRUE(last.finishLabelMissing);
}

TEST_F(QuestViewTest, TextsComeComposedInUtf8)
{
    const QuestView view = SeenIn("solo-en-curso-completa",
                                  [](CharacterScene& scene)
                                  {
                                      auto& name = scene.world.States().quest.records[11].name;
                                      std::ranges::fill(name, '\0');
                                      Client::Tests::PutQuestText(name, "Misi\xf3n \xf1");
                                  });

    EXPECT_EQ(view.questName, "Misi\xc3\xb3n \xc3\xb1");
}

// The 3D origins of the asked items of the state, with its layout's column at `top`, without the case and after lines.
std::vector<std::array<float, 3>> OriginsWithTheColumnAt(const Client::Tables::GameData& data, std::int32_t top)
{
    FamilyState state = StateOf("solo-en-curso-completa");
    const Client::Tests::SceneSetUp original = state.setUp;
    state.setUp = [original, top](CharacterScene& scene)
    {
        original(scene);
        scene.world.States().quest.layout.items.top = top;
    };
    std::vector<std::array<float, 3>> origins;
    for (const std::string& line : Client::Tests::QuestItemsOf(data, state, {640, 480}))
    {
        std::istringstream words(line);
        std::string word;
        std::array<std::uint32_t, 3> bits{};
        if (words >> word && word == "origin" && words >> std::hex >> bits[0] >> bits[1] >> bits[2])
            origins.push_back(
                {std::bit_cast<float>(bits[0]), std::bit_cast<float>(bits[1]), std::bit_cast<float>(bits[2])});
    }
    return origins;
}

TEST_F(QuestViewTest, AMovedItemsColumnMovesThe3DItems)
{
    const std::int32_t top = QuestLayout{}.items.top;
    const auto before = OriginsWithTheColumnAt(m_data, top);
    const auto moved = OriginsWithTheColumnAt(m_data, top + 40);
    ASSERT_FALSE(before.empty());
    ASSERT_EQ(moved.size(), before.size());
    for (std::size_t item = 0; item < before.size(); ++item)
    {
        EXPECT_NE(moved[item], before[item]) << item;
        for (std::size_t axis = 0; axis < 3; ++axis)
            EXPECT_NEAR(moved[item][axis] - before[item][axis], moved[0][axis] - before[0][axis], 0.01f) << item;
    }
}

// One step of the window, alone, with the quest complete, the finish button moved up to row 300 (below the answers,
// which spend a click above them, Q-C870) and a click at row
// `y`: its error, empty for none. Without the wire, sending the finish is one.
std::string FinishStepAfterAClickAt(const Client::Tables::GameData& data, std::int32_t y)
{
    CharacterScene scene(data);
    StateOf("solo-en-curso-completa").setUp(scene);
    scene.world.States().quest.layout.finish.top = 300;
    constexpr std::int32_t OverTheFinish = Client::Tests::QuestAlone + 60;
    Client::Input::InputState input;
    Client::Tests::MoveMouse(input, OverTheFinish, y);
    Client::Kernel::LatchTheLeftButton(scene.world.Mouse(), true, true);
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    const auto stepped = Client::Quests::StepTheQuestWindow(
        Client::Ui::GameUiContext{
            .world = scene.world, .random = scene.random, .input = input, .mouseX = OverTheFinish, .mouseY = y},
        panels, scene.world.States().quest, scene.world.States().tables);
    return stepped.HasValue() ? std::string() : stepped.Error();
}

TEST_F(QuestViewTest, AMovedFinishMovesItsClick)
{
    EXPECT_NE(FinishStepAfterAClickAt(m_data, 310).find("sin el cable"), std::string::npos);
    // The original's row.
    EXPECT_EQ(FinishStepAfterAClickAt(m_data, 365), "");
}
} // namespace
