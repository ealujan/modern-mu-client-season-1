#include "Gui/DialogWindows.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Render/GuiDrawList.h"
#include "Tables/GameData.h"
#include "Ui/DialogView.h"
#include "support/BarArt.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's dialogs (the Esc menu and notices, the boxes and questions, the chaos box and the jewel mix) against the
// ported drawing (dialogs Task 4): each state, drawn by the HUD's function with the documents' port, gives the quads
// the ported drawing gave, with the colors, the art, the texts and the blends, and leaves the batch as it did
// (data/dialogs/quads.txt, recorded before the documents).
namespace Client::GameGui
{
namespace
{
using Tests::DialogDocuments;
using Tests::DialogScene;
using Tests::DialogState;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
// Every state of the chaos box mode and the jewel mix.
constexpr std::size_t MixStates = 37;
// Every recorded state of the panels' dialog and of the /move window, by screen.
constexpr std::array<std::pair<Core::PixelSize, std::size_t>, 5> PanelAndMoveScreens{
    {{Xga, 28}, {FullHd, 28}, {{640, 480}, 4}, {{800, 600}, 1}, {{1280, 1024}, 1}}};

// What the documents drew for each state of a set on one screen, by the state's name.
using DrawnStates = std::map<std::string, std::vector<Tests::DrawnVertex>, std::less<>>;

// How many states of a set named a plain twin, and how many an earlier state they repeat.
struct Pairs
{
    std::size_t twins = 0;
    std::size_t repeats = 0;

    friend bool operator==(const Pairs&, const Pairs&) = default;
    friend std::ostream& operator<<(std::ostream& out, const Pairs& pairs)
    {
        return out << pairs.twins << " twins, " << pairs.repeats << " repeats";
    }
};

// Lesson 13, on what the documents draw: a state draws other vertices than its `twin` and the same as its `sameAs`,
// which are both states of its set.
void ExpectTheTwinsAndTheRepeats(const std::vector<const DialogState*>& states, const DrawnStates& drawn, Pairs& pairs)
{
    for (const DialogState* state : states)
    {
        SCOPED_TRACE(state->name);
        if (!state->twin.empty())
        {
            ASSERT_TRUE(drawn.contains(state->twin)) << state->twin << " is not a state of this set";
            EXPECT_NE(drawn.at(state->name), drawn.at(state->twin)) << "it draws what " << state->twin << " draws";
            ++pairs.twins;
        }
        if (!state->sameAs.empty())
        {
            ASSERT_TRUE(drawn.contains(state->sameAs)) << state->sameAs << " is not a state of this set";
            EXPECT_EQ(drawn.at(state->name), drawn.at(state->sameAs)) << "it does not draw what " << state->sameAs;
            ++pairs.repeats;
        }
    }
}

class Season1DialogsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::DialogArtSlots);
        ASSERT_FALSE(HasFailure());
        m_quads = Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "dialogs" / "quads.txt");
        ASSERT_FALSE(m_quads.empty());
    }

    const RecordedCase* Recorded(std::string_view name, Core::PixelSize screen) const
    {
        const auto found = std::ranges::find_if(m_quads, [&](const RecordedCase& entry)
                                                { return entry.name == name && entry.screen == screen; });
        return found == m_quads.end() ? nullptr : &*found;
    }

    // Null without a state of that name.
    static const DialogState* StateNamed(std::string_view name)
    {
        const auto found = std::ranges::find_if(Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        return found == Tests::DialogStates().end() ? nullptr : &*found;
    }

    // The state on a new scene, drawn with the documents into their list.
    void Draw(DialogDocuments& windows, const DialogState& state, DialogScene& scene)
    {
        scene.sprites.Begin(windows.screen);
        scene.Open(state);
        windows.documents.list.ClearCommands();
        const auto drawn = windows.Draw(scene);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    }

    std::vector<Tests::DrawnVertex> VerticesOf(const DialogDocuments& windows) const
    {
        return Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art);
    }

    void ExpectTheStatesOn(DialogDocuments& windows, const std::vector<const DialogState*>& states,
                           std::size_t expected, Pairs& pairs)
    {
        std::size_t drawn = 0;
        DrawnStates kept;
        for (const DialogState* state : states)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, windows.screen.width, windows.screen.height));
            DialogScene scene(m_data);
            Draw(windows, *state, scene);
            const RecordedCase* recorded = Recorded(state->name, windows.screen);
            ASSERT_NE(recorded, nullptr);
            const std::vector<Tests::DrawnVertex>& vertices = kept[state->name] = VerticesOf(windows);
            Tests::ExpectTheSameVertices(vertices, recorded->vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), recorded->handOff);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            drawn += recorded->vertices.empty() ? 0U : 1U;
        }
        EXPECT_EQ(drawn, expected);
        ExpectTheTwinsAndTheRepeats(states, kept, pairs);
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::vector<RecordedCase> m_quads;
};

