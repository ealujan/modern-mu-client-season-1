#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SiegeRig.h"
#include "support/SiegeScenes.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The example skin's castle battle: the catapult's and the gate's windows, the minimap, the battle skill, the clock and
// who holds the switches. Every zone of season1's is where the skin draws its thing, and no text leaves its place or is
// over another, at every size of the window and of the interface.
namespace Client::GameGui
{
namespace
{
using CastleSiege::SiegeLayer;
using CastleSiege::SiegeViews;
using Tests::SiegeRig;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr std::array<Core::PixelSize, 4> Screens{{Xga, {1280, 720}, FullHd, {2560, 1440}}};
constexpr std::array<int, 4> Percents{75, 100, 150, 200};
constexpr int PanelLeft = 489;
constexpr int PanelTop = 259;
constexpr float BarTop = 432.0f;
// Where the game puts the foot of the skill's tooltip, by the icon (0x652c90).
constexpr float TooltipBottom = 99.0f;
// The foot of the status icons, which are at the screen's top (estados.rml): at 4:3 the two canvases are one.
constexpr float StatusIconsBottom = 27.0f;
constexpr int Orders = 7;

std::string Longer(const std::string& text)
{
    return text.empty() ? text : text + " " + text.substr(0, text.size() * 2 / 5);
}

CastleSiege::SiegeWeaponView Catapult(int mode, std::size_t chosen)
{
    const bool attack = mode == 1;
    CastleSiege::SiegeWeaponView view;
    view.mode = mode;
    view.title = attack ? "Catapulta del equipo de ataque" : "Catapulta del equipo de defensa";
    view.notes = {"Lugar para el ataque", "Seleccione el botón y pulse", "Disparar"};
    const std::vector<std::string> places =
        attack ? std::vector<std::string>{"Puerta del castillo 1", "Puerta del castillo 2", "Puerta del castillo 3",
                                          "Patio delantero"}
               : std::vector<std::string>{"Patio delantero 1", "Patio delantero 2", "Puente"};
    for (std::size_t place = 0; place < places.size(); ++place)
        view.choices.push_back({.label = places[place], .kind = place == chosen ? "elegida" : "normal"});
    view.actionOn = chosen < places.size();
    return view;
}

CastleSiege::SiegeGateView Lever()
{
    CastleSiege::SiegeGateView view;
    view.shown = true;
    view.title = "Llave de la Puerta del Castillo ";
    view.notes = {"Sirve para abrir y cerrar ", "el portón delantero del castillo",
                  "CUIDADO, puede beneficiar a su enemigo"};
    view.action = "Abierto";
    return view;
}

CastleSiege::SiegeWeaponView Longer(CastleSiege::SiegeWeaponView view)
{
    for (std::string* text : {&view.title, &view.notes[0], &view.notes[1], &view.notes[2]})
        *text = Longer(*text);
    for (CastleSiege::SiegeChoiceView& choice : view.choices)
        choice.label = Longer(choice.label);
    return view;
}

CastleSiege::SiegeGateView Longer(CastleSiege::SiegeGateView view)
{
    for (std::string* text : {&view.title, &view.notes[0], &view.notes[1], &view.notes[2], &view.action})
        *text = Longer(*text);
    return view;
}

CastleSiege::SiegeSkillView Skill(bool enough)
{
    CastleSiege::SiegeSkillView view;
    view.shown = true;
    view.enough = enough;
    view.iconCell = 11;
    view.points = enough ? 255 : 0;
    view.cost = enough ? 100 : 4;
    view.up = "normal";
    view.down = "apretada";
    view.help = {.shown = true,
                 .text = "La habilidad sólo puede ser cambiada durante la guerra de gremios o Castle Siege"};
    return view;
}

// The minimap of a commander with the order `chosen` (from 1), its menu open, or of who does not command.
CastleSiege::SiegePanelView Minimap(int chosen, bool commander = true)
{
    CastleSiege::SiegePanelView view;
    view.shown = true;
    view.x = PanelLeft;
    view.y = PanelTop;
    view.du = view.dv = 0.5f;
    view.dots = {{.left = 60, .top = 60, .kind = "amigo"},
                 {.left = 80, .top = 60, .kind = "enemigo"},
                 {.left = 64, .top = 64, .kind = "heroe"}};
    view.heroLeft = view.heroTop = 64;
    view.members = {{.left = 20, .top = 20, .kind = "miembro-1"}};
    view.marks = {{.left = 40, .top = 90, .number = 3, .order = 1, .width = 11.0f, .height = 11.0f}};
    view.commander = commander;
    for (std::size_t row = 0; row < view.rows.size(); ++row)
        view.rows[row] = {.number = static_cast<int>(row) + 1, .chosen = static_cast<int>(row) + 1 == chosen};
    view.menuShown = commander && chosen > 0;
    view.menuTop = CastleSiege::SiegeMenuTop(chosen);
    return view;
}

Box BoxOf(const Ui::Rect& rect)
{
    return {static_cast<float>(rect.x), static_cast<float>(rect.y), static_cast<float>(rect.x + rect.width),
            static_cast<float>(rect.y + rect.height)};
}

bool HasArtOn(const DrawnWindow& drawn, const Box& zone, float around = 0.0f)
{
    const Box place{zone.left - around, zone.top - around, zone.right + around, zone.bottom + around};
    return std::ranges::any_of(drawn.art,
                               [&place](const DrawnPiece& piece) { return AreNear(piece.box, place, HalfAPixel); });
}

class ExampleSiegeTest : public ::testing::Test
{
protected:
    ExampleSiegeTest()
    {
        const Tests::BarArt game(Tests::RepoDataDir(), Tests::SiegeArtSlots);
        for (const Data::Textures::LoadedTexture& art : game.Loaded())
            m_art.push_back(art.texture);
    }

