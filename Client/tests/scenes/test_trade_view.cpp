#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Guild/GuildMarks.h"
#include "Guild/GuildState.h"
#include "Hud/GameTradeWindow.h"
#include "Hud/TradeView.h"
#include "Input/Key.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/ZenText.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"
#include "support/TradeScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// The trade's window as a fill of its view (shop Task 9): what each recorded state hands to the port, what the fill
// writes on the game, and where the boxes come from.
namespace
{
using Client::Hud::TradeView;
using Client::Kernel::LayoutBox;
using Client::Kernel::TradeLayout;
using Client::Tests::BatchHandOff;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::RecordedCase;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Ui::HelpView;
using Client::Ui::ItemMark;
using Client::Ui::ZenKind;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};
// One unit is one pixel.
constexpr Client::Core::PixelSize Vga{640, 480};
constexpr std::size_t CellCount = 8 * 4;
constexpr std::int32_t HeroGuildKey = 7;

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "comercio" / name;
}

std::vector<std::string> RecordedLines(const std::filesystem::path& path)
{
    std::ifstream file(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && line.front() != '#')
            lines.push_back(line);
    }
    return lines;
}

// A line of after.txt without the drawn texts, which a port that draws nothing does not draw.
std::string WithoutTheTexts(const std::string& line)
{
    const std::size_t from = line.find(" texts=");
    const std::size_t to = line.find(" counts=");
    return line.substr(0, from) + line.substr(to);
}

// A port that keeps what it is given, draws nothing and answers no layout. `shown` outlives the scene's draw.
void KeepTheViews(ShopScene& scene, std::vector<TradeView>& shown)
{
    scene.world.States().tradePorts.show = [&shown](const TradeView& view)
    {
        shown.push_back(view);
        return std::optional<TradeLayout>{};
    };
}

Client::Core::Expected<void, std::string> Draw(ShopScene& scene, Client::Ui::GameHudContext& context)
{
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    return Client::Hud::DrawTheTradeWindow(context, scene.world.States().guild, panels,
                                           &scene.world.States().tradePorts);
}

