#include "support/ShopNpcScenes.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowDrawing.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/FrontEndScenes.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// The window's back is two quads; the grid's cells come right after it.
constexpr std::size_t BackVertices = 12;
// Item_box.jpg (an empty cell) and InventoryBox2.jpg (a cell with an item).
constexpr std::array<std::string_view, 2> CellArt{"Interface\\Item_box.jpg", "Interface\\InventoryBox2.jpg"};
constexpr std::string_view CellsPrefix = "cells ";
constexpr std::string_view CellsSuffix = " cells=";

// 0x122 is in no texture set: the terrain uploads it, so InventoryTextureName only knows its number.
constexpr Render::TextureSlot AcceptBoxSlot{0x122};

constexpr std::uint16_t Potion = 0x1c00;
constexpr std::uint16_t Sword = 0x0001;

using Setup = std::function<void(ShopScene&)>;

// The middle of `box`, counted from the window's corner at (x, 0).
Ui::Point MiddleOf(const Kernel::LayoutBox& box, int x)
{
    return {x + box.left + box.width / 2, box.top + box.height / 2};
}

void AddState(std::vector<PieceState>& states, ShopPiece piece, std::string name, Setup setUp, std::string sameAs = {})
{
    states.push_back({.name = std::move(name), .piece = piece, .setUp = std::move(setUp), .sameAs = std::move(sameAs)});
}

// The inventory open and empty, the grids empty and nothing drawn yet.
void TheShop(ShopScene& scene)
{
    TheEmptyInventory(scene);
    EmptyTheShopGrids(scene.world);
    scene.world.Hud().inventoryX = InventoryCornerX;
    scene.world.Panels().npcShop = 1;
}

// A shop that repairs (0x78abb09, which the talk with its NPC writes).
void TheRepairShop(ShopScene& scene)
{
    TheShop(scene);
    scene.world.Panels().field78abb09 = 1;
}

void TheVault(ShopScene& scene)
{
    TheEmptyInventory(scene);
    EmptyTheShopGrids(scene.world);
    scene.world.Hud().inventoryX = InventoryCornerX;
    scene.world.Panels().warehouse = 1;
}

void TheAgreement(ShopScene& scene)
{
    TheEmptyInventory(scene);
    scene.world.Panels().inventory = 0;
    scene.world.Panels().panel2000 = 1;
}

// A cell of every mark, the last one an unknown mark, which keeps the color before it.
void MarkTheCells(ShopScene& scene)
{
    constexpr std::array<std::uint8_t, 11> Marks{0, 1, 2, 3, 4, 5, 6, 7, 8, 99, 50};
    const auto cells = CellsOfGrid(scene.world, ShopGrid::Shop);
    for (std::size_t at = 0; at < Marks.size(); ++at)
    {
        PutGridItem(cells, at, Potion, 1, 1, 1);
        cells[at].warning = Marks[at];
        // An empty cell marked too.
        cells[at + GridCellsAcross * 2].warning = Marks[at];
    }
    PutGridItem(cells, GridCellsAcross * 13, Sword, 1, 2, 20);
}

// The first cell drawn has a mark no kind knows: it takes the color the window's back left.
void MarkTheFirstCellUnknown(ShopScene& scene)
{
    const auto cells = CellsOfGrid(scene.world, ShopGrid::Shop);
    PutGridItem(cells, 0, Potion, 1, 1, 1);
    cells[0].warning = 50;
    cells[2].warning = 3;
    cells[3].warning = 9;
}

Setup Then(const Setup& first, Setup second)
{
    return [first, second = std::move(second)](ShopScene& scene)
    {
        first(scene);
        second(scene);
    };
}

Setup PointingAt(const Setup& first, const Kernel::LayoutBox& box, int corner)
{
    return Then(first, [box, corner](ShopScene& scene) { scene.mouse = MiddleOf(box, corner); });
}

Setup Pressing(const Setup& first)
{
    return Then(first, [](ShopScene& scene) { scene.leftDown = true; });
}

Setup Priced(std::int32_t price)
{
    return Then(TheRepairShop, [price](ShopScene& scene) { scene.world.States().npcWindows.repairAllPrice = price; });
}