    [[nodiscard]] DrawnWindow Draw(SiegeRig& rig, SiegeLayer layer, const SiegeViews& views) const
    {
        rig.documents.list.ClearCommands();
        EXPECT_TRUE(rig.Show(layer, views));
        return ReadTheList(rig.documents, rig.Canvas(layer), {}, m_art);
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

// What a layer shows, for the tests that go through them all.
struct Layers
{
    CastleSiege::SiegeWeaponView attack = Catapult(1, 1);
    CastleSiege::SiegeWeaponView defense = Catapult(2, 9);
    CastleSiege::SiegeGateView gate = Lever();
    CastleSiege::SiegeSkillView skill = Skill(false);
    CastleSiege::SiegePanelView panel = Minimap(3);
    CastleSiege::SiegeClockView clock{.shown = true, .dot = true, .x = 243, .y = 400, .hours = 1, .minutes = 5};
    CastleSiege::SwitchHoldersView holders{
        .lines = {{{.shown = true, .text = "1 / Teros / Ceibo"}, {.shown = true, .text = "2 / Leones"}}}};

    [[nodiscard]] std::vector<std::pair<SiegeLayer, SiegeViews>> All() const
    {
        return {{SiegeLayer::Weapon, {.weapon = &attack}},  {SiegeLayer::Weapon, {.weapon = &defense}},
                {SiegeLayer::Gate, {.gate = &gate}},        {SiegeLayer::Skill, {.skill = &skill}},
                {SiegeLayer::SkillHelp, {.skill = &skill}}, {SiegeLayer::Panel, {.panel = &panel}},
                {SiegeLayer::Clock, {.clock = &clock}},     {SiegeLayer::SwitchHolders, {.holders = &holders}}};
    }
};

// None of the seven has art of the game's, the gate's picture included.
TEST_F(ExampleSiegeTest, EachDocumentIsWhollyTheExamples)
{
    SiegeRig rig(Xga, nullptr, std::string(Example));
    ASSERT_NE(rig.windows, nullptr);
    const Layers layers;
    for (const auto& [layer, views] : layers.All())
        ASSERT_TRUE(rig.Show(layer, views));
    Tests::ExpectNoWarning(rig.documents.sink);
    const std::vector<Gui::GuiWindowFiles> windows = rig.documents.host->OpenFiles();
    ASSERT_EQ(windows.size(), 7u);
    const auto isTheExamples = [](const std::string& file) { return file.starts_with("skins/ejemplo/"); };
    for (const Gui::GuiWindowFiles& window : windows)
    {
        EXPECT_FALSE(window.fellBack);
        EXPECT_TRUE(std::ranges::all_of(window.skinFiles, isTheExamples));
        for (const std::string& file : window.art)
            EXPECT_TRUE(isTheExamples(file)) << file;
    }
}

// The gate is seen from the front as it is now: closed, or open with the courtyard behind.
TEST_F(ExampleSiegeTest, TheGateIsSeenClosedOrOpen)
{
    constexpr std::string_view Closed = "skins/ejemplo/asedio-puerta-cerrada.png";
    constexpr std::string_view Open = "skins/ejemplo/asedio-puerta-abierta.png";
    for (const bool opened : {false, true})
    {
        SCOPED_TRACE(opened);
        SiegeRig rig(Xga, nullptr, std::string(Example));
        CastleSiege::SiegeGateView gate = Lever();
        gate.opened = opened;
        ASSERT_TRUE(rig.Show(SiegeLayer::Gate, {.gate = &gate}));
        std::vector<std::string> art;
        for (const Gui::GuiWindowFiles& window : rig.documents.host->OpenFiles())
            art.insert(art.end(), window.art.begin(), window.art.end());
        EXPECT_EQ(std::ranges::count(art, Closed), opened ? 0 : 1);
        EXPECT_EQ(std::ranges::count(art, Open), opened ? 1 : 0);
    }
}

// Half of the map fills the place of the whole one, so near it has a picture with twice the detail.
TEST_F(ExampleSiegeTest, TheMapHasMoreDetailFromNear)
{
    constexpr std::string_view Far = "skins/ejemplo/asedio-mapa.png";
    constexpr std::string_view Near = "skins/ejemplo/asedio-mapa-cerca.png";
    for (const int zoom : {1, 2})
    {
        SCOPED_TRACE(zoom);
        SiegeRig rig(Xga, nullptr, std::string(Example));
        CastleSiege::SiegePanelView panel = Minimap(0);
        panel.zoom = zoom;
        panel.du = panel.dv = static_cast<float>(zoom) * 0.5f;
        ASSERT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &panel}));
        std::vector<std::string> art;
        for (const Gui::GuiWindowFiles& window : rig.documents.host->OpenFiles())
            art.insert(art.end(), window.art.begin(), window.art.end());
        EXPECT_EQ(std::ranges::count(art, Near), zoom == 1 ? 1 : 0);
        EXPECT_EQ(std::ranges::count(art, Far), zoom == 1 ? 0 : 1);
    }
}

// The game goes from 100 to 110 before it starts again at 50 (0x40f81a), and more than all of a color is another one.
TEST_F(ExampleSiegeTest, AtMoreThanAHundredPercentTheMinimapKeepsItsColors)
{
    SiegeRig rig(Xga, nullptr, std::string(Example));
    const auto colorsAt = [&rig](int percent)
    {
        CastleSiege::SiegePanelView panel = Minimap(3);
        panel.percent = percent;
        panel.alpha = static_cast<float>(percent) / 100.0f;
        rig.documents.list.ClearCommands();
        EXPECT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &panel}));
        std::vector<glm::vec4> colors;
        for (const Tests::GuiPiece& piece : Tests::PiecesOf(rig.documents.list))
            for (const Render::GuiVertex& vertex : piece.vertices)
                colors.push_back(glm::min(vertex.color, glm::vec4(1.0f)));
        return colors;
    };
    const std::vector<glm::vec4> whole = colorsAt(100);
    EXPECT_FALSE(whole.empty());
    EXPECT_EQ(colorsAt(110), whole);
}

