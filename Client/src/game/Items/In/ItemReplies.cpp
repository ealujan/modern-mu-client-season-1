#include "Items/In/ItemReplies.h"

#include "Items/InventoryMoves.h"
#include "Items/ItemsState.h"
#include "Kernel/HelperTable.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Tables/ItemCode.h"
#include "Tables/PlayerModels.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Social/Trade.h"
#include "Protocol/Items/InventoryList.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorCharacterSet.h"
#include "Actors/HelperHooks.h"
#include "Chat/GameMessages.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Items/OwnItemPlacement.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Actors/TransitionHero.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Models/Cloth.h"
#include "Kernel/TradeState.h"
#include "Kernel/PersonalShopState.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Items::In
{
namespace
{
using Kernel::ItemState;

constexpr auto Columns = static_cast<std::int32_t>(Kernel::InventoryColumns);
constexpr auto FirstGridSlot = static_cast<std::int32_t>(FirstInventoryGridSlot);
constexpr auto FirstSecondSlot = static_cast<std::int32_t>(FirstSecondGridSlot);

// 0x41ed10: moving an item and the F3 14.
constexpr Audio::SoundId ItemMoveSound = Sound::GetItemSound;
constexpr Audio::SoundId ItemPutSound = Sound::GemSound;

// 0x4d35f6..0x4d3630 and 0x4d3917..0x4d3951: the potion of the 26's or 27's slot `place`, in the inventory grid's
// cell place − 12: the durability drops by 1 if it is not 0 and, at 0, the cell is emptied. Without the footprint:
// only that cell.
Core::Expected<void, std::string> SpendThePotion(Kernel::WorldState& world, std::uint8_t place, std::string_view where)
{
    auto cell = CellAt(world.Inventory().cells, place - FirstGridSlot, where);
    if (!cell.HasValue())
        return Core::Unexpected(cell.Error());
    ItemState& potion = *cell.Value();
    if (potion.durability > 0)
        --potion.durability;
    if (potion.durability == 0)
    {
        potion.id = Kernel::EmptyOwnItemId;
        potion.occupied = 0;
    }
    return {};
}

// 0x4d1b76..0x4d1c7d: the price of the source slot ([0x78a6758], from 0x4c) in the map of the shop being viewed
// (0x7245e4 the own one, 0x7245e0 another's; without maps, nothing) moves to the new slot if it is also the shop's
// (find, erase and 0x4e7440's insert); otherwise it is lost. Without a price at the source, nothing.
void MoveTheShopPrice(Kernel::PersonalShopState& shops, std::int32_t origin, std::uint8_t slot)
{
    if (origin < FirstSecondSlot || !shops.pricesBuilt)
        return;
    if (shops.mode != Kernel::OwnShopView && shops.mode != Kernel::OtherShopView)
        return;
    std::map<std::int32_t, std::int32_t>& prices =
        shops.mode == Kernel::OwnShopView ? shops.ownPrices : shops.otherPrices;
    const auto found = prices.find(origin);
    if (found == prices.end())
        return;
    const std::int32_t price = found->second;
    prices.erase(found);
    if (slot >= FirstSecondSlot)
        prices[slot] = price;
}

// 0x4d1ccc..0x4d1cf4: 0x5bc740(0x78a92a8, 8, 4, pkt[4], pkt + 5, 0): the item in the own trade grid and the tail of
// the last argument at 0.
Core::Expected<void, std::string> PlaceInTheTradeGrid(std::uint8_t slot, const Protocol::Items::ItemData& item,
                                                      const Kernel::WorldEntryResources& resources)
{
    const InventoryItemBytes bytes(item);
    if (Protocol::Items::InventoryItemType(bytes) == Protocol::Items::NoInventoryItem)
        return {};
    if (auto placed = PlaceItemInOtherGrid(resources.world.Trade().ownGrid, Kernel::TradeGridColumns, slot, bytes,
                                           resources, "0x5bc740, la grilla de 0x78a92a8");
        !placed.HasValue())
        return placed;
    ReviewTheHeroAfterThePlacement(resources);
    return {};
}

// 0x4d1d70..0x4d1d85: the 3D that arrived with the lock (0x5767968), with the lock now released.
Core::Expected<void, std::string> ReplayTheTradeResult(const Kernel::WorldEntryResources& resources,
                                                       TradeResultApplier applyTheTradeResult)
{
    Kernel::TradeState& trade = resources.world.Trade();
    if (trade.resultDeferred == 0)
        return {};
    if (applyTheTradeResult == nullptr)
        return Core::Unexpected(std::string("0x4d1d85: 0x4d57f0 sin el comercio que lo presta"));
    const Protocol::Social::TradeResult deferred{.result = trade.deferredHead[3], .head = trade.deferredHead};
    if (auto applied = applyTheTradeResult(deferred, resources); !applied.HasValue())
        return applied;
    trade.resultDeferred = 0;
    return {};
}

Core::Expected<void, std::string> PlaceTheMovedItem(const Protocol::Items::ItemMoveResult& result,
                                                    const Kernel::WorldEntryResources& resources)
{
    if (result.result == Protocol::Items::ItemMoveRejected)
    {
        const InventoryServices services = InventoryServicesOf(resources);
        return ReturnTheCursorItem(InventoryMoveContext{.world = resources.world,
                                                        .items = Kernel::ItemsOf(resources),
                                                        .random = resources.cloth.random,
                                                        .services = services});
    }
    MoveTheShopPrice(resources.world.PersonalShop(), resources.world.Cursor().slot78a6758, result.slot);
    resources.world.Cursor().count = 0;
    resources.world.Cursor().item.occupied = 0;
    switch (result.result)
    {
    case 0:
        if (auto placed = PlaceMovedItem(result.slot, result.item, resources); !placed.HasValue())
            return placed;
        break;
    case 1:
        if (auto placed = PlaceInTheTradeGrid(result.slot, result.item, resources); !placed.HasValue())
            return placed;
        break;
    case 2:
        // 0x4d1cf6..0x4d1d0a: 0x5bc740(0x78a7070, 8, 15, slot, data, 0), the warehouse grid.
        if (auto placed =
                PlaceMovedItemInOtherGrid(resources.world.NpcGrids().grid, Kernel::NpcGridColumns, result.slot,
                                          result.item, resources, "0x4d1d0a, 0x5bc740(0x78a7070)");
            !placed.HasValue())
            return placed;
        break;
    case 3:
        // 0x4d1d20..0x4d1d34: 0x5bc740(0x7d2d380, 8, 4, slot, data, 0), the chaos box.
        if (auto placed =
                PlaceMovedItemInOtherGrid(resources.world.NpcGrids().chaosBox, Kernel::NpcGridColumns, result.slot,
                                          result.item, resources, "0x4d1d34, 0x5bc740(0x7d2d380)");
            !placed.HasValue())
            return placed;
        break;
    case 5:
        // 0x4d1d4a..0x4d1d55: 0x44ad70(slot, data, 0), 0x5bc740(0x723c80, 8, 4, slot, data, 0), the trainer box.
        if (auto placed =
                PlaceMovedItemInOtherGrid(resources.world.NpcGrids().trainerBox, Kernel::NpcGridColumns, result.slot,
                                          result.item, resources, "0x4d1d55, 0x5bc740(0x723c80)");
            !placed.HasValue())
            return placed;
        break;
    default:
        break;
    }
    resources.world.RequestSound(ItemMoveSound);
    return {};
}
} // namespace

Core::Expected<void, std::string> ApplyItemMoveResult(const Protocol::Items::ItemMoveResult& result,
                                                      const Kernel::WorldEntryResources& resources,
                                                      TradeResultApplier applyTheTradeResult)
{
    const InventoryItemBytes bytes(result.item);
    if (result.result == InventoryMoveGrid && DiscardInventoryOverflow(result.slot, bytes, resources))
        return {};
    if (result.result == TradeGridFlag || result.result == WarehouseMoveGrid || result.result == ChaosBoxMoveGrid ||
        result.result == TrainerBoxMoveGrid)
    {
        constexpr std::size_t SmallGrid = 32;
        constexpr std::size_t WarehouseGrid = 120;
        const std::size_t cells = result.result == WarehouseMoveGrid ? WarehouseGrid : SmallGrid;
        if (DiscardGridOverflow(cells, Columns, result.slot, bytes, resources, "24"))
            return {};
    }
    resources.world.GameUi().field78abb39 = 0;
    if (auto placed = PlaceTheMovedItem(result, resources); !placed.HasValue())
        return placed;
    return ReplayTheTradeResult(resources, applyTheTradeResult);
}

Core::Expected<void, std::string> ApplyItemDelete(const Protocol::Items::ItemDelete& deleted,
                                                  const Kernel::WorldEntryResources& resources)
{
    if (deleted.slot != Protocol::Items::NoItemToDelete)
    {
        const InventoryServices services = InventoryServicesOf(resources);
        const InventoryMoveContext context{.world = resources.world,
                                           .items = Kernel::ItemsOf(resources),
                                           .random = resources.cloth.random,
                                           .services = services};
        if (deleted.slot >= FirstSecondGridSlot && resources.world.PersonalShop().mode == Kernel::OtherShopView)
        {
            // 0x4c5ee3: viewing another's shop, 0x5bd750 with the own one's copy (0x78a6768, from the slot − 0x4c).
            if (auto removed = RemoveFromTheGrid(context, resources.world.PersonalShop().ownGridBackup,
                                                 deleted.slot - FirstSecondSlot, "0x5bd750, la grilla de 0x78a6768");
                !removed.HasValue())
                return removed;
        }
        else
        {
            // 0x4c5eea..0x4c5f1d: otherwise, with the cursor item lifted from that shop cell (its column and its row +
            // 0x4c), 0x5be150 first.
            const ItemState& cursor = resources.world.Cursor().item;
            if (deleted.slot >= FirstSecondGridSlot && resources.world.Cursor().count > 0 &&
                resources.world.Cursor().grid == Kernel::CursorGrid::PersonalShop &&
                deleted.slot == cursor.gridColumn + cursor.gridRow * Columns + FirstSecondSlot)
            {
                if (auto returned = ReturnTheCursorItem(context); !returned.HasValue())
                    return returned;
            }
            if (auto removed = RemoveInventoryItem(context, deleted.slot); !removed.HasValue())
                return removed;
        }
    }
    if (deleted.endsTheWait != 0)
        resources.world.GameUi().field5767954 = 0;
    return {};
}

Core::Expected<void, std::string> ApplyDurability(const Protocol::Items::Durability& durability,
                                                  const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    if (durability.slot < FirstInventoryGridSlot)
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
        world.OwnCharacter().equipment.at(durability.slot).durability = durability.durability;
    }
    else
    {
        // 0x4d3f4c..: the footprint of the cell's type, from the cell itself.
        const std::int32_t origin = durability.slot - FirstGridSlot;
        std::span<ItemState> cells(world.Inventory().cells);
        auto first = CellAt(cells, origin, "0x4d3f4c");
        if (!first.HasValue())
            return Core::Unexpected(first.Error());
        const auto footprint = ItemFootprintOf(resources.items, first.Value()->id, "0x4d3f4c");
        if (!footprint.HasValue())
            return Core::Unexpected(footprint.Error());
        for (std::int32_t row = 0; row < footprint.Value().height; ++row)
        {
            for (std::int32_t column = 0; column < footprint.Value().width; ++column)
            {
                auto cell = CellAt(cells, origin + row * Columns + column, "0x4d3f4c");
                if (!cell.HasValue())
                    return Core::Unexpected(cell.Error());
                cell.Value()->durability = durability.durability;
            }
        }
    }
    if (durability.endsTheWait != 0)
        world.GameUi().field5767954 = 0;
    return {};
}

