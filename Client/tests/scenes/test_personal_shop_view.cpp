#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Hud/GamePersonalShopWindow.h"
#include "Hud/PersonalShopView.h"
#include "Input/Key.h"
#include "Kernel/ItemState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/ZenText.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/FrontEndScenes.h"
#include "support/ShopScenes.h"
#include "support/TradeScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The personal shops' window as a fill of its view (shop Task 9): what each recorded state hands to the port, what the
// fill writes on the game, and where the boxes come from.
namespace
{
using Client::Hud::PersonalShopView;
using Client::Kernel::PersonalShopLayout;
using Client::Tests::ExpectTheSameCells;
using Client::Tests::MarkedCells;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::RecordedCase;
using Client::Tests::RecordedLines;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::WithoutTheTexts;
using Client::Ui::ItemMark;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};
// One unit is one pixel.
constexpr Client::Core::PixelSize Vga{640, 480};
constexpr std::size_t CellCount = 8 * 4;

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "tienda-personal" / name;
}

std::vector<Client::Core::PixelSize> ScreensOf(const PieceState& state)
{
    if (state.screen)
        return {*state.screen};
    return {Screens.begin(), Screens.end()};
}

// A port that keeps what it is given, draws nothing and answers no layout. `shown` outlives the scene's draw.
void KeepTheViews(ShopScene& scene, std::vector<PersonalShopView>& shown)
{
    scene.world.States().personalShopPorts.show = [&shown](const PersonalShopView& view)
    {
        shown.push_back(view);
        return std::optional<PersonalShopLayout>{};
    };
}

Client::Core::Expected<void, std::string> Draw(ShopScene& scene)
{
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    return Client::Hud::DrawThePersonalShopWindow(context, panels, &scene.world.States().personalShopPorts);
}

void DrawOnce(ShopScene& scene)
{
    const auto drawn = Draw(scene);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
}

void OpenTheShop(ShopScene& scene)
{
    Client::Tests::EmptyTheShopGrids(scene.world);
    scene.world.Panels().personalShop = 1;
    scene.world.PersonalShop().mode = Client::Kernel::OwnShopView;
}

// Field by field, so that a failure names the one that differs.
void ExpectTheSameView(const PersonalShopView& shown, const PersonalShopView& expected)
{
    EXPECT_EQ(shown.title, expected.title);
    EXPECT_EQ(shown.own, expected.own);
    EXPECT_EQ(shown.open, expected.open);
    EXPECT_EQ(shown.status, expected.status);
    EXPECT_EQ(shown.statusHeight, expected.statusHeight);
    EXPECT_EQ(shown.name, expected.name);
    ExpectTheSameCells(shown.cells, expected.cells, "cells");
    EXPECT_EQ(shown.openLabel, expected.openLabel);
    EXPECT_EQ(shown.closeLabel, expected.closeLabel);
    EXPECT_EQ(static_cast<int>(shown.pulseAlpha), static_cast<int>(expected.pulseAlpha)) << "pulseAlpha";
    EXPECT_EQ(shown.warning, expected.warning);
    EXPECT_EQ(shown.linesShown, expected.linesShown);
    for (std::size_t line = 0; line < shown.lines.size(); ++line)
        EXPECT_EQ(shown.lines[line], expected.lines[line]) << "lines[" << line << "]";
    for (std::size_t line = 0; line < shown.pulsingLines.size(); ++line)
        EXPECT_EQ(shown.pulsingLines[line], expected.pulsingLines[line]) << "pulsingLines[" << line << "]";
    // A field added to the view and not compared above.
    EXPECT_TRUE(shown == expected);
}