// Every state at both sizes: the same vertices, colors, art, texts and blends, and the batch left the same.
TEST_F(Season1DialogsTest, TheNoticeDocumentsDrawTheRecordedTexts)
{
    Pairs pairs;
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        DialogDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        const std::vector<const DialogState*> states = Tests::MenuAndNoticeStates(m_data);
        ASSERT_EQ(states.size(), 67U);
        ExpectTheStatesOn(windows, states, 66, pairs);
    }
    EXPECT_EQ(pairs, (Pairs{.twins = 70, .repeats = 6}));
}

TEST_F(Season1DialogsTest, TheBoxesAndQuestionsDrawTheRecordedTexts)
{
    Pairs pairs;
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        DialogDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        const std::vector<const DialogState*> states = Tests::BoxAndQuestionDocumentStates(m_data);
        ASSERT_EQ(states.size(), 138U);
        ExpectTheStatesOn(windows, states, 138, pairs);
    }
    EXPECT_EQ(pairs, (Pairs{.twins = 80, .repeats = 36}));
}

TEST_F(Season1DialogsTest, TheMixDrawsTheRecordedTexts)
{
    Pairs pairs;
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        DialogDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        const std::vector<const DialogState*> states = Tests::MixDocumentStates(m_data);
        ASSERT_EQ(states.size(), MixStates);
        ExpectTheStatesOn(windows, states, MixStates, pairs);
    }
    EXPECT_EQ(pairs, (Pairs{.twins = 34, .repeats = 12}));
}

// The panels' dialog and the /move window, each drawn at its own function of the HUD.
TEST_F(Season1DialogsTest, ThePanelsAndMoveDrawTheRecordedTexts)
{
    Pairs pairs;
    for (const auto& [screen, expected] : PanelAndMoveScreens)
    {
        DialogDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        const std::vector<const DialogState*> states = Tests::PanelAndMoveStates(screen);
        std::size_t drawn = 0;
        DrawnStates kept;
        for (const DialogState* state : states)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(screen);
            scene.Open(*state);
            windows.documents.list.ClearCommands();
            const auto done = windows.DrawThePiece(scene, state->piece);
            ASSERT_TRUE(done.HasValue()) << done.Error();
            const RecordedCase* recorded = Recorded(state->name, screen);
            ASSERT_NE(recorded, nullptr);
            const std::vector<Tests::DrawnVertex>& vertices = kept[state->name] = VerticesOf(windows);
            Tests::ExpectTheSameVertices(vertices, recorded->vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), recorded->handOff);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            drawn += recorded->vertices.empty() ? 0U : 1U;
        }
        EXPECT_EQ(states.size(), expected);
        EXPECT_EQ(drawn, expected);
        ExpectTheTwinsAndTheRepeats(states, kept, pairs);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
    EXPECT_EQ(pairs, (Pairs{.twins = 23, .repeats = 6}));
}

// The panels' buttons are the old window's, drawn by the old windows' template.
TEST_F(Season1DialogsTest, ThePanelsDialogUsesTheOldButtonTemplate)
{
    const std::filesystem::path skin = Tests::RepoDataDir().parent_path() / "Interface" / "skins" / "season1";
    std::ifstream in(skin / "dialogo-paneles.rml", std::ios::binary);
    const std::string document(std::istreambuf_iterator<char>(in), {});

    EXPECT_NE(document.find("href=\"boton-viejo.rml\""), std::string::npos);
    EXPECT_NE(document.find("<template src=\"s1-boton\"/>"), std::string::npos);
    EXPECT_EQ(document.find("win_button"), std::string::npos);
}