TEST_F(ExampleSiegeTest, EveryZoneOfSeason1sIsThere)
{
    struct Zone
    {
        std::string_view name;
        int count = 0;
    };
    constexpr std::array<Zone, 17> Zones{{{"ventana"},
                                          {"arma", 4},
                                          {"accion"},
                                          {"accion-clic"},
                                          {"cerrar"},
                                          {"barra"},
                                          {"icono"},
                                          {"subir"},
                                          {"bajar"},
                                          {"ayuda"},
                                          {"panel"},
                                          {"mapa"},
                                          {"zoom"},
                                          {"opacidad"},
                                          {"fila", Orders},
                                          {"orden", 3},
                                          {"opacidad-clic"}}};
    // One rig at a time: RmlUi has one state per process.
    const auto zonesOf = [&](const std::string& skin)
    {
        std::vector<std::string> found;
        SiegeRig rig(Xga, nullptr, skin);
        const Layers layers;
        for (std::size_t state = 0; const auto& [layer, views] : layers.All())
        {
            EXPECT_TRUE(rig.Show(layer, views));
            for (const Zone& zone : Zones)
            {
                for (int index = zone.count == 0 ? -1 : 0; index < zone.count; ++index)
                {
                    if (rig.windows->Zone(layer, zone.name, index).has_value())
                        found.push_back(std::format("state {}: {} {}", state, zone.name, index));
                }
            }
            ++state;
        }
        return found;
    };
    const std::vector<std::string> season1 = zonesOf("season1");
    EXPECT_FALSE(season1.empty());
    EXPECT_EQ(zonesOf(std::string(Example)), season1);
}

// Each place's button is over its zone, filled when it is the chosen one, and its name is inside it, in any language.
TEST_F(ExampleSiegeTest, ThePlacesOfTheCatapultHaveTheirNamesInside)
{
    constexpr float Light = 5.0f;
    for (const Core::PixelSize screen : Screens)
    {
        for (const int percent : Percents)
        {
            const Tests::ScopedInterfaceScale scale(percent);
            SiegeRig rig(screen, nullptr, std::string(Example));
            for (const int mode : {1, 2})
            {
                for (const CastleSiege::SiegeWeaponView& view : {Catapult(mode, 1), Longer(Catapult(mode, 1))})
                {
                    SCOPED_TRACE(std::format("mode {} on {} at {} %", mode, screen.width, percent));
                    const DrawnWindow drawn = Draw(rig, SiegeLayer::Weapon, {.weapon = &view});
                    std::vector<Box> places;
                    for (int index = 0; index < static_cast<int>(view.choices.size()); ++index)
                    {
                        const std::optional<Ui::Rect> zone = rig.windows->Zone(SiegeLayer::Weapon, "arma", index);
                        ASSERT_TRUE(zone.has_value());
                        const Box place = BoxOf(*zone);
                        places.push_back(place);
                        EXPECT_TRUE(HasArtOn(drawn, place));
                        EXPECT_EQ(HasArtOn(drawn, place, Light), index == 1);
                        const std::vector<DrawnPiece> names = TextsIn(drawn, place);
                        ASSERT_FALSE(names.empty());
                        for (const DrawnPiece& name : names)
                            EXPECT_TRUE(IsInside(name.seen, place, 0.0f)) << ::testing::PrintToString(name.seen);
                    }
                    ExpectApartInside(places, {459.0f, 70.0f, 631.0f, 158.0f});
                }
            }
        }
    }
}