class PersonalShopViewTest : public Client::Tests::GoldenDataTest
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

    [[nodiscard]] std::string Text(std::size_t index) const
    {
        return Client::Core::DecodeWindows1252(Client::Tables::TextOr(*m_data.text, index));
    }

    // The state "tp-propia": the own shop, closed and without a title, the clock at 0.
    [[nodiscard]] PersonalShopView TheOwnShop() const
    {
        PersonalShopView view;
        view.title = Text(1102);
        view.own = true;
        view.status = Text(Client::Tables::Texts::PreparingText);
        view.statusHeight = 10;
        view.name = Text(1105);
        view.cells.resize(CellCount);
        view.openLabel = Text(1107);
        view.closeLabel = Text(1108);
        view.warning = Text(370);
        view.linesShown = true;
        view.lines = {Text(1109), Text(1111), Text(1112), Text(1113), Text(1115)};
        view.pulsingLines = {Text(1134), Text(1135)};
        return view;
    }

    // Another's shop with `title`: no strip and no buttons.
    [[nodiscard]] PersonalShopView TheOthersShop(std::string title) const
    {
        PersonalShopView view = TheOwnShop();
        view.own = false;
        view.status.clear();
        view.statusHeight = 0;
        view.openLabel.clear();
        view.closeLabel.clear();
        view.name = std::move(title);
        view.lines = {Text(1110), Text(1111), Text(1112), Text(1114), Text(1116)};
        return view;
    }

    void Open(PersonalShopView& view) const
    {
        view.open = true;
        view.status = Text(1103);
        view.openLabel = Text(1106);
    }

    // What each recorded state hands to the port.
    [[nodiscard]] std::map<std::string, PersonalShopView> Expected() const;

    Client::Tables::GameData m_data;
};

std::map<std::string, PersonalShopView> PersonalShopViewTest::Expected() const
{
    std::map<std::string, PersonalShopView> views;
    const auto own = [this, &views](const std::string& name, const std::function<void(PersonalShopView&)>& change)
    {
        PersonalShopView view = TheOwnShop();
        change(view);
        views[name] = view;
    };
    const auto unchanged = [](PersonalShopView&) {};
    const auto opened = [this](PersonalShopView& view) { Open(view); };
    own("tp-propia", unchanged);
    own("tp-propia-abierta", opened);
    own("tp-propia-titulo", [](PersonalShopView& view) { view.name = "Arcos baratos"; });
    own("tp-propia-abierta-titulo",
        [this](PersonalShopView& view)
        {
            Open(view);
            view.name = "Arcos baratos";
        });
    own("tp-propia-encima-de-abrir", unchanged);
    own("tp-propia-apretado-salir", unchanged);
    own("tp-titulo-de-36", [](PersonalShopView& view) { view.name = "Treinta y seis bytes de titulo, ya!!"; });
    own("tp-titulo-acentuado", [](PersonalShopView& view) { view.name = "Ni\xC3\xB1o y se\xC3\xB1or"; });
    for (const std::string size : {"100", "150"})
    {
        own("tp-propia-franja-" + size, unchanged);
        own("tp-propia-abierta-franja-" + size, opened);
    }
    own("tp-propia-franja-800x600", [](PersonalShopView& view) { view.statusHeight = 12; });
    own("tp-propia-abierta-franja-800x600",
        [this](PersonalShopView& view)
        {
            Open(view);
            view.statusHeight = 12;
        });
    views["tp-otra-titulo"] = TheOthersShop("Arcos baratos");
    views["tp-otra-sin-titulo"] = TheOthersShop("");
    views["tp-otra-con-la-propia-abierta"] = TheOthersShop("Arcos baratos");
    // Neither the own shop nor another's: the placeholder and no lines.
    PersonalShopView none = TheOthersShop(Text(1105));
    none.linesShown = false;
    none.lines = {};
    none.pulsingLines = {};
    views["tp-modo-0"] = none;
    own("tp-reloj-pulso-medio", [](PersonalShopView& view) { view.pulseAlpha = 175; });
    own("tp-reloj-pulso-75", [](PersonalShopView& view) { view.pulseAlpha = 75; });
    PersonalShopView other = TheOthersShop("Arcos baratos");
    other.pulseAlpha = 75;
    views["tp-otra-reloj-pulso-75"] = other;
    own("tp-celdas", [](PersonalShopView& view) { view.cells = MarkedCells(); });
    other = TheOthersShop("Arcos baratos");
    other.cells = MarkedCells();
    views["tp-otra-celdas"] = other;
    own("tp-celda-desconocida-primera", [](PersonalShopView& view) { view.cells[0] = {.filled = true}; });
    return views;
}

