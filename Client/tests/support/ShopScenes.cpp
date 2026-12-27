#include "support/ShopScenes.h"

#include "Guild/GuildMarks.h"
#include "Kernel/GuildDirectory.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Items/InventoryMoves.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/HudState.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/Pass3D.h"
#include "Render/TextureSlot.h"
#include "Scenes/GameScene.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/Bytes.h"
#include "support/ChaosScenes.h"
#include "support/GameHudContexts.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/ShopNpcScenes.h"
#include "support/TradeScenes.h"
#include "support/TrainerScenes.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <filesystem>

namespace Client::Tests
{
namespace
{
constexpr std::int32_t TrainerBoxShown = 3;
constexpr std::int32_t CastleListWithInventory = 3;
constexpr std::uint8_t GuildMaster = 0x80;
constexpr std::uint16_t Potion = 0x1c00;
constexpr std::uint16_t Bundle = 0x181e;

// The corner each window's draw writes, for the grid's window.
void PutTheCorner(Kernel::WorldState& world, ShopGrid grid)
{
    switch (grid)
    {
    case ShopGrid::TradeOwn:
    case ShopGrid::TradeOther:
        world.Hud().tradeX = WindowCornerX;
        world.Hud().tradeY = 0;
        break;
    case ShopGrid::OwnShop:
    case ShopGrid::OtherShop:
        world.PersonalShop().windowX = WindowCornerX;
        world.PersonalShop().windowY = 0;
        break;
    case ShopGrid::TrainerBox:
        break;
    default:
        world.GameUi().npcWindowX = WindowCornerX;
        world.GameUi().npcWindowY = 0;
        break;
    }
}

std::string Bits(const Render::PackedColor& color)
{
    return std::format("{:08x}", Render::BitsOf(color));
}

std::string CountsText(const std::vector<std::string>& shown)
{
    std::string joined;
    for (const std::string& view : shown)
        joined += view;
    return joined.empty() ? "-" : joined;
}

// A potion of 1, of 2 and of 255, a bundle of level 0 and of level 2, and a 2 × 4 item.
void FillTheGrid(ShopScene& scene, ShopGrid grid)
{
    const std::span<Kernel::ItemState> cells = CellsOfGrid(scene.world, grid);
    PutGridItem(cells, 0, Potion, 1, 1, 1);
    PutGridItem(cells, 1, Potion + 1, 1, 1, 2);
    PutGridItem(cells, 2, Potion + 8, 1, 1, 255);
    PutGridItem(cells, 3, Bundle, 1, 1, 1, 0);
    PutGridItem(cells, 4, Bundle, 1, 1, 1, 2);
    PutGridItem(cells, 6, TypeOfSize(scene.data, 2, 4), 2, 4, 20);
}

// The inventory's window open and empty, the grid's window over it and the corners its draw leaves.
void TheGridsWindow(ShopScene& scene, ShopGrid grid)
{
    TheEmptyInventory(scene);
    EmptyTheShopGrids(scene.world);
    OpenTheGridsWindow(scene.world, grid);
    scene.world.Hud().inventoryX = InventoryCornerX;
    scene.world.Hud().inventoryY = 0;
    PutTheCorner(scene.world, grid);
}

PieceState GridState(std::string name, std::function<void(ShopScene&)> setUp, std::string sameAs = {})
{
    return {
        .name = std::move(name), .piece = ShopPiece::Numbers, .setUp = std::move(setUp), .sameAs = std::move(sameAs)};
}

// Full grids at the same place draw the same numbers and items: the code cannot tell their windows apart.
std::string TwinOfTheFullGrid(ShopGrid grid)
{
    switch (grid)
    {
    case ShopGrid::Vault:
        return "tienda-llena";
    case ShopGrid::CastleCraft:
    case ShopGrid::TrainerBox:
    case ShopGrid::OwnShop:
    case ShopGrid::OtherShop:
        return "caos-llena";
    default:
        return {};
    }
}

// An empty grid draws no number and no item, whichever it is.
std::string TwinOfTheEmptyGrid(ShopGrid grid)
{
    return grid == ShopGrid::Shop ? std::string() : std::string("tienda-vacia");
}

void AddTheMixedStates(std::vector<PieceState>& states)
{
    states.push_back(GridState("tienda-junto-al-inventario",
                               [](ShopScene& scene)
                               {
                                   TheGridsWindow(scene, ShopGrid::Shop);
                                   FillTheGrid(scene, ShopGrid::Shop);
                                   PutInventoryItem(scene.world, 0, Potion, 1, 1, 7);
                                   PutInventoryItem(scene.world, 9, Bundle, 1, 1, 1, 1);
                               }));
    states.push_back(GridState("comercio-las-dos",
                               [](ShopScene& scene)
                               {
                                   TheGridsWindow(scene, ShopGrid::TradeOwn);
                                   FillTheGrid(scene, ShopGrid::TradeOwn);
                                   FillTheGrid(scene, ShopGrid::TradeOther);
                               }));
    states.push_back(GridState(
        "castillo-sin-oficio",
        [](ShopScene& scene)
        {
            TheGridsWindow(scene, ShopGrid::CastleCraft);
            FillTheGrid(scene, ShopGrid::CastleCraft);
            scene.world.Hero().guildStatus = 0;
        },
        "tienda-vacia"));
}

struct SceneCells
{
    std::string_view name;
    std::span<const Kernel::ItemState> cells;
};

std::string ItemsText(std::span<const Kernel::ItemState> cells)
{
    std::string listed;
    for (std::size_t at = 0; at < cells.size(); ++at)
    {
        const Kernel::ItemState& item = cells[at];
        if (item.id != Kernel::EmptyOwnItemId && item.occupied != 0)
            listed += std::format("{}:{:04x}/{},", at, item.id, item.durability);
    }
    return listed.empty() ? "-" : listed;
}

std::string GridsText(const Kernel::WorldState& world)
{
    const std::array<SceneCells, 7> grids{{{"inv", world.Inventory().cells},
                                           {"second", world.Inventory().secondCells},
                                           {"npc", world.NpcGrids().grid},
                                           {"chaos", world.NpcGrids().chaosBox},
                                           {"trainer", world.NpcGrids().trainerBox},
                                           {"own", world.Trade().ownGrid},
                                           {"other", world.Trade().otherGrid}}};
    std::string joined;
    for (const SceneCells& grid : grids)
        joined += std::format(" {}={}", grid.name, ItemsText(grid.cells));
    return joined;
}

Ui::PanelId PanelOfGrid(ShopGrid grid)
{
    switch (grid)
    {
    case ShopGrid::Shop:
        return Ui::NpcShopPanel;
    case ShopGrid::Vault:
        return Ui::WarehousePanel;
    case ShopGrid::TradeOwn:
    case ShopGrid::TradeOther:
        return Ui::TradePanel;
    case ShopGrid::ChaosBox:
        return Ui::ChaosBoxPanel;
    case ShopGrid::CastleCraft:
        return Ui::CastleSiegeListPanel;
    case ShopGrid::TrainerBox:
        return Ui::TrainerPanel;
    case ShopGrid::OwnShop:
        return Ui::PersonalShopPanel;
    case ShopGrid::OtherShop:
        return Ui::OtherShopPanel;
    }
    return 0;
}
} // namespace

std::string AfterOf(const ShopScene& scene, const std::string& counts)
{
    const Kernel::WorldState& world = scene.world;
    const Kernel::HudState& hud = world.Hud();
    const Kernel::MouseState& mouse = world.Mouse();
    const Ui::GameUiState& ui = world.GameUi();
    return std::format("rand={:08x} text={} background={} font={} measure={}x{} npc={},{} trade={},{} shop={},{} "
                       "inventory={},{} mouse={},{},{},{} price={} texts={} counts={}",
                       scene.random.State(), Bits(hud.textColors.text), Bits(hud.textColors.background),
                       static_cast<int>(hud.dcFont), hud.arrowsTextWidth, hud.arrowsTextHeight, ui.npcWindowX,
                       ui.npcWindowY, hud.tradeX, hud.tradeY, world.PersonalShop().windowX,
                       world.PersonalShop().windowY, hud.inventoryX, hud.inventoryY, ui.mouseOnUi,
                       mouse.pendingClick ? 1 : 0, mouse.releasedClick ? 1 : 0, mouse.leftHeld ? 1 : 0,
                       world.States().chaosMix.mixPrice, scene.noted.Drawn(), counts);
}

Ui::GameHudContext ShopContextOf(ShopScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.noted);
    context.texts = scene.ownTexts ? &*scene.ownTexts : &*scene.data.text;
    context.items = &scene.data.items->table;
    context.skills = &*scene.data.skills;
    context.worldClock = scene.worldClock;
    context.mouse = scene.mouse;
    context.leftDown = scene.leftDown;
    context.guildMarks = &scene.marks;
    return context;
}