void DrawOnce(ShopScene& scene)
{
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    const auto drawn = Draw(scene, context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
}

void PutText(auto& target, std::string_view text)
{
    target = {};
    for (std::size_t at = 0; at < text.size() && at + 1 < target.size(); ++at)
        target[at] = static_cast<std::remove_reference_t<decltype(target[0])>>(text[at]);
}

void OpenTheTrade(ShopScene& scene)
{
    Client::Tests::EmptyTheShopGrids(scene.world);
    scene.world.Panels().trade = 1;
}

void PutTheGuild(ShopScene& scene, std::size_t index, std::int32_t key, std::string_view name)
{
    auto& entry = scene.world.States().guild.table[index];
    entry.key = key;
    PutText(entry.guildName, name);
    entry.mark.fill(static_cast<std::uint8_t>(index % 8));
}

// The mouse on the middle of `box`, counted from the corner at (left, top).
void PointAt(ShopScene& scene, const LayoutBox& box, int left = 260, int top = 0)
{
    scene.mouse = {.x = left + box.left + box.width / 2, .y = top + box.top + box.height / 2};
}

void ExpectTheSameHelp(const HelpView& shown, const HelpView& expected, std::string_view field)
{
    EXPECT_EQ(shown.shown, expected.shown) << field;
    EXPECT_EQ(shown.text, expected.text) << field;
}

void ExpectTheSameCells(const std::vector<Client::Ui::GridCell>& shown,
                        const std::vector<Client::Ui::GridCell>& expected, std::string_view field)
{
    ASSERT_EQ(shown.size(), expected.size()) << field;
    for (std::size_t at = 0; at < shown.size(); ++at)
    {
        EXPECT_EQ(shown[at].filled, expected[at].filled) << field << "[" << at << "].filled";
        EXPECT_EQ(static_cast<int>(shown[at].mark), static_cast<int>(expected[at].mark))
            << field << "[" << at << "].mark";
    }
}

void ExpectTheSameOk(const Client::Hud::TradeOkView& shown, const Client::Hud::TradeOkView& expected,
                     std::string_view field)
{
    EXPECT_EQ(shown.on, expected.on) << field << ".on";
    EXPECT_EQ(shown.waiting, expected.waiting) << field << ".waiting";
}

// Field by field, so that a failure names the one that differs.
void ExpectTheSameView(const TradeView& shown, const TradeView& expected)
{
    ExpectTheSameCells(shown.otherCells, expected.otherCells, "otherCells");
    ExpectTheSameCells(shown.ownCells, expected.ownCells, "ownCells");
    ASSERT_EQ(shown.guilds.size(), expected.guilds.size()) << "guilds";
    for (std::size_t at = 0; at < shown.guilds.size(); ++at)
    {
        EXPECT_EQ(shown.guilds[at].mark.value, expected.guilds[at].mark.value) << "guilds[" << at << "].mark";
        EXPECT_EQ(shown.guilds[at].name, expected.guilds[at].name) << "guilds[" << at << "].name";
    }
    EXPECT_EQ(shown.title, expected.title);
    ExpectTheSameOk(shown.otherOk, expected.otherOk, "otherOk");
    ExpectTheSameOk(shown.ownOk, expected.ownOk, "ownOk");
    EXPECT_EQ(shown.moneyPressed, expected.moneyPressed);
    ExpectTheSameHelp(shown.moneyHelp, expected.moneyHelp, "moneyHelp");
    ExpectTheSameHelp(shown.okHelp, expected.okHelp, "okHelp");
    ExpectTheSameHelp(shown.closeHelp, expected.closeHelp, "closeHelp");
    EXPECT_EQ(shown.zenLabel, expected.zenLabel);
    EXPECT_EQ(shown.otherZen, expected.otherZen);
    EXPECT_EQ(static_cast<int>(shown.otherZenKind), static_cast<int>(expected.otherZenKind)) << "otherZenKind";
    EXPECT_EQ(shown.ownZen, expected.ownZen);
    EXPECT_EQ(static_cast<int>(shown.ownZenKind), static_cast<int>(expected.ownZenKind)) << "ownZenKind";
    EXPECT_EQ(shown.otherName, expected.otherName);
    EXPECT_EQ(shown.arrowTop, expected.arrowTop);
    EXPECT_EQ(shown.levelLabel, expected.levelLabel);
    EXPECT_EQ(shown.level, expected.level);
    EXPECT_EQ(shown.levelBracket, expected.levelBracket);
    EXPECT_EQ(shown.heroName, expected.heroName);
    EXPECT_EQ(static_cast<int>(shown.pulseAlpha), static_cast<int>(expected.pulseAlpha)) << "pulseAlpha";
    EXPECT_EQ(shown.warning, expected.warning);
    for (std::size_t line = 0; line < shown.lines.size(); ++line)
        EXPECT_EQ(shown.lines[line], expected.lines[line]) << "lines[" << line << "]";
    // A field added to the view and not compared above.
    EXPECT_TRUE(shown == expected);
}

// The cells the states' MarkTheGrid leaves: a cell of every mark from 0 and from 16, the last one a mark no kind knows,
// which keeps the one before.
std::vector<Client::Ui::GridCell> MarkedCells()
{
    constexpr std::array<ItemMark, 11> Marks{ItemMark::Normal,   ItemMark::Grey,         ItemMark::Over,
                                             ItemMark::Refused,  ItemMark::Jewel,        ItemMark::Worn,
                                             ItemMark::VeryWorn, ItemMark::NearlyBroken, ItemMark::Broken,
                                             ItemMark::Refused,  ItemMark::Refused};
    std::vector<Client::Ui::GridCell> cells(CellCount);
    for (std::size_t at = 0; at < Marks.size(); ++at)
    {
        cells[at] = {.filled = true, .mark = Marks[at]};
        cells[at + 16] = {.filled = false, .mark = Marks[at]};
    }
    return cells;
}

class TradeViewTest : public Client::Tests::GoldenDataTest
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

    [[nodiscard]] std::string Bytes(std::size_t index) const
    {
        return std::string(Client::Tables::TextOr(*m_data.text, index));
    }

    [[nodiscard]] std::string Text(std::size_t index) const
    {
        return Client::Core::DecodeWindows1252(Bytes(index));
    }

    [[nodiscard]] HelpView Help(std::size_t index) const
    {
        return {.shown = true, .text = Text(index)};
    }

    [[nodiscard]] std::string LevelOf(int bracket) const
    {
        return Client::Core::DecodeWindows1252(Client::Crt::Sprintf(Bytes(369), bracket));
    }

    // The state "comercio": an empty trade with "Otro", at level 1, the clock at 0.
    [[nodiscard]] TradeView TheTrade() const
    {
        TradeView view;
        view.otherCells.resize(CellCount);
        view.ownCells.resize(CellCount);
        view.title = Text(226);
        view.zenLabel = Text(Client::Tables::Texts::ZenText);
        view.otherZen = "0";
        view.ownZen = "0";
        view.otherName = "Otro";
        view.levelLabel = Text(Client::Tables::Texts::LevelText);
        view.level = LevelOf(10);
        view.heroName = "Heroe";
        view.warning = Text(370);
        view.lines = {Text(365), Text(366), Text(367)};
        return view;
    }

    // What each recorded state differs from TheTrade in.
    [[nodiscard]] std::map<std::string, std::function<void(TradeView&)>> Changes() const;

    Client::Tables::GameData m_data;
};