TEST_F(PersonalShopViewTest, EachStateFillsItsView)
{
    const auto expected = Expected();
    std::size_t compared = 0;
    for (const PieceState& state : Client::Tests::TradeStates(ShopPiece::PersonalShop))
    {
        for (const Client::Core::PixelSize screen : ScreensOf(state))
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            std::vector<PersonalShopView> shown;
            KeepTheViews(scene, shown);
            static_cast<void>(Client::Tests::DrawThePiece(scene, state));
            if (state.name == "tp-cerrada")
            {
                EXPECT_TRUE(shown.empty());
                continue;
            }
            ASSERT_EQ(shown.size(), 1u);
            ASSERT_TRUE(expected.contains(state.name));
            ExpectTheSameView(shown.front(), expected.at(state.name));
        }
        compared += state.name == "tp-cerrada" ? 0u : 1u;
    }
    EXPECT_EQ(compared, expected.size());
}

// The recorded after.txt (rand(), the DC, the measure, the corners, the mouse) of each state, with a port that draws
// nothing: what is left is the fill's.
TEST_F(PersonalShopViewTest, TheFillLeavesWhatTheDrawingLeft)
{
    const std::vector<std::string> after = RecordedLines(DataOf("after.txt"));
    std::size_t line = 0;
    for (const PieceState& state : Client::Tests::TradeStates(ShopPiece::PersonalShop))
    {
        for (const Client::Core::PixelSize screen : ScreensOf(state))
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            std::vector<PersonalShopView> shown;
            KeepTheViews(scene, shown);
            const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
            EXPECT_TRUE(drawing.vertices.empty());
            ASSERT_LT(line, after.size());
            const std::string filled =
                std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after);
            EXPECT_EQ(WithoutTheTexts(filled), WithoutTheTexts(after[line++]));
        }
    }
    EXPECT_EQ(line, after.size());
}

// 0x5f3238..0x5f3351: the own without a title shows text 1105; another's shows its title, empty or not; with neither
// (mode 0) and no title, 1105.
TEST_F(PersonalShopViewTest, TheShopsNameFollowsItsMode)
{
    struct Case
    {
        std::int32_t mode;
        std::string_view title;
        std::string name;
    };
    const std::array<Case, 6> cases{{{Client::Kernel::OwnShopView, "", Text(1105)},
                                     {Client::Kernel::OwnShopView, "Arcos", "Arcos"},
                                     {Client::Kernel::OtherShopView, "", ""},
                                     {Client::Kernel::OtherShopView, "Arcos", "Arcos"},
                                     {0, "", Text(1105)},
                                     {0, "Arcos", "Arcos"}}};
    for (const Case& one : cases)
    {
        SCOPED_TRACE(std::format("mode {} title '{}'", one.mode, one.title));
        ShopScene scene(m_data, Vga);
        OpenTheShop(scene);
        scene.world.PersonalShop().mode = one.mode;
        scene.world.PersonalShop().ownTitle = one.title;
        std::vector<PersonalShopView> shown;
        KeepTheViews(scene, shown);
        DrawOnce(scene);
        ASSERT_EQ(shown.size(), 1u);
        EXPECT_EQ(shown.front().name, one.name);
    }
}

// The price that the item's help gives, of the shop's item under the mouse: by its cell, in the map of the shop that is
// open. An item of the own shop can be without one; another's has it, or the original says nothing.
TEST_F(PersonalShopViewTest, ThePriceIsOfTheItemUnderTheMouse)
{
    using Client::Hud::ShopPriceView;
    using Client::Ui::HoveredItem;
    using Client::Ui::ZenKind;
    constexpr std::size_t Cell = 11;
    static constexpr std::int32_t PlaceOfTheCell = 0x4c + 11;
    const auto priceOf = [this](std::int32_t mode, HoveredItem hovered, bool priced)
    {
        ShopScene scene(m_data, Vga);
        OpenTheShop(scene);
        Client::Kernel::PersonalShopState& shops = scene.world.PersonalShop();
        shops.mode = mode;
        shops.pricesBuilt = true;
        if (priced)
        {
            shops.ownPrices[PlaceOfTheCell] = 2500000;
            shops.otherPrices[PlaceOfTheCell] = 12000000;
        }
        Client::Kernel::ItemState& item = scene.world.Inventory().secondCells.at(Cell);
        item.gridColumn = 3;
        item.gridRow = 1;
        scene.world.GameUi().shopGridHovered = hovered.place == HoveredItem::Place::ShopCell ? 1 : 0;
        scene.world.GameUi().hoveredItem = hovered;
        std::vector<PersonalShopView> shown;
        KeepTheViews(scene, shown);
        DrawOnce(scene);
        EXPECT_EQ(shown.size(), 1u);
        return shown.empty() ? ShopPriceView{} : shown.front().price;
    };
    const HoveredItem item{.place = HoveredItem::Place::ShopCell, .index = Cell};
    const HoveredItem carried{.place = HoveredItem::Place::InventoryCell, .index = Cell};

    using Client::Kernel::OtherShopView;
    using Client::Kernel::OwnShopView;
    EXPECT_EQ(priceOf(OwnShopView, item, true), (ShopPriceView{true, "2,500,000", ZenKind::Million}));
    EXPECT_EQ(priceOf(OtherShopView, item, true), (ShopPriceView{true, "12,000,000", ZenKind::TenMillion}));
    EXPECT_EQ(priceOf(OwnShopView, item, false), (ShopPriceView{true, "", {}}));
    EXPECT_EQ(priceOf(OtherShopView, item, false), ShopPriceView{});
    EXPECT_EQ(priceOf(OwnShopView, carried, true), ShopPriceView{});
    EXPECT_EQ(priceOf(OwnShopView, {}, true), ShopPriceView{});
}

