#pragma once

#include "Core/PixelSize.h"
#include "Items/HudItems.h"
#include "Kernel/ItemState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/PetStats.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Render/Text/FontSet.h"
#include "Monsters/NpcNames.h"
#include "Player/OwnDerivedStats.h"
#include "Player/OwnStatHelpers.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Tables/ItemRecord.h"
#include "Tooltips/GameTooltips.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/GoldenDir.h"
#include "support/GuiScenes.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The item's, repair's, pets' and sale's tooltips' states (interface step 6, family 6, tooltips Task 2): a world with
// an item of the game's tables under the mouse, as HoverTheGridItem and HoverTheEquipment leave it (the presses of
// data/tooltips/items-presses.txt show they do), drawn by DrawTheTooltips.
namespace Client::Tests
{
// The golden folder's tables, loaded once.
inline const Tables::GameData& ItemTooltipData()
{
    static const Tables::GameData Data = []
    {
        auto loaded = Tables::LoadGameData(GoldenDir());
        EXPECT_TRUE(loaded.HasValue()) << loaded.Error();
        return loaded.HasValue() ? std::move(loaded).Value() : Tables::GameData{};
    }();
    return Data;
}

// An item as the server's data names it: the type, +level, B3's excellent bits, B4's set piece and the skill and luck
// of B1.
struct ItemSpec
{
    std::uint16_t type = 0;
    std::int32_t level = 0;
    std::uint8_t excellent = 0;
    std::uint8_t set = 0;
    bool skill = false;
    bool luck = false;
    std::uint8_t option = 0;

