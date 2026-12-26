#include "Hud/GameInventoryHud.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Core/Windows1252.h"
#include "Kernel/WindowLayouts.h"
#include "Tables/ItemCode.h"
#include "Items/ItemsState.h"
#include "Math/X87.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "Math/FloatConstants.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/DialogView.h"
#include "Ui/GameHudContext.h"
#include "Chat/GameMessages.h"
#include "Ui/GameWindowDrawing.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/WorldState.h"
#include "Ui/ZenText.h"
#include "Ui/GameText.h"
#include "Ui/ItemMarks.h"
#include "Ui/GridCells.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Ui/GameUiState.h"
#include "Kernel/TradeState.h"
#include "Kernel/PersonalShopState.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Hud
{
namespace
{
namespace Codes = Tables::ItemCodes;
using Tables::FirstCodeOf;
using Tables::ItemGroup;

using Items::DrawUiItem;
using Items::ItemSizeOf;
using Render::BlendMode;
using Render::Color;
using Ui::WindowDrawing::DrawTheGridBoxes;
using Ui::WindowDrawing::DrawTheWindowBack;
using Ui::WindowDrawing::Quad;
using Ui::WindowDrawing::SetWarningColor;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
// glColor3f(1, 0.9, 0.7) of 0x5e3760's numbers.
constexpr Color NumberColor{1.0f, 0.9f, 0.7f, 1.0f};

// The Text.bmd texts (the address − 0x76bd1dc, over 300).
constexpr std::size_t InventoryTitleText = 223;
constexpr std::size_t ZenText = Tables::Texts::ZenText;
constexpr std::size_t CloseHelpText = 225;
constexpr std::size_t RepairHelpText = Tables::Texts::RepairText;
constexpr std::size_t OpenShopHelpText = 1125;
constexpr std::size_t ShopOpenHelpText = 1127;
constexpr std::size_t SetText = 989;

// Trade (0x5f3b40, 0x5f7610 and 0x5f7840): the 8 × 4 grids at the corner plus 15 (0x6b87bc) and 70 (0x6ba1b0) or
// 270 (0x6ba10c).
constexpr std::size_t TradeColumns = 8;
constexpr std::size_t TradeRows = 4;
// Personal shops (0x5f3030, 0x5f7610 and 0x5f7840): the 8 × 4 grid 0x78ab0b8 at the corner plus 15 and 110
// (0x6ba184).
constexpr std::size_t ShopColumns = 8;
constexpr std::size_t ShopRows = 4;

// 0x449c00: [0x724580] at 3.
constexpr std::int32_t TrainerWithBox = 3;
// [0x7d536fc] + 0x18 at 3.
constexpr std::int32_t SiegeListWithInventory = 3;

using Math::F32;
using Math::Truncate;

Models::LogicalAccess OwnAccess(Ui::GameHudContext& context)
{
    return Models::LogicalAccess(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
}

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// SelectObject on the text DC: the font the following texts measure and draw with.
void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font)
{
    context.hud.dcFont = font;
}

} // namespace

namespace
{
// ---------------------------------------------------------------------------------------------------------------
// The window (0x5f2340), as a view (InventoryView), which the ports' documents draw.

using Ui::ItemMark;

// The window's corner when no document places it: 0x1c2, or 0x104 with the character or the party open.
constexpr std::int32_t CornerAlone = 0x1c2;
constexpr std::int32_t CornerBeside = 0x104;

// 0x5e2460's reads: each slot's kind in the order the drawing visits them, with the own record open around them (3848
// rand() when closing it without other accesses) and another access inside for the class: the helmet has no
// background with class 3. The kind in effect carries from one slot to the next, as the color does.
void FillTheEquipment(Ui::GameHudContext& context, InventoryView& view, ItemMark& inEffect)
{
    const Kernel::OwnCharacterRecord& own = context.world.OwnCharacter();
    const auto outer = OwnAccess(context);
    const auto note = [&](std::size_t slot)
    {
        inEffect = Ui::ItemMarkOf(own.equipment[slot], inEffect);
        view.equipment[slot] = inEffect;
    };
    note(8);
    note(7);
    {
        const auto inner = OwnAccess(context);
        view.helmetShown = (own.characterClass & 7u) != 3u;
        if (view.helmetShown)
            note(2);
    }
    for (const std::size_t slot : {3u, 4u, 0u, 1u, 5u, 6u, 9u, 10u, 11u})
        note(slot);
}

// 0x5e3660's reads: each cell's kind (the same color in effect) and whether it holds an item.
void FillTheCells(const Kernel::WorldState& world, InventoryView& view, ItemMark& inEffect)
{
    std::ranges::copy(Ui::GridCellsOf(world.Inventory().cells, inEffect), view.cells.begin());
}

// 0x5f23e1..0x5f2441 and 0x5f2441..0x5f27ef: the title, and the zen's label, amount and kind. The record is open
// around the zen's read.
Core::Expected<void, std::string> FillTheTitleAndTheZen(Ui::GameHudContext& context, InventoryView& view)
{
    SelectFont(context, Render::Text::FontKind::Bold);
    context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu},
                                                      .background = Render::PackedColor{0xff141414u}};
    auto title = TextOf(context, InventoryTitleText, "0x5f241c");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    view.title = Core::DecodeWindows1252(title.Value());
    std::uint32_t zen = 0;
    {
        // 0x5f249d..0x5f26a2: the zen of +0xecc, read with the record open.
        const auto own = OwnAccess(context);
        zen = context.world.OwnCharacter().zen;
    }
    view.zenAmount = Ui::FormatZen(zen);
    view.zenKind = Ui::ZenKindOf(zen);
    context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xff96dcffu},
                                                      .background = Render::PackedColor{0xff282828u}};
    auto label = TextOf(context, ZenText, "0x5f2795");
    if (!label.HasValue())
        return Core::Unexpected(label.Error());
    view.zenLabel = Core::DecodeWindows1252(label.Value());
    return {};
}

