#include "CastleSiege/CastleWindowView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/SkinFiles.h"
#include "Kernel/WindowLayouts.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/CastleRig.h"
#include "support/CastleScenes.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's castle windows (the registration, the lord's and the hunting ground's): every state of their
// recording in the skin's own art and letters, the zones that season1 gives and no other, each control drawn where its
// zone is, every text of the game shown whole and over no other, and what tells one gate, one tab and one price from
// another.
namespace Client::GameGui
{
namespace
{
using CastleSiege::CastleButtonView;
using CastleSiege::CastleLayer;
using CastleSiege::CastleNpcView;
using CastleSiege::CastleSeniorView;
using Tests::ShownCastle;

// Where the windows stand: at the inventory's place and, the lord's shop, beside it.
constexpr Box Window{450.0f, 0.0f, 640.0f, 433.0f};
constexpr Box Beside{260.0f, 0.0f, 450.0f, 433.0f};
constexpr std::array<std::string_view, 3> Documents{"asedio-registro", "asedio-caza", "asedio-senior"};
constexpr Box Plan{465.0f, 79.0f, 625.0f, 244.0f};

const Box& WindowOf(const ShownCastle& state)
{
    return state.layer == CastleLayer::Senior && state.senior.page == "mezcla" ? Beside : Window;
}

Kernel::LayoutBox LayoutOf(const Ui::Rect& zone)
{
    return {zone.x, zone.y, zone.width, zone.height};
}

Box BoxOf(const Ui::Rect& zone)
{
    return GameGui::BoxOf(LayoutOf(zone));
}

// The three documents of a skin on a host of their own.
class Castle
{
public:
    explicit Castle(Core::PixelSize screen, const Gui::ISkinFiles* files = nullptr, std::string_view skin = Example)
        : m_rig(screen, files, std::string(skin)), m_ports(m_rig.Ports())
    {
    }

    [[nodiscard]] bool Opened() const
    {
        return m_rig.windows != nullptr;
    }

    // What the state's document draws of it. The plan, a picture of the game's, is art.
    [[nodiscard]] DrawnWindow Draw(const ShownCastle& state)
    {
        m_rig.documents.list.ClearCommands();
        m_layer = state.layer;
        EXPECT_TRUE(m_ports.show(state.layer, Tests::ViewsOf(state)));
        DrawnWindow drawn =
            ReadTheList(m_rig.documents, m_rig.Canvas(), {}, m_art, Render::FirstGuildMarkTextureSlot.value,
                        Render::FirstGuiImageTextureSlot.value);
        const auto isThePlan = [](const DrawnPiece& piece) { return AreNear(piece.box, Plan, HalfAPixel); };
        std::ranges::copy_if(drawn.texts, std::back_inserter(drawn.art), isThePlan);
        std::erase_if(drawn.texts, isThePlan);
        return drawn;
    }

    // Of the document drawn last.
    [[nodiscard]] std::optional<Ui::Rect> Zone(std::string_view zone, int index = -1)
    {
        return m_ports.zone(m_layer, zone, index);
    }

