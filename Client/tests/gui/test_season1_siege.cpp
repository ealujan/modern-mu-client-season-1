#include "Assets/ArtSampling.h"
#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Terrain/WorldTerrain.h"
#include "Render/GuiDrawList.h"
#include "Render/Text/FontSet.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PortedBar.h"
#include "support/SiegeRig.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// season1's castle battle documents against the ported drawing (events Task 14): each recorded state of the controls,
// the skill bar, the clock, the holders and the minimap gives the quads the ported drawing gave, with the colors, the
// art and the blends, and leaves the batch as it left it (data/siege/quads.txt, events Task 11).
namespace
{
using Client::CastleSiege::SiegeLayer;
using Client::Core::PixelSize;
using Client::Tests::RecordedCase;
using Client::Tests::ShownSiege;
using Client::Ui::Rect;

void ExpectTheStatesOn(PixelSize screen)
{
    const std::filesystem::path data = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "siege";
    std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(data / "quads.txt");
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::SiegeArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    for (RecordedCase& one : recorded)
    {
        for (Client::Tests::DrawnVertex& vertex : one.vertices)
        {
            if (vertex.texture == Client::Tests::RecordedMapName)
                vertex.texture = art.FileOf(Client::Tests::SiegeMapSlot);
        }
    }
    const std::vector<ShownSiege> states = Client::Tests::ShownSiegeViews(screen);
    ASSERT_GT(states.size(), 100u);
    Client::Tests::SiegeRig rig(screen);
    ASSERT_NE(rig.windows, nullptr);
    for (const ShownSiege& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.name, screen.width, screen.height));
        const auto ported = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& one)
                                                 { return one.name == state.name && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        EXPECT_EQ(state.drawn.out, ported->handOff);
        rig.documents.list.ClearCommands();
        rig.Show(state.drawn.shown);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art), ported->vertices);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        ASSERT_FALSE(::testing::Test::HasFailure());
    }
}

TEST(Season1SiegeTest, EachStateDrawsAsThePortedPieceAt1024x768)
{
    ExpectTheStatesOn({1024, 768});
}

TEST(Season1SiegeTest, EachStateDrawsAsThePortedPieceAt1920x1080)
{
    ExpectTheStatesOn({1920, 1080});
}
// The weapon's window in `mode`, the gate's and the skill's bar, as much of each as has a zone.
Client::CastleSiege::SiegeWeaponView Weapon(int mode)
{
    Client::CastleSiege::SiegeWeaponView view;
    view.mode = mode;
    view.choices.resize(mode == 1 ? 4 : 3, {.label = {}, .kind = "normal"});
    return view;
}

Client::CastleSiege::SiegeGateView ShownGate()
{
    Client::CastleSiege::SiegeGateView view{};
    view.shown = true;
    return view;
}

// The zone `name` of the layer's document in `rig`, after it drew `views`.
std::optional<Rect> ZoneOf(Client::Tests::SiegeRig& rig, SiegeLayer layer, const Client::CastleSiege::SiegeViews& views,
                           std::string_view name, int index = -1)
{
    EXPECT_TRUE(rig.Show(layer, views));
    return rig.windows->Zone(layer, name, index);
}

// A full panel of `dots` actors, `members` and `marks`, with the commander's rows.
Client::CastleSiege::SiegePanelView Panel(std::size_t dots, std::size_t members, std::size_t marks)
{
    Client::CastleSiege::SiegePanelView view;
    view.shown = true;
    view.x = 489;
    view.y = 259;
    view.commander = true;
    view.dots.assign(dots, {.left = 10, .top = 10, .kind = "amigo"});
    view.members.assign(members, {.left = 20, .top = 20, .kind = "miembro"});
    view.marks.assign(marks, {.left = 30, .top = 30, .number = 1, .order = 1, .width = 11.0f, .height = 11.0f});
    return view;
}

