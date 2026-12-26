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
#include "support/GuiScenes.h"
#include "support/PortedBar.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <map>
#include <filesystem>
#include <format>
#include <set>
#include <string>
#include <vector>

// season1's castle registration, Senior and hunting ground windows against the ported drawing (events Tasks 9, 10):
// each recorded state, drawn by the HUD's turn with the documents' ports, gives the quads the ported drawing gave, with
// the colors, the art and the blends, and leaves the batch as it left it (data/castle/quads.txt and handoff.txt, events
// Task 6).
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

// The fonts the ported drawing used (0x6694c0): the buttons' come from the view, the lines' from their kind.
TEST(Season1CastleTest, EachTextHasThePortedWindowsFontInSenior)
{
    Client::CastleSiege::CastleSeniorView view;
    view.x = 257;
    view.page = "mezcla";
    view.title = {.text = "title"};
    view.tabs = {{{.label = {.text = "first tab"}, .kind = "normal"},
                  {.label = {.text = "second tab"}, .kind = "normal"},
                  {.label = {.text = "third tab"}, .kind = "prohibida"},
                  {.label = {.text = "fourth tab"}, .kind = "elegida"}}};
    view.lines = {LineOf("note", "normal", "nota-1"), LineOf("warning", "negro", "aviso-1")};
    view.buttons[6] = ShownButton("craft", Client::Render::Text::FontKind::Bold);
    view.closeHelp = {.shown = true, .text = "close help"};
    EXPECT_EQ(FontsOf(Client::CastleSiege::CastleLayer::Senior, {.senior = &view}),
              (std::set<std::string>{"bold: title", "bold: first tab", "bold: second tab", "bold: third tab",
                                     "bold: fourth tab", "normal: note", "bold: warning", "bold: craft",
                                     "normal: close help"}));
}

// The view's vertices in `skin`, at 1024 x 768 (one reference unit is 1.6 pixels).
std::vector<Client::Tests::DrawnVertex> VerticesIn(const std::string& skin, Client::CastleSiege::CastleLayer layer,
                                                   const Client::CastleSiege::CastleViews& views)
{
    const Client::Tests::GuiSkins files;
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::CastleArtSlots);
    Client::Tests::CastleWindowsRig rig({1024, 768}, &files, skin);
    EXPECT_NE(rig.windows, nullptr);
    EXPECT_TRUE(rig.Ports().show(layer, views));
    return Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art);
}

// How far movida moved each vertex of season1's, in units to the right, by what it is drawn with ("text" for a text).
std::map<std::string, std::set<long>> MovedInMovida(Client::CastleSiege::CastleLayer layer,
                                                    const Client::CastleSiege::CastleViews& views)
{
    const auto plain = VerticesIn(std::string(Client::Gui::Season1Skin), layer, views);
    const auto moved = VerticesIn("movida", layer, views);
    std::map<std::string, std::set<long>> by;
    EXPECT_EQ(plain.size(), moved.size());
    for (std::size_t i = 0; i < plain.size() && i < moved.size(); ++i)
    {
        const float across = std::bit_cast<float>(moved[i].bits[0]) - std::bit_cast<float>(plain[i].bits[0]);
        const std::string drawn = moved[i].texture.starts_with("text") ? "text" : moved[i].texture;
        by[drawn].insert(std::lround(across / 1.6f));
    }
    return by;
}

// One rule moves a button and its arrow, a tab and its text, and the close button and its help.
TEST(Season1CastleTest, ASkinMovesAButtonWithItsArrowAndTheCloseButtonWithItsHelp)
{
    Client::CastleSiege::CastleHuntView view;
    view.mode = "administrador";
    view.buttons = {ShownButton("", Client::Render::Text::FontKind::Normal),
                    ShownButton("", Client::Render::Text::FontKind::Normal),
                    ShownButton("", Client::Render::Text::FontKind::Normal),
                    ShownButton("", Client::Render::Text::FontKind::Normal)};
    view.closeHelp = {.shown = true, .text = "close help"};
    const auto moved = MovedInMovida(Client::CastleSiege::CastleLayer::Hunt, {.hunt = &view});
    // The arrows are drawn with the cursor's art: "+" 30 units left and "-" 30 right.
    const std::string arrow =
        Client::Tests::BarArt(Client::Tests::RepoDataDir(), Client::Tests::CastleArtSlots).FileOf(0x09);
    EXPECT_EQ(moved.at(arrow), (std::set<long>{-30, 30}));
    EXPECT_EQ(moved.at("text"), (std::set<long>{45}));
}

TEST(Season1CastleTest, ASkinMovesATabWithItsText)
{
    Client::CastleSiege::CastleRegistrationView view;
    view.page = "estado";
    view.tabs = {{{.label = {.text = "first tab"}, .kind = "elegida"},
                  {.label = {}, .kind = "normal"},
                  {.label = {}, .kind = "normal"}}};
    const auto moved = MovedInMovida(Client::CastleSiege::CastleLayer::Registration, {.registration = &view});
    // Only the first tab moves, 10 units left: its text with it.
    EXPECT_EQ(moved.at("text"), (std::set<long>{-10}));
}
} // namespace