Core::Expected<void, std::string> ApplyLifeRefill(const Protocol::Items::LifeRefill& refill, Kernel::WorldState& world,
                                                  Crt::CrtRandom& random)
{
    const Models::LogicalAccess own(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    switch (refill.place)
    {
    case Protocol::Items::EndTheWaitPlace:
        world.GameUi().field5767954 = 0;
        return {};
    case Protocol::Items::MaximumPlace:
        world.OwnCharacter().maxLife = refill.life;
        return {};
    case Protocol::Items::CurrentPlace:
        world.OwnCharacter().life = refill.life;
        return {};
    default:
        return SpendThePotion(world, refill.place, "0x4d35f6");
    }
}

Core::Expected<void, std::string> ApplyManaRefill(const Protocol::Items::ManaRefill& refill, Kernel::WorldState& world,
                                                  Crt::CrtRandom& random)
{
    const Models::LogicalAccess own(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    Kernel::OwnCharacterRecord& record = world.OwnCharacter();
    switch (refill.place)
    {
    case Protocol::Items::MaximumPlace:
        record.maxMana = refill.mana;
        record.maxBp = refill.bp;
        return {};
    case Protocol::Items::CurrentPlace:
        record.mana = refill.mana;
        record.bp = refill.bp;
        return {};
    default:
        record.mana = refill.mana;
        return SpendThePotion(world, refill.place, "0x4d3917");
    }
}

Core::Expected<void, std::string> ApplyItemPut(const Protocol::Items::ItemPut& put,
                                               const Kernel::WorldEntryResources& resources)
{
    resources.world.Cursor().count = 0;
    resources.world.Cursor().item.occupied = 0;
    if (auto placed = PlaceMovedItem(put.slot, put.item, resources); !placed.HasValue())
        return placed;
    resources.world.RequestSound(ItemPutSound);
    return {};
}

Core::Expected<void, std::string> ApplyDropResult(const Protocol::Items::DropResult& result,
                                                  const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    const InventoryServices services = InventoryServicesOf(resources);
    const InventoryMoveContext context{
        .world = world, .items = Kernel::ItemsOf(resources), .random = resources.cloth.random, .services = services};
    if (result.result == Protocol::Items::DropRejected)
    {
        // 0x4d13e0..0x4d13e5.
        if (auto returned = ReturnTheCursorItem(context); !returned.HasValue())
            return returned;
        context.items.floor.pendingDrop = -1;
        return {};
    }
    if (result.slot < FirstInventoryGridSlot)
    {
        // 0x4d10f2..0x4d13c5: all with the record open, also 0x512a30 and 0x443d40.
        const auto place = static_cast<std::size_t>(result.slot);
        Kernel::ActorState& hero = HeroOf(world);
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        ItemState& item = world.OwnCharacter().equipment.at(place);
        // 0x4d11b8..0x4d11df: the raven of +0x430.
        if (place == LeftHandSlot && Tables::ItemCode{item.id} == DarkRaven)
            hero.darkSpirit.reset();
        // 0x4d11e8..0x4d11f5: unlike 0x5bd750, +0x3c at 0 and +0x44's notice at 0.
        item.id = Kernel::EmptyOwnItemId;
        item.occupied = 0;
        item.warning = 0;
        if (auto dressed = Dress(services, "0x4d11f9"); !dressed.HasValue())
            return dressed;
        if (place == PetSlot)
            Kernel::TurnOffHelpersOf(world.Helpers(), world.HeroIndex());
    }
    else if (auto removed = RemoveInventoryItem(context, result.slot); !removed.HasValue())
        return removed;
    // 0x4d13c7..0x4d13d1.
    world.Cursor().count = 0;
    world.Cursor().item.occupied = 0;
    context.items.floor.pendingDrop = -1;
    return {};
}

Core::Expected<void, std::string> ApplyEquipmentChange(const Protocol::Items::EquipmentChange& change,
                                                       const Kernel::WorldEntryResources& resources,
                                                       const Actors::IHelperHooks& helpers)
{
    // 0x5139f0 with 0x5110d0's index (400 with none, which exists in the 401 array) checks the type (+2) and, if it is
    // not a player, returns without touching anything (0x513a12).
    const std::size_t index = Kernel::ActorWithKey(resources.world, change.key);
    if (!Tables::IsPlayerType(resources.world.Actors()[index].type))
        return {};
    return Actors::ApplyCharacterSet(index, change.equipment, resources, helpers);
}
} // namespace Client::Items::In