TEST(Season1SiegeTest, EachZoneIsTheOriginalsBox)
{
    namespace Siege = Client::CastleSiege;
    Client::Tests::SiegeRig rig({1024, 768});
    for (const int mode : {1, 2})
    {
        const Siege::SiegeWeaponView weapon = Weapon(mode);
        const Siege::SiegeViews views{.weapon = &weapon};
        for (int index = 0; index < static_cast<int>(weapon.choices.size()); ++index)
            EXPECT_EQ(ZoneOf(rig, SiegeLayer::Weapon, views, "arma", index), Siege::SiegeChoiceBox(mode, index));
        EXPECT_EQ(ZoneOf(rig, SiegeLayer::Weapon, views, "ventana"), Siege::SiegeWindowBox);
        EXPECT_EQ(ZoneOf(rig, SiegeLayer::Weapon, views, "accion-clic"), Siege::SiegeWeaponActionBox);
        EXPECT_EQ(ZoneOf(rig, SiegeLayer::Weapon, views, "cerrar"), Siege::SiegeCloseBox);
    }
    const Siege::SiegeGateView gate = ShownGate();
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Gate, {.gate = &gate}, "ventana"), Siege::SiegeWindowBox);
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Gate, {.gate = &gate}, "accion-clic"), Siege::SiegeGateActionBox);
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Gate, {.gate = &gate}, "cerrar"), Siege::SiegeCloseBox);
    const Siege::SiegePanelView panel = []
    {
        Siege::SiegePanelView view = Panel(1, 0, 0);
        view.menuShown = true;
        view.menuTop = Siege::SiegeMenuTop(2);
        view.rows[1].chosen = true;
        return view;
    }();
    const Siege::SiegeViews map{.panel = &panel};
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Panel, map, "panel"), Siege::SiegePanelBox(489, 259));
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Panel, map, "mapa"), Siege::SiegeMapBox(489, 259));
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Panel, map, "zoom"), Siege::SiegeZoomBox(489, 259));
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Panel, map, "opacidad-clic"), Siege::SiegeOpacityBox(489, 259));
    for (int row = 0; row < 7; ++row)
        EXPECT_EQ(ZoneOf(rig, SiegeLayer::Panel, map, "fila", row), Siege::SiegeRowBox(489, 259, row));
    for (int command = 0; command < 3; ++command)
        EXPECT_EQ(ZoneOf(rig, SiegeLayer::Panel, map, "orden", command),
                  Siege::SiegeOrderBox(489, 259, panel.menuTop, command));
    Siege::SiegeSkillView skill{};
    skill.shown = true;
    skill.up = "normal";
    skill.down = "normal";
    const Siege::SiegeViews bar{.skill = &skill};
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Skill, bar, "barra"), Siege::SiegeBarBox);
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Skill, bar, "icono"), Siege::SiegeIconBox);
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Skill, bar, "subir"), Siege::SiegeUpBox);
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Skill, bar, "bajar"), Siege::SiegeDownBox);
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Skill, bar, "ayuda"), Siege::SiegeHelpBox);
}

TEST(Season1SiegeTest, AMovedActionMovesBothItsZones)
{
    const Client::Tests::GuiSkins files;
    Client::Tests::SiegeRig rig({1024, 768}, &files, "movida");
    const Client::CastleSiege::SiegeWeaponView weapon = Weapon(1);
    const Client::CastleSiege::SiegeViews armed{.weapon = &weapon};
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Weapon, armed, "accion"), (Rect{250, 305, 150, 48}));
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Weapon, armed, "accion-clic"), (Rect{250, 310, 150, 48}));
    const Client::CastleSiege::SiegeGateView gate = ShownGate();
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Gate, {.gate = &gate}, "accion"), (Rect{250, 305, 150, 48}));
    EXPECT_EQ(ZoneOf(rig, SiegeLayer::Gate, {.gate = &gate}, "accion-clic"), (Rect{250, 305, 213, 64}));
}

// The fonts a document asked for, showing the view on a host of its own.
std::set<std::string> FontsOf(SiegeLayer layer, const Client::CastleSiege::SiegeViews& views)
{
    Client::Tests::FontRecord fonts;
    Client::Tests::SiegeRig rig({1024, 768}, nullptr, std::string(Client::Gui::Season1Skin), fonts.Letters());
    EXPECT_TRUE(rig.Show(layer, views));
    return fonts.Drawn();
}