    [[nodiscard]] Tests::SkinDocuments& Documents()
    {
        return m_rig.documents;
    }

private:
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
    Tests::CastleWindowsRig m_rig;
    CastleSiege::CastlePorts m_ports;
    CastleLayer m_layer{};
};

// Each recorded state, once for the views that the same packets leave.
const std::vector<ShownCastle>& States()
{
    static const std::vector<ShownCastle> Shown = []
    {
        std::vector<ShownCastle> states = Tests::ShownCastleViews(FullHd);
        std::ranges::move(Tests::ShownCastleViews(FullHd, Tests::CastleHandSetStates()), std::back_inserter(states));
        return states;
    }();
    return Shown;
}

ShownCastle StateNamed(std::string_view name)
{
    const auto found = std::ranges::find(States(), name, &ShownCastle::name);
    EXPECT_NE(found, States().end()) << name;
    return found == States().end() ? ShownCastle{} : *found;
}

// One state for each page, and for each of its looks that changes the texts.
constexpr std::array<std::string_view, 26> Pages{"registro-1-estado",
                                                 "registro-9-estado",
                                                 "registro-dueno-desconocido",
                                                 "registro-1-registrar",
                                                 "registro-1-gremio-dueno",
                                                 "registro-1-no-maestro",
                                                 "registro-3-registrar",
                                                 "registro-4-registrar",
                                                 "registro-3-200-marcas",
                                                 "registro-1-lista-40",
                                                 "registro-5-lista-40",
                                                 "registro-2-lista",
                                                 "registro-8-lista",
                                                 "senior-puerta-4",
                                                 "senior-puerta-1-muerta",
                                                 "senior-estatua-4",
                                                 "senior-impuestos-3",
                                                 "senior-dinero-8589934592",
                                                 "senior-mezcla",
                                                 "senior-mezcla-sin-maestro",
                                                 "a-mano-senior-sin-solapa",
                                                 "caza-3",
                                                 "caza-3-precio-maximo",
                                                 "caza-1-con-zen",
                                                 "caza-1-cerrada",
                                                 "caza-2"};

void AddTheButton(std::vector<std::string*>& texts, CastleButtonView& button)
{
    if (button.shown)
        texts.push_back(&button.look.label);
}

// Every text of the game's that the state shows; a guild's name and a number are not here.
std::vector<std::string*> TextsOf(ShownCastle& state)
{
    std::vector<std::string*> texts;
    const auto addLines = [&texts](std::vector<CastleSiege::CastleTextView>& lines)
    {
        for (CastleSiege::CastleTextView& line : lines)
            texts.push_back(&line.text.text);
    };
    if (state.layer == CastleLayer::Registration)
    {
        CastleSiege::CastleRegistrationView& view = state.registration;
        texts = {&view.title.text, &view.master.text, &view.guild.text};
        for (CastleSiege::CastleTabView& tab : view.tabs)
            texts.push_back(&tab.label.text);
        addLines(view.lines);
        AddTheButton(texts, view.button);
    }
    else if (state.layer == CastleLayer::Senior)
    {
        texts = {&state.senior.title.text};
        for (CastleSiege::CastleTabView& tab : state.senior.tabs)
            texts.push_back(&tab.label.text);
        addLines(state.senior.lines);
        for (CastleButtonView& button : state.senior.buttons)
            AddTheButton(texts, button);
    }
    else
    {
        texts = {&state.hunt.title.text};
        addLines(state.hunt.lines);
        for (std::string* text : {&state.hunt.fee, &state.hunt.edited, &state.hunt.unit})
            texts.push_back(text);
        for (CastleButtonView& button : state.hunt.buttons)
            AddTheButton(texts, button);
    }
    std::erase_if(texts, [](const std::string* text) { return text->empty(); });
    return texts;
}

// The state with the longest names, and every text of the game's 40 % longer if `longer`.
ShownCastle WithLongTexts(ShownCastle state, bool longer)
{
    if (longer)
    {
        for (std::string* text : TextsOf(state))
            *text = Longer(*text);
    }
    for (CastleSiege::CastleGuildRowView& row : state.registration.rows)
    {
        row.name = "WWWWWWWW";
        for (CastleSiege::CastleColumnView& column : row.columns)
        {
            const bool isAWord = column.text.find_first_not_of("0123456789") != std::string::npos;
            if (longer && isAWord)
                column.text = Longer(column.text);
        }
    }
    return state;
}

// The zones that `castle` gives of the state it drew last, by their name and their number.
std::map<std::string, Box> ZonesOf(Castle& castle)
{
    constexpr std::array<std::string_view, 15> Names{"ventana",     "solapa",       "solapa-clic", "boton",  "lista",
                                                     "casilla",     "casilla-clic", "cerrar",      "puerta", "estatua",
                                                     "puerta-clic", "estatua-clic", "plano-clic",  "flecha", "grilla"};
    constexpr int MostIndex = 12;
    std::map<std::string, Box> zones;
    const auto add = [&castle, &zones](std::string_view name, int index)
    {
        const std::optional<Ui::Rect> zone = castle.Zone(name, index);
        if (zone.has_value())
            zones.emplace(std::format("{} {}", name, index), BoxOf(*zone));
        return zone.has_value();
    };
    for (const std::string_view name : Names)
    {
        bool isNumbered = false;
        for (int index = 0; index < MostIndex; ++index)
            isNumbered = add(name, index) || isNumbered;
        // Without a number, the zone is the first of its name.
        if (!isNumbered)
            static_cast<void>(add(name, -1));
    }
    return zones;
}

// What the player presses, of `zones`: the plan and what stands on it are asked together.
std::vector<Box> PressedOf(const std::map<std::string, Box>& zones)
{
    constexpr std::array<std::string_view, 7> Pressed{"solapa-clic", "boton",  "lista",     "casilla-clic",
                                                      "cerrar",      "flecha", "plano-clic"};
    std::vector<Box> places;
    for (const auto& [name, box] : zones)
    {
        if (std::ranges::any_of(Pressed, [&name](std::string_view one) { return name.starts_with(one); }))
            places.push_back(box);
    }
    return places;
}

std::map<std::string, std::vector<std::string>> ZoneNamesIn(std::string_view skin)
{
    std::map<std::string, std::vector<std::string>> names;
    Castle castle(FullHd, nullptr, skin);
    EXPECT_TRUE(castle.Opened());
    for (const ShownCastle& state : States())
    {
        static_cast<void>(castle.Draw(state));
        for (const auto& [name, box] : ZonesOf(castle))
            names[state.name].push_back(name);
    }
    return names;
}

class ExampleCastleTest : public ::testing::Test
{
protected:
    // The states come from a game that opens a host of its own: before any of the tests', for the process has one
    // RmlUi.
    static void SetUpTestSuite()
    {
        ASSERT_FALSE(States().empty());
    }
};

TEST_F(ExampleCastleTest, EveryStateIsDrawnInTheSkinsOwnArt)
{
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Castle castle(screen);
        ASSERT_TRUE(castle.Opened());
        for (const ShownCastle& state : States())
        {
            SCOPED_TRACE(state.name);
            const DrawnWindow drawn = castle.Draw(state);
            EXPECT_FALSE(drawn.texts.empty());
        }
        ExpectTheExamplesOwnFiles(*castle.Documents().host, Documents);
        Tests::ExpectNoWarning(castle.Documents().sink);
    }
}

TEST_F(ExampleCastleTest, EveryStateGivesTheZonesOfSeason1)
{
    EXPECT_EQ(ZoneNamesIn(Example), ZoneNamesIn(Gui::Season1Skin));
}

TEST_F(ExampleCastleTest, ThePressedPlacesAreInTheWindowAndApart)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    for (const std::string_view page : Pages)
    {
        SCOPED_TRACE(page);
        const ShownCastle state = StateNamed(page);
        static_cast<void>(castle.Draw(state));
        ExpectApartInside(PressedOf(ZonesOf(castle)), WindowOf(state));
    }
}

