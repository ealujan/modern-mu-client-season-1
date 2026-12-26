#include "support/TradeScenes.h"

#include "Core/Expected.h"
#include "Guild/GuildMarks.h"
#include "Hud/PersonalShopView.h"
#include "Hud/TradeView.h"
#include "Hud/GamePersonalShopWindow.h"
#include "Hud/GameTradeWindow.h"
#include "Kernel/HudState.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ShopScenes.h"
#include "support/BarArt.h"
#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/GuildDirectory.h"
#include "Render/SpriteVertex.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <initializer_list>
#include <iterator>
#include <type_traits>

namespace Client::Tests
{
namespace
{
using Ui::ItemMark;

constexpr std::string_view CellsPrefix = "cells ";
constexpr std::string_view CellsSuffix = " cells=";

constexpr std::uint16_t Potion = 0x1c00;
constexpr std::int32_t HeroGuildKey = 7;
constexpr Core::PixelSize LargeScreen{2560, 1440};
constexpr Core::PixelSize SmallScreen{800, 600};
constexpr std::uint16_t OkOffSlot = 0x122;

using Setup = std::function<void(ShopScene&)>;

// The middle of `box`, counted from the window's corner at (260, 0).
Ui::Point MiddleOf(const Kernel::LayoutBox& box)
{
    return {WindowCornerX + box.left + box.width / 2, box.top + box.height / 2};
}

Setup Then(const Setup& first, Setup second)
{
    return [first, second = std::move(second)](ShopScene& scene)
    {
        first(scene);
        second(scene);
    };
}

Setup PointingAt(const Setup& first, const Kernel::LayoutBox& box)
{
    return Then(first, [box](ShopScene& scene) { scene.mouse = MiddleOf(box); });
}

Setup Pressing(const Setup& first)
{
    return Then(first, [](ShopScene& scene) { scene.leftDown = true; });
}

Setup AtClock(const Setup& first, float clock)
{
    return Then(first, [clock](ShopScene& scene) { scene.worldClock = clock; });
}

void PutText(auto& target, std::string_view text)
{
    target = {};
    for (std::size_t at = 0; at < text.size() && at + 1 < target.size(); ++at)
        target[at] = static_cast<std::remove_reference_t<decltype(target[0])>>(text[at]);
}

struct StateList
{
    ShopPiece piece{};
    std::vector<PieceState> states{};

    void Add(std::string name, Setup setUp, std::string sameAs = {})
    {
        states.push_back(
            {.name = std::move(name), .piece = piece, .setUp = std::move(setUp), .sameAs = std::move(sameAs)});
    }

