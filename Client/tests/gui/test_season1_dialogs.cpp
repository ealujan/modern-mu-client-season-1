#include "Gui/DialogWindows.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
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
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's Esc menu and notices against the ported drawing (dialogs Task 4): each state of the two groups, drawn by
// the HUD's function with the documents' port, gives the quads the ported drawing gave, with the colors, the art, the
// texts and the blends, and leaves the batch as it did (data/dialogs/quads.txt, recorded before the documents).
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

// 0x61ccb0's art of the dialogs: Message_box, ok, ok2, cancel and cancel2.
constexpr std::array<std::uint16_t, 5> DialogArtSlots{0xf0, 0xf1, 0xf2, 0xf3, 0xf4};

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
        m_art.emplace(m_dataRoot, DialogArtSlots);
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

    void ExpectTheStatesOn(DialogDocuments& windows)
    {
        std::size_t drawn = 0;
        for (const DialogState* state : Tests::MenuAndNoticeStates(m_data))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, windows.screen.width, windows.screen.height));
            DialogScene scene(m_data);
            Draw(windows, *state, scene);
            const RecordedCase* recorded = Recorded(state->name, windows.screen);
            ASSERT_NE(recorded, nullptr);
            Tests::ExpectTheSameVertices(VerticesOf(windows), recorded->vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), recorded->handOff);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            drawn += recorded->vertices.empty() ? 0U : 1U;
        }
        EXPECT_GE(drawn, 60u);
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::vector<RecordedCase> m_quads;
};

// Every state at both sizes: the same vertices, colors, art, texts and blends, and the batch left the same.
TEST_F(Season1DialogsTest, TheNoticeDocumentsDrawTheRecordedTexts)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        DialogDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        ExpectTheStatesOn(windows);
    }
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