// Each button that the game shows is drawn over its zone, with its words inside.
TEST_F(ExampleCastleTest, EveryButtonIsOverItsZone)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    for (const std::string_view page : Pages)
    {
        SCOPED_TRACE(page);
        const ShownCastle state = StateNamed(page);
        const DrawnWindow drawn = castle.Draw(state);
        std::vector<CastleButtonView> buttons;
        if (state.layer == CastleLayer::Registration)
            buttons = {state.registration.button};
        else if (state.layer == CastleLayer::Senior)
            buttons.assign(state.senior.buttons.begin(), state.senior.buttons.end());
        else
            buttons.assign(state.hunt.buttons.begin(), state.hunt.buttons.end());
        for (const CastleButtonView& button : buttons)
        {
            if (!button.shown)
                continue;
            const auto zone = castle.Zone("boton", static_cast<int>(button.id));
            ASSERT_TRUE(zone.has_value());
            if (button.look.label.empty())
                EXPECT_NE(ArtOn(drawn, BoxOf(*zone)), nullptr);
            else
                EXPECT_EQ(TextsIn(drawn, BoxOf(*zone)).size(), 1u) << button.look.label;
        }
    }
}

// Every text of the game's is somewhere in the window: another text in its place changes what is drawn.
TEST_F(ExampleCastleTest, EveryTextOfTheGameIsShown)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    const auto looksOf = [](const DrawnWindow& drawn)
    {
        std::vector<std::pair<std::size_t, float>> looks;
        for (const DrawnPiece& text : drawn.texts)
            looks.emplace_back(text.glyphs, text.box.Width());
        return looks;
    };
    for (const std::string_view page : Pages)
    {
        SCOPED_TRACE(page);
        ShownCastle state = StateNamed(page);
        const auto before = looksOf(castle.Draw(state));
        for (std::string* text : TextsOf(state))
        {
            const std::string own = std::exchange(*text, "i");
            EXPECT_NE(looksOf(castle.Draw(state)), before) << own;
            *text = own;
        }
    }
}