std::map<std::string, std::function<void(TradeView&)>> TradeViewTest::Changes() const
{
    std::map<std::string, std::function<void(TradeView&)>> changes;
    const auto ok = [](bool ownOn, bool ownWaits, bool otherOn, bool otherWaits)
    {
        return [=](TradeView& view)
        {
            view.ownOk = {.on = ownOn, .waiting = ownWaits};
            view.otherOk = {.on = otherOn, .waiting = otherWaits};
        };
    };
    changes["comercio-ok-propia"] = ok(true, false, false, false);
    changes["comercio-ok-propia-espera"] = ok(false, true, false, false);
    changes["comercio-ok-propia-espera-el-ultimo"] = ok(false, true, false, false);
    changes["comercio-ok-propia-puesta-en-espera"] = ok(true, true, false, false);
    changes["comercio-ok-otra"] = ok(false, false, true, false);
    changes["comercio-ok-otra-espera"] = ok(false, false, false, true);
    changes["comercio-ok-otra-puesta-en-espera"] = ok(false, false, true, true);
    changes["comercio-encima-zen"] = [this](TradeView& view) { view.moneyHelp = Help(227); };
    changes["comercio-apretado-zen"] = [this](TradeView& view)
    {
        view.moneyHelp = Help(227);
        view.moneyPressed = true;
    };
    for (const char* name : {"comercio-ayuda-ok", "comercio-apretado-ok"})
        changes[name] = [this](TradeView& view) { view.okHelp = Help(Client::Tables::Texts::ConfirmText); };
    for (const char* name : {"comercio-ayuda-salir", "comercio-apretado-salir"})
        changes[name] = [this](TradeView& view) { view.closeHelp = Help(Client::Tables::Texts::CancelText); };
    const auto zen = [](std::uint32_t other, std::uint32_t own)
    {
        return [=](TradeView& view)
        {
            view.otherZen = Client::Ui::FormatZen(other);
            view.otherZenKind = Client::Ui::ZenKindOf(other);
            view.ownZen = Client::Ui::FormatZen(own);
            view.ownZenKind = Client::Ui::ZenKindOf(own);
        };
    };
    for (const std::uint32_t edge : {100'000u, 1'000'000u, 10'000'000u})
    {
        changes[std::format("comercio-zen-{}-{}", edge - 1, edge)] = zen(edge - 1, edge);
        changes[std::format("comercio-zen-{}-{}", edge, edge - 1)] = zen(edge, edge - 1);
    }
    for (const auto& [level, bracket] : std::initializer_list<std::pair<int, int>>{
             {49, 10}, {50, 50}, {99, 50}, {100, 100}, {199, 100}, {200, 200}, {299, 200}, {300, 300}, {400, 300}})
    {
        changes[std::format("comercio-nivel-{}", level)] = [this, bracket](TradeView& view)
        {
            view.level = LevelOf(bracket);
            view.levelBracket = bracket;
        };
    }
    const auto clock = [](float arrowTop, std::uint8_t pulse)
    {
        return [=](TradeView& view)
        {
            view.arrowTop = arrowTop;
            view.pulseAlpha = pulse;
        };
    };
    changes["comercio-reloj-flecha-baja"] = clock(0x1.dp+4f, 255);
    changes["comercio-reloj-flecha-alta"] = clock(0x1.b00002p+4f, 255);
    changes["comercio-reloj-pulso-al-tope"] = clock(0x1.c1dd62p+4f, 255);
    changes["comercio-reloj-pulso-bajo-el-tope"] = clock(0x1.c37122p+4f, 253);
    changes["comercio-reloj-pulso-medio"] = clock(0x1.cdda74p+4f, 175);
    changes["comercio-reloj-pulso-75"] = clock(0x1.c01392p+4f, 75);
    const auto slotOf = [](std::int32_t index) { return Client::Guild::GuildMarkTextures::SlotOf(index, false); };
    changes["comercio-gremio"] = [slotOf](TradeView& view) { view.guilds = {{.mark = slotOf(3), .name = "Talas"}}; };
    changes["comercio-gremio-dos-entradas"] = [slotOf](TradeView& view)
    { view.guilds = {{.mark = slotOf(3), .name = "Talas"}, {.mark = slotOf(9), .name = "Ceibos"}}; };
    changes["comercio-nombre-de-diez"] = [](TradeView& view) { view.otherName = "Abcdefghij"; };
    changes["comercio-nombre-acentuado"] = [](TradeView& view) { view.otherName = "Pe\xC3\xB1\x61"; };
    changes["comercio-celdas"] = [](TradeView& view)
    {
        view.otherCells = MarkedCells();
        view.ownCells = MarkedCells();
    };
    changes["comercio-celda-desconocida-primera-de-la-segunda"] = [](TradeView& view)
    {
        view.otherCells[CellCount - 1].mark = ItemMark::Refused;
        view.ownCells[0] = {.filled = true, .mark = ItemMark::Refused};
    };
    return changes;
}

TEST_F(TradeViewTest, EachStateFillsItsView)
{
    const auto changes = Changes();
    std::size_t changed = 0;
    for (const PieceState& state : Client::Tests::TradeStates(ShopPiece::Trade))
    {
        SCOPED_TRACE(state.name);
        ShopScene scene(m_data, Screens[0]);
        std::vector<TradeView> shown;
        KeepTheViews(scene, shown);
        static_cast<void>(Client::Tests::DrawThePiece(scene, state));
        if (state.name == "comercio-cerrado")
        {
            EXPECT_TRUE(shown.empty());
            continue;
        }
        ASSERT_EQ(shown.size(), 1u);
        TradeView expected = TheTrade();
        if (const auto change = changes.find(state.name); change != changes.end())
        {
            change->second(expected);
            ++changed;
        }
        ExpectTheSameView(shown.front(), expected);
    }
    // Every change names a state.
    EXPECT_EQ(changed, changes.size());
}

// The recorded after.txt (rand(), the DC, the corners, the mouse) and "out" hand-off of each state, with a port that
// draws nothing: what is left is the fill's.
TEST_F(TradeViewTest, TheFillLeavesWhatTheDrawingLeft)
{
    const std::vector<std::string> after = RecordedLines(DataOf("after.txt"));
    std::map<std::string, BatchHandOff> handOffs;
    for (const RecordedCase& seam : Client::Tests::ReadRecordedCases(DataOf("handoff.txt")))
        handOffs.emplace(std::format("{}x{} {}", seam.screen.width, seam.screen.height, seam.name), seam.handOff);
    std::size_t line = 0;
    for (const PieceState& state : Client::Tests::TradeStates(ShopPiece::Trade))
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            std::vector<TradeView> shown;
            KeepTheViews(scene, shown);
            const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
            EXPECT_TRUE(drawing.vertices.empty());
            ASSERT_LT(line, after.size());
            const std::string filled =
                std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after);
            EXPECT_EQ(WithoutTheTexts(filled), WithoutTheTexts(after[line++]));
            const std::string out = std::format("{}x{} out {}", screen.width, screen.height, state.name);
            ASSERT_TRUE(handOffs.contains(out));
            EXPECT_EQ(drawing.out, handOffs.at(out));
        }
    }
    EXPECT_EQ(line, after.size());
}