bool IsAGuildMark(Render::TextureSlot slot)
{
    const auto first = Guild::GuildMarkTextures::SlotOf(0, false).value;
    const auto last = Guild::GuildMarkTextures::SlotOf(static_cast<std::int32_t>(Kernel::GuildTableSize), false).value;
    return slot.value >= first && slot.value < last;
}

std::string WithoutTheTexts(const std::string& line)
{
    const std::size_t from = line.find(" texts=");
    const std::size_t to = line.find(" counts=");
    return from == std::string::npos || to == std::string::npos ? line : line.substr(0, from) + line.substr(to);
}

std::string RecordedAfterOf(const std::filesystem::path& after, std::string_view state, Core::PixelSize screen)
{
    const std::string prefix = std::format("{} {}x{} ", state, screen.width, screen.height);
    std::ifstream file(after);
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        if (line.starts_with(prefix))
            return line.substr(prefix.size());
    }
    return {};
}

std::string DrawnTextsOf(const std::string& after)
{
    const std::size_t from = after.find(" texts=") + 7;
    std::string drawn = after.substr(from, after.find(" counts=") - from);
    if (drawn.ends_with('|'))
        drawn.pop_back();
    return drawn;
}

std::string RecordedColorOf(const std::string& after, std::string_view textHex)
{
    std::string_view texts = after;
    std::string_view styles = after;
    texts.remove_prefix(after.find(" texts=") + 7);
    styles.remove_prefix(after.find(" styles=") + 8);
    std::string color;
    while (!texts.empty() && !styles.empty() && !texts.starts_with(' '))
    {
        const std::string_view text = texts.substr(0, texts.find('|'));
        // font:color:background
        if (text == textHex)
            color = styles.substr(styles.find(':') + 1, 8);
        texts.remove_prefix(text.size() + 1);
        styles.remove_prefix(styles.find('|') + 1);
    }
    return color;
}