// The skins, with the catapult's shot drawn as while the mouse button is down on it: the document never asks for that,
// but the windows' sheet says how an off button looks then.
class WithThePressedShot final : public Gui::ISkinFiles
{
public:
    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> text = m_files.Read(path);
        constexpr std::string_view Shot = R"(class="accion boton")";
        if (text.has_value() && path.ends_with("asedio-arma.rml"))
        {
            const std::size_t at = text->find(Shot);
            EXPECT_NE(at, std::string::npos);
            if (at != std::string::npos)
                text->replace(at, Shot.size(), R"(class="accion boton apretado")");
        }
        return text;
    }
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }
    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    Gui::FolderSkinFiles m_files{InterfaceRoot()};
};

TEST_F(ExampleSiegeTest, AnOffShotIsNotPressed)
{
    const WithThePressedShot pressedFiles;
    const auto platesOf = [this](const Gui::ISkinFiles* files, bool on)
    {
        SiegeRig rig(FullHd, files, std::string(Example));
        CastleSiege::SiegeWeaponView view = Catapult(1, 1);
        view.actionOn = on;
        const DrawnWindow drawn = Draw(rig, SiegeLayer::Weapon, {.weapon = &view});
        // Which of the art each one is: a slot's number says nothing between two hosts.
        std::vector<std::ptrdiff_t> plates;
        const Box shot = BoxOf(rig.windows->Zone(SiegeLayer::Weapon, "accion", -1).value_or(Ui::Rect{}));
        for (const DrawnPiece& art : drawn.art)
        {
            if (!art.texture.has_value() || !AreNear(art.box, shot, HalfAPixel))
                continue;
            const auto drawnOne = rig.documents.store.Find(*art.texture);
            if (!drawnOne.has_value())
                continue;
            const auto picture = std::ranges::find_if(m_art, [&drawnOne](const Data::Textures::Texture& one)
                                                      { return IsThePicture(drawnOne->texture, one); });
            EXPECT_NE(picture, m_art.end());
            plates.push_back(picture - m_art.begin());
        }
        EXPECT_FALSE(plates.empty());
        return plates;
    };
    EXPECT_EQ(platesOf(&pressedFiles, false), platesOf(nullptr, false));
    // The same button, on, does show that it is pressed.
    EXPECT_NE(platesOf(&pressedFiles, true), platesOf(nullptr, true));
}

// The windows are the inventory's: the same corner and width, a button as tall, and the cross in its place.
TEST_F(ExampleSiegeTest, TheWindowsButtonsAreWhereTheGameClicks)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SiegeRig rig(screen, nullptr, std::string(Example));
        const Layers layers;
        for (const auto& [layer, views, height, action] :
             {std::tuple{SiegeLayer::Weapon, SiegeViews{.weapon = &layers.attack}, 200, 166},
              std::tuple{SiegeLayer::Gate, SiegeViews{.gate = &layers.gate}, 251, 217}})
        {
            const DrawnWindow drawn = Draw(rig, layer, views);
            const Ui::Rect button{459, action, 172, 20};
            EXPECT_EQ(rig.windows->Zone(layer, "ventana", -1), (Ui::Rect{450, 0, 190, height}));
            EXPECT_EQ(rig.windows->Zone(layer, "accion", -1), button);
            EXPECT_EQ(rig.windows->Zone(layer, "accion-clic", -1), button);
            EXPECT_EQ(rig.windows->Zone(layer, "cerrar", -1), (Ui::Rect{613, 5, 19, 19}));
            EXPECT_TRUE(HasArtOn(drawn, BoxOf(button)));
            EXPECT_NE(ArtOn(drawn, BoxOf(Ui::Rect{613, 5, 19, 19})), nullptr);
        }
    }
}