// 0x5f2be1..0x5f2da9: repair with no other window, without 0x78abb00 and from level 50.
bool RepairIsShown(Ui::GameHudContext& context, Ui::PanelRegistry& panels, std::uint16_t level)
{
    const Kernel::WorldState& world = context.world;
    return !panels.IsOpen(Ui::TradePanel) && !panels.IsOpen(Ui::NpcShopPanel) && !panels.IsOpen(Ui::WarehousePanel) &&
           !panels.IsOpen(Ui::ChaosBoxPanel) && !panels.IsOpen(Ui::CastleSiegeListPanel) &&
           !panels.IsOpen(Ui::EventNpcPanel) && !panels.IsOpen(Ui::SecondEventNpcPanel) &&
           world.Panels().delegated.trainer != TrainerWithBox && world.Panels().field78abb00 == 0 && level > 0x31;
}

// 0x5f2dac..0x5f3008: the personal shop, with the same windows in another order and from level 6.
bool ShopIsShown(Ui::GameHudContext& context, Ui::PanelRegistry& panels, std::uint16_t level)
{
    const Kernel::WorldState& world = context.world;
    return !panels.IsOpen(Ui::TradePanel) && !panels.IsOpen(Ui::NpcShopPanel) &&
           world.Panels().delegated.trainer != TrainerWithBox && !panels.IsOpen(Ui::WarehousePanel) &&
           !panels.IsOpen(Ui::ChaosBoxPanel) && !panels.IsOpen(Ui::CastleSiegeListPanel) &&
           !panels.IsOpen(Ui::EventNpcPanel) && !panels.IsOpen(Ui::SecondEventNpcPanel) &&
           world.Panels().field78abb00 == 0 && level > 5;
}

// 0x5f27ff..0x5f3008: which of the foot's buttons the window shows.
void FillTheFootButtons(Ui::GameHudContext& context, Ui::PanelRegistry& panels, InventoryView& view)
{
    // 0x5f27ff..0x5f28f5: close, without the trade and without the trainer's box.
    view.closeShown = !panels.IsOpen(Ui::TradePanel) && context.world.Panels().delegated.trainer != TrainerWithBox;
    std::uint16_t level = 0;
    {
        // 0x5f28f8..0x5f2bdc: the level at [0x7681eb0] + 0xe, read with the record open.
        const auto own = OwnAccess(context);
        level = context.world.OwnCharacter().level;
    }
    view.repairShown = RepairIsShown(context, panels, level);
    view.repairOn = context.world.Panels().repairMode != 0;
    view.shopShown = ShopIsShown(context, panels, level);
    if (view.shopShown)
        view.shopOpen = panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel);
}

// The reads of the window that the corner does not change, in the order the original does them.
Core::Expected<void, std::string> FillTheWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                InventoryView& view)
{
    view.neighborOpen = panels.IsOpen(Ui::CharacterPanel) || panels.IsOpen(Ui::PartyPanel);
    // The kind in effect entering stage 18 is assumed Normal (white): DrawTheWindowBack sets no color, so the original
    // would keep an incoming one for a warning outside the table, which no item has (warnings are 0 to 8 and 99).
    ItemMark inEffect = ItemMark::Normal;
    FillTheEquipment(context, view, inEffect);
    FillTheCells(context.world, view, inEffect);
    if (auto titled = FillTheTitleAndTheZen(context, view); !titled.HasValue())
        return titled;
    FillTheFootButtons(context, panels, view);
    return {};
}