// What a text may not cross: the controls, the cells and the plan.
void ExpectTheTextsInTheirPlaces(const DrawnWindow& drawn, Castle& castle)
{
    std::vector<Box> places = PressedOf(ZonesOf(castle));
    if (castle.Zone("grilla").has_value())
        places.push_back({275.0f, 73.0f, 435.0f, 153.0f});
    ExpectNoTextCrosses(drawn, places);
    ExpectTextsApart(drawn);
}

// The texts of the game with the longest names, and all of them and the skin's own words 40 % longer.
void ExpectWholeTextsAt(Core::PixelSize screen, bool longer)
{
    SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, longer ? "longer" : "the game's"));
    const ExampleShopFiles limited(longer);
    const ExampleShopFiles unlimited(longer, ".letra { overflow: visible; text-overflow: clip; }");
    std::vector<ShownCastle> states;
    for (const std::string_view page : Pages)
        states.push_back(WithLongTexts(StateNamed(page), longer));
    std::vector<DrawnWindow> drawn;
    // One host at a time: the process has one RmlUi.
    {
        Castle castle(screen, &limited);
        ASSERT_TRUE(castle.Opened());
        for (const ShownCastle& state : states)
        {
            SCOPED_TRACE(state.name);
            drawn.push_back(castle.Draw(state));
            ExpectTheTextsInTheirPlaces(drawn.back(), castle);
        }
    }
    {
        Castle castle(screen, &unlimited);
        ASSERT_TRUE(castle.Opened());
        for (std::size_t state = 0; state < states.size(); ++state)
        {
            SCOPED_TRACE(states[state].name);
            ExpectWholeTexts(drawn[state], castle.Draw(states[state]), WindowOf(states[state]));
        }
    }
    const ExampleShopFiles cut(longer, std::string(CutAtFixedBoxes));
    Castle castle(screen, &cut);
    ASSERT_TRUE(castle.Opened());
    for (const ShownCastle& state : states)
    {
        SCOPED_TRACE(state.name);
        ExpectNoLineCut(castle.Draw(state));
    }
}

TEST_F(ExampleCastleTest, EveryTextIsWholeAndApart)
{
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        for (const bool longer : {false, true})
            ExpectWholeTextsAt(screen, longer);
    }
    for (const int percent : InterfacePercents)
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        for (const bool longer : {false, true})
            ExpectWholeTextsAt(FullHd, longer);
    }
}

// The game stands the items 3 to the right and 2 over the grid's zone: the cells are there.
TEST_F(ExampleCastleTest, TheShopsCellsAreWhereTheGameStandsItsItems)
{
    constexpr std::size_t Rows = 4;
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Castle castle(screen);
        ASSERT_TRUE(castle.Opened());
        const DrawnWindow drawn = castle.Draw(StateNamed("senior-mezcla"));
        const auto grid = castle.Zone("grilla");
        ASSERT_TRUE(grid.has_value());
        ExpectTheCells(drawn, {grid->x + 3, grid->y - 2, grid->width, grid->height}, Rows);
        // The window that the game takes the mouse over is 3 to the right of its zone.
        const auto window = castle.Zone("ventana");
        ASSERT_TRUE(window.has_value());
        EXPECT_EQ(static_cast<float>(window->x + 3), Beside.left);
    }
}

// The colors of what is drawn inside `place`.
std::vector<glm::vec4> ColorsIn(const DrawnWindow& drawn, const Box& place)
{
    std::vector<glm::vec4> colors;
    for (const std::vector<DrawnPiece>* pieces : {&drawn.art, &drawn.texts, &drawn.flats})
    {
        for (const DrawnPiece& piece : *pieces)
        {
            if (IsInside(piece.box, place, HalfAPixel))
                colors.push_back(piece.color);
        }
    }
    return colors;
}

// The tab that is open, one of the others and the one that only the lord opens have each its own colors.
TEST_F(ExampleCastleTest, TheOpenTabAndTheForbiddenOneAreToldApart)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    ShownCastle state = StateNamed("senior-puerta-4");
    const auto tab = [&castle, &state](const std::string& kind)
    {
        state.senior.tabs.at(2).kind = kind;
        const DrawnWindow drawn = castle.Draw(state);
        return ColorsIn(drawn, BoxOf(castle.Zone("solapa", 2).value_or(Ui::Rect{})));
    };
    const auto closed = tab("normal");
    const auto forbidden = tab("prohibida");
    state.senior.page = "impuestos";
    const auto open = tab("elegida");
    EXPECT_NE(closed, forbidden);
    EXPECT_NE(closed, open);
    EXPECT_NE(forbidden, open);
}