// No text leaves the gold edge nor crosses another, also when each is longer.
TEST_F(ExampleSiegeTest, TheWindowsTextsAreWhole)
{
    for (const Core::PixelSize screen : Screens)
    {
        for (const int percent : Percents)
        {
            const Tests::ScopedInterfaceScale scale(percent);
            SiegeRig rig(screen, nullptr, std::string(Example));
            for (const CastleSiege::SiegeWeaponView& view : {Catapult(1, 1), Longer(Catapult(1, 1)), Catapult(2, 9)})
            {
                SCOPED_TRACE(std::format("catapult on {} at {} %", screen.width, percent));
                const DrawnWindow drawn = Draw(rig, SiegeLayer::Weapon, {.weapon = &view});
                for (const DrawnPiece& text : drawn.texts)
                    EXPECT_TRUE(IsInside(text.seen, {458.0f, 4.0f, 632.0f, 195.0f}, 0.0f))
                        << ::testing::PrintToString(text.seen);
                ExpectTextsApart(drawn);
            }
            for (const CastleSiege::SiegeGateView& view : {Lever(), Longer(Lever())})
            {
                SCOPED_TRACE(std::format("gate on {} at {} %", screen.width, percent));
                const DrawnWindow drawn = Draw(rig, SiegeLayer::Gate, {.gate = &view});
                for (const DrawnPiece& text : drawn.texts)
                    EXPECT_TRUE(IsInside(text.seen, {458.0f, 4.0f, 632.0f, 246.0f}, 0.0f))
                        << ::testing::PrintToString(text.seen);
                ExpectTextsApart(drawn);
            }
            Tests::ExpectNoWarning(rig.documents.sink);
        }
    }
}

// The shot has a name although the installation's text for it is empty.
TEST_F(ExampleSiegeTest, TheShotSaysWhatItDoes)
{
    SiegeRig rig(FullHd, nullptr, std::string(Example));
    CastleSiege::SiegeWeaponView view = Catapult(1, 9);
    for (const std::string_view action : {"", "Fuego"})
    {
        view.action = action;
        const DrawnWindow drawn = Draw(rig, SiegeLayer::Weapon, {.weapon = &view});
        const std::vector<DrawnPiece> names = TextsIn(drawn, {459.0f, 166.0f, 631.0f, 186.0f});
        ASSERT_EQ(names.size(), 1u);
        EXPECT_EQ(names[0].glyphs, action.empty() ? 8u : 5u);
    }
}

// The skill's plate: the bar's painting of the skill, and its numbers clear of the icon and of the arrows.
TEST_F(ExampleSiegeTest, TheSkillsNumbersAreBetweenItsIconAndItsArrows)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SiegeRig rig(screen, nullptr, std::string(Example));
        for (const bool enough : {false, true})
        {
            const CastleSiege::SiegeSkillView view = Skill(enough);
            const DrawnWindow drawn = Draw(rig, SiegeLayer::Skill, {.skill = &view});
            const auto zone = [&rig](std::string_view name)
            { return BoxOf(rig.windows->Zone(SiegeLayer::Skill, name, -1).value_or(Ui::Rect{})); };
            const std::array<Box, 3> parts{zone("icono"), zone("subir"), zone("bajar")};
            const Box plate = zone("barra");
            ExpectApartInside(parts, plate);
            EXPECT_GE(plate.top, StatusIconsBottom);
            EXPECT_TRUE(HasArtOn(drawn, parts[0]));
            EXPECT_TRUE(HasArtOn(drawn, parts[1]));
            EXPECT_TRUE(HasArtOn(drawn, parts[2]));
            ASSERT_FALSE(drawn.texts.empty());
            for (const DrawnPiece& number : drawn.texts)
                EXPECT_TRUE(IsInside(number.seen, {parts[0].right, plate.top, parts[1].left, plate.bottom}, 0.0f))
                    << ::testing::PrintToString(number.seen);
            const DrawnWindow help = Draw(rig, SiegeLayer::SkillHelp, {.skill = &view});
            for (const DrawnPiece& text : help.texts)
                EXPECT_TRUE(IsInside(text.seen, {0.0f, TooltipBottom, 200.0f, 136.0f}, 0.0f));
        }
    }
}

// The clock is a tab in the middle of the bar, on its top edge.
TEST_F(ExampleSiegeTest, TheClockStandsOnTheBar)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SiegeRig rig(screen, nullptr, std::string(Example));
        for (const int hours : {1, 23})
        {
            const CastleSiege::SiegeClockView view{
                .shown = true, .dot = true, .x = 243, .y = 400, .hours = hours, .minutes = 5};
            const DrawnWindow drawn = Draw(rig, SiegeLayer::Clock, {.clock = &view});
            ASSERT_EQ(drawn.flats.size(), 1u);
            const Box& plate = drawn.flats[0].box;
            EXPECT_NEAR(MiddleOf(plate).x, 320.0f, HalfAPixel);
            EXPECT_NEAR(plate.bottom, BarTop + 1.0f, 1.0f);
            ASSERT_EQ(drawn.texts.size(), 3u) << "the hours, the colon and the minutes";
            for (const DrawnPiece& text : drawn.texts)
                EXPECT_TRUE(IsInside(text.seen, plate, 0.0f));
            EXPECT_EQ(drawn.texts[2].glyphs, 2u) << "05";
            ExpectTextsApart(drawn);
        }
    }
}