    // At one screen of its own, where the recording's two would not show what the name says.
    void AddAt(std::string name, Setup setUp, Core::PixelSize screen, int interfacePercent = 100)
    {
        Add(std::move(name), std::move(setUp));
        states.back().interfacePercent = interfacePercent;
        states.back().screen = screen;
    }
};

// The inventory open and empty, the grids empty, the hero and the other named, and nothing drawn yet.
void TheTrade(ShopScene& scene)
{
    TheEmptyInventory(scene);
    EmptyTheShopGrids(scene.world);
    OpenTheGridsWindow(scene.world, ShopGrid::TradeOwn);
    scene.world.Hud().inventoryX = InventoryCornerX;
    PutText(scene.world.Hero().name, "Heroe");
    PutText(scene.world.Trade().otherName, "Otro");
    scene.world.Trade().otherLevel = 1;
}

Setup Trading(std::function<void(Kernel::TradeState&)> set)
{
    return Then(TheTrade, [set = std::move(set)](ShopScene& scene) { set(scene.world.Trade()); });
}

void AddTheOks(StateList& list)
{
    const Setup ownOn = Trading([](Kernel::TradeState& trade) { trade.ownOk = 1; });
    list.Add("comercio-ok-propia", ownOn);
    list.Add("comercio-ok-propia-espera", Trading([](Kernel::TradeState& trade) { trade.okWait = 150; }));
    list.Add("comercio-ok-propia-espera-el-ultimo", Trading([](Kernel::TradeState& trade) { trade.okWait = 1; }),
             "comercio-ok-propia-espera");
    list.Add("comercio-ok-propia-puesta-en-espera", Trading(
                                                        [](Kernel::TradeState& trade)
                                                        {
                                                            trade.ownOk = 1;
                                                            trade.okWait = 150;
                                                        }));
    list.Add("comercio-ok-otra", Trading([](Kernel::TradeState& trade) { trade.otherOk = 1; }));
    // Nobody writes a 0x78abac4 above 0: the state is written by hand, to hold the other's red.
    list.Add("comercio-ok-otra-espera", Trading([](Kernel::TradeState& trade) { trade.field78abac4 = 1; }));
    list.Add("comercio-ok-otra-puesta-en-espera", Trading(
                                                      [](Kernel::TradeState& trade)
                                                      {
                                                          trade.otherOk = 1;
                                                          trade.field78abac4 = 1;
                                                      }));
}

void AddTheTradeButtons(StateList& list)
{
    const TradeBoxes layout;
    list.Add("comercio-encima-zen", PointingAt(TheTrade, layout.money));
    list.Add("comercio-apretado-zen", Pressing(PointingAt(TheTrade, layout.money)));
    list.Add("comercio-apretado-fuera", Pressing(TheTrade), "comercio");
    list.Add("comercio-ayuda-ok", PointingAt(TheTrade, layout.ok));
    list.Add("comercio-apretado-ok", Pressing(PointingAt(TheTrade, layout.ok)), "comercio-ayuda-ok");
    // The help of the own OK while it waits: the quad red, the help white.
    list.Add("comercio-ayuda-ok-espera",
             PointingAt(Trading([](Kernel::TradeState& trade) { trade.okWait = 150; }), layout.ok));
    list.Add("comercio-ayuda-salir", PointingAt(TheTrade, layout.close));
    list.Add("comercio-apretado-salir", Pressing(PointingAt(TheTrade, layout.close)), "comercio-ayuda-salir");
}

Setup Zen(std::uint32_t other, std::uint32_t own)
{
    return Trading(
        [other, own](Kernel::TradeState& trade)
        {
            trade.otherMoney = other;
            trade.ownMoney = own;
        });
}

void AddTheZen(StateList& list)
{
    // Both sides of each edge of the colour, on each side of the trade.
    for (const std::uint32_t edge : {100'000u, 1'000'000u, 10'000'000u})
    {
        list.Add(std::format("comercio-zen-{}-{}", edge - 1, edge), Zen(edge - 1, edge));
        list.Add(std::format("comercio-zen-{}-{}", edge, edge - 1), Zen(edge, edge - 1));
    }
}

void AddTheLevels(StateList& list)
{
    const auto add = [&list](std::uint32_t level, std::string sameAs = {})
    {
        list.Add(std::format("comercio-nivel-{}", level),
                 Trading([level](Kernel::TradeState& trade) { trade.otherLevel = level; }), std::move(sameAs));
    };
    add(49, "comercio");
    add(50);
    add(99, "comercio-nivel-50");
    add(100);
    add(199, "comercio-nivel-100");
    add(200);
    add(299, "comercio-nivel-200");
    add(300);
    add(400, "comercio-nivel-300");
}

// The arrow's top is 28 + sin(T · 0.01) and the pulse's alpha sin(T · 0.005) · 200 + 275, at most 255.
void AddTheClocks(StateList& list)
{
    for (const auto& [name, clock] :
         std::initializer_list<std::pair<std::string_view, float>>{{"comercio-reloj-flecha-baja", 157.0f},
                                                                   {"comercio-reloj-flecha-alta", 471.0f},
                                                                   {"comercio-reloj-pulso-al-tope", 640.0f},
                                                                   {"comercio-reloj-pulso-bajo-el-tope", 650.0f},
                                                                   {"comercio-reloj-pulso-medio", 733.0f},
                                                                   {"comercio-reloj-pulso-75", 942.0f}})
        list.Add(std::string(name), AtClock(TheTrade, clock));
}

// The guild table's entry `index` with the other's key, as a 66 leaves it.
void PutTheGuild(ShopScene& scene, std::size_t index, std::int32_t key, std::string_view name, std::uint8_t colour)
{
    auto& entry = scene.world.States().guild.table[index];
    entry.key = key;
    PutText(entry.guildName, name);
    for (std::size_t at = 0; at < entry.mark.size(); ++at)
        entry.mark[at] = static_cast<std::uint8_t>(at % 3 == 0 ? colour : 0);
}

void AddTheGuilds(StateList& list)
{
    const auto trading = [](std::int32_t other)
    { return Trading([other](Kernel::TradeState& trade) { trade.otherGuild = other; }); };
    const Setup one =
        Then(trading(HeroGuildKey), [](ShopScene& scene) { PutTheGuild(scene, 3, HeroGuildKey, "Talas", 2); });
    list.Add("comercio-gremio", one);
    list.Add("comercio-gremio-dos-entradas",
             Then(one, [](ShopScene& scene) { PutTheGuild(scene, 9, HeroGuildKey, "Ceibos", 5); }));
    list.Add("comercio-gremio-ausente",
             Then(trading(HeroGuildKey + 1), [](ShopScene& scene) { PutTheGuild(scene, 3, HeroGuildKey, "Talas", 2); }),
             "comercio");
    list.Add("comercio-gremio-sin-gremio",
             Then(trading(-1), [](ShopScene& scene) { PutTheGuild(scene, 3, HeroGuildKey, "Talas", 2); }), "comercio");
}

// A cell of every mark from `origin`, the last one a mark no kind knows.
void MarkTheGrid(ShopScene& scene, ShopGrid grid)
{
    constexpr std::array<std::uint8_t, 11> Marks{0, 1, 2, 3, 4, 5, 6, 7, 8, 99, 50};
    const auto cells = CellsOfGrid(scene.world, grid);
    for (std::size_t at = 0; at < Marks.size(); ++at)
    {
        PutGridItem(cells, at, Potion, 1, 1, 1);
        cells[at].warning = Marks[at];
        // An empty cell marked too.
        cells[at + GridCellsAcross * 2].warning = Marks[at];
    }
}

// The other's grid is drawn first and ends coloured; the own grid starts with a mark no kind knows.
void MarkTheSecondGridFirst(ShopScene& scene)
{
    const auto other = CellsOfGrid(scene.world, ShopGrid::TradeOther);
    other[Kernel::TradeGridCells - 1].warning = 3;
    const auto own = CellsOfGrid(scene.world, ShopGrid::TradeOwn);
    PutGridItem(own, 0, Potion, 1, 1, 1);
    own[0].warning = 50;
}

std::vector<PieceState> OfTheTrade()
{
    StateList list{.piece = ShopPiece::Trade};
    list.Add("comercio-cerrado", Then(TheTrade, [](ShopScene& scene) { scene.world.Panels().trade = 0; }));
    list.Add("comercio", TheTrade);
    AddTheOks(list);
    AddTheTradeButtons(list);
    AddTheZen(list);
    AddTheLevels(list);
    AddTheClocks(list);
    AddTheGuilds(list);
    list.Add("comercio-nombre-de-diez",
             Trading([](Kernel::TradeState& trade) { PutText(trade.otherName, "Abcdefghij"); }));
    list.Add("comercio-nombre-acentuado",
             Trading([](Kernel::TradeState& trade) { PutText(trade.otherName, "Pe\xF1\x61"); }));
    list.Add("comercio-celdas", Then(TheTrade,
                                     [](ShopScene& scene)
                                     {
                                         MarkTheGrid(scene, ShopGrid::TradeOther);
                                         MarkTheGrid(scene, ShopGrid::TradeOwn);
                                     }));
    list.Add("comercio-celda-desconocida-primera-de-la-segunda", Then(TheTrade, MarkTheSecondGridFirst));
    return std::move(list.states);
}

// The inventory and the personal shop open, the grid empty: the own one, closed and without a title.
void TheOwnShop(ShopScene& scene)
{
    TheEmptyInventory(scene);
    EmptyTheShopGrids(scene.world);
    OpenTheGridsWindow(scene.world, ShopGrid::OwnShop);
    scene.world.Hud().inventoryX = InventoryCornerX;
}

void TheOthersShop(ShopScene& scene)
{
    TheOwnShop(scene);
    scene.world.PersonalShop().mode = Kernel::OtherShopView;
}

Setup Titled(const Setup& first, std::string title)
{
    return Then(first, [title = std::move(title)](ShopScene& scene) { scene.world.PersonalShop().ownTitle = title; });
}

Setup Open(const Setup& first)
{
    return Then(first, [](ShopScene& scene) { scene.world.PersonalShop().ownOpen = 1; });
}

void AddTheOwnShops(StateList& list)
{
    const PersonalShopBoxes layout;
    const Setup titled = Titled(TheOwnShop, "Arcos baratos");
    list.Add("tp-propia", TheOwnShop);
    list.Add("tp-propia-abierta", Open(TheOwnShop));
    list.Add("tp-propia-titulo", titled);
    list.Add("tp-propia-abierta-titulo", Open(titled));
    list.Add("tp-propia-encima-de-abrir", PointingAt(TheOwnShop, layout.open), "tp-propia");
    list.Add("tp-propia-apretado-salir", Pressing(PointingAt(TheOwnShop, layout.close)), "tp-propia");
    list.Add("tp-titulo-de-36", Titled(TheOwnShop, "Treinta y seis bytes de titulo, ya!!"));
    list.Add("tp-titulo-acentuado", Titled(TheOwnShop, "Ni\xF1o y se\xF1or"));
    // The status strip is as tall as the font's step plus 2, in reference units.
    // LargeScreen is above the windows' ceiling, where the interface's size still tells.
    for (const int percent : {100, 150})
    {
        list.AddAt(std::format("tp-propia-franja-{}", percent), TheOwnShop, LargeScreen, percent);
        list.AddAt(std::format("tp-propia-abierta-franja-{}", percent), Open(TheOwnShop), LargeScreen, percent);
    }
    // On a small screen the font's step is another height in reference units.
    list.AddAt("tp-propia-franja-800x600", TheOwnShop, SmallScreen);
    list.AddAt("tp-propia-abierta-franja-800x600", Open(TheOwnShop), SmallScreen);
}

std::vector<PieceState> OfThePersonalShop()
{
    StateList list{.piece = ShopPiece::PersonalShop};
    list.Add("tp-cerrada", Then(TheOwnShop, [](ShopScene& scene) { scene.world.Panels().personalShop = 0; }));
    AddTheOwnShops(list);
    const Setup others = Titled(TheOthersShop, "Arcos baratos");
    list.Add("tp-otra-titulo", others);
    list.Add("tp-otra-sin-titulo", TheOthersShop);
    // The own shop open changes nothing in another's.
    list.Add("tp-otra-con-la-propia-abierta", Open(others), "tp-otra-titulo");
    list.Add("tp-modo-0", Then(TheOwnShop, [](ShopScene& scene) { scene.world.PersonalShop().mode = 0; }));
    list.Add("tp-reloj-pulso-medio", AtClock(TheOwnShop, 733.0f));
    list.Add("tp-reloj-pulso-75", AtClock(TheOwnShop, 942.0f));
    list.Add("tp-otra-reloj-pulso-75", AtClock(others, 942.0f));
    list.Add("tp-celdas", Then(TheOwnShop, [](ShopScene& scene) { MarkTheGrid(scene, ShopGrid::OwnShop); }));
    list.Add("tp-otra-celdas", Then(others, [](ShopScene& scene) { MarkTheGrid(scene, ShopGrid::OtherShop); }));
    list.Add("tp-celda-desconocida-primera", Then(TheOwnShop,
                                                  [](ShopScene& scene)
                                                  {
                                                      const auto cells = CellsOfGrid(scene.world, ShopGrid::OwnShop);
                                                      PutGridItem(cells, 0, Potion, 1, 1, 1);
                                                      cells[0].warning = 50;
                                                  }));
    return std::move(list.states);
}

// The other's guild mark is painted into its own slot: named by its pixels, not by the slot.
std::string NameOf(ShopScene& scene, std::optional<Render::TextureSlot> slot)
{
    const auto first = Guild::GuildMarkTextures::SlotOf(0, false).value;
    const auto last = Guild::GuildMarkTextures::SlotOf(static_cast<std::int32_t>(Kernel::GuildTableSize), false).value;
    if (slot && slot->value >= first && slot->value < last)
        return "mark " + TextNamed(scene.store, *slot);
    // 0x122, the OK without its mark: in neither of the sets the inventory's names come from.
    if (slot && slot->value == OkOffSlot)
        return "Interface\\accept_box01.jpg";
    return InventoryTextureName(scene.store, slot);
}

bool IsACell(const DrawnVertex& vertex)
{
    return vertex.texture.ends_with("InventoryBox2.jpg") || vertex.texture.ends_with("Item_box.jpg");
}
} // namespace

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

// The cells the states' MarkTheGrid leaves: a cell of every mark from 0 and from 16, the last one a mark no kind knows,
// which keeps the one before.
std::vector<Ui::GridCell> MarkedCells()
{
    constexpr std::array<ItemMark, 11> Marks{ItemMark::Normal,   ItemMark::Grey,         ItemMark::Over,
                                             ItemMark::Refused,  ItemMark::Jewel,        ItemMark::Worn,
                                             ItemMark::VeryWorn, ItemMark::NearlyBroken, ItemMark::Broken,
                                             ItemMark::Refused,  ItemMark::Refused};
    std::vector<Ui::GridCell> cells(GridCellCount);
    for (std::size_t at = 0; at < Marks.size(); ++at)
    {
        cells[at] = {.filled = true, .mark = Marks[at]};
        cells[at + 2 * GridCellsAcross] = {.filled = false, .mark = Marks[at]};
    }
    return cells;
}

void ExpectTheSameCells(const std::vector<Ui::GridCell>& shown, const std::vector<Ui::GridCell>& expected,
                        std::string_view field)
{
    ASSERT_EQ(shown.size(), expected.size()) << field;
    for (std::size_t at = 0; at < shown.size(); ++at)
    {
        EXPECT_EQ(shown[at].filled, expected[at].filled) << field << "[" << at << "].filled";
        EXPECT_EQ(static_cast<int>(shown[at].mark), static_cast<int>(expected[at].mark))
            << field << "[" << at << "].mark";
    }
}

std::vector<PieceState> TradeStates(ShopPiece piece)
{
    switch (piece)
    {
    case ShopPiece::Trade:
        return OfTheTrade();
    case ShopPiece::PersonalShop:
        return OfThePersonalShop();
    default:
        ADD_FAILURE() << "not one of the windows of this task";
        return {};
    }
}

void LeaveTheTextAsTheInventory(Kernel::HudState& hud)
{
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu},
                                              .background = Render::PackedColor{0x00000064u}};
}

PieceDrawing DrawTheTradePiece(ShopScene& scene, const PieceState& state)
{
    PieceDrawing drawing;
    const ScopedInterfaceScale scale(state.interfacePercent);
    scene.sprites.SetBlend(Render::BlendMode::Alpha);
    scene.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    if (state.piece == ShopPiece::Trade)
        LeaveTheTextAsTheInventory(scene.world.Hud());
    state.setUp(scene);
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = ShopContextOf(scene);
    drawing.in = HandOffOf(scene.sprites);
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        const Core::Expected<void, std::string> drawn =
            state.piece == ShopPiece::Trade
                ? Hud::DrawTheTradeWindow(context, scene.world.States().guild, panels, &scene.world.States().tradePorts)
                : Hud::DrawThePersonalShopWindow(context, panels, &scene.world.States().personalShopPorts);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    }
    drawing.out = HandOffOf(scene.sprites);
    drawing.vertices =
        VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot) { return NameOf(scene, slot); });
    drawing.after = AfterOf(scene, "-");
    return drawing;
}