void AddTheShopButtons(std::vector<PieceState>& states)
{
    const ShopBoxes layout;
    const int x = WindowCornerX;
    const auto add = [&states](std::string name, Setup setUp, std::string sameAs = {})
    { AddState(states, ShopPiece::Shop, std::move(name), std::move(setUp), std::move(sameAs)); };
    for (const std::uint8_t cursor : {std::uint8_t{1}, std::uint8_t{2}})
        add(std::format("tienda-cursor-{}", cursor),
            Then(TheRepairShop, [cursor](ShopScene& scene) { scene.world.Panels().repairCursor = cursor; }));
    add("tienda-modo-reparar", Then(TheRepairShop, [](ShopScene& scene) { scene.world.Panels().repairMode = 1; }));
    add("tienda-ayuda-comprar", PointingAt(TheRepairShop, layout.buy, x));
    add("tienda-ayuda-vender", PointingAt(TheRepairShop, layout.sell, x));
    add("tienda-ayuda-reparar", PointingAt(TheRepairShop, layout.repair, x));
    add("tienda-ayuda-reparar-todo", PointingAt(TheRepairShop, layout.repairAll, x));
    const Setup clicked = Then(TheRepairShop, [](ShopScene& scene) { scene.world.Mouse().pendingClick = true; });
    add("tienda-reparar-todo-con-clic", PointingAt(clicked, layout.repairAll, x));
    add("tienda-clic-fuera-de-reparar-todo", PointingAt(clicked, layout.buy, x), "tienda-ayuda-comprar");
    add("tienda-sin-reparar-encima-de-reparar", PointingAt(TheShop, layout.repair, x), "tienda-sin-reparar");
    add("tienda-sin-reparar-ayuda-vender", PointingAt(TheShop, layout.sell, x));
}