// The mouse over a button's box at the corner the frame holds plus the layout's place.
bool MouseOverTheButton(const Ui::GameHudContext& context, const Kernel::LayoutBox& box)
{
    return Ui::WindowDrawing::MouseInBox(
        context.mouse, F32(static_cast<double>(context.hud.inventoryX) + static_cast<double>(box.left)),
        F32(static_cast<double>(context.hud.inventoryY) + static_cast<double>(box.top)), box.width, box.height);
}

// A button's help with the mouse over it: the normal font, white on black, and 0x554340 leaves the text white.
Core::Expected<void, std::string> ShowTheHelp(Ui::GameHudContext& context, InventoryHelp& help, std::size_t index,
                                              std::string_view where)
{
    SelectFont(context, Render::Text::FontKind::Normal);
    context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu},
                                                      .background = Render::PackedColor{0xff000000u}};
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    help.shown = true;
    help.text = Core::DecodeWindows1252(text.Value());
    context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
    return {};
}

// The helps of the foot's buttons, which depend on where the window stands, then the set label (0x40e720): "[text
// 989]", lit with some set option (+0x9348 or +0x9349). The set label's text is the last the window writes into the DC.
Core::Expected<void, std::string> FillTheHelpsAndTheSet(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                        InventoryView& view)
{
    const Kernel::InventoryLayout& layout = context.hud.inventoryLayout;
    if (view.closeShown && MouseOverTheButton(context, layout.close))
    {
        if (auto shown = ShowTheHelp(context, view.closeHelp, CloseHelpText, "0x5f28d6"); !shown.HasValue())
            return shown;
    }
    if (view.repairShown && MouseOverTheButton(context, layout.repair))
    {
        if (auto shown = ShowTheHelp(context, view.repairHelp, RepairHelpText, "0x5f2d8a"); !shown.HasValue())
            return shown;
    }
    if (view.shopShown && MouseOverTheButton(context, layout.shop))
    {
        const bool open = panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel);
        if (auto shown = ShowTheHelp(context, view.shopHelp, open ? ShopOpenHelpText : OpenShopHelpText, "0x5f2fc4");
            !shown.HasValue())
            return shown;
    }
    SelectFont(context, Render::Text::FontKind::Bold);
    context.hud.textColors =
        Render::Text::TextColors{.text = Render::PackedColor{0xff000000u}, .background = Render::PackedColor{0x64u}};
    auto set = TextOf(context, SetText, "0x40e786");
    if (!set.HasValue())
        return Core::Unexpected(set.Error());
    view.setLabel = Core::DecodeWindows1252(std::format("[{}]", set.Value()));
    const Player::ItemSetOptionList& list = context.world.ItemSets().list;
    view.setLit = list.count9348 != 0 || list.count9349 != 0;
    context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    return {};
}

// What the ported window left in the batch for the next piece (the trade window's, the shop's): the normal blend and
// the color white. The documents draw it; the ported pieces after it start from this.
void LeaveTheBatchAsTheWindowLeftIt(Render::SpriteBatch& sprites)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
}

// Where the window stands: the documents' place, or today's corner and the default layout.
InventoryPlace PlaceOf(const InventoryView& view, const InventoryPorts* ports)
{
    if (ports != nullptr && ports->place)
    {
        if (const std::optional<InventoryPlace> placed = ports->place(view))
            return *placed;
    }
    return InventoryPlace{.x = view.neighborOpen ? CornerBeside : CornerAlone, .y = 0, .layout = {}};
}
} // namespace

Core::Expected<void, std::string> DrawTheInventory(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                   const InventoryPorts* ports)
{
    if (!panels.IsOpen(Ui::InventoryPanel))
        return {};
    InventoryView view;
    if (auto filled = FillTheWindow(context, panels, view); !filled.HasValue())
        return filled;
    const InventoryPlace place = PlaceOf(view, ports);
    context.hud.inventoryX = place.x;
    context.hud.inventoryY = place.y;
    context.hud.inventoryLayout = place.layout;
    if (auto helped = FillTheHelpsAndTheSet(context, panels, view); !helped.HasValue())
        return helped;
    LeaveTheBatchAsTheWindowLeftIt(context.sprites);
    if (ports != nullptr && ports->show)
        ports->show(InventoryLayer::Window, view);
    return {};
}