// The arrow's top is 28 + sin(T · 0.01) stored as float and the pulse's alpha min(sin(T · 0.005) · 200 + 275, 255)
// cut (0x5f4489 and 0x5f4623).
TEST_F(TradeViewTest, TheArrowAndThePulseAreTheX87s)
{
    struct Clock
    {
        float time;
        float arrowTop;
        int alpha;
    };
    constexpr std::array<Clock, 10> Clocks{{{0.0f, 0x1.cp+4f, 255},
                                            {100.0f, 0x1.cd76aap+4f, 255},
                                            {157.0f, 0x1.dp+4f, 255},
                                            {314.5f, 0x1.bff20cp+4f, 255},
                                            {471.0f, 0x1.b00002p+4f, 255},
                                            {640.0f, 0x1.c1dd62p+4f, 255},
                                            {650.0f, 0x1.c37122p+4f, 253},
                                            {733.0f, 0x1.cdda74p+4f, 175},
                                            {942.0f, 0x1.c01392p+4f, 75},
                                            {1000.0f, 0x1.b74bbp+4f, 83}}};
    for (const Clock& clock : Clocks)
    {
        SCOPED_TRACE(clock.time);
        ShopScene scene(m_data, Vga);
        OpenTheTrade(scene);
        scene.worldClock = clock.time;
        std::vector<TradeView> shown;
        KeepTheViews(scene, shown);
        DrawOnce(scene);
        ASSERT_EQ(shown.size(), 1u);
        EXPECT_EQ(shown.front().arrowTop, clock.arrowTop);
        EXPECT_EQ(static_cast<int>(shown.front().pulseAlpha), clock.alpha);
    }
}