const GridPlace& PlaceOfGrid(ShopGrid grid)
{
    const auto found = std::ranges::find(ShopGrids, grid, &GridPlace::grid);
    return found != ShopGrids.end() ? *found : ShopGrids.front();
}

std::span<Kernel::ItemState> CellsOfGrid(Kernel::WorldState& world, ShopGrid grid)
{
    switch (grid)
    {
    case ShopGrid::Shop:
    case ShopGrid::Vault:
        return world.NpcGrids().grid;
    case ShopGrid::TradeOwn:
        return world.Trade().ownGrid;
    case ShopGrid::TradeOther:
        return world.Trade().otherGrid;
    case ShopGrid::ChaosBox:
    case ShopGrid::CastleCraft:
        return world.NpcGrids().chaosBox;
    case ShopGrid::TrainerBox:
        return world.NpcGrids().trainerBox;
    default:
        return world.Inventory().secondCells;
    }
}

void PutGridItem(std::span<Kernel::ItemState> cells, std::size_t origin, std::uint16_t type, std::size_t width,
                 std::size_t height, std::uint8_t durability, std::uint32_t level)
{
    for (std::size_t y = 0; y < height; ++y)
    {
        for (std::size_t x = 0; x < width; ++x)
        {
            Kernel::ItemState& item = cells[origin + y * GridCellsAcross + x];
            item = Kernel::ItemState{};
            item.id = type;
            item.durability = durability;
            item.scalar1Low = level << 3U;
            item.occupied = x == 0 && y == 0 ? 1u : 0u;
            item.gridColumn = static_cast<std::uint8_t>(origin % GridCellsAcross);
            item.gridRow = static_cast<std::uint8_t>(origin / GridCellsAcross);
        }
    }
}

void MarkTheGrid(ShopScene& scene, ShopGrid grid)
{
    constexpr std::array<std::uint8_t, 11> Marks{0, 1, 2, 3, 4, 5, 6, 7, 8, 99, 50};
    constexpr std::uint16_t MarkedItem = 0x1c00;
    const auto cells = CellsOfGrid(scene.world, grid);
    for (std::size_t at = 0; at < Marks.size(); ++at)
    {
        PutGridItem(cells, at, MarkedItem, 1, 1, 1);
        cells[at].warning = Marks[at];
        // An empty cell marked too.
        cells[at + GridCellsAcross * 2].warning = Marks[at];
    }
}