namespace
{
// ---------------------------------------------------------------------------------------------------------------
// The 3D items and the grids' numbers (0x5e3760).

// 0x5e2fc0: the equipment slots in their order and their boxes: the window's corner (0x78a5a14 and 0x78a5a10) plus
// the table's floats (fild, fadd and fstp; the 3 also an fsub of 10, 0x6b87a8). The 6, 9, 10 and 11 go through
// 0x5e2d00 with the corner stored as float before adding: with these integers, the same.
struct EquipmentPlace
{
    std::size_t slot = 0;
    float lift = 0.0f;
};

constexpr std::array<EquipmentPlace, 12> EquipmentOrder{{
    {.slot = 8},
    {.slot = 7},
    {.slot = 2},
    {.slot = 3, .lift = 10.0f},
    {.slot = 4},
    {.slot = 0},
    {.slot = 1},
    {.slot = 5},
    {.slot = 6},
    {.slot = 9},
    {.slot = 10},
    {.slot = 11},
}};

// The shop and warehouse grid (0x78a7070): 8 × 15.
constexpr std::size_t NpcWindowGridColumns = 8;
constexpr std::size_t NpcWindowGridRows = 15;

// A grid's top left: the corner its window holds plus its box, with the fild, fadd and fstp. The trainer has no
// corner: its box is on the screen.
struct GridAt
{
    float left = 0.0f;
    float top = 0.0f;
};

GridAt AtTheCorner(std::int32_t x, std::int32_t y, const Kernel::LayoutBox& box)
{
    return GridAt{.left = F32(static_cast<double>(x) + static_cast<double>(box.left)),
                  .top = F32(static_cast<double>(y) + static_cast<double>(box.top))};
}

// The grids of the NPC windows, from 0x78aba28's corner (0x6b87bc and 0x6b86b0 are their places).
GridAt AtTheNpcCorner(const Ui::GameHudContext& context, const Kernel::LayoutBox& box)
{
    return AtTheCorner(context.world.GameUi().npcWindowX, context.world.GameUi().npcWindowY, box);
}

// 0x5e3760(x, y, grid, columns, rows, 0): each top-left cell's item (+0x3c > 0), in the cell
// ((float)(20 · column) + x, (float)(20 · row) + y) with the fstp, of Item.bmd's size.
Core::Expected<void, std::string> DrawTheGridModels(Ui::GameHudContext& context, float x, float y,
                                                    std::span<const Kernel::ItemState> cells, std::size_t columns,
                                                    std::size_t rows)
{
    for (std::size_t row = 0; row < rows; ++row)
    {
        const float top = F32(static_cast<double>(row * 20) + static_cast<double>(y));
        for (std::size_t column = 0; column < columns; ++column)
        {
            const Kernel::ItemState& item = cells[row * columns + column];
            if (item.id == Kernel::EmptyOwnItemId || static_cast<std::int32_t>(item.occupied) <= 0)
                continue;
            const Tables::ItemCode type = Tables::SignedItemCode(item.id);
            auto box = ItemSizeOf(context, type, "0x5e37fd");
            if (!box.HasValue())
                return Core::Unexpected(box.Error());
            box.Value().x = F32(static_cast<double>(column * 20) + static_cast<double>(x));
            box.Value().y = top;
            if (auto drawn = DrawUiItem(context, box.Value(), type, item.scalar1Low, item.flags1b, item.flags1c, false);
                !drawn.HasValue())
                return drawn;
        }
    }
    return {};
}

// 0x5e3760(x, y, grid, columns, rows, 1)'s reads: potions 0x1c00 to 0x1c08 with durability 2 or more show it (9 × 10,
// 13 to the right); the others, if 0x402b30 gives 2 or more (the bundles 0x181e and 0x181f), the count ((level + 1) ·
// 5) · 2 (7 × 8, 14 to the right).
std::vector<InventoryCount> CountsOfTheGrid(std::span<const Kernel::ItemState> cells, std::size_t columns,
                                            std::size_t rows)
{
    std::vector<InventoryCount> counts;
    for (std::size_t row = 0; row < rows; ++row)
    {
        for (std::size_t column = 0; column < columns; ++column)
        {
            const Kernel::ItemState& item = cells[row * columns + column];
            if (item.id == Kernel::EmptyOwnItemId || static_cast<std::int32_t>(item.occupied) <= 0)
                continue;
            const Tables::ItemCode type = Tables::SignedItemCode(item.id);
            const auto at = InventoryCount{.column = static_cast<int>(column), .row = static_cast<int>(row)};
            if (type < FirstCodeOf(ItemGroup::Potions) || type > Codes::Antidote || item.durability < 2)
            {
                // 0x402b30: 2 with 0x181e and 3 with 0x181f; with the others, less than 2.
                if (type != Codes::JewelOfBlessPlus1 && type != Codes::JewelOfSoulPlus1)
                    continue;
                counts.push_back(InventoryCount{.column = at.column,
                                                .row = at.row,
                                                .value = (static_cast<std::int32_t>(LevelOf(item)) * 5 + 5) * 2,
                                                .bundle = true});
                continue;
            }
            counts.push_back(InventoryCount{.column = at.column, .row = at.row, .value = item.durability});
        }
    }
    return counts;
}

// The shop's and the warehouse's items, from the NPC window's corner.
Core::Expected<void, std::string> DrawTheNpcWindowModels(Ui::GameHudContext& context, const Kernel::LayoutBox& box)
{
    const GridAt at = AtTheNpcCorner(context, box);
    return DrawTheGridModels(context, at.left, at.top, context.world.NpcGrids().grid, NpcWindowGridColumns,
                             NpcWindowGridRows);
}

// The chaos box grid (0x7d2d380): 8 × 4.
constexpr std::size_t ChaosBoxGridColumns = 8;
constexpr std::size_t ChaosBoxGridRows = 4;

Core::Expected<void, std::string> DrawTheInventoryModels(Ui::GameHudContext& context)
{
    Kernel::WorldState& world = context.world;
    // 0x5e2fc0: the equipment, with the own record open around it (each slot's accesses, 0x4e79a0 and 0x40f370 or
    // those of 0x5e2d00, stay inside and take nothing; the model's draw overwrites each slot's 0x5e22d0 color).
    // Each with its type and +0x3c > 0, in its box.
    {
        const auto own = OwnAccess(context);
        const auto& equipment = world.OwnCharacter().equipment;
        const Kernel::InventoryLayout& layout = context.hud.inventoryLayout;
        for (const EquipmentPlace& place : EquipmentOrder)
        {
            const Kernel::ItemState& item = equipment[place.slot];
            if (item.id == Kernel::EmptyOwnItemId || static_cast<std::int32_t>(item.occupied) <= 0)
                continue;
            const Tables::ItemCode type = Tables::SignedItemCode(item.id);
            const Kernel::LayoutBox& at = layout.equipment[place.slot];
            const Items::UiItemBox box{
                .x = F32(static_cast<double>(context.hud.inventoryX) + static_cast<double>(at.left)),
                .y = F32(static_cast<double>(context.hud.inventoryY) + static_cast<double>(at.top) -
                         static_cast<double>(place.lift)),
                .width = static_cast<float>(at.width),
                .height = static_cast<float>(at.height)};
            if (auto drawn = DrawUiItem(context, box, type, item.scalar1Low, item.flags1b, item.flags1c, false);
                !drawn.HasValue())
                return drawn;
        }
    }
    // 0x5f7624: the grid, at the corner plus its place (15 and 200 by default, 0x6b87bc and 0x6b8928).
    const Kernel::LayoutBox& grid = context.hud.inventoryLayout.grid;
    return DrawTheGridModels(context, F32(static_cast<double>(context.hud.inventoryX) + static_cast<double>(grid.left)),
                             F32(static_cast<double>(context.hud.inventoryY) + static_cast<double>(grid.top)),
                             world.Inventory().cells, Kernel::InventoryColumns, Kernel::InventoryColumns);
}

Core::Expected<void, std::string> DrawTheTradeModels(Ui::GameHudContext& context)
{
    Kernel::WorldState& world = context.world;
    // 0x5f76b4..0x5f7717: the other's grid (0x78a5a20) at the corner plus 15 and 70, and the own one (0x78a92a8) at
    // 270.
    const Kernel::TradeState& trade = world.Trade();
    const GridAt theirs = AtTheCorner(context.hud.tradeX, context.hud.tradeY, context.hud.tradeLayout.otherGrid);
    if (auto other = DrawTheGridModels(context, theirs.left, theirs.top, trade.otherGrid, TradeColumns, TradeRows);
        !other.HasValue())
        return other;
    const GridAt mine = AtTheCorner(context.hud.tradeX, context.hud.tradeY, context.hud.tradeLayout.ownGrid);
    if (auto own = DrawTheGridModels(context, mine.left, mine.top, trade.ownGrid, TradeColumns, TradeRows);
        !own.HasValue())
        return own;
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheGridItems(Ui::GameHudContext& context, Ui::PanelRegistry& panels)
{
    Kernel::WorldState& world = context.world;
    const Ui::DelegatedPanels& delegated = world.Panels().delegated;
    const Kernel::NpcWindowLayouts& layouts = world.GameUi().npcLayouts;
    if (panels.IsOpen(Ui::InventoryPanel))
    {
        if (auto inventory = DrawTheInventoryModels(context); !inventory.HasValue())
            return inventory;
    }
    // 0x5f769b and 0x5f7756: the shop (with its rand()) and the warehouse, 0x5e3760(x + 15, y + 50, 0x78a7070, 8, 15,
    // 0) from the corner their draw left (0x78aba28 and 0x78aba2c).
    if (panels.IsOpen(Ui::NpcShopPanel))
    {
        if (auto shop = DrawTheNpcWindowModels(context, layouts.shop.grid); !shop.HasValue())
            return shop;
    }
    if (panels.IsOpen(Ui::TradePanel))
    {
        if (auto trade = DrawTheTradeModels(context); !trade.HasValue())
            return trade;
    }
    if (panels.IsOpen(Ui::WarehousePanel))
    {
        if (auto warehouse = DrawTheNpcWindowModels(context, layouts.vault.grid); !warehouse.HasValue())
            return warehouse;
    }
    // 0x5f77c6: the chaos box, 0x5e3760(x + 15, y + 110, 0x7d2d380, 8, 4, 0) from the corner its draw left.
    const bool chaosBoxOpen = panels.IsOpen(Ui::ChaosBoxPanel);
    if (chaosBoxOpen ||
        (panels.IsOpen(Ui::CastleSiegeListPanel) && delegated.castleSiegeListMode == SiegeListWithInventory &&
         Ui::HeroCanCraftAtTheCastle(context.world)))
    {
        const GridAt at = AtTheNpcCorner(context, Kernel::ChaosGridOf(layouts, chaosBoxOpen));
        if (auto chaos = DrawTheGridModels(context, at.left, at.top, world.NpcGrids().chaosBox, ChaosBoxGridColumns,
                                           ChaosBoxGridRows);
            !chaos.HasValue())
            return chaos;
    }
    // 0x5f7772..0x5f7799: without the box, with the siege list, the same draw if the hero's mark asks for it.
    if (panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel))
    {
        // 0x5f77f6..0x5f7821: the personal shops' grid (0x78ab0b8) at the corner (0x78aba58 and 0x78aba5c) plus 15 and
        // 110.
        const Kernel::PersonalShopState& shops = world.PersonalShop();
        const GridAt at = AtTheCorner(shops.windowX, shops.windowY, shops.layout.grid);
        if (auto shop =
                DrawTheGridModels(context, at.left, at.top, world.Inventory().secondCells, ShopColumns, ShopRows);
            !shop.HasValue())
            return shop;
    }
    // 0x5f782b: 0x44ad40(0), with 0x724580 at 3 the trainer's box.
    if (delegated.trainer == TrainerWithBox)
    {
        const GridAt at = AtTheCorner(0, 0, layouts.trainer.grid);
        return DrawTheGridModels(context, at.left, at.top, world.NpcGrids().trainerBox, ChaosBoxGridColumns,
                                 ChaosBoxGridRows);
    }
    return {};
}

namespace
{
// What the ported numbers left in the batch (DrawTheGridNumbers sets the normal blend before them): their color after
// the first, which the next grid's numbers set again.
void LeaveTheBatchAsTheNumbersLeftIt(const InventoryView& view, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(BlendMode::Alpha);
    if (!view.counts.empty())
        sprites.SetColor(NumberColor);
}

// 0x5f7840's inventory grid: the corner the frame holds (another window may have overwritten it) plus the grid's place,
// and the numbers over the items, which the documents show.
void ShowTheInventoryNumbers(Ui::GameHudContext& context, const InventoryPorts* ports)
{
    const Kernel::LayoutBox& grid = context.hud.inventoryLayout.grid;
    InventoryView view;
    view.gridLeft = F32(static_cast<double>(context.hud.inventoryX) + static_cast<double>(grid.left));
    view.gridTop = F32(static_cast<double>(context.hud.inventoryY) + static_cast<double>(grid.top));
    view.counts = CountsOfTheGrid(context.world.Inventory().cells, Kernel::InventoryColumns, Kernel::InventoryColumns);
    LeaveTheBatchAsTheNumbersLeftIt(view, context.sprites);
    if (ports != nullptr && ports->show)
        ports->show(InventoryLayer::Numbers, view);
}

// 0x5e3760 with 1: the numbers of an 8-wide grid whose top left cell is at `at`, in the order of CountsOfTheGrid: at
// +14 for a bundle and at +13 for a potion. The corners and the places are whole units.
void AddTheGridNumbers(GridNumbersView& view, const GridAt& at, std::span<const Kernel::ItemState> cells,
                       std::size_t columns, std::size_t rows)
{
    for (const InventoryCount& count : CountsOfTheGrid(cells, columns, rows))
    {
        view.numbers.push_back(
            GridNumber{.left = static_cast<std::int32_t>(at.left) + count.column * 20 + (count.bundle ? 14 : 13),
                       .top = static_cast<std::int32_t>(at.top) + count.row * 20,
                       .value = count.value,
                       .bundle = count.bundle});
    }
}

// 0x5f7840's grids but the inventory's, in its order.
GridNumbersView TheOtherGridNumbers(Ui::GameHudContext& context, Ui::PanelRegistry& panels)
{
    GridNumbersView view;
    Kernel::WorldState& world = context.world;
    const Ui::DelegatedPanels& delegated = world.Panels().delegated;
    const Kernel::NpcWindowLayouts& layouts = world.GameUi().npcLayouts;
    // 0x5f7973 and 0x5f7a2e: the shop and the warehouse, 0x5e3760(x + 15, y + 50, 0x78a7070, 8, 15, 1).
    if (panels.IsOpen(Ui::NpcShopPanel))
        AddTheGridNumbers(view, AtTheNpcCorner(context, layouts.shop.grid), world.NpcGrids().grid, NpcWindowGridColumns,
                          NpcWindowGridRows);
    if (panels.IsOpen(Ui::TradePanel))
    {
        // 0x5f798c..0x5f79f0: the trade's two grids, like their items.
        const Kernel::TradeState& trade = world.Trade();
        const Kernel::TradeLayout& boxes = context.hud.tradeLayout;
        AddTheGridNumbers(view, AtTheCorner(context.hud.tradeX, context.hud.tradeY, boxes.otherGrid), trade.otherGrid,
                          TradeColumns, TradeRows);
        AddTheGridNumbers(view, AtTheCorner(context.hud.tradeX, context.hud.tradeY, boxes.ownGrid), trade.ownGrid,
                          TradeColumns, TradeRows);
    }
    if (panels.IsOpen(Ui::WarehousePanel))
        AddTheGridNumbers(view, AtTheNpcCorner(context, layouts.vault.grid), world.NpcGrids().grid,
                          NpcWindowGridColumns, NpcWindowGridRows);
    // 0x5f7a9e: the chaos box, 0x5e3760(x + 15, y + 110, 0x7d2d380, 8, 4, 1).
    const bool chaosBoxOpen = panels.IsOpen(Ui::ChaosBoxPanel);
    if (chaosBoxOpen ||
        (panels.IsOpen(Ui::CastleSiegeListPanel) && delegated.castleSiegeListMode == SiegeListWithInventory &&
         Ui::HeroCanCraftAtTheCastle(context.world)))
        AddTheGridNumbers(view, AtTheNpcCorner(context, Kernel::ChaosGridOf(layouts, chaosBoxOpen)),
                          world.NpcGrids().chaosBox, ChaosBoxGridColumns, ChaosBoxGridRows);
    if (panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel))
    {
        // 0x5f7ace..0x5f7af9: the personal shops' grid, like its items.
        const Kernel::PersonalShopState& shops = world.PersonalShop();
        AddTheGridNumbers(view, AtTheCorner(shops.windowX, shops.windowY, shops.layout.grid),
                          world.Inventory().secondCells, ShopColumns, ShopRows);
    }
    // 0x5f7b03: 0x44ad40(1).
    if (delegated.trainer == TrainerWithBox)
        AddTheGridNumbers(view, AtTheCorner(0, 0, layouts.trainer.grid), world.NpcGrids().trainerBox,
                          ChaosBoxGridColumns, ChaosBoxGridRows);
    return view;
}

// The ported digits left their color in the batch, which the next ported piece may take: the batch is left so before
// the document is shown.
void ShowTheOtherGridNumbers(Ui::GameHudContext& context, Ui::PanelRegistry& panels, const GridNumbersPorts* ports)
{
    const GridNumbersView view = TheOtherGridNumbers(context, panels);
    if (!view.numbers.empty())
        context.sprites.SetColor(NumberColor);
    if (ports != nullptr && ports->show)
        ports->show(view);
}
} // namespace