// Who holds the switches is in one plate that is as wide as its longest row.
TEST_F(ExampleSiegeTest, TheSwitchesHoldersAreInTheirPlate)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SiegeRig rig(screen, nullptr, std::string(Example));
        CastleSiege::SwitchHoldersView view;
        EXPECT_TRUE(Draw(rig, SiegeLayer::SwitchHolders, {.holders = &view}).texts.empty());
        view.lines = {{{.shown = true, .text = "Interruptor de la Corona1 / Teros123 / Jacaranda1"},
                       {.shown = true, .text = "2 / Leones"}}};
        const DrawnWindow drawn = Draw(rig, SiegeLayer::SwitchHolders, {.holders = &view});
        ASSERT_EQ(drawn.flats.size(), 1u);
        ASSERT_EQ(drawn.texts.size(), 3u) << "the heading and the two";
        for (const DrawnPiece& text : drawn.texts)
            EXPECT_TRUE(IsInside(text.seen, drawn.flats[0].box, 0.0f));
        ExpectTextsApart(drawn);
    }
}

// The map keeps its scale; what is drawn is inside the panel's zone, and the game's clicks are on their drawings.
TEST_F(ExampleSiegeTest, TheMinimapsZonesAreOnTheirDrawings)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SiegeRig rig(screen, nullptr, std::string(Example));
        for (const int chosen : {1, 3, 7})
        {
            SCOPED_TRACE(chosen);
            const CastleSiege::SiegePanelView view = Minimap(chosen);
            const DrawnWindow drawn = Draw(rig, SiegeLayer::Panel, {.panel = &view});
            const auto zone = [&rig](std::string_view name, int index = -1)
            { return BoxOf(rig.windows->Zone(SiegeLayer::Panel, name, index).value_or(Ui::Rect{})); };
            const Box panel = zone("panel");
            EXPECT_TRUE(IsInside(panel, {0.0f, 0.0f, 640.0f, BarTop}, 0.0f));
            const Box map = zone("mapa");
            EXPECT_FLOAT_EQ(map.Width(), 128.0f);
            EXPECT_FLOAT_EQ(map.Height(), 128.0f);
            EXPECT_TRUE(HasArtOn(drawn, map));
            std::vector<Box> buttons{map, zone("zoom"), zone("opacidad")};
            for (int row = 0; row < Orders; ++row)
                buttons.push_back(zone("fila", row));
            ExpectApartInside(buttons, panel);
            EXPECT_TRUE(HasArtOn(drawn, buttons[1]));
            for (std::size_t row = 3; row < buttons.size(); ++row)
            {
                EXPECT_TRUE(HasArtOn(drawn, buttons[row]));
                EXPECT_EQ(TextsIn(drawn, buttons[row]).size(), 1u);
            }
            const std::array<Box, 3> menu{zone("orden", 0), zone("orden", 1), zone("orden", 2)};
            ExpectApartInside(menu, map);
            for (const Box& order : menu)
                EXPECT_TRUE(HasArtOn(drawn, order));
            const Box& row = buttons[static_cast<std::size_t>(chosen) + 2];
            EXPECT_LE(menu[0].top, row.top);
            EXPECT_GE(menu[2].bottom, row.bottom - 1.0f);
        }
    }
}

// The pictures of who is on the map (puntos.py).
constexpr std::string_view Bead = "asedio-punto.png";
constexpr std::string_view GuildBead = "asedio-punto-clan.png";
constexpr std::string_view Medallion = "asedio-heroe.png";
constexpr std::string_view Look = "asedio-heroe-rumbo.png";
constexpr std::string_view Ring = "asedio-heroe-onda.png";

// The meshes that drew one of the example's pictures.
std::vector<Tests::GuiPiece> PiecesWith(const SiegeRig& rig, std::string_view picture)
{
    const std::optional<Data::Textures::Texture> art = ExampleArtOf(ExampleRoot() / picture);
    std::vector<Tests::GuiPiece> pieces = Tests::PiecesOf(rig.documents.list);
    std::erase_if(pieces,
                  [&](const Tests::GuiPiece& piece)
                  {
                      const auto drawn =
                          piece.command.texture ? rig.documents.store.Find(*piece.command.texture) : std::nullopt;
                      return !art || !drawn || !IsThePicture(drawn->texture, *art);
                  });
    return pieces;
}

// One time that a document drew a picture: its four corners in the canvas's units, in the order of the art's own top
// left, bottom left, bottom right and top right.
struct Stamp
{
    std::array<glm::vec2, 4> corners{};
    glm::vec4 colour{};

    [[nodiscard]] glm::vec2 Centre() const
    {
        return (corners[0] + corners[2]) * 0.5f;
    }
    // Where the art's top looks: (0, -1) is up.
    [[nodiscard]] glm::vec2 Up() const
    {
        return glm::normalize((corners[0] + corners[3]) * 0.5f - Centre());
    }
};