std::uint16_t TypeOfSize(const Tables::GameData& data, int width, int height)
{
    constexpr std::uint16_t Types = 16 * 512;
    for (std::uint16_t type = 0; type < Types; ++type)
    {
        const auto footprint = Items::ItemFootprintOf(&data.items->table, type, "TypeOfSize");
        if (footprint.HasValue() && footprint.Value().width == width && footprint.Value().height == height)
            return type;
    }
    ADD_FAILURE() << "Item.bmd has no item of " << width << " x " << height;
    return 0;
}

void EmptyTheShopGrids(Kernel::WorldState& world)
{
    for (const GridPlace& place : ShopGrids)
    {
        for (Kernel::ItemState& cell : CellsOfGrid(world, place.grid))
        {
            cell = Kernel::ItemState{};
            cell.id = Kernel::EmptyOwnItemId;
        }
    }
}

void OpenTheGridsWindow(Kernel::WorldState& world, ShopGrid grid)
{
    Ui::PanelState& panels = world.Panels();
    switch (grid)
    {
    case ShopGrid::Shop:
        panels.npcShop = 1;
        break;
    case ShopGrid::Vault:
        panels.warehouse = 1;
        break;
    case ShopGrid::TradeOwn:
    case ShopGrid::TradeOther:
        panels.trade = 1;
        break;
    case ShopGrid::ChaosBox:
        panels.chaosBox = 1;
        break;
    case ShopGrid::CastleCraft:
        world.Hero().guildStatus = GuildMaster;
        world.Hero().word1f2 = 0;
        panels.delegated.castleSiegeList = 1;
        panels.delegated.castleSiegeListMode = CastleListWithInventory;
        break;
    case ShopGrid::TrainerBox:
        panels.delegated.trainer = TrainerBoxShown;
        break;
    case ShopGrid::OwnShop:
    case ShopGrid::OtherShop:
        panels.personalShop = 1;
        world.PersonalShop().mode = grid == ShopGrid::OwnShop ? Kernel::OwnShopView : Kernel::OtherShopView;
        break;
    }
}

PieceDrawing DrawThePiece(ShopScene& scene, const PieceState& state)
{
    if (state.piece == ShopPiece::Trade || state.piece == ShopPiece::PersonalShop)
        return DrawTheTradePiece(scene, state);
    if (state.piece == ShopPiece::ChaosBox)
        return DrawTheChaosPiece(scene, state);
    if (state.piece == ShopPiece::Trainer)
        return DrawTheTrainerPiece(scene, state);
    if (state.piece != ShopPiece::Numbers)
        return DrawTheNpcPiece(scene, state);
    PieceDrawing drawing;
    state.setUp(scene);
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = ShopContextOf(scene);
    std::vector<std::string> shown;
    const Hud::InventoryPorts ports{.place = {},
                                    .show = [&shown](Hud::InventoryLayer, const Hud::InventoryView& view)
                                    {
                                        shown.push_back(std::format("[{},{}", view.gridLeft, view.gridTop));
                                        for (const Hud::InventoryCount& count : view.counts)
                                            shown.push_back(std::format(" {}.{}={}{}", count.column, count.row,
                                                                        count.value, count.bundle ? "b" : ""));
                                        shown.emplace_back("]");
                                    }};
    const Hud::GridNumbersPorts others{.show = [&drawing](const Hud::GridNumbersView& view)
                                       { drawing.numbers = view; }};
    drawing.in = HandOffOf(scene.sprites);
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        const auto drawn = Hud::DrawTheGridNumbers(context, panels, &ports, &others);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    }
    drawing.out = HandOffOf(scene.sprites);
    drawing.vertices = VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                  { return InventoryTextureName(scene.store, slot); });
    drawing.after = AfterOf(scene, CountsText(shown));
    return drawing;
}

