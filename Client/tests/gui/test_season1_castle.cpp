#include "CastleSiege/CastleWindowView.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Render/Text/FontSet.h"
#include "Ui/OldControlViews.h"
#include "support/BarArt.h"
#include "support/CastleRig.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <set>
#include <string>
#include <vector>

// season1's castle registration and hunting ground windows against the ported drawing (events Task 9): each recorded
// state, drawn by the HUD's turn with the documents' ports, gives the quads the ported drawing gave, with the colors,
// the art and the blends, and leaves the batch as it left it (data/castle/quads.txt and handoff.txt, events Task 6).
namespace
{
using Client::Core::PixelSize;
using Client::Tests::RecordedCase;

using Client::Tests::ShownCastle;
using Client::Tests::ShownCastleViews;
using Client::Tests::ViewsOf;

void ExpectTheStatesOn(PixelSize screen)
{
    const std::filesystem::path data = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "castle";
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(data / "quads.txt");
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::CastleArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<ShownCastle> states = ShownCastleViews(screen);
    ASSERT_GT(states.size(), 20u);
    for (const ShownCastle& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.name, screen.width, screen.height));
        const auto ported = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& one)
                                                 { return one.name == state.name && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        EXPECT_EQ(state.out, ported->handOff);
        Client::Tests::CastleWindowsRig rig(screen);
        ASSERT_NE(rig.windows, nullptr);
        ASSERT_TRUE(rig.Ports().show(state.layer, ViewsOf(state)));
        Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art), ported->vertices);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        ASSERT_FALSE(::testing::Test::HasFailure());
    }
}

TEST(Season1CastleTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn({1024, 768});
}

TEST(Season1CastleTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn({1920, 1080});
}

// The fonts a document asked for, showing the view on a host of its own.
std::set<std::string> FontsOf(Client::CastleSiege::CastleLayer layer, const Client::CastleSiege::CastleViews& views)
{
    Client::Tests::FontRecord fonts;
    Client::Tests::CastleWindowsRig rig({1024, 768}, nullptr, std::string(Client::Gui::Season1Skin), fonts.Letters());
    EXPECT_NE(rig.windows, nullptr);
    EXPECT_TRUE(rig.Ports().show(layer, views));
    return fonts.Drawn();
}

Client::CastleSiege::CastleButtonView ShownButton(const std::string& label, Client::Render::Text::FontKind font)
{
    Client::CastleSiege::CastleButtonView button{.shown = true, .font = font};
    button.look = {.width = 50, .height = 18, .label = label, .kind = "normal"};
    return button;
}

Client::CastleSiege::CastleTextView LineOf(const std::string& text, const std::string& kind, const std::string& slot)
{
    return {.text = {.text = text}, .kind = kind, .slot = slot, .left = 450, .top = 125};
}

// The fonts the ported drawing used (0x64d860): the fake letters and their measures are the same in every font, so
// neither the vertices nor the pixels tell one.
TEST(Season1CastleTest, EachTextHasThePortedWindowsFontInTheRegistration)
{
    Client::CastleSiege::CastleRegistrationView view;
    view.page = "lista";
    view.title = {.text = "title"};
    view.master = {.text = "master"};
    view.guild = {.text = "guild"};
    view.tabs = {{{.label = {.text = "first tab"}, .kind = "elegida"},
                  {.label = {.text = "second tab"}, .kind = "normal"},
                  {.label = {.text = "third tab"}, .kind = "normal"}}};
    view.lines = {LineOf("header", "titulo", "cabecera"), LineOf("plain", "normal", "aviso")};
    view.list = Client::Ui::OldListFrame{.left = 470, .top = 125, .width = 157, .height = 235};
    view.rows = {{.top = 140, .kind = {}, .color = {}, .name = "row", .columns = {{.text = "column", .left = 550}}}};
    view.button = ShownButton("button", Client::Render::Text::FontKind::Bold);
    view.closeHelp = {.shown = true, .text = "close help"};
    EXPECT_EQ(FontsOf(Client::CastleSiege::CastleLayer::Registration, {.registration = &view}),
              (std::set<std::string>{"bold: title", "bold: master", "bold: guild", "bold: first tab",
                                     "bold: second tab", "bold: third tab", "bold: header", "normal: plain",
                                     "normal: row", "normal: column", "bold: button", "normal: close help"}));
}

TEST(Season1CastleTest, EachTextHasThePortedWindowsFontInTheHuntingGround)
{
    Client::CastleSiege::CastleHuntView view;
    view.mode = "administrador";
    view.title = {.text = "title"};
    view.lines = {LineOf("head", "titulo", "cabeza"), LineOf("note", "normal", "nota-1"),
                  LineOf("box", "normal", "casilla"), LineOf("price", "titulo", "precio"),
                  LineOf("most", "normal", "maximo")};
    view.fee = "fee";
    view.edited = "edited";
    view.unit = "unit";
    view.editedLeft = 500;
    view.unitLeft = 530;
    view.buttons = {ShownButton("commit", Client::Render::Text::FontKind::Normal),
                    ShownButton("", Client::Render::Text::FontKind::Normal),
                    ShownButton("", Client::Render::Text::FontKind::Normal),
                    ShownButton("enter", Client::Render::Text::FontKind::Bold)};
    view.closeHelp = {.shown = true, .text = "close help"};
    EXPECT_EQ(FontsOf(Client::CastleSiege::CastleLayer::Hunt, {.hunt = &view}),
              (std::set<std::string>{"bold: title", "bold: head", "normal: note", "normal: box", "bold: price",
                                     "normal: most", "normal: fee", "normal: edited", "normal: unit", "normal: commit",
                                     "bold: enter", "normal: close help"}));
}

// The visitor's price is bold whether the zen is enough or not.
TEST(Season1CastleTest, TheVisitorsMoneyLineIsBold)
{
    Client::CastleSiege::CastleHuntView view;
    view.mode = "visitante";
    view.lines = {LineOf("enough", "alcanza", "precio"), LineOf("short", "no-alcanza", "entrada-1")};
    EXPECT_EQ(FontsOf(Client::CastleSiege::CastleLayer::Hunt, {.hunt = &view}),
              (std::set<std::string>{"bold: enough", "bold: short"}));
}
} // namespace