std::vector<PieceState> ShopStates()
{
    std::vector<PieceState> states;
    const auto add = [&states](std::string name, Setup setUp, std::string sameAs = {})
    { AddState(states, ShopPiece::Shop, std::move(name), std::move(setUp), std::move(sameAs)); };
    add("tienda-cerrada", Then(TheShop, [](ShopScene& scene) { scene.world.Panels().npcShop = 0; }));
    add("tienda-sin-reparar", TheShop);
    add("tienda-repara", TheRepairShop);
    AddTheShopButtons(states);
    add("tienda-precio-cien-mil", Priced(100'000));
    add("tienda-precio-millon", Priced(1'000'000));
    add("tienda-precio-diez-millones", Priced(10'000'000));
    add("tienda-impuesto-3",
        Then(TheRepairShop, [](ShopScene& scene) { scene.world.States().castleSiege.taxes.shop = 3; }));
    add("tienda-celdas", Then(TheRepairShop, MarkTheCells));
    add("tienda-celda-desconocida-primero", Then(TheRepairShop, MarkTheFirstCellUnknown));
    add("tienda-titulo-acentuado",
        Then(TheRepairShop,
             [](ShopScene& scene) { scene.ownTexts = TextsWith(scene.data, {{230, "Tienda de \xD1\x61nd\xFA"}}); }));
    // What a player sees while repairing: every writer sets the cursor and the mode together.
    add("tienda-reparando", Then(TheRepairShop,
                                 [](ShopScene& scene)
                                 {
                                     scene.world.Panels().repairCursor = 2;
                                     scene.world.Panels().repairMode = 1;
                                 }));
    return states;
}

Setup Locked(const Setup& first)
{
    return Then(first, [](ShopScene& scene) { scene.world.WarehouseLock().locked = 1; });
}

Setup Stored(std::uint32_t zen)
{
    return Then(TheVault, [zen](ShopScene& scene) { scene.world.OwnCharacter().warehouseZen = zen; });
}

Setup AtLevel(const Setup& first, std::uint16_t level)
{
    return Then(first, [level](ShopScene& scene) { scene.world.OwnCharacter().level = level; });
}

void AddTheVaultButtons(std::vector<PieceState>& states)
{
    const VaultBoxes layout;
    const int x = WindowCornerX;
    const auto add = [&states](std::string name, Setup setUp)
    { AddState(states, ShopPiece::Vault, std::move(name), std::move(setUp)); };
    add("baul-ayuda-depositar", PointingAt(TheVault, layout.deposit, x));
    add("baul-ayuda-retirar", PointingAt(TheVault, layout.withdraw, x));
    add("baul-ayuda-candado", PointingAt(TheVault, layout.lock, x));
    add("baul-apretado-depositar", Pressing(PointingAt(TheVault, layout.deposit, x)));
    add("baul-apretado-retirar", Pressing(PointingAt(TheVault, layout.withdraw, x)));
    add("baul-apretado-candado", Pressing(PointingAt(TheVault, layout.lock, x)));
    add("baul-bloqueado-ayuda-candado", PointingAt(Locked(TheVault), layout.lock, x));
    add("baul-bloqueado-apretado-candado", Pressing(PointingAt(Locked(TheVault), layout.lock, x)));
    const Setup keypad = Then(TheVault, [](ShopScene& scene) { scene.world.GameUi().field78abb20 = 4; });
    add("baul-teclado", keypad);
    add("baul-teclado-encima", PointingAt(keypad, layout.lock, x));
    add("baul-teclado-apretado", Pressing(PointingAt(keypad, layout.lock, x)));
    add("baul-bloqueado-teclado", Locked(keypad));
}

std::vector<PieceState> VaultStates()
{
    std::vector<PieceState> states;
    const auto add = [&states](std::string name, Setup setUp, std::string sameAs = {})
    { AddState(states, ShopPiece::Vault, std::move(name), std::move(setUp), std::move(sameAs)); };
    add("baul-cerrado", Then(TheVault, [](ShopScene& scene) { scene.world.Panels().warehouse = 0; }));
    add("baul", TheVault);
    add("baul-bloqueado", Locked(TheVault));
    add("baul-zen-cien-mil", Stored(100'000));
    add("baul-zen-millon", Stored(1'000'000));
    add("baul-zen-diez-millones", Stored(10'000'000));
    // 30 is a level where the original's factor (one above 0.04f) gives another fee.
    for (const std::uint16_t level : {std::uint16_t{30}, std::uint16_t{100}, std::uint16_t{400}})
    {
        add(std::format("baul-nivel-{}", level), AtLevel(TheVault, level));
        add(std::format("baul-bloqueado-nivel-{}", level), AtLevel(Locked(TheVault), level));
    }
    AddTheVaultButtons(states);
    add("baul-celdas", Then(TheVault, MarkTheCells));
    add("baul-titulo-acentuado",
        Then(TheVault, [](ShopScene& scene) { scene.ownTexts = TextsWith(scene.data, {{234, "Ba\xFAl"}}); }));
    // Fees that the rounding changes: 121 is drawn as 120 and 1,197 as 1,100.
    for (const std::uint16_t level : {std::uint16_t{55}, std::uint16_t{173}})
        add(std::format("baul-nivel-{}", level), AtLevel(TheVault, level));
    return states;
}

// The batch as another piece could leave it: opaque, and untextured as a color quad leaves it (Restart drops the quad).
void LeaveItOpaqueAndUntextured(ShopScene& scene)
{
    scene.sprites.SetBlend(Render::BlendMode::Opaque);
    scene.sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
    scene.sprites.Restart();
}

std::vector<PieceState> AgreementStates()
{
    std::vector<PieceState> states;
    const AgreementBoxes layout;
    const auto add = [&states](std::string name, Setup setUp, std::string sameAs = {})
    { AddState(states, ShopPiece::Agreement, std::move(name), std::move(setUp), std::move(sameAs)); };
    const Setup accepted = Then(TheAgreement, [](ShopScene& scene) { scene.world.Panels().field78abb08 = 1; });
    add("acuerdo-cerrado", Then(TheAgreement, [](ShopScene& scene) { scene.world.Panels().panel2000 = 0; }));
    add("acuerdo", TheAgreement);
    add("acuerdo-aceptado", accepted);
    add("acuerdo-desde-opaco", Then(TheAgreement, LeaveItOpaqueAndUntextured), "acuerdo");
    add("acuerdo-aceptado-desde-opaco", Then(accepted, LeaveItOpaqueAndUntextured), "acuerdo-aceptado");
    add("acuerdo-encima-de-aceptar", PointingAt(accepted, layout.accept, InventoryCornerX), "acuerdo-aceptado");
    add("acuerdo-texto-acentuado", Then(TheAgreement, [](ShopScene& scene)
                                        { scene.ownTexts = TextsWith(scene.data, {{462, "Atenci\xF3n, se\xF1or"}}); }));
    return states;
}

bool IsACell(const DrawnVertex& vertex)
{
    return std::ranges::find(CellArt, vertex.texture) != CellArt.end();
}

// The cells' run of a drawing, from BackVertices on; empty if it draws none.
std::vector<DrawnVertex> CellsOf(const std::vector<DrawnVertex>& vertices)
{
    std::size_t end = BackVertices;
    while (end < vertices.size() && IsACell(vertices[end]))
        ++end;
    if (vertices.size() <= BackVertices || end == BackVertices)
        return {};
    return {vertices.begin() + static_cast<std::ptrdiff_t>(BackVertices),
            vertices.begin() + static_cast<std::ptrdiff_t>(end)};
}
} // namespace

std::vector<PieceState> NpcWindowStates(ShopPiece piece)
{
    switch (piece)
    {
    case ShopPiece::Shop:
        return ShopStates();
    case ShopPiece::Vault:
        return VaultStates();
    case ShopPiece::Agreement:
        return AgreementStates();
    default:
        ADD_FAILURE() << "not one of the NPC windows of this task";
        return {};
    }
}

void EnterAsAFrameDoes(ShopScene& scene, ShopPiece piece)
{
    scene.sprites.SetBlend(piece == ShopPiece::Agreement ? Render::BlendMode::Opaque : Render::BlendMode::Alpha);
    scene.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
}

PieceDrawing DrawTheNpcPiece(ShopScene& scene, const PieceState& state)
{
    PieceDrawing drawing;
    EnterAsAFrameDoes(scene, state.piece);
    state.setUp(scene);
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = ShopContextOf(scene);
    drawing.in = HandOffOf(scene.sprites);
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        Core::Expected<void, std::string> drawn{};
        if (state.piece == ShopPiece::Shop)
            drawn = Npc::DrawTheNpcShop(context, panels, scene.world.States().npcWindows,
                                        scene.world.States().castleSiege.taxes);
        else if (state.piece == ShopPiece::Vault)
            drawn = Npc::DrawTheWarehouse(context, panels, &scene.world.States().npcWindows.ports);
        else
            drawn = Npc::DrawThePanel2000(context, panels, &scene.world.States().npcWindows.ports);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    }
    drawing.out = HandOffOf(scene.sprites);
    drawing.vertices = VerticesOf(scene.sprites,
                                  [&scene](std::optional<Render::TextureSlot> slot)
                                  {
                                      return slot == AcceptBoxSlot ? std::string("Interface\\accept_box01.jpg")
                                                                   : InventoryTextureName(scene.store, slot);
                                  });
    drawing.after = AfterOf(scene, "-");
    return drawing;
}

std::optional<Npc::ShopView> ShopViewOf(ShopScene& scene, const PieceState& state)
{
    std::optional<Npc::ShopView> shown;
    scene.world.States().npcWindows.ports.showShop = [&shown](const Npc::ShopView& view)
    {
        shown = view;
        return std::optional<Kernel::ShopLayout>{};
    };
    static_cast<void>(DrawTheNpcPiece(scene, state));
    scene.world.States().npcWindows.ports.showShop = {};
    return shown;
}

std::vector<RecordedCase> CompactedNpcDrawings(const std::vector<RecordedCase>& drawings)
{
    std::vector<RecordedCase> compacted;
    std::vector<RecordedCase> grids;
    for (const RecordedCase& drawing : drawings)
    {
        RecordedCase kept = drawing;
        const std::vector<DrawnVertex> cells = CellsOf(drawing.vertices);
        if (!cells.empty())
        {
            const auto from = kept.vertices.begin() + static_cast<std::ptrdiff_t>(BackVertices);
            kept.vertices.erase(from, from + static_cast<std::ptrdiff_t>(cells.size()));
            auto grid = std::ranges::find_if(grids, [&](const RecordedCase& known)
                                             { return known.screen == drawing.screen && known.vertices == cells; });
            if (grid == grids.end())
            {
                grids.push_back({.name = std::string(CellsPrefix) + drawing.name,
                                 .screen = drawing.screen,
                                 .vertices = cells,
                                 .handOff = drawing.handOff});
                grid = grids.end() - 1;
            }
            kept.name += std::string(CellsSuffix) + grid->name.substr(CellsPrefix.size());
        }
        compacted.push_back(std::move(kept));
    }
    compacted.insert(compacted.end(), grids.begin(), grids.end());
    return compacted;
}

std::vector<RecordedCase> NpcDrawingsOf(const std::filesystem::path& path)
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
            drawing.name = kept.name.substr(0, at);
            const std::string name = std::string(CellsPrefix) + kept.name.substr(at + CellsSuffix.size());
            const auto grid = std::ranges::find_if(recorded, [&](const RecordedCase& known)
                                                   { return known.screen == kept.screen && known.name == name; });
            if (grid == recorded.end() || drawing.vertices.size() < BackVertices)
            {
                ADD_FAILURE() << path << ": no " << name;
                continue;
            }
            drawing.vertices.insert(drawing.vertices.begin() + static_cast<std::ptrdiff_t>(BackVertices),
                                    grid->vertices.begin(), grid->vertices.end());
        }
        drawings.push_back(std::move(drawing));
    }
    return drawings;
}
} // namespace Client::Tests