// The fonts the ported drawing used: neither the vertices nor the pixels of the fake letters tell one.
TEST(Season1SiegeTest, EachTextHasThePortedWindowsFont)
{
    using Client::Render::Text::FontKind;
    Client::CastleSiege::SiegeWeaponView weapon = Weapon(2);
    weapon.title = "title";
    weapon.notes = {"first note", "second note", "third note"};
    weapon.choices = {{.label = "choice", .kind = "normal"}};
    weapon.action = "action";
    weapon.font = FontKind::Bold;
    weapon.closeHelp = {.shown = true, .text = "close help"};
    EXPECT_EQ(FontsOf(SiegeLayer::Weapon, {.weapon = &weapon}),
              (std::set<std::string>{"bold: title", "bold: first note", "bold: second note", "bold: third note",
                                     "bold: choice", "bigbold: action", "normal: close help"}));
    // Mode 3 has no title: its notes and action take the font the frame left.
    Client::CastleSiege::SiegeWeaponView leftover = Weapon(3);
    leftover.notes = {"first note", "second note", "third note"};
    leftover.choices.clear();
    leftover.action = "action";
    leftover.font = FontKind::Normal;
    EXPECT_EQ(
        FontsOf(SiegeLayer::Weapon, {.weapon = &leftover}),
        (std::set<std::string>{"normal: first note", "normal: second note", "normal: third note", "bigbold: action"}));
    Client::CastleSiege::SiegeGateView gate = ShownGate();
    gate.title = "title";
    gate.notes = {"first note", "second note", "third note"};
    gate.action = "action";
    gate.closeHelp = {.shown = true, .text = "close help"};
    EXPECT_EQ(FontsOf(SiegeLayer::Gate, {.gate = &gate}),
              (std::set<std::string>{"bold: title", "bold: first note", "bold: second note", "bold: third note",
                                     "bigbold: action", "normal: close help"}));
    Client::CastleSiege::SiegeSkillView skill{};
    skill.help = {.shown = true, .text = "skill help"};
    EXPECT_EQ(FontsOf(SiegeLayer::SkillHelp, {.skill = &skill}), (std::set<std::string>{"normal: skill help"}));
    Client::CastleSiege::SwitchHoldersView holders;
    holders.lines = {{{.shown = true, .text = "first holder"}, {.shown = true, .text = "second holder"}}};
    EXPECT_EQ(FontsOf(SiegeLayer::SwitchHolders, {.holders = &holders}),
              (std::set<std::string>{"normal: first holder", "normal: second holder"}));
}

std::size_t QuadsOf(Client::Tests::SiegeRig& rig, const Client::CastleSiege::SiegePanelView& view)
{
    rig.documents.list.ClearCommands();
    EXPECT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &view}));
    std::size_t vertices = 0;
    for (const Client::Render::GuiDrawCommand& command : rig.documents.list.Commands())
        vertices += rig.documents.list.Vertices(command.mesh).size();
    return vertices / 6;
}

TEST(Season1SiegeTest, TheListsShrinkWithoutAWarning)
{
    Client::Tests::SiegeRig rig({1024, 768});
    const std::size_t full = QuadsOf(rig, Panel(399, 40, 7));
    const std::size_t few = QuadsOf(rig, Panel(3, 0, 0));
    // 396 actors' dots, 40 members' and the quads of the marks and the rows that the small field does not have.
    EXPECT_EQ(full - few, 450U);
    static_cast<void>(QuadsOf(rig, Panel(399, 40, 7)));
    Client::Tests::ExpectNoWarning(rig.documents.sink);
}

TEST(Season1SiegeTest, AResizedMapIsWarnedAboutOnceAndKeepsItsScale)
{
    const Client::Tests::GuiSkins files;
    Client::Tests::SiegeRig rig({1024, 768}, &files, "movida");
    const Client::CastleSiege::SiegePanelView view = Panel(1, 0, 0);
    for (int show = 0; show < 3; ++show)
        ASSERT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &view}));

    EXPECT_EQ(std::ranges::count_if(rig.documents.sink.lines, [](const std::string& line)
                                    { return line.find("\"mapa\" is 200 x 200") != std::string::npos; }),
              1);
}

// The terrain's loader uploads the two maps with the sampling the documents read them with. The bilinear pixels on both
// backends are held by test_siege_pixels' minimap states.
TEST(Season1SiegeTest, TheMapSamplesAsTheTerrainsLoader)
{
    const auto loaded = Client::Terrain::CastleSiegeTextures(30);
    ASSERT_EQ(loaded.size(), 2u);
    for (const Client::Terrain::WorldTileTexture& map : loaded)
    {
        const auto sampled = Client::Assets::SamplingOfArt(map.path);
        ASSERT_TRUE(sampled.has_value()) << map.path;
        EXPECT_TRUE(sampled->filter == map.sampling.filter && sampled->wrap == map.sampling.wrap) << map.path;
    }
}
} // namespace