// Each time that the panel drew `picture`.
std::vector<Stamp> StampsOf(const SiegeRig& rig, std::string_view picture)
{
    // A quad is two triangles, of its corners 0, 1, 2 and 0, 2, 3.
    constexpr std::size_t QuadVertices = 6;
    constexpr std::array<std::size_t, 4> Corners{0, 1, 2, 5};
    std::vector<Stamp> stamps;
    const Render::CanvasTransform canvas = rig.Canvas(SiegeLayer::Panel);
    for (const Tests::GuiPiece& piece : PiecesWith(rig, picture))
    {
        const float down =
            Render::UsesSpriteSpace(piece.command.blend) ? static_cast<float>(rig.documents.screenOf.height) : 0.0f;
        for (std::size_t first = 0; first + QuadVertices <= piece.vertices.size(); first += QuadVertices)
        {
            Stamp& stamp = stamps.emplace_back();
            stamp.colour = piece.vertices[first].color;
            for (std::size_t corner = 0; corner < Corners.size(); ++corner)
                stamp.corners[corner] = canvas.ToReference(piece.vertices[first + Corners[corner]].position +
                                                           piece.command.translation + glm::vec2(0.0f, down));
        }
    }
    return stamps;
}

// The middle of the game's dot of 3 x 3 with its corner at (left, top) of the map.
glm::vec2 MiddleOf(const Box& map, int left, int top)
{
    constexpr float Half = 1.5f;
    return {map.left + static_cast<float>(left) + Half, map.top + static_cast<float>(top) + Half};
}

Box MapOf(const SiegeRig& rig)
{
    return BoxOf(rig.windows->Zone(SiegeLayer::Panel, "mapa", -1).value_or(Ui::Rect{}));
}

// A kind of dot of the minimap and its colour in the skin.
struct DotKind
{
    std::string_view name;
    glm::vec3 colour;
};
constexpr std::array<DotKind, 9> DotKinds{{{"neutral", {0.72f, 0.7f, 0.64f}},
                                           {"amigo", {0.42f, 0.85f, 0.45f}},
                                           {"enemigo", {0.94f, 0.3f, 0.24f}},
                                           {"npc", {0.78f, 0.5f, 1.0f}},
                                           {"heroe", {1.0f, 0.83f, 0.42f}},
                                           {"miembro", {0.42f, 0.85f, 0.45f}},
                                           {"miembro-1", {0.35f, 0.82f, 0.88f}},
                                           {"miembro-2", {1.0f, 0.62f, 0.25f}},
                                           {"miembro-sin-color", {1.0f, 1.0f, 1.0f}}}};

// A dot of each kind, in a row at `top` of the map.
std::vector<CastleSiege::SiegeDotView> ADotOfEachKind(int top)
{
    std::vector<CastleSiege::SiegeDotView> dots;
    for (std::size_t kind = 0; kind < DotKinds.size(); ++kind)
        dots.push_back({.left = 8 + 10 * static_cast<int>(kind), .top = top, .kind = std::string(DotKinds[kind].name)});
    return dots;
}

// Each one on the map is a bead around the game's dot, of its kind's colour: friends green, enemies red. The guild's
// are another picture, and the hero's own bead is not seen under the medallion.
TEST_F(ExampleSiegeTest, TheMinimapsBeadsAreOfTheirKindsColours)
{
    constexpr std::size_t Hero = 4;
    for (const Core::PixelSize screen : Screens)
    {
        SiegeRig rig(screen, nullptr, std::string(Example));
        CastleSiege::SiegePanelView view = Minimap(0);
        view.dots = ADotOfEachKind(30);
        view.members = ADotOfEachKind(60);
        ASSERT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &view}));
        const Box map = MapOf(rig);
        for (const auto& [dots, picture] : {std::pair(&view.dots, Bead), std::pair(&view.members, GuildBead)})
        {
            const std::vector<Stamp> beads = StampsOf(rig, picture);
            ASSERT_EQ(beads.size(), DotKinds.size());
            for (std::size_t kind = 0; kind < DotKinds.size(); ++kind)
            {
                const CastleSiege::SiegeDotView& dot = (*dots)[kind];
                SCOPED_TRACE(std::format("{} {} {}", screen.width, dot.kind, dot.top));
                EXPECT_LT(glm::distance(beads[kind].Centre(), MiddleOf(map, dot.left, dot.top)), HalfAPixel);
                const bool unseen = kind == Hero && picture == Bead;
                EXPECT_EQ(beads[kind].colour.a, unseen ? 0.0f : 1.0f);
                for (int channel = 0; channel < 3; ++channel)
                    EXPECT_NEAR(beads[kind].colour[channel], unseen ? 0.0f : DotKinds[kind].colour[channel], 0.01f);
            }
        }
    }
}