TEST_F(TradeViewTest, EveryMatchingGuildIsListedAndUploaded)
{
    ShopScene scene(m_data, Vga);
    OpenTheTrade(scene);
    scene.world.Trade().otherGuild = HeroGuildKey;
    PutTheGuild(scene, 3, HeroGuildKey, "Talas");
    PutTheGuild(scene, 5, HeroGuildKey + 1, "Otros");
    PutTheGuild(scene, Client::Kernel::GuildTableSize - 1, HeroGuildKey, "Ceibos");
    std::vector<TradeView> shown;
    KeepTheViews(scene, shown);

    DrawOnce(scene);

    ASSERT_EQ(shown.size(), 1u);
    const auto& guilds = shown.front().guilds;
    ASSERT_EQ(guilds.size(), 2u);
    EXPECT_EQ(guilds[0].name, "Talas");
    EXPECT_EQ(guilds[1].name, "Ceibos");
    EXPECT_TRUE(scene.store.Find(guilds[0].mark).has_value());
    EXPECT_TRUE(scene.store.Find(guilds[1].mark).has_value());
    EXPECT_FALSE(scene.store.Find(Client::Guild::GuildMarkTextures::SlotOf(5, false)).has_value());
}

TEST_F(TradeViewTest, WithoutTheMarksTableItStopsWithItsAddress)
{
    ShopScene scene(m_data, Vga);
    OpenTheTrade(scene);
    scene.world.Trade().otherGuild = HeroGuildKey;
    PutTheGuild(scene, 3, HeroGuildKey, "Talas");
    std::vector<TradeView> shown;
    KeepTheViews(scene, shown);
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    context.guildMarks = nullptr;

    const auto drawn = Draw(scene, context);

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x5f3c10"), std::string::npos) << drawn.Error();
    EXPECT_TRUE(shown.empty());
}