std::vector<std::string> ItemsOfTheGrids(ShopScene& scene, const PieceState& state)
{
    state.setUp(scene);
    UiItemsRig rig;
    rig.models.Begin(Render::Pass3D{});
    Items::UiItemResources resources = rig.Resources(scene, scene.screen);
    {
        Ui::PanelRegistry panels(scene.world, scene.random);
        Ui::GameHudContext context = ShopContextOf(scene);
        context.uiItems = &resources;
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        const auto drawn = Hud::DrawTheGridItems(context, panels);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    }
    Items::CloseUiItemPass(resources);
    std::vector<std::string> lines{std::format("case {} {}x{}", state.name, scene.screen.width, scene.screen.height)};
    for (const glm::vec3& origin : rig.TriangleOrigins())
        lines.push_back(std::format("origin {:08x} {:08x} {:08x}", std::bit_cast<std::uint32_t>(origin.x),
                                    std::bit_cast<std::uint32_t>(origin.y), std::bit_cast<std::uint32_t>(origin.z)));
    const glm::vec3 angles = scene.world.Hud().uiItemAngles;
    lines.push_back(std::format("after rand={:08x} angles {:08x} {:08x} {:08x}", scene.random.State(),
                                std::bit_cast<std::uint32_t>(angles.x), std::bit_cast<std::uint32_t>(angles.y),
                                std::bit_cast<std::uint32_t>(angles.z)));
    return lines;
}

std::vector<std::string> OriginsOf(std::vector<std::string> lines)
{
    std::erase_if(lines, [](const std::string& line) { return !line.starts_with("origin"); });
    EXPECT_FALSE(lines.empty());
    return lines;
}

std::vector<PieceState> GridStates()
{
    std::vector<PieceState> states;
    for (const GridPlace& place : ShopGrids)
    {
        const ShopGrid grid = place.grid;
        states.push_back(GridState(
            std::format("{}-llena", place.name),
            [grid](ShopScene& scene)
            {
                TheGridsWindow(scene, grid);
                FillTheGrid(scene, grid);
            },
            TwinOfTheFullGrid(grid)));
        states.push_back(GridState(
            std::format("{}-vacia", place.name), [grid](ShopScene& scene) { TheGridsWindow(scene, grid); },
            TwinOfTheEmptyGrid(grid)));
    }
    // The numbers' first check asks for the inventory before any other window: with it closed, one rand() more.
    states.push_back(GridState("tienda-sin-inventario",
                               [](ShopScene& scene)
                               {
                                   TheGridsWindow(scene, ShopGrid::Shop);
                                   FillTheGrid(scene, ShopGrid::Shop);
                                   scene.world.Panels().inventory = 0;
                               }));
    AddTheMixedStates(states);
    return states;
}

void ShopGuiScene::TheWorld()
{
    Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
    own.ClearEquipmentForEntry();
    own.life = 100;
    own.maxLife = 100;
    own.mana = 100;
    own.maxMana = 100;
    own.level = 50;
    own.zen = 1'000'000;
    for (auto& keys : own.skillKeys)
        keys.fill(0xff);
    m_world->Inventory().ClearForInventoryReply();
    EmptyTheShopGrids(*m_world);
}

Scenes::GameChatTables ShopGuiScene::ChatTables()
{
    return Scenes::GameChatTables{.setOptions = &m_data->itemSets->options, .itemSetTables = &*m_data->itemSets};
}

void ShopGuiScene::OpenByPacket(ShopPiece piece)
{
    const auto talk = [this](std::uint8_t result) { Receive(Bytes({0xc1, 0x08, 0x30, result, 0, 0, 0, 0})); };
    switch (piece)
    {
    case ShopPiece::Shop:
        talk(0);
        break;
    case ShopPiece::Vault:
        talk(2);
        break;
    case ShopPiece::ChaosBox:
        talk(3);
        break;
    case ShopPiece::Agreement:
        talk(5);
        break;
    case ShopPiece::Trainer:
        talk(7);
        break;
    case ShopPiece::Trade:
    {
        // The 37 that accepts: the name at 4, the level at 0xe and the guild at 0x10.
        std::vector<std::byte> reply = Bytes({0xc1, 0x14, 0x37, 0x01, 'O', 't', 'r', 'o'});
        reply.resize(0x14);
        Receive(std::move(reply));
        break;
    }
    case ShopPiece::PersonalShop:
    {
        // The 3F 05 of another's shop, with no items: the key at 6, the title at 0x12 and the count at 0x36.
        std::vector<std::byte> list = Bytes({0xc2, 0x00, 0x37, 0x3f, 0x05, 0x01, 0x02, 0x34});
        list.resize(0x37);
        Receive(std::move(list), false);
        break;
    }
    case ShopPiece::Keypad:
    case ShopPiece::Numbers:
        ADD_FAILURE() << "no packet opens that piece";
        break;
    }
    ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
}