    [[nodiscard]] std::uint8_t B1() const
    {
        return static_cast<std::uint8_t>((level << 3) | (skill ? 0x80 : 0) | (luck ? 4 : 0) | option);
    }
};

// The item of `spec`, made by 0x54bf40 from Item.bmd, at its full durability.
inline Kernel::ItemState ItemOf(TooltipScene& scene, const ItemSpec& spec)
{
    Kernel::ItemState item{};
    item.id = spec.type;
    item.flags1b = spec.excellent;
    item.flags1c = spec.set;
    item.occupied = 1;
    const auto record = Tables::ItemRecordAt(ItemTooltipData().items->table, spec.type);
    EXPECT_TRUE(record.has_value()) << spec.type;
    if (!record)
        return item;
    const std::uint16_t heroLevel = scene.world.OwnCharacter().level;
    // The Dark Horse's option (0x4225d0, not exported): its tag 0x96, after its skill's, whose value the pets' tooltip
    // writes on each draw.
    Kernel::InitializeItemState(item, *record, {.b1 = spec.B1(), .b3 = spec.excellent, .b4 = spec.set}, heroLevel,
                                [](Kernel::ItemState& horse)
                                {
                                    constexpr std::uint8_t DarkHorseOption = 0x96;
                                    horse.optionBytes[horse.optionCount++] = DarkHorseOption;
                                });
    item.durability = static_cast<std::uint8_t>(Items::MaxDurability(item, *record, spec.level));
    return item;
}

inline std::int32_t WidthOf(const Kernel::ItemState& item)
{
    const auto record = Tables::ItemRecordAt(ItemTooltipData().items->table, item.id);
    return record ? record->Width() : 0;
}

// A Dark Knight of level 150 with stats enough for the plain items, and the game's tables in the context.
inline void TheTooltipHero(TooltipScene& scene)
{
    const Tables::GameData& data = ItemTooltipData();
    scene.context.texts = &*data.text;
    scene.context.items = &data.items->table;
    scene.context.skills = &*data.skills;
    scene.context.setOptions = &data.itemSets->options;
    scene.context.setTypes = &data.itemSets->types;
    scene.world.States().tables.npcNames = Monsters::NpcNameTableOf(data.npcNames);
    scene.world.States().castleSiege.taxes.shop = 3;
    scene.canvas = Render::Canvas::Right;
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.ClearEquipmentForEntry();
    own.characterClass = 1;
    own.level = 150;
    own.strength = 300;
    own.agility = 200;
    own.energy = 100;
    own.zen = 12345678;
    scene.world.Inventory().ClearForInventoryReply();
    scene.world.Hud().inventoryX = 450;
    scene.world.Hud().inventoryY = 0;
    scene.world.GameUi().npcWindowX = 260;
    scene.world.GameUi().npcWindowY = 0;
}

// The anchor HoverTheGridItem writes for the item in cell (column, row) of the grid whose first cell is at (left, top).
inline void Hover(TooltipScene& scene, Ui::HoveredItem::Place place, std::int32_t column, std::int32_t row,
                  std::int32_t left, std::int32_t top, const Kernel::ItemState& item)
{
    Ui::GameUiState& ui = scene.world.GameUi();
    ui.hoveredItem = Ui::HoveredItem{.place = place, .index = static_cast<std::size_t>(row * 8 + column)};
    ui.tooltipCanvas = Render::Canvas::Right;
    ui.field78aba27 = 0;
    ui.skillTooltipX = left + WidthOf(item) * 10 + column * 20;
    ui.skillTooltipY = top + row * 20;
}

inline void PutInCell(std::span<Kernel::ItemState> cells, std::int32_t column, std::int32_t row, Kernel::ItemState item)
{
    item.gridColumn = static_cast<std::uint8_t>(column);
    item.gridRow = static_cast<std::uint8_t>(row);
    cells[static_cast<std::size_t>(row * 8 + column)] = item;
}

// The item in the hero's inventory (its window at 450, the grid at 465, 200), under the mouse.
inline Kernel::ItemState& InInventory(TooltipScene& scene, const ItemSpec& spec, std::int32_t column = 2,
                                      std::int32_t row = 4)
{
    const Kernel::ItemState item = ItemOf(scene, spec);
    PutInCell(scene.world.Inventory().cells, column, row, item);
    Hover(scene, Ui::HoveredItem::Place::InventoryCell, column, row, 465, 200, item);
    return scene.world.Inventory().cells[static_cast<std::size_t>(row * 8 + column)];
}

// The item worn in `slot`, hovered at the middle of the top of the slot's box (x, y, width).
inline Kernel::ItemState& Worn(TooltipScene& scene, std::size_t slot, const ItemSpec& spec)
{
    Kernel::ItemState& item = scene.world.OwnCharacter().equipment[slot];
    item = ItemOf(scene, spec);
    Ui::GameUiState& ui = scene.world.GameUi();
    ui.hoveredItem = Ui::HoveredItem{.place = Ui::HoveredItem::Place::Equipment, .index = slot};
    ui.tooltipCanvas = Render::Canvas::Right;
    // HoverTheEquipment's: the middle of the top of the slot's box, from the inventory's corner (450, 0).
    const Kernel::LayoutBox box = Kernel::InventoryLayout{}.equipment.at(slot);
    ui.skillTooltipX = scene.world.Hud().inventoryX + box.left + box.width / 2;
    ui.skillTooltipY = scene.world.Hud().inventoryY + box.top;
    return item;
}

inline void Open(TooltipScene& scene, Ui::PanelId panel)
{
    Ui::PanelRegistry panels(scene.world, scene.random);
    const auto opened = panels.Open(panel);
    EXPECT_TRUE(opened.HasValue()) << opened.Error();
}

inline void DrawTheStage(TooltipScene& scene)
{
    const auto drawn = Tooltips::DrawTheTooltips(scene.context);
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
}

// A frame before the recorded one: what it leaves in the world stays and its quads do not.
inline void AFrameBefore(TooltipScene& scene)
{
    const Core::PixelSize screen = scene.sprites.Screen();
    DrawTheStage(scene);
    scene.sprites.Begin(screen);
}

inline TooltipState ItemState(std::string_view name, std::function<void(TooltipScene&)> prepare,
                              std::string_view sameAs = {})
{
    return TooltipState{.name = name,
                        .sameAs = sameAs,
                        .prepare =
                            [prepare = std::move(prepare)](TooltipScene& scene)
                        {
                            TheTooltipHero(scene);
                            prepare(scene);
                        },
                        .draw = DrawTheStage};
}

inline TooltipState Item(std::string_view name, ItemSpec spec)
{
    return ItemState(name, [spec](TooltipScene& scene) { InInventory(scene, spec); });
}

// Types (group · 512 + index).
inline constexpr std::uint16_t ShortSword = 0x0001;
inline constexpr std::uint16_t LightningSword = 0x000e;
inline constexpr std::uint16_t ArchangelSword = 0x0013;
inline constexpr std::uint16_t SkullStaff = 0x0a00;
inline constexpr std::uint16_t LeatherArmor = 0x1005;
inline constexpr std::uint16_t LeatherHelm = 0x0e05;
inline constexpr std::uint16_t LeatherPants = 0x1205;
inline constexpr std::uint16_t SpiritWings = 0x1803;
inline constexpr std::uint16_t DarkHorse = 0x1a04;
inline constexpr std::uint16_t DarkRaven = 0x1a05;
inline constexpr std::uint16_t TransformationRing = 0x1a0a;
inline constexpr std::uint16_t StatFruit = 0x1a0f;
inline constexpr std::uint16_t GuardmanArmor = 0x1a1d;
inline constexpr std::uint16_t Bless = 0x1c0d;
inline constexpr std::uint16_t LostMap = 0x1c1c;
inline constexpr std::uint16_t HealingPotion = 0x1c01;
inline constexpr std::uint16_t LoveRemedy = 0x1c14;

inline std::vector<TooltipState> KindStates()
{
    return {
        Item("arma", {.type = ShortSword}),
        Item("arma-mas-9", {.type = ShortSword, .level = 9, .skill = true, .luck = true, .option = 2}),
        Item("arma-excelente", {.type = ShortSword, .excellent = 0x21}),
        ItemState("sin-fuerza",
                  [](TooltipScene& scene)
                  {
                      scene.world.OwnCharacter().strength = 10;
                      InInventory(scene, {.type = LightningSword});
                  }),
        Item("otra-clase", {.type = SkullStaff}),
        ItemState("conjunto-puesto",
                  [](TooltipScene& scene)
                  {
                      Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
                      own.equipment[2] = ItemOf(scene, {.type = LeatherHelm, .set = 1});
                      own.equipment[4] = ItemOf(scene, {.type = LeatherPants, .set = 1});
                      Worn(scene, 3, {.type = LeatherArmor, .set = 1});
                      const auto done = Player::RecalculateOwnStats(
                          own, Player::OwnStatsContext{.itemSetTables = &*ItemTooltipData().itemSets,
                                                       .itemSets = &scene.world.ItemSets(),
                                                       .items = &ItemTooltipData().items->table,
                                                       .publishedHero = scene.world.Hero(),
                                                       .ownRecordAccesses = scene.world.OwnRecordDepth(),
                                                       .random = scene.random,
                                                       .held = Player::HeldItemOf(scene.world.Cursor()),
                                                       .scan505820 = scene.world.FullSetScan()});
                      EXPECT_TRUE(done.HasValue()) << done.Error();
                  }),
        Item("conjunto-sin-poner", {.type = LeatherArmor, .set = 1}),
        Item("arcangel", {.type = ArchangelSword}),
        Item("joya", {.type = Bless}),
        Item("alas", {.type = SpiritWings, .level = 7, .excellent = 0x20}),
        Item("fruta", {.type = StatFruit, .level = 2}),
        ItemState("mapa-perdido",
                  [](TooltipScene& scene)
                  {
                      scene.world.OwnCharacter().level = 20;
                      InInventory(scene, {.type = LostMap, .level = 2});
                  }),
        Item("armadura-del-guardia", {.type = GuardmanArmor}),
        Item("anillo-de-transformacion", {.type = TransformationRing, .level = 1}),
    };
}

// The item in the NPC's grid with the NPC shop open: the buy price, with the tax (0x78aba27 at 1).
inline TooltipState ShopState(std::string_view name, ItemSpec spec)
{
    return ItemState(name,
                     [spec](TooltipScene& scene)
                     {
                         Open(scene, Ui::NpcShopPanel);
                         const Kernel::ItemState item = ItemOf(scene, spec);
                         PutInCell(scene.world.NpcGrids().grid, 2, 6, item);
                         Hover(scene, Ui::HoveredItem::Place::NpcGridCell, 2, 6, 275, 50, item);
                         scene.world.GameUi().field78aba27 = 1;
                     });
}

// The item in the personal shop's grid with its price, if any, in the mode's map (3F 05 and 3F 01 write them).
inline TooltipState PersonalShopState(std::string_view name, std::int32_t mode, std::int32_t price)
{
    return ItemState(name,
                     [mode, price](TooltipScene& scene)
                     {
                         const bool own = mode == Kernel::OwnShopView;
                         // Its owner is not among WindowPanels': the flag both personal shops' panels read.
                         scene.world.Panels().personalShop = 1;
                         const Kernel::ItemState item = ItemOf(scene, {.type = ShortSword});
                         PutInCell(scene.world.Inventory().secondCells, 1, 1, item);
                         scene.world.PersonalShop().windowX = 260;
                         scene.world.PersonalShop().windowY = 0;
                         Hover(scene, Ui::HoveredItem::Place::ShopCell, 1, 1, 275, 0x6e, item);
                         Kernel::PersonalShopState& shops = scene.world.PersonalShop();
                         shops.mode = mode;
                         shops.pricesBuilt = true;
                         if (price != 0)
                             (own ? shops.ownPrices : shops.otherPrices)[1 + 8 + 0x4c] = price;
                         scene.world.GameUi().shopGridHovered = 1;
                     });
}

inline std::vector<TooltipState> PriceStates()
{
    return {
        ShopState("tienda-npc", {.type = ShortSword}),
        ShopState("tienda-npc-cara", {.type = SpiritWings, .level = 9}),
        ItemState("venta",
                  [](TooltipScene& scene)
                  {
                      Open(scene, Ui::NpcShopPanel);
                      InInventory(scene, {.type = ShortSword});
                  }),
        PersonalShopState("propia-con-precio", Kernel::OwnShopView, 99999),
        PersonalShopState("propia-cien-mil", Kernel::OwnShopView, 100000),
        PersonalShopState("propia-un-millon", Kernel::OwnShopView, 1000000),
        PersonalShopState("propia-diez-millones", Kernel::OwnShopView, 10000000),
        PersonalShopState("propia-sin-precio", Kernel::OwnShopView, 0),
        PersonalShopState("ajena-sin-zen", Kernel::OtherShopView, 20000000),
        ShopState("boleto", {.type = LoveRemedy, .level = 1}),
    };
}

// The mouse over the inventory with the repair button on.
inline void Repairing(TooltipScene& scene)
{
    scene.world.Panels().repairMode = 1;
    scene.context.mouse = Ui::Point{500, 250};
}

inline std::vector<TooltipState> RepairStates()
{
    return {
        ItemState("reparar-entera",
                  [](TooltipScene& scene)
                  {
                      Repairing(scene);
                      InInventory(scene, {.type = ShortSword, .level = 3});
                  }),
        ItemState("reparar-danada",
                  [](TooltipScene& scene)
                  {
                      Repairing(scene);
                      InInventory(scene, {.type = ShortSword, .level = 3}).durability = 5;
                  }),
        ItemState("reparar-puesta",
                  [](TooltipScene& scene)
                  {
                      Repairing(scene);
                      Worn(scene, 3, {.type = LeatherArmor, .excellent = 0x20}).durability = 2;
                  }),
        ItemState("reparar-sin-arreglo",
                  [](TooltipScene& scene)
                  {
                      Repairing(scene);
                      InInventory(scene, {.type = HealingPotion});
                  }),
    };
}

// Where a pet is hovered: in the inventory, in a shop grid so high that its box has no room above, or in the inventory
// with the shop open.
enum class PetPlace : std::uint8_t
{
    Inventory,
    HighUp,
    InTheShop,
};

inline void PutThePetUnderTheMouse(TooltipScene& scene, std::uint16_t type, PetPlace place)
{
    const ItemSpec spec{.type = type, .skill = true};
    if (place != PetPlace::Inventory)
        Open(scene, Ui::NpcShopPanel);
    if (place != PetPlace::HighUp)
    {
        InInventory(scene, spec, 2, 6);
        return;
    }
    const Kernel::ItemState item = ItemOf(scene, spec);
    PutInCell(scene.world.NpcGrids().grid, 2, 0, item);
    Hover(scene, Ui::HoveredItem::Place::NpcGridCell, 2, 0, 275, 5, item);
}

// A pet hovered for the second time: the first hover, a frame before, asked for the A9, which wrote the level and the
// experience.
inline TooltipState PetState(std::string_view name, std::uint16_t type, PetPlace place)
{
    return ItemState(
        name,
        [type, place](TooltipScene& scene)
        {
            PutThePetUnderTheMouse(scene, type, place);
            AFrameBefore(scene);
            Kernel::PetStats& stats =
                scene.world.PetStats()[type == DarkHorse ? Kernel::DarkHorsePetStats : Kernel::RavenPetStats];
            stats.level = 10;
            stats.experience = 1234;
        });
}

inline std::vector<TooltipState> PetTooltipStates()
{
    return {
        PetState("caballo", DarkHorse, PetPlace::Inventory),
        PetState("caballo-sin-lugar-arriba", DarkHorse, PetPlace::HighUp),
        PetState("cuervo", DarkRaven, PetPlace::Inventory),
        PetState("cuervo-sin-lugar-arriba", DarkRaven, PetPlace::HighUp),
        PetState("caballo-en-la-tienda", DarkHorse, PetPlace::InTheShop),
        ItemState("caballo-primera-vez",
                  [](TooltipScene& scene) { InInventory(scene, {.type = DarkHorse, .skill = true}); }),
    };
}

// The sale's warning (the 0x98 of a valuable item on the shop) with the mouse over the dialog's item.
inline void TheSale(TooltipScene& scene)
{
    scene.world.Cursor().item = ItemOf(scene, {.type = ShortSword, .level = 9});
    scene.world.Cursor().count = 1;
    scene.world.Trade().warningKind = 1;
    scene.context.mouse = Ui::Point{265, 145};
}

inline void APlace(TooltipScene& scene, std::int32_t column, std::int32_t row)
{
    InInventory(scene, {.type = ShortSword, .level = 1}, column, row);
}

inline std::vector<TooltipState> PlaceStates()
{
    return {
        ItemState("primera-columna", [](TooltipScene& scene) { APlace(scene, 0, 4); }),
        ItemState("ultima-columna", [](TooltipScene& scene) { APlace(scene, 7, 4); }),
        ItemState("fila-de-arriba",
                  [](TooltipScene& scene)
                  {
                      const Kernel::ItemState item = ItemOf(scene, {.type = ShortSword, .excellent = 0x3f});
                      PutInCell(scene.world.NpcGrids().grid, 2, 0, item);
                      Hover(scene, Ui::HoveredItem::Place::NpcGridCell, 2, 0, 275, 50, item);
                  }),
        ItemState("equipo", [](TooltipScene& scene) { Worn(scene, 3, {.type = LeatherArmor}); }),
        ItemState("comercio",
                  [](TooltipScene& scene)
                  {
                      const Kernel::ItemState item = ItemOf(scene, {.type = ShortSword, .level = 1});
                      PutInCell(scene.world.Trade().otherGrid, 2, 1, item);
                      scene.world.Hud().tradeX = 260;
                      scene.world.Hud().tradeY = 0;
                      Hover(scene, Ui::HoveredItem::Place::OtherTradeCell, 2, 1, 275, 0x46, item);
                  }),
        // Every real frame of the sale reaches the stage with the bold font in the DC.
        ItemState("aviso-de-venta",
                  [](TooltipScene& scene)
                  {
                      TheSale(scene);
                      scene.world.Hud().dcFont = Render::Text::FontKind::Bold;
                  }),
        ItemState("aviso-de-venta-fuera",
                  [](TooltipScene& scene)
                  {
                      TheSale(scene);
                      scene.context.mouse = Ui::Point{285, 145};
                  }),
        // Q-C596: the price line writes no bold, so it keeps the one the skill's title left in that line.
        ItemState("despues-de-una-habilidad",
                  [](TooltipScene& scene)
                  {
                      scene.world.OwnCharacter().SetSkillAt(0, 0x13);
                      scene.world.GameUi().skillTooltip = 0;
                      scene.world.GameUi().skillTooltipX = 320;
                      scene.world.GameUi().skillTooltipY = 400;
                      AFrameBefore(scene);
                      scene.world.GameUi().skillTooltip = -1;
                      Open(scene, Ui::NpcShopPanel);
                      InInventory(scene, {.type = ShortSword});
                  }),
        ItemState("arma-mas-1", [](TooltipScene& scene) { APlace(scene, 2, 4); }),
        ItemState("al-75",
                  [](TooltipScene& scene)
                  {
                      APlace(scene, 2, 4);
                      scene.interfacePercent = 75;
                  }),
        // The right canvas is already as tall as these screens: 150 % changes nothing on it.
        ItemState(
            "al-150",
            [](TooltipScene& scene)
            {
                APlace(scene, 2, 4);
                scene.interfacePercent = 150;
            },
            "arma-mas-1"),
        // A monster's name with letters above 0x7f and one the code page does not define.
        ItemState("acentos",
                  [](TooltipScene& scene)
                  {
                      for (auto& record : scene.world.States().tables.npcNames)
                      {
                          constexpr std::string_view Name = "Da\xf1o \x81 m\xe1gico";
                          std::ranges::fill(record.name, '\0');
                          std::ranges::copy(Name, record.name.begin());
                      }
                      InInventory(scene, {.type = TransformationRing, .level = 1});
                  }),
    };
}

// The stage as most real frames reach it: the last piece's bold font in the DC, which measures the box's top, or the
// last tooltip's bolds in the lines, which the "\n" rows keep.
inline void EnterInBold(TooltipScene& scene)
{
    scene.world.Hud().dcFont = Render::Text::FontKind::Bold;
}

inline void LeaveOldBolds(TooltipScene& scene)
{
    scene.world.Hud().tooltip.bold.fill(1);
}

inline std::vector<TooltipState> EntryStates()
{
    return {
        ItemState("arma-entrando-en-negrita",
                  [](TooltipScene& scene)
                  {
                      EnterInBold(scene);
                      InInventory(scene, {.type = ShortSword});
                  }),
        ItemState("reparar-entrando-en-negrita",
                  [](TooltipScene& scene)
                  {
                      EnterInBold(scene);
                      Repairing(scene);
                      InInventory(scene, {.type = ShortSword, .level = 3});
                  }),
        ItemState("caballo-entrando-en-negrita",
                  [](TooltipScene& scene)
                  {
                      PutThePetUnderTheMouse(scene, DarkHorse, PetPlace::Inventory);
                      AFrameBefore(scene);
                      EnterInBold(scene);
                  }),
        ItemState("arma-con-negritas-viejas",
                  [](TooltipScene& scene)
                  {
                      LeaveOldBolds(scene);
                      InInventory(scene, {.type = ShortSword});
                  }),
        ItemState("reparar-con-negritas-viejas",
                  [](TooltipScene& scene)
                  {
                      LeaveOldBolds(scene);
                      Repairing(scene);
                      InInventory(scene, {.type = ShortSword, .level = 3});
                  }),
        // No room above the worn armor: the repair box flips under it.
        ItemState("reparar-puesta-sin-lugar-arriba",
                  [](TooltipScene& scene)
                  {
                      Repairing(scene);
                      Worn(scene, 3, {.type = LeatherArmor}).durability = 2;
                      scene.world.GameUi().skillTooltipY = 30;
                  }),
    };
}

inline std::span<const TooltipState> ItemTooltipStates()
{
    static const std::vector<TooltipState> States = []
    {
        std::vector<TooltipState> states;
        for (auto family : {KindStates, PriceStates, RepairStates, PetTooltipStates, PlaceStates, EntryStates})
        {
            for (TooltipState& state : family())
                states.push_back(std::move(state));
        }
        return states;
    }();
    return States;
}

// What a tooltip reads and writes besides the frame's line: the item under the mouse, the anchor and its canvas, the
// pets' last request, the repair mode, the set's bytes and the option bytes of the worn pet and of the item under the
// mouse's cell.
inline std::string TooltipProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    const Ui::GameUiState& ui = world.GameUi();
    const Kernel::PetTooltipQuery& query = world.PetTooltipQuery();
    const auto options = [](const Kernel::ItemState& item)
    {
        std::string bytes = std::format("{:04x}/{}:", item.id, item.optionCount);
        for (const std::uint8_t byte : item.optionBytes)
            bytes += std::format("{:02x}", byte);
        return bytes;
    };
    const std::size_t index = ui.hoveredItem.index;
    const bool inInventory =
        ui.hoveredItem.place == Ui::HoveredItem::Place::InventoryCell && index < world.Inventory().cells.size();
    return std::format("hover={}:{} tip={},{} on={} grid={} shop={} query={:08x}/{:04x}/{} repair={} sets={},{},{} "
                       "horse={} item={}",
                       static_cast<int>(ui.hoveredItem.place), index, ui.skillTooltipX, ui.skillTooltipY,
                       static_cast<int>(ui.tooltipCanvas), ui.field78aba27, ui.shopGridHovered, query.key, query.type,
                       query.scalar, world.Panels().repairMode, world.ItemSets().byte9304, world.ItemSets().byte9305,
                       world.ItemSets().byte9306, options(world.OwnCharacter().equipment[8]),
                       inInventory ? options(world.Inventory().cells[index]) : "-");
}
} // namespace Client::Tests