Core::Expected<void, std::string> DrawTheGridNumbers(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                     const InventoryPorts* inventory, const GridNumbersPorts* others)
{
    Kernel::WorldState& world = context.world;
    const Ui::DelegatedPanels& delegated = world.Panels().delegated;
    // 0x5f7849..0x5f78e4: returns with no grid open, in this order.
    bool any = panels.IsOpen(Ui::InventoryPanel) || panels.IsOpen(Ui::NpcShopPanel) ||
               panels.IsOpen(Ui::WarehousePanel) || panels.IsOpen(Ui::ChaosBoxPanel) || panels.IsOpen(Ui::TradePanel);
    if (!any && panels.IsOpen(Ui::CastleSiegeListPanel) && delegated.castleSiegeListMode == SiegeListWithInventory)
        any = Ui::HeroCanCraftAtTheCastle(context.world);
    if (!any)
        any = panels.IsOpen(Ui::TrainerPanel);
    if (!any)
        return {};
    context.sprites.SetBlend(BlendMode::Alpha);
    if (panels.IsOpen(Ui::InventoryPanel))
        ShowTheInventoryNumbers(context, inventory);
    ShowTheOtherGridNumbers(context, panels, others);
    return {};
}

Core::Expected<void, std::string> DrawTheCursorItem(Ui::GameHudContext& context)
{
    if (context.world.Cursor().count <= 0)
        return {};
    const Kernel::ItemState& item = context.world.Cursor().item;
    const Tables::ItemCode type = Tables::SignedItemCode(item.id);
    // Item.bmd's size, centered on the mouse: fild of the mouse minus half (0x6b882c), with the fstp.
    auto box = ItemSizeOf(context, type, "0x5f7b34");
    if (!box.HasValue())
        return Core::Unexpected(box.Error());
    constexpr double Half = Math::HalfAsDouble;
    box.Value().x = F32(static_cast<double>(context.mouse.x) - static_cast<double>(box.Value().width) * Half);
    box.Value().y = F32(static_cast<double>(context.mouse.y) - static_cast<double>(box.Value().height) * Half);
    return DrawUiItem(context, box.Value(), type, item.scalar1Low, item.flags1b, item.flags1c, true);
}