// How wide the red of the life of the `index`th gate or statue is, of what it is when it is whole.
float LifeOf(const DrawnWindow& drawn, const Box& mark)
{
    float widest = 0.0f;
    for (const DrawnPiece& flat : drawn.flats)
    {
        const bool isRed = flat.color.r > 3.0f * flat.color.g && flat.color.r > 0.5f;
        if (isRed && IsInside(flat.box, mark, HalfAPixel))
            widest = std::max(widest, flat.box.Width());
    }
    return widest;
}

// The view's buttons of the page that the state shows.
std::vector<CastleButtonView*> ButtonsOf(ShownCastle& state)
{
    std::vector<CastleButtonView*> buttons;
    if (state.layer == CastleLayer::Registration)
        buttons = {&state.registration.button};
    for (CastleButtonView& button : state.senior.buttons)
    {
        if (state.layer == CastleLayer::Senior)
            buttons.push_back(&button);
    }
    for (CastleButtonView& button : state.hunt.buttons)
    {
        if (state.layer == CastleLayer::Hunt)
            buttons.push_back(&button);
    }
    std::erase_if(buttons, [](const CastleButtonView* button) { return !button->shown; });
    return buttons;
}

// `button` of the state, drawn with `kind`.
ButtonLook LookAs(Castle& castle, const ShownCastle& state, CastleButtonView& button, std::string_view kind)
{
    button.look.kind = kind;
    button.look.mouseOver = false;
    const DrawnWindow drawn = castle.Draw(state);
    const auto zone = castle.Zone("boton", static_cast<int>(button.id));
    EXPECT_TRUE(zone.has_value());
    return LookOf(drawn, LayoutOf(zone.value_or(Ui::Rect{})));
}

// A button that is off has neither the plate (or the light) nor the ink of one that can be pressed.
TEST_F(ExampleCastleTest, AButtonThatIsOffDoesNotLookAsOneThatIsOn)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    for (const std::string_view page : Pages)
    {
        SCOPED_TRACE(page);
        ShownCastle state = StateNamed(page);
        for (CastleButtonView* const button : ButtonsOf(state))
        {
            SCOPED_TRACE(static_cast<int>(button->id));
            const ButtonLook on = LookAs(castle, state, *button, "normal");
            const ButtonLook off = LookAs(castle, state, *button, "deshabilitado");
            ASSERT_FALSE(on.art.empty());
            ASSERT_FALSE(off.art.empty());
            // The first is the plate or, under it, the light; a step's sign is on both.
            EXPECT_EQ(std::ranges::count(off.art, on.art.front()), 0);
            if (!button->look.label.empty())
            {
                EXPECT_NE(off.words, on.words);
            }
        }
    }
}

// The bar under a gate says how much life it has, of its own most: half of it is half the bar, whatever its level.
TEST_F(ExampleCastleTest, AGatesBarIsItsLife)
{
    constexpr int Gate = 1;
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    ShownCastle state = StateNamed("senior-puerta-1");
    const auto lifeAt = [&castle, &state](float full, float life)
    {
        CastleNpcView& npc = state.senior.npcs.at(Gate);
        npc.full = full;
        npc.life = life;
        const DrawnWindow drawn = castle.Draw(state);
        return LifeOf(drawn, BoxOf(castle.Zone("puerta", Gate).value_or(Ui::Rect{})));
    };
    const float whole = lifeAt(24.0f, 24.0f);
    EXPECT_GT(whole, 15.0f);
    EXPECT_NEAR(lifeAt(24.0f, 12.0f), whole / 2.0f, HalfAPixel);
    EXPECT_NEAR(lifeAt(6.0f, 3.0f), whole / 2.0f, HalfAPixel);
    EXPECT_NEAR(lifeAt(12.0f, 0.0f), 0.0f, HalfAPixel);
}