TEST_F(PersonalShopViewTest, WithoutAScreenTheStripStops)
{
    ShopScene scene(m_data, {0, 0});
    OpenTheShop(scene);
    Client::Kernel::PersonalShopState& shops = scene.world.PersonalShop();
    shops.layout.window.left = 200;
    shops.layout.window.top = 10;
    Client::Kernel::HudState& hud = scene.world.Hud();
    hud.arrowsTextWidth = -1;
    hud.arrowsTextHeight = -1;
    std::vector<PersonalShopView> shown;
    KeepTheViews(scene, shown);

    const auto drawn = Draw(scene);

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x5f314e"), std::string::npos) << drawn.Error();
    EXPECT_TRUE(shown.empty());
    // It stops after the corner and the title.
    EXPECT_EQ(shops.windowX, 200);
    EXPECT_EQ(shops.windowY, 10);
    EXPECT_EQ(hud.dcFont, Client::Render::Text::FontKind::Bold);
    EXPECT_TRUE(hud.textColors == Client::Hud::ShopTitleColors);
    EXPECT_NE(hud.arrowsTextWidth, -1);
    EXPECT_NE(hud.arrowsTextHeight, -1);
}

// The texts the recordings hold in plain ASCII, with accents: each reaches the view in UTF-8.
TEST_F(PersonalShopViewTest, TheFillConvertsItsTextsToUtf8)
{
    const std::map<std::size_t, std::string> accented{
        {1102, "Tiend\xE1"},     {Client::Tables::Texts::PreparingText, "Prepar\xE1ndo"},
        {1103, "Abi\xE9rta"},    {1105, "Sin t\xEDtulo"},
        {1106, "Aplic\xE1r"},    {1107, "Abr\xEDr"},
        {1108, "Cerr\xE1r"},     {370, "Atenci\xF3n"},
        {1109, "L\xEDnea 1109"}, {1110, "L\xEDnea 1110"},
        {1111, "L\xEDnea 1111"}, {1112, "L\xEDnea 1112"},
        {1113, "L\xEDnea 1113"}, {1114, "L\xEDnea 1114"},
        {1115, "L\xEDnea 1115"}, {1116, "L\xEDnea 1116"},
        {1134, "Se vendi\xF3"},  {1135, "S\xF3lo zen"}};
    const auto viewOf = [this, &accented](std::int32_t mode, std::uint8_t ownOpen)
    {
        ShopScene scene(m_data, Vga);
        OpenTheShop(scene);
        scene.world.PersonalShop().mode = mode;
        scene.world.PersonalShop().ownOpen = ownOpen;
        scene.ownTexts = Client::Tests::TextsWith(m_data, accented);
        std::vector<PersonalShopView> shown;
        KeepTheViews(scene, shown);
        DrawOnce(scene);
        EXPECT_EQ(shown.size(), 1u);
        return shown.empty() ? PersonalShopView{} : shown.front();
    };
    const auto lines = [](const std::array<int, 5>& numbers)
    {
        std::array<std::string, 5> expected;
        for (std::size_t at = 0; at < numbers.size(); ++at)
            expected.at(at) = std::format("L\xC3\xADnea {}", numbers.at(at));
        return expected;
    };

    const PersonalShopView closed = viewOf(Client::Kernel::OwnShopView, 0);
    const PersonalShopView open = viewOf(Client::Kernel::OwnShopView, 1);
    const PersonalShopView another = viewOf(Client::Kernel::OtherShopView, 0);

    EXPECT_EQ(closed.title, "Tiend\xC3\xA1");
    EXPECT_EQ(closed.status, "Prepar\xC3\xA1ndo");
    EXPECT_EQ(closed.name, "Sin t\xC3\xADtulo");
    EXPECT_EQ(closed.openLabel, "Abr\xC3\xADr");
    EXPECT_EQ(closed.closeLabel, "Cerr\xC3\xA1r");
    EXPECT_EQ(closed.warning, "Atenci\xC3\xB3n");
    EXPECT_EQ(closed.lines, lines({1109, 1111, 1112, 1113, 1115}));
    EXPECT_EQ(closed.pulsingLines[0], "Se vendi\xC3\xB3");
    EXPECT_EQ(closed.pulsingLines[1], "S\xC3\xB3lo zen");
    EXPECT_EQ(open.status, "Abi\xC3\xA9rta");
    EXPECT_EQ(open.openLabel, "Aplic\xC3\xA1r");
    EXPECT_EQ(another.lines, lines({1110, 1111, 1112, 1114, 1116}));
}