void ShopGuiScene::OpenTheGrid(ShopGrid grid)
{
    switch (grid)
    {
    case ShopGrid::Shop:
        OpenByPacket(ShopPiece::Shop);
        break;
    case ShopGrid::Vault:
        OpenByPacket(ShopPiece::Vault);
        break;
    case ShopGrid::TradeOwn:
    case ShopGrid::TradeOther:
        OpenByPacket(ShopPiece::Trade);
        break;
    case ShopGrid::ChaosBox:
        OpenByPacket(ShopPiece::ChaosBox);
        break;
    case ShopGrid::TrainerBox:
        // The trainer's box and the craft list open with the inventory, whose step walks their grids.
        OpenByPacket(ShopPiece::Trainer);
        OpenTheGridsWindow(*m_world, grid);
        m_world->Panels().inventory = 1;
        break;
    case ShopGrid::CastleCraft:
        Receive(Bytes({0xc1, 0x08, 0x30, 12, 0, 0, 0, 0}));
        OpenTheGridsWindow(*m_world, grid);
        m_world->Panels().inventory = 1;
        // The corner the list's button leaves (0x104, 0).
        m_world->GameUi().npcWindowX = WindowCornerX;
        break;
    case ShopGrid::OwnShop:
        OpenTheGridsWindow(*m_world, grid);
        m_world->Panels().inventory = 1;
        break;
    case ShopGrid::OtherShop:
        OpenByPacket(ShopPiece::PersonalShop);
        break;
    }
}

void ShopGuiScene::CloseTheGrid(ShopGrid grid)
{
    Ui::PanelRegistry panels(*m_world, m_cloth->random);
    for (const Ui::PanelId id : {PanelOfGrid(grid), Ui::InventoryPanel})
    {
        const auto closed = panels.Close(id);
        EXPECT_TRUE(closed.HasValue()) << (closed.HasValue() ? "" : closed.Error());
    }
    EXPECT_EQ(OpenPanels(), 0u);
    static_cast<void>(Sent());
}

std::string ShopProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    const Ui::GameUiState& ui = world.GameUi();
    const Kernel::MouseState& mouse = world.Mouse();
    const Kernel::TradeState& trade = world.Trade();
    const Ui::PanelState& panels = world.Panels();
    const auto& typed = world.WarehouseLock().typedNumber;
    const auto typedLength = std::ranges::count_if(typed, [](std::uint8_t digit) { return digit != 0; });
    std::string line = std::format(
        "panels={:x} corners={},{}/{},{}/{},{} onUi={} click={} held={} cursor={}:{:04x}@{} help={},{} hovered={} "
        "lock={} repair={},{} trade={},{},{},{} dialog={} warning={} price={} mix={} trainer={} keypad={} typed={} "
        "agreed={} hover={}/{} under={} slot={}",
        scene.OpenPanels(), ui.npcWindowX, ui.npcWindowY, world.Hud().tradeX, world.Hud().tradeY,
        world.PersonalShop().windowX, world.PersonalShop().windowY, ui.mouseOnUi, mouse.pendingClick ? 1 : 0,
        mouse.leftHeld ? 1 : 0, world.Cursor().count, world.Cursor().count > 0 ? world.Cursor().item.id : 0,
        static_cast<int>(world.Cursor().grid), ui.field78abb28, ui.field78abb2c, ui.shopGridHovered,
        world.States().npcWindows.buyLock, panels.repairMode, panels.repairCursor, trade.ownOk, trade.otherOk,
        trade.okWait, trade.changed, world.Dialogs().current, trade.warningKind, world.States().chaosMix.mixPrice,
        world.NpcGrids().chaosMixState, panels.delegated.trainer, ui.field78abb20, typedLength, panels.field78abb08,
        static_cast<int>(ui.hoveredItem.place), ui.hoveredItem.index, ui.hovered, world.Cursor().slot78a6758);
    return line + GridsText(world);
}
} // namespace Client::Tests