// The chosen gate, another and one that is down have each its own colors, and nothing else of the plan changes.
TEST_F(ExampleCastleTest, TheChosenGateAndTheFallenOneAreToldApart)
{
    constexpr int Gate = 1;
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    ShownCastle state = StateNamed("senior-puerta-1");
    const auto gateAs = [&castle, &state](bool chosen, bool alive, int seen)
    {
        state.senior.npcs.at(Gate).chosen = chosen;
        state.senior.npcs.at(Gate).alive = alive;
        const DrawnWindow drawn = castle.Draw(state);
        return ColorsIn(drawn, BoxOf(castle.Zone("puerta", seen).value_or(Ui::Rect{})));
    };
    const auto quiet = gateAs(false, true, Gate);
    const auto chosen = gateAs(true, true, Gate);
    const auto down = gateAs(false, false, Gate);
    EXPECT_NE(quiet, chosen);
    EXPECT_NE(quiet, down);
    EXPECT_NE(chosen, down);
    EXPECT_EQ(gateAs(false, true, Gate + 1), gateAs(true, false, Gate + 1));
}

// The steps that an improvement has, of its three: none at the first width of the game's bar and all at the last.
TEST_F(ExampleCastleTest, AnImprovementSaysItsSteps)
{
    constexpr std::array<float, 4> Widths{6.0f, 12.0f, 18.0f, 24.0f};
    // The three steps, between the text and the button of the life.
    constexpr Box Steps{560.0f, 339.0f, 576.0f, 359.0f};
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    ShownCastle state = StateNamed("senior-puerta-1");
    const auto chosen = std::ranges::find_if(state.senior.npcs, &CastleNpcView::chosen);
    ASSERT_NE(chosen, state.senior.npcs.end());
    for (std::size_t level = 0; level < Widths.size(); ++level)
    {
        chosen->full = Widths.at(level);
        const std::vector<glm::vec4> colors = ColorsIn(castle.Draw(state), Steps);
        ASSERT_EQ(colors.size(), 3u);
        const auto lit = std::ranges::count_if(colors, [](const glm::vec4& color) { return color.r > 0.5f; });
        EXPECT_EQ(static_cast<std::size_t>(lit), level);
    }
}

// What the visitor pays is green when they have it and red when they do not.
TEST_F(ExampleCastleTest, ThePriceSaysWhetherTheVisitorCanPay)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    constexpr Box Price{459.0f, 192.0f, 631.0f, 218.0f};
    const auto colorOf = [&castle, &Price](std::string_view name)
    {
        const std::vector<DrawnPiece> texts = TextsIn(castle.Draw(StateNamed(name)), Price);
        EXPECT_EQ(texts.size(), 1u);
        return texts.empty() ? glm::vec4{0.0f} : texts.front().color;
    };
    const glm::vec4 enough = colorOf("caza-1-con-zen");
    const glm::vec4 short_ = colorOf("caza-1-sin-zen");
    EXPECT_GT(enough.g, enough.r);
    EXPECT_GT(short_.r, 1.5f * short_.g);
}

// The rows are inside the list, over its well, and the columns of a row do not touch.
TEST_F(ExampleCastleTest, TheGuildsRowsAreInTheirList)
{
    Castle castle(FullHd);
    ASSERT_TRUE(castle.Opened());
    for (const std::string_view name : {"registro-1-lista-40", "registro-5-lista-40"})
    {
        SCOPED_TRACE(name);
        const ShownCastle state = WithLongTexts(StateNamed(name), false);
        const DrawnWindow drawn = castle.Draw(state);
        const Box list = BoxOf(castle.Zone("lista").value_or(Ui::Rect{}));
        const std::size_t columns = 1 + state.registration.rows.front().columns.size();
        EXPECT_EQ(TextsIn(drawn, list).size(), state.registration.rows.size() * columns);
    }
}

// The game shows a guild of the list only to some: with none to show, the list says so, whole at any length.
TEST_F(ExampleCastleTest, AListWithoutRowsSaysSo)
{
    ShownCastle state = StateNamed("registro-1-lista-40");
    state.registration.rows.clear();
    for (const bool longer : {false, true})
    {
        SCOPED_TRACE(longer);
        const ExampleShopFiles files(longer);
        Castle castle(FullHd, &files);
        ASSERT_TRUE(castle.Opened());
        const DrawnWindow drawn = castle.Draw(state);
        const Box list = BoxOf(castle.Zone("lista").value_or(Ui::Rect{}));
        const std::vector<DrawnPiece> words = TextsIn(drawn, list);
        ASSERT_FALSE(words.empty());
        EXPECT_TRUE(
            std::ranges::all_of(words, [&list](const DrawnPiece& text) { return IsInside(text.box, list, 0.0f); }));
    }
}
} // namespace
} // namespace Client::GameGui