DialogItemSource DialogItemOf(std::int32_t dialog, std::int32_t warningKind)
{
    constexpr std::int32_t PriceDialog = 0x94;
    constexpr std::int32_t ItemDialog = 0x96;
    constexpr std::int32_t SaleDialog = 0x98;
    constexpr std::int32_t PriceBelowValueDialog = 0x99;
    constexpr std::int32_t FruitDialog = 0xa8;
    constexpr std::int32_t SaleWarning = 1;
    constexpr std::int32_t OtherShopWarning = 5;
    // 0x633116..0x633144: CL at 1 with 0x94 or 0x98 and warning 1, or with 0x96 or 0xa8.
    const bool shown = ((dialog == PriceDialog || dialog == SaleDialog) && warningKind == SaleWarning) ||
                       dialog == ItemDialog || dialog == FruitDialog;
    // 0x633146..0x63315d: 0x94 with warning 5 draws; with another, 0x99 draws; otherwise, CL.
    const bool draws =
        dialog == PriceDialog ? warningKind == OtherShopWarning || shown : dialog == PriceBelowValueDialog || shown;
    if (!draws)
        return DialogItemSource::None;
    // 0x6331fc..0x633220: with warning 5, 0x96; 0x96, 0x99 and 0xa8 go to the dialogs' item.
    const std::int32_t chosen = warningKind == OtherShopWarning ? ItemDialog : dialog;
    if (chosen == ItemDialog || chosen == PriceBelowValueDialog || chosen == FruitDialog)
        return DialogItemSource::Dialog;
    return DialogItemSource::Cursor;
}