// Before the fill, from the layout of the last draw; after the show, from the one that came back, which is kept.
TEST_F(PersonalShopViewTest, ThePortsLayoutIsKept)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene);
    Client::Kernel::PersonalShopState& shops = scene.world.PersonalShop();
    shops.layout.window = {200, 10, 190, 433};
    PersonalShopLayout moved;
    moved.window = {180, 4, 190, 433};
    moved.open.top = 100;
    scene.world.States().personalShopPorts.show = [&](const PersonalShopView&)
    {
        EXPECT_EQ(shops.windowX, 200);
        EXPECT_EQ(shops.windowY, 10);
        return std::optional{moved};
    };

    DrawOnce(scene);

    EXPECT_TRUE(shops.layout == moved);
    EXPECT_EQ(shops.windowX, 180);
    EXPECT_EQ(shops.windowY, 4);
    // A port that answers nothing keeps the last one.
    std::vector<PersonalShopView> shown;
    KeepTheViews(scene, shown);
    DrawOnce(scene);
    EXPECT_EQ(shown.size(), 1u);
    EXPECT_TRUE(shops.layout == moved);
}

class PersonalShopViewFrameTest : public Client::Tests::ShopGuiScene
{
protected:
    void OpenTheOwnShop()
    {
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        ASSERT_TRUE(panels.Open(Client::Ui::InventoryPanel).HasValue());
        ASSERT_TRUE(panels.Open(Client::Ui::PersonalShopPanel).HasValue());
    }
};

TEST_F(PersonalShopViewFrameTest, AFrameGivesTheShopsViewToItsPort)
{
    std::vector<PersonalShopView> shown;
    m_world->States().personalShopPorts.show = [&shown](const PersonalShopView& view)
    {
        shown.push_back(view);
        return std::optional<PersonalShopLayout>{};
    };
    ASSERT_NO_FATAL_FAILURE(OpenTheOwnShop());

    Run("opened");

    EXPECT_EQ(shown.size(), 1u);
}

// The own shop's step writes the corner from the layout before it reads it (0x5ea2f1): right after opening, before any
// draw, the title box of a moved window is where the layout puts it.
TEST_F(PersonalShopViewFrameTest, TheStepsCornerIsTheLayouts)
{
    // The mouse's counter needs frames before a first click counts.
    for (int frame = 0; frame < 30; ++frame)
        Run("settle");
    ASSERT_NO_FATAL_FAILURE(OpenTheOwnShop());
    m_world->PersonalShop().layout.window.left = 200;
    // Left of where the original draws the box.
    MoveTo(200.0f + 20.0f + 10.5f, 65.0f + 12.5f, Client::Render::Canvas::Right);

    Button(Client::Input::MouseButton::Left, true);
    static_cast<void>(FrameLine("press"));
    Button(Client::Input::MouseButton::Left, false);

    EXPECT_EQ(m_world->Dialogs().current, 0x91);
}
} // namespace