// 0x5e3660 keeps the color in effect for a warning outside its table, from the last cell of the other's grid to the
// first of the own.
TEST_F(TradeViewTest, TheSecondGridStartsFromTheFirstsMark)
{
    ShopScene scene(m_data, Vga);
    OpenTheTrade(scene);
    scene.world.Trade().otherGrid[CellCount - 1].warning = 5;
    scene.world.Trade().ownGrid[0].warning = 50;
    scene.world.Trade().ownGrid[1].warning = 0;
    std::vector<TradeView> shown;
    KeepTheViews(scene, shown);

    DrawOnce(scene);

    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown.front().ownCells[0].mark, ItemMark::Worn);
    EXPECT_EQ(shown.front().ownCells[1].mark, ItemMark::Normal);
}

TEST_F(TradeViewTest, TheFillsMouseTestsReadTheLayoutsBoxes)
{
    ShopScene scene(m_data, Vga);
    OpenTheTrade(scene);
    TradeLayout& layout = scene.world.Hud().tradeLayout;
    layout.window = {100, 10, 190, 433};
    layout.money = {50, 60, 24, 24};
    layout.ok = {80, 60, 24, 24};
    layout.close = {110, 60, 24, 24};
    std::vector<TradeView> shown;
    KeepTheViews(scene, shown);

    for (const LayoutBox* box : {&layout.money, &layout.ok, &layout.close})
    {
        PointAt(scene, *box, 100, 10);
        DrawOnce(scene);
    }

    ASSERT_EQ(shown.size(), 3u);
    EXPECT_TRUE(shown[0].moneyHelp.shown);
    EXPECT_TRUE(shown[1].okHelp.shown);
    EXPECT_TRUE(shown[2].closeHelp.shown);
}

// Before the fill, from the layout of the last draw; after the show, from the one that came back, which is kept.
TEST_F(TradeViewTest, ThePortsLayoutIsKept)
{
    ShopScene scene(m_data, Vga);
    OpenTheTrade(scene);
    Client::Kernel::HudState& hud = scene.world.Hud();
    hud.tradeLayout.window = {200, 10, 190, 433};
    TradeLayout moved;
    moved.window = {180, 4, 190, 433};
    moved.ok.top = 100;
    scene.world.States().tradePorts.show = [&](const TradeView&)
    {
        EXPECT_EQ(hud.tradeX, 200);
        EXPECT_EQ(hud.tradeY, 10);
        return std::optional{moved};
    };

    DrawOnce(scene);

    EXPECT_TRUE(hud.tradeLayout == moved);
    EXPECT_EQ(hud.tradeX, 180);
    EXPECT_EQ(hud.tradeY, 4);
    // A port that answers nothing keeps the last one.
    std::vector<TradeView> shown;
    KeepTheViews(scene, shown);
    DrawOnce(scene);
    EXPECT_EQ(shown.size(), 1u);
    EXPECT_TRUE(hud.tradeLayout == moved);
}

class TradeViewFrameTest : public Client::Tests::ShopGuiScene
{
};

TEST_F(TradeViewFrameTest, AFrameGivesTheTradesViewToItsPort)
{
    std::vector<TradeView> shown;
    m_world->States().tradePorts.show = [&shown](const TradeView& view)
    {
        shown.push_back(view);
        return std::optional<TradeLayout>{};
    };
    OpenByPacket(ShopPiece::Trade);

    Run("opened");

    EXPECT_EQ(shown.size(), 1u);
}

// The step right after an opening reads the corner of the last draw (Q-C650): the trade drawn at (200, 0), closed and
// opened again opens the zen's dialog from there before any draw.
TEST_F(TradeViewFrameTest, TheFirstStepKeepsTheLastCorner)
{
    m_world->States().tradePorts.show = [](const TradeView&)
    {
        TradeLayout moved;
        moved.window.left = 200;
        return std::optional{moved};
    };
    OpenByPacket(ShopPiece::Trade);
    Run("opened");
    Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
    ASSERT_TRUE(panels.CloseAll().HasValue());
    Run("closed");
    OpenByPacket(ShopPiece::Trade);
    MoveTo(200.0f + 26.0f + 12.5f, 390.0f + 12.5f, Client::Render::Canvas::Right);

    Button(Client::Input::MouseButton::Left, true);
    static_cast<void>(FrameLine("press"));
    Button(Client::Input::MouseButton::Left, false);

    EXPECT_EQ(m_world->Dialogs().current, 0x73);
}
} // namespace