std::optional<Hud::TradeView> TradeViewOf(ShopScene& scene, const PieceState& state)
{
    std::optional<Hud::TradeView> view;
    scene.world.States().tradePorts.show = [&view](const Hud::TradeView& shown)
    {
        view = shown;
        return std::optional<Kernel::TradeLayout>{};
    };
    static_cast<void>(DrawTheTradePiece(scene, state));
    scene.world.States().tradePorts = {};
    return view;
}

std::optional<Hud::PersonalShopView> PersonalShopViewOf(ShopScene& scene, const PieceState& state)
{
    std::optional<Hud::PersonalShopView> view;
    scene.world.States().personalShopPorts.show = [&view](const Hud::PersonalShopView& shown)
    {
        view = shown;
        return std::optional<Kernel::PersonalShopLayout>{};
    };
    static_cast<void>(DrawTheTradePiece(scene, state));
    scene.world.States().personalShopPorts = {};
    return view;
}

std::vector<RecordedCase> CompactedTradeDrawings(const std::vector<RecordedCase>& drawings)
{
    std::vector<RecordedCase> blocks;
    std::vector<RecordedCase> kept;
    for (const RecordedCase& drawing : drawings)
    {
        RecordedCase without = drawing;
        const auto first = std::ranges::find_if(without.vertices, IsACell);
        const auto last = std::find_if_not(first, without.vertices.end(), IsACell);
        if (first != last)
        {
            const std::vector<DrawnVertex> run(first, last);
            auto block = std::ranges::find_if(blocks, [&](const RecordedCase& known)
                                              { return known.screen == drawing.screen && known.vertices == run; });
            if (block == blocks.end())
            {
                blocks.push_back({.name = std::string(CellsPrefix) + drawing.name,
                                  .screen = drawing.screen,
                                  .vertices = run,
                                  .handOff = drawing.handOff});
                block = std::prev(blocks.end());
            }
            without.name += std::format("{}{}@{}", CellsSuffix, block->name.substr(CellsPrefix.size()),
                                        first - without.vertices.begin());
            without.vertices.erase(first, last);
        }
        kept.push_back(std::move(without));
    }
    kept.insert(kept.end(), blocks.begin(), blocks.end());
    return kept;
}