// The hero is one medallion over everybody's bead, and its arrow turns with the hero.
TEST_F(ExampleSiegeTest, TheHerosMedallionLooksWhereTheHeroDoes)
{
    struct Turned
    {
        int turn = 0;
        glm::vec2 up{};
    };
    constexpr std::array<Turned, 4> Turns{
        {{0, {0.0f, -1.0f}}, {90, {-1.0f, 0.0f}}, {180, {0.0f, 1.0f}}, {270, {1.0f, 0.0f}}}};
    SiegeRig rig(FullHd, nullptr, std::string(Example));
    CastleSiege::SiegePanelView view = Minimap(0);
    view.heroLeft = 64;
    view.heroTop = 78;
    for (const auto& [turn, up] : Turns)
    {
        SCOPED_TRACE(turn);
        view.heroTurn = turn;
        rig.documents.list.ClearCommands();
        ASSERT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &view}));
        const glm::vec2 middle = MiddleOf(MapOf(rig), view.heroLeft, view.heroTop);
        for (const std::string_view picture : {Medallion, Look, Ring})
        {
            const std::vector<Stamp> stamps = StampsOf(rig, picture);
            ASSERT_EQ(stamps.size(), 1u) << picture;
            EXPECT_LT(glm::distance(stamps[0].Centre(), middle), HalfAPixel) << picture;
        }
        EXPECT_LT(glm::distance(StampsOf(rig, Look)[0].Up(), up), 0.01f);
    }
}

// The ring around the hero opens and goes out, and starts again.
TEST_F(ExampleSiegeTest, TheHerosRingOpensAndGoesOut)
{
    SiegeRig rig(FullHd, nullptr, std::string(Example));
    const CastleSiege::SiegePanelView view = Minimap(0);
    // RmlUi moves an animation a tenth of a second in a frame at most.
    const auto ringAfter = [&](int tenths)
    {
        for (int frame = 0; frame < tenths; ++frame)
        {
            rig.documents.clock.Advance(std::chrono::milliseconds(100));
            rig.documents.list.ClearCommands();
            EXPECT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &view}));
        }
        const std::vector<Stamp> stamps = StampsOf(rig, Ring);
        return stamps.empty() ? Stamp{} : stamps[0];
    };
    const auto widthOf = [](const Stamp& stamp) { return glm::distance(stamp.corners[0], stamp.corners[3]); };
    const Stamp early = ringAfter(3);
    const Stamp late = ringAfter(15);
    const Stamp again = ringAfter(12);
    EXPECT_GT(widthOf(late), widthOf(early));
    EXPECT_LT(late.colour.a, early.colour.a);
    EXPECT_LT(widthOf(again), widthOf(late));
    EXPECT_GT(again.colour.a, late.colour.a);
}

// The game also gives who is off the crop: nobody is drawn over the panel's border.
TEST_F(ExampleSiegeTest, NobodyIsDrawnOffTheMap)
{
    SiegeRig rig(FullHd, nullptr, std::string(Example));
    CastleSiege::SiegePanelView view = Minimap(0);
    view.dots = {{.left = -20, .top = 60, .kind = "enemigo"}, {.left = 127, .top = 140, .kind = "amigo"}};
    view.members = {{.left = 127, .top = 0, .kind = "miembro"}};
    view.heroLeft = 126;
    view.heroTop = 126;
    ASSERT_TRUE(rig.Show(SiegeLayer::Panel, {.panel = &view}));
    const Box map = MapOf(rig);
    for (const std::string_view picture : {Bead, GuildBead, Medallion, Look, Ring})
    {
        const std::vector<Tests::GuiPiece> pieces = PiecesWith(rig, picture);
        ASSERT_EQ(pieces.size(), 1u) << picture;
        EXPECT_TRUE(IsInside(PieceOn(pieces[0], rig.Canvas(SiegeLayer::Panel), FullHd).seen, map, HalfAPixel))
            << picture;
    }
}

// Who does not command has the map alone, and the panel's zone, which takes the world's clicks, is no wider.
TEST_F(ExampleSiegeTest, WithoutOrdersTheMinimapIsNarrower)
{
    SiegeRig rig(FullHd, nullptr, std::string(Example));
    const CastleSiege::SiegePanelView view = Minimap(0, false);
    const DrawnWindow drawn = Draw(rig, SiegeLayer::Panel, {.panel = &view});
    const std::optional<Ui::Rect> panel = rig.windows->Zone(SiegeLayer::Panel, "panel", -1);
    ASSERT_TRUE(panel.has_value());
    EXPECT_EQ(panel->x, PanelLeft + 18);
    for (const std::vector<DrawnPiece>* pieces : {&drawn.art, &drawn.texts, &drawn.flats})
    {
        for (const DrawnPiece& piece : *pieces)
            EXPECT_TRUE(IsInside(piece.seen, BoxOf(*panel), HalfAPixel)) << ::testing::PrintToString(piece.seen);
    }
}

// Every recorded state of the battle shows on the skin without a warning.
TEST_F(ExampleSiegeTest, EachRecordedStateShows)
{
    const std::vector<Tests::ShownSiege> states = Tests::ShownSiegeViews(Xga);
    SiegeRig rig(Xga, nullptr, std::string(Example));
    for (const Tests::ShownSiege& state : states)
    {
        SCOPED_TRACE(state.name);
        rig.documents.list.ClearCommands();
        rig.Show(state.drawn.shown);
        Tests::ExpectNoWarning(rig.documents.sink);
        ASSERT_FALSE(HasFailure());
    }
}
} // namespace
} // namespace Client::GameGui