namespace
{
// 0x63326f..0x633283, or where the dialog's document put it.
Items::UiItemBox DialogItemBoxOf(const Ui::DialogPorts* ports)
{
    Ui::DialogItemBox box;
    if (ports != nullptr && ports->itemBox)
        box = ports->itemBox().value_or(box);
    return {.x = box.x, .y = box.y, .width = box.width, .height = box.height};
}
} // namespace

Core::Expected<void, std::string> DrawTheDialogItem(Ui::GameHudContext& context, const Items::ItemsState& items,
                                                    float farPlane, const Ui::DialogPorts* ports)
{
    const DialogItemSource source = DialogItemOf(context.world.Dialogs().current, context.world.Trade().warningKind);
    if (source == DialogItemSource::None)
        return {};
    // 0x633222..0x633247 the cursor's and 0x633249..0x63326e the dialogs': the signed WORD, the DWORD +4, the byte
    // +0x1b and the DWORD +0x1c & 0xff.
    const Kernel::ItemState& item = source == DialogItemSource::Cursor ? context.world.Cursor().item : items.dialogItem;
    const Tables::ItemCode type = Tables::SignedItemCode(item.id);
    const Items::UiItemBox box = DialogItemBoxOf(ports);
    if (context.uiItems == nullptr)
        return DrawUiItem(context, box, type, item.scalar1Low, item.flags1b, item.flags1c, true);
    // 0x633163..0x6331f7: its own pass; 0x633288..0x633293, the two glPopMatrix. 0x5ac120's pass is put back for the
    // next frame.
    Items::UiItemResources& resources = *context.uiItems;
    auto pass = Items::UiItemPassFor(resources, context.sprites.ActiveCanvas(), farPlane);
    if (!pass.HasValue())
        return Core::Unexpected(pass.Error());
    const Items::UiItemPass itemsPass = resources.pass;
    resources.pass = pass.Value();
    auto drawn = DrawUiItem(context, box, type, item.scalar1Low, item.flags1b, item.flags1c, true);
    Items::CloseUiItemPass(resources);
    resources.pass = itemsPass;
    return drawn;
}
} // namespace Client::Hud