std::vector<RecordedCase> TradeDrawingsOf(const std::filesystem::path& path)
{
    const std::vector<RecordedCase> recorded = ReadRecordedCases(path);
    std::vector<RecordedCase> drawings;
    for (const RecordedCase& kept : recorded)
    {
        if (kept.name.starts_with(CellsPrefix))
            continue;
        RecordedCase drawing = kept;
        const std::size_t at = kept.name.find(CellsSuffix);
        if (at != std::string::npos)
        {
            const std::size_t mark = kept.name.rfind('@');
            const std::string name =
                std::string(CellsPrefix) + kept.name.substr(at + CellsSuffix.size(), mark - at - CellsSuffix.size());
            const auto block = std::ranges::find_if(recorded, [&](const RecordedCase& known)
                                                    { return known.screen == kept.screen && known.name == name; });
            const auto place = static_cast<std::size_t>(std::stoul(kept.name.substr(mark + 1)));
            if (block == recorded.end() || place > drawing.vertices.size())
            {
                ADD_FAILURE() << path << ": no " << name;
                continue;
            }
            drawing.name = kept.name.substr(0, at);
            drawing.vertices.insert(drawing.vertices.begin() + static_cast<std::ptrdiff_t>(place),
                                    block->vertices.begin(), block->vertices.end());
        }
        drawings.push_back(std::move(drawing));
    }
    return drawings;
}
} // namespace Client::Tests