// The bundle list's bar is the guild's template, with none of its rules written again.
TEST_F(Season1DialogsTest, TheBundleListUsesTheOldListTemplate)
{
    const std::filesystem::path skin = Tests::RepoDataDir().parent_path() / "Interface" / "skins" / "season1";
    const auto textOf = [&skin](std::string_view file)
    {
        std::ifstream in(skin / file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const std::string document = textOf("dialogo-mezcla.rml");

    EXPECT_NE(document.find("href=\"lista-vieja.rml\""), std::string::npos);
    EXPECT_NE(document.find("<template src=\"s1-barra-lista\"/>"), std::string::npos);
    EXPECT_EQ(document.find(".barra-"), std::string::npos);
    EXPECT_EQ(textOf("dialogo.rcss").find(".barra-"), std::string::npos);
}

// CursorSitDown.tga is the game's one linear set of the dialogs; the frame is nearest.
TEST_F(Season1DialogsTest, TheArrowsSampleLinear)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    DialogScene scene(m_data);
    const DialogState* paged = StateNamed("paged-middle");
    ASSERT_NE(paged, nullptr);
    Draw(windows, *paged, scene);

    std::size_t arrows = 0;
    std::size_t frame = 0;
    for (const Render::GuiDrawCommand& command : windows.documents.list.Commands())
    {
        if (!command.texture.has_value())
            continue;
        const auto texture = windows.documents.store.Find(*command.texture);
        ASSERT_TRUE(texture.has_value());
        const std::string name = m_art->NameOf(windows.documents.store, command.texture);
        if (name.find("CursorSitDown") != std::string::npos)
        {
            EXPECT_EQ(texture->sampling.filter, Data::Textures::Filter::Linear);
            ++arrows;
        }
        else if (name.find("Message_box") != std::string::npos)
        {
            EXPECT_EQ(texture->sampling.filter, Data::Textures::Filter::Nearest);
            ++frame;
        }
    }
    EXPECT_GE(arrows, 1u);
    EXPECT_GE(frame, 1u);
}

TEST_F(Season1DialogsTest, OnlyTheOpenDialogsDocumentIsShown)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    DialogScene menu(m_data);
    const DialogState* menuState = StateNamed("menu-open");
    ASSERT_NE(menuState, nullptr);
    Draw(windows, *menuState, menu);
    ASSERT_FALSE(windows.documents.list.Commands().empty());
    DialogScene invited(m_data);
    const DialogState* invitation = StateNamed("party-invitation");
    ASSERT_NE(invitation, nullptr);
    Draw(windows, *invitation, invited);
    ASSERT_FALSE(windows.documents.list.Commands().empty());

    windows.documents.list.ClearCommands();
    windows.windows->Draw(Ui::DialogLayer::Menu, Tests::HudOf(Xga), windows.documents.list);

    EXPECT_TRUE(windows.documents.list.Commands().empty());
}

// The row's kind picks its color: the same text in another kind is other pixels.
TEST_F(Season1DialogsTest, TheKindsColourAsTheGameDid)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    const auto textsOf = [&](std::string kind)
    {
        Ui::DialogView view;
        view.open = true;
        view.kind = "si-no";
        view.rows = {Ui::DialogRowView{
            .text = "Mu", .x = 320, .y = 70, .centered = true, .font = "normal", .kind = std::move(kind)}};
        windows.documents.list.ClearCommands();
        windows.ports.show(view);
        std::vector<std::string> names;
        for (const Tests::DrawnVertex& vertex : VerticesOf(windows))
        {
            if (vertex.texture.starts_with("text "))
                names.push_back(vertex.texture);
        }
        return names;
    };

    const std::vector<std::string> normal = textsOf("normal");
    const std::vector<std::string> red = textsOf("rojo");

    ASSERT_EQ(normal.size(), 6u);
    ASSERT_EQ(red.size(), 6u);
    EXPECT_NE(normal.front(), red.front());
}

// A skin without the dialogs' documents (ajena, the tests' own) draws season1's.
TEST_F(Season1DialogsTest, AMissingDocumentFallsBackToSeason1)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "ajena");
    ASSERT_TRUE(windows.Opened());
    DialogScene scene(m_data);
    const DialogState* invitation = StateNamed("party-invitation");
    ASSERT_NE(invitation, nullptr);
    Draw(windows, *invitation, scene);
    const RecordedCase* recorded = Recorded("party-invitation", Xga);
    ASSERT_NE(recorded, nullptr);

    Tests::ExpectTheSameVertices(VerticesOf(windows), recorded->vertices);
}
} // namespace
} // namespace Client::GameGui
