#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/DialogWindows.h"
#include "Gui/SkinFiles.h"
#include "Tables/GameData.h"
#include "Ui/DialogZones.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's dialogs: the Esc menu, the notices, the message boxes, the questions, the mixes and the dialog
// over the panels, each in one panel with the skin's buttons. The game takes the clicks where the document has them.
namespace Client::GameGui
{
namespace
{
using Tests::DialogDocuments;
using Tests::DialogPiece;
using Tests::DialogScene;
using Tests::DialogState;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array Screens{Core::PixelSize{1024, 768}, FullHdScreen};
constexpr std::array<std::string_view, 6> DialogFiles{"dialogo-menu",     "dialogo-aviso",  "dialogo-caja",
                                                      "dialogo-pregunta", "dialogo-mezcla", "dialogo-paneles"};
// The most places of one name that a dialog has: an NPC's answers.
constexpr int MostIndices = 10;
constexpr Ui::Rect NoPlace{.x = 0, .y = 0, .width = -1, .height = -1};

// A dialog's place, by its name and its index.
using PlaceName = std::pair<std::string_view, int>;
using Places = std::map<PlaceName, Box>;

// The places that `state`'s document has.
Places PlacesOf(const DialogDocuments& windows, const DialogState& state)
{
    const Ui::DialogZones& zones =
        state.piece == DialogPiece::PanelDialog ? windows.windows->PanelZones() : windows.windows->Zones();
    Places places;
    for (const std::string_view name : DialogZoneNames)
    {
        for (int index = -1; index < MostIndices; ++index)
        {
            const Ui::Rect place = zones.ZoneOr(name, index, NoPlace);
            if (place.width < 0)
                continue;
            const auto left = static_cast<float>(place.x);
            const auto top = static_cast<float>(place.y);
            places[{name, index}] = {left, top, left + static_cast<float>(place.width),
                                     top + static_cast<float>(place.height)};
        }
    }
    return places;
}

class ExampleDialogsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_states = Tests::PanelAndMoveStates(FullHdScreen);
        std::erase_if(m_states, [](const DialogState* state) { return state->piece == DialogPiece::Move; });
        for (const auto& states : {Tests::MenuAndNoticeStates(m_data), Tests::BoxAndQuestionDocumentStates(m_data),
                                   Tests::MixDocumentStates(m_data)})
            m_states.insert(m_states.end(), states.begin(), states.end());
        ASSERT_GT(m_states.size(), 200u);
    }

    // `state` drawn by the HUD into its document, twice: the second time with the places that the document gave.
    void Draw(DialogDocuments& windows, const DialogState& state) const
    {
        for (int frame = 0; frame < 2; ++frame)
        {
            DialogScene scene(m_data);
            scene.sprites.Begin(windows.screen);
            scene.Open(state);
            windows.documents.list.ClearCommands();
            const auto drawn = windows.DrawThePiece(scene, state.piece);
            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        }
    }

    [[nodiscard]] DrawnWindow Read(DialogDocuments& windows) const
    {
        return ReadTheList(windows.documents, Tests::HudOf(windows.screen), {}, m_exampleArt);
    }

    Tables::GameData m_data;
    std::vector<const DialogState*> m_states;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
};

TEST_F(ExampleDialogsTest, EveryStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Screens)
    {
        DialogDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (const DialogState* const state : m_states)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, screen.width, screen.height));
            Draw(windows, *state);
            EXPECT_EQ(Read(windows).art.empty(), state->name == "menu-closed");
        }
        ExpectTheExamplesOwnFiles(*windows.documents.host, DialogFiles);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

// The places of each state: those that season1's document has, no more and no less, each on an art or a band of this
// skin's as large as it, or in the panel for the item's and the list's.
TEST_F(ExampleDialogsTest, EachOfSeason1sPlacesIsOnItsButton)
{
    std::map<std::string, Places> season1;
    // One host at a time: the process has one RmlUi.
    {
        DialogDocuments windows(FullHdScreen);
        ASSERT_TRUE(windows.Opened());
        for (const DialogState* const state : m_states)
        {
            Draw(windows, *state);
            season1[state->name] = PlacesOf(windows, *state);
        }
    }
    DialogDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    for (const DialogState* const state : m_states)
    {
        SCOPED_TRACE(state->name);
        Draw(windows, *state);
        const DrawnWindow drawn = Read(windows);
        const Places places = PlacesOf(windows, *state);
        const Places& theirs = season1.at(state->name);
        EXPECT_EQ(places.size(), theirs.size());
        for (const auto& [name, place] : places)
        {
            SCOPED_TRACE(std::format("{} {}", name.first, name.second));
            EXPECT_TRUE(theirs.contains(name));
            if (name.first == "objeto" || name.first == "lista")
                continue;
            const auto covers = [&place](const DrawnPiece& piece)
            {
                constexpr float Near = 2.1f;
                return AreNear(piece.box, place, Near);
            };
            // An answer without a text is a place alone, as the game has it.
            EXPECT_TRUE(std::ranges::any_of(drawn.art, covers) || std::ranges::any_of(drawn.flats, covers) ||
                        (name.first == "respuesta" && TextsIn(drawn, place).empty()));
        }
    }
}

// With the game's longest texts and with texts 40 % longer, on every screen and at every size of the interface.
TEST_F(ExampleDialogsTest, NoTextLeavesItsBoxNorIsOverAnother)
{
    Tests::GuiSkins longer;
    longer.Append("dialogo.rcss", std::string(LongerTexts));
    const auto expectWhole = [this, &longer](Core::PixelSize screen)
    {
        for (const Gui::ISkinFiles* const files :
             {static_cast<const Gui::ISkinFiles*>(nullptr), static_cast<const Gui::ISkinFiles*>(&longer)})
        {
            DialogDocuments windows(screen, files, std::string(Example));
            ASSERT_TRUE(windows.Opened());
            for (const DialogState* const state : m_states)
            {
                SCOPED_TRACE(std::format("{} on {} x {}, {}", state->name, screen.width, screen.height,
                                         files == nullptr ? "its texts" : "longer"));
                Draw(windows, *state);
                const DrawnWindow drawn = Read(windows);
                ExpectTextsInTheirBoxes(drawn);
                ExpectTextsApart(drawn);
            }
        }
    };
    for (const Core::PixelSize screen : Screens)
        expectWhole(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}
} // namespace
} // namespace Client::GameGui
