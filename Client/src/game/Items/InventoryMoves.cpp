#include "Items/InventoryMoves.h"
#include "Items/ItemsState.h"
#include "Kernel/HelperTable.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemTable.h"
#include "Pathfinding/PathCell.h"
#include "Maps/MapId.h"
#include "Math/FloatConstants.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/PersonalShop/PersonalShop.h"
#include "Protocol/Social/Trade.h"
#include "Protocol/Items/InventoryList.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorCharacterSet.h"
#include "Actors/HelperHooks.h"
#include "Chat/GameMessages.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Items/OwnItemPlacement.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Actors/TransitionHero.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/MessageArea.h"
#include "Ui/PanelRegistry.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/CharacterClass.h"
#include "Math/Ftol.h"
#include "Kernel/ItemState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Models/Cloth.h"
#include "Kernel/TradeState.h"
#include "Kernel/PersonalShopState.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Items
{
namespace
{
using Kernel::ItemState;

// The Item.bmd record (*[0x7758550] + type · 0x54): the equipment slot (0x5bee1a), the width, the height and the
// byte the Dark Lord checks (0x5bee96).
constexpr std::size_t ItemEquipSlotOffset = 0x22;
constexpr std::size_t ItemWidthOffset = 0x24;
constexpr std::size_t ItemHeightOffset = 0x25;
constexpr std::size_t ItemDarkLordOffset = 0x49;

// 0x5bd75c.
constexpr std::int32_t NoSlot = 0xff;
constexpr auto Columns = static_cast<std::int32_t>(Kernel::InventoryColumns);
constexpr auto Rows = static_cast<std::int32_t>(Kernel::InventoryCellCount / Kernel::InventoryColumns);
constexpr auto FirstGridSlot = static_cast<std::int32_t>(FirstInventoryGridSlot);
constexpr auto FirstSecondSlot = static_cast<std::int32_t>(FirstSecondGridSlot);
// 0x5dec19: the personal shop grid (0x78ab0b8).
constexpr std::int32_t ShopGridColumns = 8;
constexpr std::int32_t ShopGridRows = 4;
// 0x6b8ad0 (0.05f) and 0x6b882c (0.5f): the 20-pixel cell and the item's middle.
constexpr double CellScale = static_cast<double>(0.05f);
constexpr double Half = Math::HalfAsDouble;

// 0x41ed10: moving an item and the F3 14.
constexpr Audio::SoundId ItemMoveSound = Sound::GetItemSound;
constexpr Audio::SoundId ItemPutSound = Sound::GemSound;
// +0x44: fits (2), does not fit (3) and the jewel that could go on another item (4).
// 0x5cf3c9..0x5cf40b: what goes to no grid other than the inventory: 0x1c17 to 0x1c1a, 0x1a13, 0x1a14 and the 0x1c0b
// of level 13 (+4 & 0x78 at 0x68).
constexpr std::int32_t FirstUnmovedTicket = 0x1c17;
constexpr std::int32_t LastUnmovedTicket = 0x1c1a;
constexpr std::uint16_t FirstUnmovedOrb = 0x1a13;
constexpr std::uint16_t SecondUnmovedOrb = 0x1a14;
constexpr std::uint16_t UnmovedAtThirteen = 0x1c0b;
constexpr std::uint32_t LevelBits = 0x78;
constexpr std::uint32_t ThirteenBits = 0x68;
// 0x5cb3d8: the warehouse keypad (rand() % 10).
constexpr int KeypadSwaps = 20;
constexpr int KeypadKeys = 10;
constexpr std::uint8_t FitsMark = 2;
constexpr std::uint8_t RefusedMark = 3;
constexpr std::uint8_t JewelMark = 4;

// 0x5cf3c9..0x5cf40b: what does not go to the trade grid: 0x1c17..0x1c1a, 0x1a13, the wizard's ring (0x1a14) and the
// 0x1c0b of level 13 (+4 & 0x78 at 0x68).
constexpr std::int32_t FirstUntradable = 0x1c17;
constexpr std::int32_t LastUntradable = 0x1c1a;
constexpr std::uint16_t Untradable1a13 = 0x1a13;
constexpr std::uint16_t Untradable1c0b = 0x1c0b;
constexpr std::uint32_t UntradableLevelBits = 0x78;
constexpr std::uint32_t UntradableLevel = 0x68;

constexpr std::size_t RightHandSlot = 0;
constexpr std::size_t LeftHandSlot = 1;
constexpr std::size_t PetSlot = 8;
constexpr std::size_t FirstRingSlot = 10;
constexpr std::size_t SecondRingSlot = 11;
constexpr std::uint8_t NoEquipSlot = 0;

constexpr std::uint16_t GuardianAngel = 0x1a00;
constexpr std::uint16_t HornOfUnilia = 0x1a02;
constexpr std::uint16_t HornOfDinorant = 0x1a03;
constexpr std::uint16_t DarkHorseHorn = 0x1a04;
constexpr std::uint16_t DarkRaven = 0x1a05;
constexpr std::uint16_t WizardsRing = 0x1a14;
constexpr std::uint16_t HornOfDoom = 0x1a25;
// The helpers of 0x5be50e..0x5be5ea, the same ones 0x5bc740 creates.
constexpr std::uint16_t GuardianAngelHelper = 0x1c12;
constexpr std::uint16_t UniliaHelper = 0xc6;
constexpr std::uint16_t DinorantHelper = 0x110;
constexpr std::uint16_t DarkHorseHelper = 0xbf;
constexpr std::uint16_t FenrirFirstHelper = 0x14a;
constexpr std::uint16_t FenrirSecondHelper = 0x14c;
constexpr std::uint16_t FenrirOtherHelper = 0x14b;
constexpr std::uint8_t FenrirFirstKind = 1;
constexpr std::uint8_t FenrirSecondKind = 2;
// +4 & ~7 at 0x18: the ring's level 3; (+4 >> 3) & 0xf, the level.
constexpr std::uint32_t LevelBitsMask = ~std::uint32_t{7};
constexpr std::uint32_t LevelThreeBits = 0x18;
constexpr int LevelShift = 3;
constexpr std::uint32_t LevelMask = 0xf;
// The hero's +0x360: 1 to 3 leave slot 10's ring unchecked; 0x5be65c and 0x5bcaa7 set it to 4.
constexpr std::uint8_t FirstRingLayer = 1;
constexpr std::uint8_t LastRingLayer = 3;
constexpr std::uint8_t WizardsRingLayer = 4;
// The tail of 0x5bc740 with the last argument at 0: below 6 it drops the layer; above 3, +0x360 at 0.
constexpr std::uint8_t LayerLimit = 6;

// The stackable ones (0x5c9b40 and 0x5ca4c9..0x5ca542); the arrows and bolts only with the same level.
constexpr std::uint16_t FirstPotion = 0x1c00;
constexpr std::uint16_t LastPotion = 0x1c08;
constexpr std::uint16_t Bolts = 0x807;
constexpr std::uint16_t Arrows = 0x80f;
constexpr std::uint16_t StackedAlone = 0x1c1d;
constexpr std::uint16_t FirstStackedBox = 0x1a20;
constexpr std::uint16_t LastStackedBox = 0x1a22;
// The jewels marked with 4 (0x5ca3fc..0x5ca418); the first three go on another item (0x5d82a8).
constexpr std::uint16_t JewelOfBless = 0x1c0d;
constexpr std::uint16_t JewelOfSoul = 0x1c0e;
constexpr std::uint16_t JewelOfLife = 0x1c10;
constexpr std::uint16_t JewelOfCreation = 0x1c16;
// 0x5d82d4..0x5d82fb: the jewel goes on the types up to 0x1806 and 0x1a1e, except the bolts and the arrows.
constexpr std::int32_t LastJeweledType = 0x1806;
constexpr std::int32_t JeweledType1a1e = 0x1a1e;
// 0x5d8305 and 0x5d8313: Bless up to level 5; Soul up to 8.
constexpr std::uint32_t BlessLevelEnd = 6;
constexpr std::uint32_t SoulLevelEnd = 9;
// 0x5d8324..0x5d8366: Bless on the 0x1a25 without durability 0xff opens dialog 0xa9 with text 1865.
constexpr std::int32_t BlessDialogType = 0x1a25;
constexpr std::uint8_t BlessDialogDurability = 0xff;
constexpr std::int32_t BlessDialogText = 0x749;
constexpr std::int32_t BlessDialog = 0xa9;

// 0x5bee04..0x5bf2a0, the equipment test.
constexpr std::uint8_t ClassUpperMask = 0xf8;
constexpr std::int32_t FirstBow = 0x800;
constexpr std::int32_t BowsEnd = 0xa00;
constexpr std::uint16_t FirstPetForbidden = 0x1a0e;
constexpr std::uint16_t LastPetForbidden = 0x1a13;
// 0x5bf03f: 0x1a5 is 13 · 32 + 5, the Dark Raven with 32 types per group; with Item.bmd's 512 it is 0x1a05, and 0x1a5
// is an empty type of group 0 (Q-C775). The requirement is the raven's level ([0x723968]) · 15 + 0xb9.
constexpr std::uint16_t OldDarkRaven = 0x1a5;
constexpr std::uint32_t RavenLeadershipPerLevel = 15;
constexpr std::uint32_t RavenLeadershipBase = 0xb9;
constexpr std::uint8_t FirstLevelCheckedSlot = 7;
constexpr std::uint8_t LastLevelCheckedSlot = 11;
using Maps::AtlansMap;
using Maps::IcarusMap;
using Maps::IsChaosCastle;
constexpr std::uint32_t CrywolfLockFlag = 0x200000;
constexpr std::uint16_t FirstRidingAction = 0xc5;
constexpr std::uint16_t LastRidingAction = 0xc8;
constexpr std::int32_t FirstOneHanded = 0;
constexpr std::int32_t OneHandedEnd = 0x600;
constexpr std::int32_t FirstStaff = 0xa00;
constexpr std::int32_t StavesEnd = 0xc00;
constexpr std::int32_t WideItem = 2;
// In the repo's Text.bmd, 1862 and 1915 are empty.
constexpr std::size_t FenrirText = 1862;
constexpr std::size_t KeptText = 269;
constexpr std::size_t BoxText = 1915;
constexpr std::size_t ArrowsText = 251;
constexpr std::size_t EquippedArrowsText = 250;

// 0x5579e0 and 0x561840: the left-hand bows shoot arrows and the right-hand crossbows shoot bolts. −1, no cell.
constexpr std::int32_t FirstBowOfTheLeft = 0x800;
constexpr std::int32_t LastBowOfTheLeft = 0x806;
constexpr std::array<std::int32_t, 3> LateBowsOfTheLeft{0x811, 0x814, 0x815};
constexpr std::int32_t FirstCrossbow = 0x808;
constexpr std::int32_t LastCrossbow = 0x80e;
constexpr std::int32_t FirstLateCrossbow = 0x810;
constexpr std::int32_t LastLateCrossbow = 0x9ff;
constexpr std::int32_t NoArrowCell = -1;
constexpr std::int32_t EmptyHand = -1;
// 0x5df4de..0x5df544: the eight loose types that are not dropped, the extra level and the +0x1b bits;
// 0x5df54a..0x5df554, the boxes that warn with 1915.
constexpr std::array<std::uint16_t, 8> KeptOnTheGround{0x13, 0xa0a, 0x812, 0x40d, 0x180f, 0x1a0e, 0x1a0f, 0x1a13};
constexpr std::uint32_t MaxDroppedLevel = 4;
constexpr std::uint8_t DroppedFlagsMask = 0x3f;
constexpr std::uint16_t LastBox = 0x1a25;
// 0x402b30: the item's jewel, 2 and 3 for the Bless and Soul bundles (+1); 0x5df574 sends them with JGE to 0x5e06b6,
// like the Jewel of Guardian (0x5df57c).
constexpr std::uint16_t BlessBundle = 0x181e;
constexpr std::uint16_t SoulBundle = 0x181f;
constexpr std::uint16_t JewelOfGuardian = 0x1c1f;

// 0x5c2c8b..0x5c2d25: what is not taken off in Icarus without something else that flies (the wings from 0x1800 to
// 0x1806 and Cape of Lord in 7; Guardian Angel, Imp, Horn of Dinorant and Dark Horse in 8) nor in Chaos Castle
// (0x1a02..0x1a05).
constexpr std::uint16_t FirstWing = 0x1800;
constexpr std::uint16_t LastWing = 0x1806;
constexpr std::uint16_t CapeOfLord = 0x1a1e;
constexpr std::uint16_t Imp = 0x1a01;
constexpr std::size_t WingSlot = 7;

// 0x449c00.
constexpr std::int32_t TrainerWithBox = 3;
// 0x44acd0: the only ones that go into the trainer box, the jewel of chaos, the mix ones and 0x1a1f.
constexpr std::array<std::uint16_t, 6> TrainerBoxItems{0x180f, 0x1c0d, 0x1c0e, 0x1c10, 0x1c16, 0x1a1f};

// CL9 milestone 5. 0x5df62f: the Castle Siege list in mode 3 goes along with the inventory.
constexpr std::int32_t CastleSiegeListMode = 3;
// 0x5df7a4..0x5df8ad: the hero levels the level 2 and 1 rings need, with notice 923 (0x7700b80).
constexpr std::int32_t HighRingLevel = 80;
constexpr std::int32_t LowRingLevel = 40;
constexpr std::size_t RingLevelText = 923;
// 0x5dfa55: the one 0x4379f0 checks before it is dropped.
constexpr std::uint16_t EventTicket = 0x1c1c;
// 0x5e069d.
constexpr std::int32_t DropMouseUpdateTimeMax = 6;
// 0x5a2bd3: the "cannot use" text (0x76dfd54); 0x5a2bf7: the use wait; 0x5a32aa..0x5a32c4: 0x41ed10's sounds (CL10),
// in lastSoundId.
constexpr std::size_t UseRefusedText = 474;
constexpr std::int32_t UseWait = 10;
constexpr Audio::SoundId FirstPotionSound{0x21};
constexpr Audio::SoundId PotionSound{0x20};
constexpr std::int32_t LastSoundedPotion = 0x1c09;

bool InRange(std::int32_t value, std::int32_t first, std::int32_t last)
{
    return value >= first && value <= last;
}

std::int32_t Signed(std::uint16_t type)
{
    return std::bit_cast<std::int16_t>(type);
}

std::uint32_t LevelOf(const ItemState& item)
{
    return (item.scalar1Low >> LevelShift) & LevelMask;
}

Kernel::ActorState& HeroOf(Kernel::WorldState& world)
{
    return world.Hero();
}

Core::Expected<std::span<const std::byte, Tables::ItemRecordSize>, std::string>
ItemRecordOf(const Tables::ItemTable* items, std::uint16_t type, std::string_view where)
{
    if (items == nullptr)
        return Core::Unexpected(std::format("{}: lee *[0x7758550] (Item.bmd) y no está cargado", where));
    const std::optional<std::span<const std::byte, Tables::ItemRecordSize>> record = items->Record(type);
    if (!record)
        return Core::Unexpected(std::format("{}: el tipo {:#x} lee fuera de Item.bmd", where, type));
    return *record;
}

Core::Expected<void, std::string> Dress(const InventoryServices& services, std::string_view where)
{
    if (!services.dressTheHero)
        return Core::Unexpected(std::format("{}: 0x512a30 sin el héroe publicado ni Player.bmd", where));
    if (auto dressed = services.dressTheHero(); !dressed.HasValue())
        return Core::Unexpected(std::format("{}, 0x512a30: {}", where, dressed.Error()));
    return {};
}

Core::Expected<void, std::string> Message(const InventoryServices& services, std::size_t text, std::int32_t type,
                                          std::string_view where)
{
    if (!services.systemMessage)
        return Core::Unexpected(std::format("{}: 0x555190 con el texto {} sin el chat", where, text));
    if (auto added = services.systemMessage(text, type); !added.HasValue())
        return Core::Unexpected(std::format("{}, 0x555190: {}", where, added.Error()));
    return {};
}

// Past the end is an error: the original writes outside the grid.
Core::Expected<ItemState*, std::string> CellAt(std::span<ItemState> cells, std::int32_t index, std::string_view where)
{
    if (index < 0 || index >= static_cast<std::int32_t>(cells.size()))
        return Core::Unexpected(
            std::format("{}: la casilla {} está fuera de las {} de la grilla (Q-C200)", where, index, cells.size()));
    return &cells[static_cast<std::size_t>(index)];
}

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

// 0x5bd750 on the grid (0x5bde68.. and 0x5bdfcc..): the footprint of `origin`'s item, from its column and its row.
Core::Expected<void, std::string> RemoveFromTheGrid(const InventoryMoveContext& context, std::span<ItemState> cells,
                                                    std::int32_t origin, std::string_view where)
{
    auto first = CellAt(cells, origin, where);
    if (!first.HasValue())
        return Core::Unexpected(first.Error());
    const ItemState item = *first.Value();
    if (item.id == Kernel::EmptyOwnItemId)
        return {};
    const auto footprint = ItemFootprintOf(context.services.items, item.id, where);
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    for (std::int32_t row = item.gridRow; row < item.gridRow + footprint.Value().height; ++row)
    {
        for (std::int32_t column = item.gridColumn; column < item.gridColumn + footprint.Value().width; ++column)
        {
            auto cell = CellAt(cells, row * Columns + column, where);
            if (!cell.HasValue())
                return Core::Unexpected(cell.Error());
            cell.Value()->id = Kernel::EmptyOwnItemId;
            cell.Value()->occupied = 0;
        }
    }
    return {};
}

bool IsABowOfTheLeft(std::int32_t hand)
{
    return InRange(hand, FirstBowOfTheLeft, LastBowOfTheLeft) ||
           std::ranges::find(LateBowsOfTheLeft, hand) != LateBowsOfTheLeft.end();
}

bool IsACrossbow(std::int32_t hand)
{
    return InRange(hand, FirstCrossbow, LastCrossbow) || InRange(hand, FirstLateCrossbow, LastLateCrossbow);
}

// 0x5579e0: the elf's arrow cell. With the own record open it reads the class and both hands and closes it (3848
// rand() if left with no accesses); with another class, −1. It looks for the arrows (0x80f) with a bow on the left;
// otherwise, the bolts (0x807) with a crossbow on the right. It walks the inventory grid from column 7 to 0 and, in
// each one, from row 7 to 0, and gives the first cell of that type with +0x3c greater than 0; with none, −1. Without
// a bow or crossbow the type it looks for is [ebp-0xc], what the record's search in the protection table left there
// when closing it: how many entries it looked at before its own (Q-C772). MuRet does not have the table: if any cell
// can be that one, it stops.
Core::Expected<std::int32_t, std::string> FindTheArrows(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    std::int32_t right = EmptyHand;
    std::int32_t left = EmptyHand;
    {
        const Models::LogicalAccess own(world.Runtime().ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
        if (Kernel::BaseClassOf(record.characterClass) != Kernel::CharacterClass::Elf)
            return NoArrowCell;
        right = Signed(record.equipment[RightHandSlot].id);
        left = Signed(record.equipment[LeftHandSlot].id);
    }
    std::optional<std::uint16_t> wanted;
    if (IsABowOfTheLeft(left))
        wanted = Arrows;
    else if (IsACrossbow(right))
        wanted = Bolts;
    const auto& cells = world.Inventory().cells;
    for (std::int32_t column = Columns - 1; column >= 0; --column)
    {
        for (std::int32_t row = Rows - 1; row >= 0; --row)
        {
            const std::int32_t index = row * Columns + column;
            const ItemState& cell = cells[static_cast<std::size_t>(index)];
            if (static_cast<std::int32_t>(cell.occupied) <= 0)
                continue;
            if (!wanted)
            {
                if (Signed(cell.id) >= 0)
                    return Core::Unexpected(std::format(
                        "0x557c62: sin arco ni ballesta, 0x5579e0 busca el tipo [ebp-0xc], la cuenta de la búsqueda "
                        "del registro propio en la tabla de protección (Q-C772), y la casilla {} ({:#x}) puede serlo",
                        index, cell.id));
                continue;
            }
            if (cell.id == *wanted)
                return index;
        }
    }
    return NoArrowCell;
}

// 0x561b45..0x561b9e and 0x561bcf..0x561c28: the arrows of cell `index` to the cursor, out of the grid (0x5bd750),
// the target in 0x77f3cc8, the 24 (0x449d80, which does nothing with the lock set) and text 250 with type 1. The name
// (0x77f3bdc or 0x77f3be0) goes empty (P-C72 a). 0x78ab9b8, the cursor's grid, stays as it was.
Core::Expected<void, std::string> EquipTheArrows(const InventoryMoveContext& context, std::int32_t index,
                                                 std::uint8_t target, std::string_view where)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    auto cell = CellAt(context.world.Inventory().cells, index, where);
    if (!cell.HasValue())
        return Core::Unexpected(cell.Error());
    runtime.cursorItem = *cell.Value();
    runtime.cursorItemCount = static_cast<std::int32_t>(cell.Value()->occupied);
    runtime.slot78a6758 = index + FirstGridSlot;
    if (auto removed = RemoveInventoryItem(context, index + FirstGridSlot); !removed.HasValue())
        return removed;
    runtime.items.moveTarget = target;
    if (runtime.ui.field78abb39 == 0)
    {
        if (auto sent = SendTheCursorItem(context, target); !sent.HasValue())
            return sent;
    }
    return Message(context.services, EquippedArrowsText, Ui::SystemMessage, where);
}

// 0x561840: with −1 from 0x5579e0, text 251 with type 2 (0x561c31). Otherwise it opens the record, checks whether it
// is an elf with an empty cursor and closes it (3848 rand() if left with no accesses, inlined), and only then reads
// the hands: with the bow on the left and the right empty, the arrows go to the right (0); with a crossbow from 0x808
// to 0x80e on the right, or from 0x810 to 0x9ff with the left empty, to the left (1), even if it is taken. If the
// close left the record with no accesses, the hands are what it left in it (Q-C202): it stops.
Core::Expected<void, std::string> UpdateTheArrows(const InventoryMoveContext& context)
{
    const auto found = FindTheArrows(context);
    if (!found.HasValue())
        return Core::Unexpected(found.Error());
    if (found.Value() == NoArrowCell)
        return Message(context.services, ArrowsText, Ui::ErrorMessage, "0x561c31");
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    bool equips = false;
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        equips = Kernel::BaseClassOf(world.OwnCharacter().characterClass) == Kernel::CharacterClass::Elf &&
                 runtime.cursorItemCount == 0;
    }
    if (!equips)
        return {};
    if (runtime.ownRecordDepth == 0)
        return Core::Unexpected(std::string("0x561b13: 0x561840 lee las manos de [0x7681eb4] (+0xb6c y +0xbb4) con el "
                                            "registro propio cerrado, lo que dejó su último cierre (Q-C202)"));
    const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
    const std::int32_t right = Signed(record.equipment[RightHandSlot].id);
    const std::int32_t left = Signed(record.equipment[LeftHandSlot].id);
    if (IsABowOfTheLeft(left) && right == EmptyHand)
        return EquipTheArrows(context, found.Value(), static_cast<std::uint8_t>(RightHandSlot), "0x561b99");
    if (InRange(right, FirstCrossbow, LastCrossbow) ||
        (InRange(right, FirstLateCrossbow, LastLateCrossbow) && left == EmptyHand))
        return EquipTheArrows(context, found.Value(), static_cast<std::uint8_t>(LeftHandSlot), "0x561c23");
    return {};
}

// 0x5be4f0..0x5be5f2: the helper of each pet that goes back to slot 8.
std::optional<std::uint16_t> HelperOfThePet(const ItemState& item)
{
    switch (item.id)
    {
    case GuardianAngel:
        return GuardianAngelHelper;
    case HornOfUnilia:
        return UniliaHelper;
    case HornOfDinorant:
        return DinorantHelper;
    case DarkHorseHorn:
        return DarkHorseHelper;
    case HornOfDoom:
        if (item.flags1b == FenrirFirstKind)
            return FenrirFirstHelper;
        return item.flags1b == FenrirSecondKind ? FenrirSecondHelper : FenrirOtherHelper;
    default:
        return std::nullopt;
    }
}

// 0x5be612..0x5be65c and 0x5bca6c..0x5bcaa7: slot 11, or 10 with +0x360 outside 1 to 3.
bool RingSlotLooksAtTheLayer(std::size_t slot, const Kernel::ActorState& hero)
{
    if (slot == SecondRingSlot)
        return true;
    return slot == FirstRingSlot && (hero.byte360 < FirstRingLayer || hero.byte360 > LastRingLayer);
}

bool IsLevelThreeWizardsRing(const ItemState& item)
{
    return item.id == WizardsRing && (item.scalar1Low & LevelBitsMask) == LevelThreeBits;
}

// The 8-column grids other than the inventory: the shop's and the warehouse's (0x78a7070), the chaos box (0x7d2d380)
// or the trainer's (0x723c80).
std::span<ItemState> OtherGridCells(Kernel::NpcGrids& grids, Kernel::CursorGrid grid)
{
    if (grid == Kernel::CursorGrid::ChaosBox)
        return grids.chaosBox;
    if (grid == Kernel::CursorGrid::TrainerBox)
        return grids.trainerBox;
    return grids.grid;
}

// 0x5be1a1..0x5be258, 0x5be3f6..0x5be4af and 0x5beb16..0x5bebd7: the source's column (origin % 8) and row (origin /
// 8), signed, and the cursor copy in each footprint cell, with +0x3c at 1 only in the one at its column (+0x42) and
// its row (+0x43).
Core::Expected<void, std::string> ReturnToAGrid(std::span<ItemState> cells, std::int32_t origin, ItemState cursor,
                                                ItemFootprint footprint, std::string_view where)
{
    const std::int32_t column = origin % Columns;
    const std::int32_t row = origin / Columns;
    for (std::int32_t y = row; y < row + footprint.height; ++y)
    {
        for (std::int32_t x = column; x < column + footprint.width; ++x)
        {
            auto cell = CellAt(cells, y * Columns + x, where);
            if (!cell.HasValue())
                return Core::Unexpected(cell.Error());
            *cell.Value() = cursor;
            cell.Value()->occupied = y == cursor.gridRow && x == cursor.gridColumn ? 1u : 0u;
        }
    }
    return {};
}

// 0x5be4e2..0x5bebd7: the cursor item goes back to [0x78a6758].
Core::Expected<void, std::string> ReturnToTheSlot(const InventoryMoveContext& context, ItemFootprint footprint)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const ItemState cursor = runtime.cursorItem;
    const std::int32_t slot = runtime.slot78a6758;
    if (slot >= FirstGridSlot)
        return ReturnToAGrid(world.Inventory().cells, slot - FirstGridSlot, cursor, footprint, "0x5be150 (0x5beb7f)");
    if (slot < 0)
        return Core::Unexpected(std::format("0x5be150: el lugar {} de 0x78a6758 no es del equipo", slot));
    const auto place = static_cast<std::size_t>(slot);
    Kernel::ActorState& hero = HeroOf(world);
    bool lookAtTheRing = true;
    if (place == PetSlot)
    {
        const std::optional<std::uint16_t> helper = HelperOfThePet(cursor);
        lookAtTheRing = helper.has_value();
        if (helper)
        {
            if (context.services.helpers == nullptr)
                return Core::Unexpected(std::string("0x5be150: 0x443fa0 sin las mascotas que lo prestan"));
            if (auto created = context.services.helpers->CreateTheHelper(*helper, hero.position, runtime.hero);
                !created.HasValue())
                return Core::Unexpected(std::format("0x5be150, 0x443fa0: {}", created.Error()));
        }
    }
    else if (place == LeftHandSlot)
    {
        lookAtTheRing = cursor.id == DarkRaven;
        if (lookAtTheRing)
        {
            if (!context.services.replaceTheRaven)
                return Core::Unexpected(std::string("0x5be60a: 0x420cf0 sin el cuervo"));
            if (auto raven = context.services.replaceTheRaven(); !raven.HasValue())
                return Core::Unexpected(std::format("0x5be60a, 0x420cf0: {}", raven.Error()));
        }
    }
    if (lookAtTheRing && RingSlotLooksAtTheLayer(place, hero) && IsLevelThreeWizardsRing(cursor))
    {
        Kernel::ReleaseTheLayer(hero);
        hero.byte360 = WizardsRingLayer;
    }
    const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    world.OwnCharacter().equipment.at(place) = cursor;
    return {};
}

} // namespace

Core::Expected<void, std::string> UseInventoryItem(const InventoryMoveContext& context, Ui::PanelRegistry& panels,
                                                   std::int32_t cell)
{
    return UseInventoryItemOn(context, panels, InventoryUse{.slot = cell + FirstGridSlot, .where = "0x5af520"});
}

Core::Expected<void, std::string> UseInventoryItemOn(const InventoryMoveContext& context, Ui::PanelRegistry& panels,
                                                     const InventoryUse& use)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    // 0x5af520 (or inlined): !IsOpen(0x40) && !IsOpen(0x80) && !IsOpen(0x20), in that order.
    if (panels.IsOpen(Ui::WarehousePanel) || panels.IsOpen(Ui::ClosedPanel) || panels.IsOpen(Ui::TradePanel))
        return Message(context.services, UseRefusedText, Ui::ErrorMessage, use.where);
    if (runtime.ui.field5767954 > 0)
        return {};
    runtime.ui.field5767954 = UseWait;
    context.random.Discard(2);
    if (!context.services.sendUseItem)
        return Core::Unexpected(std::format("{}: el C1 06 26 (como 0x5a30dc y 0x5c5e4a) sin la sesión", use.where));
    const Protocol::Items::UseItem packet{.slot = static_cast<std::uint8_t>(use.slot & 0xff),
                                          .target = static_cast<std::uint8_t>(use.target & 0xff),
                                          .kind = runtime.ui.field78abb26};
    if (auto sent = context.services.sendUseItem(packet); !sent.HasValue())
        return sent;
    // 0x5a3296..0x5a32c9 (and 0x5c6030, 0x5d8c9a): the type of the cell slot − 12 after the send. With a slot outside
    // the grid, the original only reads the memory next to it (0x78a9bb0 + 0x48 · (slot − 12)) and the packet is
    // already out: MuRet does not make it up and records no sound.
    const std::span<const ItemState> cells(context.world.Inventory().cells);
    const std::int32_t cell = use.slot - FirstGridSlot;
    if (cell < 0 || cell >= static_cast<std::int32_t>(cells.size()))
        return {};
    const std::int32_t type = Signed(cells[static_cast<std::size_t>(cell)].id);
    if (type == FirstPotion)
        runtime.RequestSound(FirstPotionSound);
    else if (type > FirstPotion && type <= LastSoundedPotion)
        runtime.RequestSound(PotionSound);
    return {};
}

namespace
{
// The tail of 0x5bc740 with the last argument at 0 (0x5bd405.. with the other grids): with the own record open, the
// helpers without a pet, the raven without slot 1 and the cape without the level 3 ring.
void ReviewTheHeroAfterThePlacement(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::ActorState& hero = HeroOf(world);
    const Models::LogicalAccess own(runtime.ownRecordDepth, resources.cloth.random, Models::OwnRecordCloseRandoms);
    const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
    if (record.equipment[PetSlot].id == Kernel::EmptyOwnItemId)
        Kernel::TurnOffHelpersOf(world.Helpers(), runtime.hero);
    if (record.equipment[LeftHandSlot].id == Kernel::EmptyOwnItemId)
        hero.darkSpirit.reset();
    if (!IsLevelThreeWizardsRing(record.equipment[SecondRingSlot]) &&
        !IsLevelThreeWizardsRing(record.equipment[FirstRingSlot]) && hero.byte360 < LayerLimit)
    {
        Kernel::ReleaseTheLayer(hero);
        if (hero.byte360 > LastRingLayer)
            hero.byte360 = 0;
    }
}
} // namespace

Core::Expected<void, std::string> PlaceMovedItem(std::uint8_t slot, const Protocol::Items::ItemData& item,
                                                 const Kernel::WorldEntryResources& resources)
{
    const InventoryItemBytes bytes(item);
    if (Protocol::Items::InventoryItemType(bytes) == Protocol::Items::NoInventoryItem)
        return {};
    if (auto placed = PlaceInventoryItem(slot, bytes, resources); !placed.HasValue())
        return Core::Unexpected(placed.Error());
    ReviewTheHeroAfterThePlacement(resources);
    return {};
}

Core::Expected<void, std::string> PlaceMovedItemInOtherGrid(std::span<Kernel::ItemState> cells, std::int32_t columns,
                                                            std::uint8_t slot, const Protocol::Items::ItemData& item,
                                                            const Kernel::WorldEntryResources& resources,
                                                            std::string_view where)
{
    const InventoryItemBytes bytes(item);
    if (Protocol::Items::InventoryItemType(bytes) == Protocol::Items::NoInventoryItem)
        return {};
    if (auto placed = PlaceItemInOtherGrid(cells, columns, slot, bytes, resources, where); !placed.HasValue())
        return placed;
    ReviewTheHeroAfterThePlacement(resources);
    return {};
}

namespace
{
// The cursor copy, the grid (0x78ab9b8) and the source slot in one pass (0x5c52b1.. and 0x5c2d2b..).
void TakeIntoTheCursor(Kernel::WorldRuntime& runtime, const ItemState& item, std::int32_t slot,
                       Kernel::CursorGrid grid = Kernel::CursorGrid::Inventory)
{
    runtime.cursorItem = item;
    runtime.cursorItemCount = static_cast<std::int32_t>(item.occupied);
    runtime.cursorGrid = grid;
    runtime.slot78a6758 = slot;
}

// With an item in the cursor, nothing is under the mouse (0x5c52f4.. and 0x5c2d67..).
void ForgetTheHoveredItem(Kernel::WorldRuntime& runtime)
{
    runtime.items.hoveredCopy.id = Kernel::EmptyOwnItemId;
    runtime.ui.hoveredItem = {};
    runtime.ui.field78abb28 = 0;
}

// 0x5bee04..0x5bf1db.
Core::Expected<bool, std::string> FitsTheSlot(const InventoryMoveContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    const Kernel::WorldRuntime& runtime = world.Runtime();
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    const Kernel::ActorState& hero = HeroOf(world);
    const ItemState& cursor = runtime.cursorItem;
    const auto record = ItemRecordOf(context.services.items, cursor.id, "0x5bed9e");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const auto equipSlot = std::to_integer<std::uint8_t>(record.Value()[ItemEquipSlotOffset]);
    const std::int32_t right = Signed(own.equipment[RightHandSlot].id);
    const std::int32_t left = Signed(own.equipment[LeftHandSlot].id);
    const std::int32_t type = Signed(cursor.id);
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(hero.characterClass);
    const auto isBowOrCrossbow = [](std::int32_t hand)
    { return hand >= FirstBow && hand < BowsEnd && hand != Arrows && hand != Bolts; };
    bool ok = true;
    bool skipToTheRequirements = false;
    if (equipSlot != slot && slot != LeftHandSlot && slot != SecondRingSlot)
        ok = false;
    else
    {
        ok = heroClass != Kernel::CharacterClass::DarkLord ||
             std::to_integer<std::uint8_t>(record.Value()[ItemDarkLordOffset]) != 0;
        bool failed = (slot == LeftHandSlot && equipSlot != NoEquipSlot && equipSlot != LeftHandSlot) ||
                      (slot == SecondRingSlot && equipSlot != FirstRingSlot && equipSlot != SecondRingSlot);
        if (!failed &&
            (heroClass == Kernel::CharacterClass::DarkLord || heroClass == Kernel::CharacterClass::DarkWizard) &&
            slot != RightHandSlot && equipSlot == NoEquipSlot)
            failed = true;
        if (failed)
            ok = false;
        else if (cursor.id == Arrows && slot == LeftHandSlot)
        {
            ok = false;
            skipToTheRequirements = true;
        }
        else if (heroClass == Kernel::CharacterClass::Elf && slot != RightHandSlot && equipSlot == NoEquipSlot &&
                 (type < FirstBow || type > BowsEnd))
            ok = false;
        else if (cursor.id != Arrows && cursor.id != Bolts && heroClass != Kernel::CharacterClass::MagicGladiator &&
                 (slot == RightHandSlot || slot == LeftHandSlot))
        {
            if (isBowOrCrossbow(right))
                ok = false;
            else if (isBowOrCrossbow(left))
                ok = false;
        }
    }
    if (!skipToTheRequirements && InRange(type, FirstPetForbidden, LastPetForbidden))
        ok = false;
    // 0x5bef8a..0x5bf00f: the requirements against the own record, in words that wrap around.
    const auto sum = [](std::uint16_t a, std::uint16_t b) { return static_cast<std::uint16_t>(a + b); };
    if (cursor.word1e > sum(own.word2a, own.strength) || cursor.word20 > sum(own.word2c, own.agility) ||
        cursor.word22 > sum(own.word30, own.energy) || cursor.word24 > sum(own.word2e, own.vitality) ||
        cursor.word26 > sum(own.word36, own.leadership) || cursor.word28 > own.level)
        ok = false;
    // 0x5bf013..0x5bf04a: 0x4221a0 copies the 20 bytes at 0x725a44 − type · 20 with any type, and only 0x1a5 looks at
    // them: 0x725a44 − 0x1a5 · 20 is 0x723960, 0x421db0's pet 0 (the raven), and +8 its level. The dword · 15 + 0xb9,
    // in 16 bits (the upper word does not reach), against the leadership (+0x20) without additions.
    if (cursor.id == OldDarkRaven)
    {
        const auto required = static_cast<std::uint16_t>(
            (runtime.pets[Kernel::RavenPetStats].level * RavenLeadershipPerLevel + RavenLeadershipBase) & 0xffffu);
        if (required > own.leadership)
            ok = false;
    }
    if (equipSlot >= FirstLevelCheckedSlot && equipSlot <= LastLevelCheckedSlot && cursor.word28 > own.level)
        ok = false;
    // 0x5bf084..0x5bf185: the map, Crywolf and the mount.
    const std::int32_t map = runtime.map;
    const bool horn = InRange(type, HornOfUnilia, DarkHorseHorn) || cursor.id == HornOfDoom;
    if (equipSlot == PetSlot && (map == AtlansMap || IsChaosCastle(map)) &&
        InRange(type, HornOfUnilia, DarkHorseHorn - 1))
        return false;
    bool lookAtTheMount = false;
    if (equipSlot == PetSlot && map == IcarusMap)
    {
        if (cursor.id == HornOfUnilia)
            return false;
        lookAtTheMount = true;
    }
    else if (IsChaosCastle(map))
        lookAtTheMount = false;
    else
        lookAtTheMount = true;
    // 0x5bf0f6..0x5bf112: 0x435a00 and the hero's 0x200000 in +0x7c.
    const bool crywolfLock = Protocol::Events::CrywolfIsReadyOrStarted(runtime.crywolf.stage) &&
                             (hero.flags7c & CrywolfLockFlag) == CrywolfLockFlag;
    if (lookAtTheMount && !crywolfLock)
    {
        if (equipSlot == PetSlot && horn && hero.animation.action >= FirstRidingAction &&
            hero.animation.action <= LastRidingAction)
            return false;
    }
    else if ((equipSlot == PetSlot && horn) || (equipSlot == LeftHandSlot && cursor.id == DarkRaven))
        return false;
    // 0x5bf18c..0x5bf1db.
    if (!ok)
        return false;
    if (equipSlot == slot || (equipSlot == FirstRingSlot && slot == SecondRingSlot))
        return true;
    if (equipSlot != NoEquipSlot || slot != LeftHandSlot)
        return false;
    return std::to_integer<std::int32_t>(record.Value()[ItemWidthOffset]) < WideItem;
}

// 0x5df58b..0x5df6c8: the windows keep the item when the mouse is to their right.
bool WindowKeepsTheItem(const Kernel::WorldState& world, Ui::PanelRegistry& panels, const GroundDrop& drop)
{
    const Kernel::WorldRuntime& runtime = world.Runtime();
    bool over = drop.inventoryOpen && drop.mouseX >= runtime.hud.inventoryX;
    if (panels.IsOpen(Ui::NpcShopPanel) && drop.mouseX >= runtime.ui.npcWindowX)
        over = true;
    if (panels.IsOpen(Ui::WarehousePanel) && drop.mouseX >= runtime.ui.npcWindowX)
        over = true;
    if (panels.IsOpen(Ui::ChaosBoxPanel))
    {
        if (drop.mouseX >= runtime.ui.npcWindowX)
            over = true;
    }
    else if (panels.IsOpen(Ui::CastleSiegeListPanel) &&
             runtime.panels.delegated.castleSiegeListMode == CastleSiegeListMode)
    {
        // 0x6689d0: the signed WORD mark and the published hero's guild master state.
        const Kernel::ActorState& hero = world.Hero();
        constexpr std::uint8_t GuildMaster = 0x80;
        if (std::bit_cast<std::int16_t>(hero.word1f2) >= 0 && hero.guildStatus == GuildMaster &&
            drop.mouseX >= runtime.ui.npcWindowX)
            over = true;
    }
    if (panels.IsOpen(Ui::TradePanel) && drop.mouseX >= runtime.hud.tradeX)
        over = true;
    if (panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel))
        over = true;
    if (panels.IsOpen(Ui::TrainerPanel) && drop.mouseX >= runtime.ui.npcWindowX)
        over = true;
    return over;
}

// 0x5df6c8..0x5dfa52: the wizard's ring, with the own record open (3848 rand() when closing it with no accesses).
// Level 2 needs 80 and level 1 needs 40 ([0x7681eb0] + 0xe), with notice 923 (sprintf with the level) of type 1;
// level 3 is not dropped, with no notice. Returns whether it goes on.
Core::Expected<bool, std::string> CheckTheWizardsRing(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const ItemState& cursor = runtime.cursorItem;
    std::optional<std::int32_t> required;
    bool throws = true;
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        if (cursor.id == WizardsRing)
        {
            const std::uint32_t level = LevelOf(cursor);
            const std::uint16_t heroLevel = world.OwnCharacter().level;
            if (heroLevel < HighRingLevel && level == 2)
                required = HighRingLevel;
            else if (heroLevel < LowRingLevel && level == 1)
                required = LowRingLevel;
            else if (level == 3)
                throws = false;
        }
        if (required)
        {
            throws = false;
            const std::optional<std::string_view> format = Ui::TextAt(context.services.texts, RingLevelText);
            if (!format)
                return Core::Unexpected(std::format("0x5df7c9: falta el texto {} de Text.bmd", RingLevelText));
            if (!context.services.chatLine)
                return Core::Unexpected(std::string("0x5df7dc: 0x555190 con el aviso del anillo sin el chat"));
            if (auto said = context.services.chatLine(Crt::Sprintf(*format, *required), Ui::SystemMessage);
                !said.HasValue())
                return Core::Unexpected(std::format("0x5df7dc, 0x555190: {}", said.Error()));
        }
    }
    return throws;
}

// 0x4379f0: the signed DWORD lower bounds from 0x6b8b10. The item level has four bits; the ends also read the
// adjacent .data constants, as the original does.
constexpr std::array<std::int32_t, 23> TicketLowerLevels{
    1101529088, 40,         131,        181,         231,        281,        331,       350,
    20,         111,        161,        211,         261,        311,        350,       1136197632,
    1017370378, 1062557013, 1116733440, -1038090240, 1067030938, 1097649357, 1059481190};

Core::Expected<bool, std::string> CheckTheEntryTicket(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    if (runtime.cursorItem.id != EventTicket)
        return true;
    const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    constexpr std::size_t SpecialClassOffset = 7;
    constexpr std::int32_t FirstEventMap = 24;
    constexpr std::int32_t LastEventMap = 29;
    constexpr std::int32_t FinalEventMap = 36;
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(world.Hero().characterClass);
    const std::size_t offset =
        heroClass == Kernel::CharacterClass::MagicGladiator || heroClass == Kernel::CharacterClass::DarkLord
            ? SpecialClassOffset
            : 0;
    const std::int32_t level = world.OwnCharacter().level;
    if (level < TicketLowerLevels[offset + LevelOf(runtime.cursorItem)] ||
        InRange(runtime.map, FirstEventMap, LastEventMap) || runtime.map == FinalEventMap)
        return false;
    // 0x437a20(1), with the nested access: the close consumes no rand() while the caller's goes on.
    const Models::LogicalAccess nested(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    if (world.Hero().safeZone != 0)
    {
        if (auto shown = Message(context.services, 1238, Ui::ErrorMessage, "0x437b9b"); !shown.HasValue())
            return Core::Unexpected(shown.Error());
        return false;
    }
    const std::int32_t minimum = TicketLowerLevels[offset + 1];
    if (level >= minimum)
        return true;
    const auto format = Ui::TextAt(context.services.texts, 1123);
    if (!format || !context.services.chatLine)
        return Core::Unexpected(std::string("0x437c33: falta el aviso del nivel para entrar al evento"));
    if (auto shown = context.services.chatLine(Crt::Sprintf(*format, minimum), Ui::ErrorMessage); !shown.HasValue())
        return Core::Unexpected(shown.Error());
    return false;
}

Core::Expected<void, std::string> ThrowToTheGround(const InventoryMoveContext& context, const GroundDrop& drop)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    if (drop.panels == nullptr)
        return Core::Unexpected(std::string("0x5df59a: 0x659290 sin el registro de las ventanas"));
    Ui::PanelRegistry& panels = *drop.panels;
    const bool over = WindowKeepsTheItem(context.world, panels, drop);
    const auto ring = CheckTheWizardsRing(context);
    if (!ring.HasValue())
        return Core::Unexpected(ring.Error());
    const auto ticket = CheckTheEntryTicket(context);
    if (!ticket.HasValue())
        return Core::Unexpected(ticket.Error());
    // 0x5dfd9d..0x5dfdb7: if it is not dropped or with the trade open (its rand()), 0x5be150.
    if (over || !ring.Value() || !ticket.Value() || panels.IsOpen(Ui::TradePanel))
        return ReturnTheCursorItem(context);
    if (!context.services.pickTheGround)
        return Core::Unexpected(std::string("0x5dfdbf: 0x5fc260(1) sin el rayo del mouse"));
    const auto cell = context.services.pickTheGround();
    if (!cell.HasValue())
        return Core::Unexpected(std::format("0x5dfdf2: {}", cell.Error()));
    // 0x5dfdfc: with no terrain under the mouse, nothing: the item stays in the cursor.
    if (!cell.Value())
        return {};
    // 0x5dfe27..0x5e0685: the C1 06 23 with the cell and the low byte of [0x78a6758].
    context.random.Discard(2);
    if (!context.services.sendDrop)
        return Core::Unexpected(std::string("0x5e04cc: el C1 06 23 sin la sesión"));
    const Protocol::Items::Drop thrown{
        .x = cell.Value()->x, .y = cell.Value()->y, .slot = static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff)};
    if (auto sent = context.services.sendDrop(thrown); !sent.HasValue())
        return sent;
    // 0x5e0685..0x5e069d.
    runtime.items.floor.pendingDrop = runtime.slot78a6758;
    runtime.mouse.updateTime = 0;
    runtime.mouse.updateTimeMax = DropMouseUpdateTimeMax;
    return {};
}
} // namespace

InventoryServices InventoryServicesOf(const Kernel::WorldEntryResources& resources)
{
    return InventoryServices{
        .items = resources.items,
        .dressTheHero = [&resources]
        { return Actors::DressTransitionHero(Actors::PublishedHero(resources), resources); },
        .replaceTheRaven = [&resources]() -> Core::Expected<void, std::string>
        {
            if (resources.helperHooks == nullptr)
                return Core::Unexpected(std::string("sin las mascotas que lo prestan"));
            return resources.helperHooks->ReplaceTheRaven(Actors::PublishedHero(resources), resources);
        },
        .systemMessage = [&resources](std::size_t index, std::int32_t type) -> Core::Expected<void, std::string>
        {
            const std::optional<std::string_view> text = Ui::TextAt(resources.texts, index);
            if (!text)
                return Core::Unexpected(std::format("sin el texto {} de Text.bmd", index));
            if (resources.textMeasure == nullptr)
                return Core::Unexpected(std::string("sin el medidor de los textos"));
            const Core::PixelSize screen = resources.screen ? resources.screen() : Core::PixelSize{640, 480};
            return Chat::AddGameMessage(resources.world.Runtime(), *resources.textMeasure, screen, {}, *text, type);
        },
        .sendItemMove = {},
        .texts = resources.texts,
        .chatLine = [&resources](std::string_view text, std::int32_t type) -> Core::Expected<void, std::string>
        {
            if (resources.textMeasure == nullptr)
                return Core::Unexpected(std::string("sin el medidor de los textos"));
            const Core::PixelSize screen = resources.screen ? resources.screen() : Core::PixelSize{640, 480};
            return Chat::AddGameMessage(resources.world.Runtime(), *resources.textMeasure, screen, {}, text, type);
        },
        .helpers = resources.helperHooks};
}

Core::Expected<ItemFootprint, std::string> ItemFootprintOf(const Tables::ItemTable* items, std::uint16_t type,
                                                           std::string_view where)
{
    const auto record = ItemRecordOf(items, type, where);
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    return ItemFootprint{.width = std::to_integer<std::int32_t>(record.Value()[ItemWidthOffset]),
                         .height = std::to_integer<std::int32_t>(record.Value()[ItemHeightOffset])};
}

GridCell CellUnderTheMouse(std::int32_t mouseX, std::int32_t mouseY, std::int32_t left, std::int32_t top,
                           ItemFootprint footprint)
{
    const auto axis = [](std::int32_t mouse, std::int32_t corner, std::int32_t size) {
        return Math::FtolLow(static_cast<double>(mouse - corner) * CellScale - static_cast<double>(size) * Half + Half);
    };
    return GridCell{.column = axis(mouseX, left, footprint.width), .row = axis(mouseY, top, footprint.height)};
}

namespace
{
// 0x5c9b40..0x5c9c4e: every footprint cell inside the grid is empty (type 0xffff).
bool TheFootprintIsEmpty(std::span<const ItemState> cells, std::int32_t columns, std::int32_t rows, GridCell cell,
                         ItemFootprint footprint)
{
    std::int32_t empty = 0;
    for (std::int32_t row = cell.row; row < cell.row + footprint.height; ++row)
    {
        for (std::int32_t column = cell.column; column < cell.column + footprint.width; ++column)
        {
            if (row < 0 || column < 0 || row >= rows || column >= columns)
                continue;
            if (cells[static_cast<std::size_t>(row * columns + column)].id == Kernel::EmptyOwnItemId)
                ++empty;
        }
    }
    return empty == footprint.width * footprint.height;
}
} // namespace

std::optional<GridCell> FindFreeGridCell(std::span<const ItemState> cells, std::int32_t columns, std::int32_t rows,
                                         ItemFootprint footprint)
{
    for (std::int32_t column = columns - footprint.width; column >= 0; --column)
    {
        for (std::int32_t row = rows - footprint.height; row >= 0; --row)
        {
            const GridCell cell{.column = column, .row = row};
            if (TheFootprintIsEmpty(cells, columns, rows, cell, footprint))
                return cell;
        }
    }
    return std::nullopt;
}

bool ItemFitsInTheGrid(const ItemState& cursor, std::span<const ItemState> cells, std::int32_t columns,
                       std::int32_t rows, GridCell cell, ItemFootprint footprint)
{
    if (TheFootprintIsEmpty(cells, columns, rows, cell, footprint))
        return true;
    const std::int32_t index = cell.row * columns + cell.column;
    if (index < 0 || index >= static_cast<std::int32_t>(cells.size()))
        return false;
    const ItemState& under = cells[static_cast<std::size_t>(index)];
    if (under.id != cursor.id)
        return false;
    const std::int32_t type = Signed(cursor.id);
    if (InRange(type, FirstPotion, LastPotion))
        return true;
    if ((cursor.id == Bolts || cursor.id == Arrows) && under.scalar1Low == cursor.scalar1Low)
        return true;
    return cursor.id == StackedAlone || InRange(type, FirstStackedBox, LastStackedBox);
}

Core::Expected<void, std::string> RemoveInventoryItem(const InventoryMoveContext& context, std::int32_t slot)
{
    if (slot == NoSlot)
        return {};
    Kernel::WorldState& world = context.world;
    if (slot >= FirstSecondSlot)
        return RemoveFromTheGrid(context, world.Inventory().secondCells, slot - FirstSecondSlot,
                                 "0x5bd750, la grilla de 0x78ab0b8");
    if (slot >= FirstGridSlot)
        return RemoveFromTheGrid(context, world.Inventory().cells, slot - FirstGridSlot,
                                 "0x5bd750, la grilla de 0x78a9bb0");
    if (slot < 0)
        return Core::Unexpected(std::format("0x5bd750: el lugar {} no es del equipo", slot));
    const auto place = static_cast<std::size_t>(slot);
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::ActorState& hero = HeroOf(world);
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        ItemState& item = world.OwnCharacter().equipment.at(place);
        if (item.id == Kernel::EmptyOwnItemId)
            return {};
        // 0x5bdbc5..0x5bdbd8: the raven of +0x430.
        if (place == LeftHandSlot && item.id == DarkRaven)
            hero.darkSpirit.reset();
        item.id = Kernel::EmptyOwnItemId;
        item.occupied = 0xffffffffu;
        item.flags1b = 0;
        item.flags1c = 0;
    }
    if (place == RightHandSlot || place == LeftHandSlot)
    {
        if (auto arrows = UpdateTheArrows(context); !arrows.HasValue())
            return arrows;
        hero.hands.at(place).model = Kernel::EmptyOwnItemId;
        hero.hands.at(place).flags1b = 0;
    }
    else if (place == PetSlot)
    {
        Kernel::TurnOffHelpersOf(world.Helpers(), runtime.hero);
        hero.pet.model = Kernel::EmptyOwnItemId;
        hero.pet.flags1b = 0;
    }
    return {};
}

Core::Expected<void, std::string> ReturnTheCursorItem(const InventoryMoveContext& context)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    if (runtime.cursorItemCount <= 0)
        return {};
    // 0x5be166..0x5be18e: the type's width and height. From 0x5be191, by 0x78ab9b8's grid: the own trade grid and the
    // shop's (from the slot − 0x4c) have their branch; with the NPC shop's and the warehouse's or the chaos box
    // (0x5be25d.. and 0x5be324..) the copy returns to its footprint from [0x78a6758] (signed column and row, by 8).
    // With the others (the inventory, the other's in the trade, or none) it goes on at 0x5be4b4, where 0x449c80 does
    // the same with the trainer box and gives 0 with the others.
    const auto footprint = ItemFootprintOf(context.services.items, runtime.cursorItem.id, "0x5be150 (0x5be183)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    Kernel::WorldState& world = context.world;
    const auto returned = [&]() -> Core::Expected<void, std::string>
    {
        switch (runtime.cursorGrid)
        {
        case Kernel::CursorGrid::OwnTrade:
            return ReturnToAGrid(runtime.trade.ownGrid, runtime.slot78a6758, runtime.cursorItem, footprint.Value(),
                                 "0x5be150 (0x5be205)");
        case Kernel::CursorGrid::PersonalShop:
            return ReturnToAGrid(world.Inventory().secondCells, runtime.slot78a6758 - FirstSecondSlot,
                                 runtime.cursorItem, footprint.Value(), "0x5be150 (0x5be459)");
        case Kernel::CursorGrid::NpcGrid:
        case Kernel::CursorGrid::ChaosBox:
        case Kernel::CursorGrid::TrainerBox:
            return ReturnToAGrid(OtherGridCells(runtime.npcGrids, runtime.cursorGrid), runtime.slot78a6758,
                                 runtime.cursorItem, footprint.Value(), "0x5be150 (0x5be2d9)");
        default:
            return ReturnToTheSlot(context, footprint.Value());
        }
    }();
    if (!returned.HasValue())
        return returned;
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
    if (auto dressed = Dress(context.services, "0x5be150 (0x5bebea)"); !dressed.HasValue())
        return dressed;
    runtime.RequestSound(ItemMoveSound);
    return {};
}

Core::Expected<void, std::string> SendTheCursorItem(const InventoryMoveContext& context, std::uint8_t targetSlot,
                                                    std::uint8_t sourceFlag, std::uint8_t targetFlag)
{
    const Kernel::WorldRuntime& runtime = context.world.Runtime();
    return SendTheCursorItemBetween(context, sourceFlag, static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff),
                                    targetFlag, targetSlot);
}

Core::Expected<void, std::string> SendTheCursorItemBetween(const InventoryMoveContext& context, std::uint8_t sourceGrid,
                                                           std::uint8_t sourceSlot, std::uint8_t targetGrid,
                                                           std::uint8_t targetSlot)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    if (runtime.ui.field78abb39 != 0)
        return {};
    runtime.ui.field78abb39 = 1;
    // The C3's padding and serial (0x40b0a0).
    context.random.Discard(2);
    const ItemState& cursor = runtime.cursorItem;
    const auto byte = [](std::uint32_t value) { return static_cast<std::byte>(value & 0xffu); };
    const Protocol::Items::ItemMove move{
        .sourceFlag = sourceGrid,
        .sourceSlot = sourceSlot,
        .item = {byte(cursor.id), byte(cursor.scalar1Low), byte(cursor.durability), byte(cursor.flags1b),
                 byte(cursor.flags1c), byte((static_cast<std::uint32_t>(Signed(cursor.id)) >> 5) & 0xf0u), byte(0)},
        .targetFlag = targetGrid,
        .targetSlot = targetSlot};
    if (!context.services.sendItemMove)
        return Core::Unexpected(std::string("0x449d80: el C1 0E 24 sin la sesión"));
    return context.services.sendItemMove(move);
}

void ShuffleTheKeypad(Crt::CrtRandom& random, std::array<std::uint16_t, Kernel::WarehouseKeyCount>& keys)
{
    for (std::size_t key = 0; key < keys.size(); ++key)
        keys[key] = static_cast<std::uint16_t>(key);
    for (int swap = 0; swap < KeypadSwaps; ++swap)
    {
        const auto first = static_cast<std::size_t>(random.Next() % KeypadKeys);
        const auto second = static_cast<std::size_t>(random.Next() % KeypadKeys);
        if (first != second)
            std::swap(keys[first], keys[second]);
    }
}

Core::Expected<void, std::string> PickUpFromTheGrid(const InventoryMoveContext& context, std::size_t cell)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    runtime.mouse.pendingClick = false;
    const ItemState& hovered = world.Inventory().cells.at(cell);
    const std::int32_t topLeft = hovered.gridRow * Columns + hovered.gridColumn;
    auto source = CellAt(world.Inventory().cells, topLeft, "0x5c52b1");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(runtime, *source.Value(), topLeft + FirstGridSlot);
    if (auto removed = RemoveInventoryItem(context, topLeft + FirstGridSlot); !removed.HasValue())
        return removed;
    ForgetTheHoveredItem(runtime);
    return {};
}

Core::Expected<void, std::string> PickUpFromOtherGrid(const InventoryMoveContext& context, Kernel::CursorGrid grid,
                                                      std::size_t cell)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    const std::span<ItemState> cells = OtherGridCells(runtime.npcGrids, grid);
    runtime.mouse.pendingClick = false;
    const ItemState& hovered = cells[cell];
    const std::int32_t topLeft = hovered.gridRow * Columns + hovered.gridColumn;
    auto source = CellAt(cells, topLeft, "0x5c52b1");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(runtime, *source.Value(), topLeft, grid);
    // 0x5c5348: 0x5bd750(slot, grid, 8) with a slot from 0 to 11 does not touch the equipment: it goes down the other
    // grids' branch.
    if (auto removed = RemoveFromTheGrid(context, cells, topLeft, "0x5bd750 (0x5bddf5)"); !removed.HasValue())
        return removed;
    ForgetTheHoveredItem(runtime);
    return {};
}

Core::Expected<void, std::string> PickUpFromTheTradeGrid(const InventoryMoveContext& context, std::size_t cell)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    runtime.mouse.pendingClick = false;
    const std::span<ItemState> cells(runtime.trade.ownGrid);
    if (cell >= cells.size())
        return Core::Unexpected(std::format("0x5c52b1: la casilla {} está fuera de la grilla del comercio", cell));
    const ItemState& hovered = cells[cell];
    // 0x5c5342..0x5c5348: 0x5bd750 with 0x5c4110's 8 columns, the same as RemoveFromTheGrid.
    static_assert(Kernel::TradeGridColumns == Columns);
    const std::int32_t topLeft = hovered.gridRow * Kernel::TradeGridColumns + hovered.gridColumn;
    auto source = CellAt(cells, topLeft, "0x5c52b1 (0x5c52cd)");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(runtime, *source.Value(), topLeft, Kernel::CursorGrid::OwnTrade);
    if (auto removed = RemoveFromTheGrid(context, cells, topLeft, "0x5bd750, la grilla de 0x78a92a8");
        !removed.HasValue())
        return removed;
    ForgetTheHoveredItem(runtime);
    return {};
}

Core::Expected<void, std::string> PickUpForTheShop(const InventoryMoveContext& context, std::int32_t slot,
                                                   Kernel::CursorGrid grid)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    runtime.mouse.pendingClick = false;
    // 0x5c5200..0x5c5213: the copy of the cell of 0x5c4110's grid (the shop's or the inventory's).
    auto source = slot >= FirstSecondSlot
                      ? CellAt(world.Inventory().secondCells, slot - FirstSecondSlot, "0x5c5110 (0x5c520b)")
                      : CellAt(world.Inventory().cells, slot - FirstGridSlot, "0x5c5110 (0x5c51c9)");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(runtime, *source.Value(), slot, grid);
    // 0x5c5219..0x5c521f: 0x5bd750(slot, 0x78a9bb0, columns), which picks the grid by the slot.
    return RemoveInventoryItem(context, slot);
}

Core::Expected<void, std::string> PickUpFromTheEquipment(const InventoryMoveContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    ItemState& item = world.OwnCharacter().equipment.at(slot);
    if (runtime.panels.repairMode != 0)
        return Core::Unexpected(
            std::format("0x5c2dd5: el caller debe reparar el {:#x} del lugar {} antes de levantarlo", item.id, slot));
    runtime.mouse.pendingClick = false;
    const std::int32_t type = Signed(item.id);
    const auto isWingOrCape = [](std::int32_t id) { return InRange(id, FirstWing, LastWing) || id == CapeOfLord; };
    if (runtime.map == IcarusMap)
    {
        // 0x5c2c90..0x5c2d0a: in Icarus, with only one thing that flies, that one is not taken off.
        const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        std::int32_t swimming = isWingOrCape(Signed(own.equipment[WingSlot].id)) ? 1 : 0;
        const std::uint16_t pet = own.equipment[PetSlot].id;
        if (pet == GuardianAngel || pet == Imp || pet == HornOfDinorant || pet == DarkHorseHorn)
            ++swimming;
        if (swimming <= 1 && (isWingOrCape(type) || item.id == HornOfDinorant || item.id == DarkHorseHorn))
            return {};
    }
    else if (IsChaosCastle(runtime.map) && InRange(type, HornOfUnilia, DarkRaven))
        return {};
    // 0x5c2d2b..0x5c2d5c: +0x3c stays as it was.
    TakeIntoTheCursor(runtime, item, static_cast<std::int32_t>(slot));
    item.id = Kernel::EmptyOwnItemId;
    item.scalar1Low = 0;
    item.flags1b = 0;
    item.flags1c = 0;
    if (auto dressed = Dress(context.services, "0x5c2d62"); !dressed.HasValue())
        return dressed;
    runtime.ui.hoveredItem = {};
    runtime.items.hoveredCopy.id = Kernel::EmptyOwnItemId;
    runtime.ui.field78abb28 = 0;
    runtime.ui.field78abb2c = static_cast<std::int32_t>(slot) + FirstGridSlot;
    runtime.RequestSound(ItemMoveSound);
    if (slot == PetSlot)
        Kernel::TurnOffHelpersOf(world.Helpers(), runtime.hero);
    else if (slot == LeftHandSlot && runtime.cursorItem.id == DarkRaven)
        HeroOf(world).darkSpirit.reset();
    return {};
}

Core::Expected<void, std::string> MoveTheLeftWeaponToTheRight(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    {
        // 0x59bd3e..0x59bf17: opens the own record and closes it with its count (3848 rand() with no other accesses).
        const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        ItemState& left = world.OwnCharacter().equipment[LeftHandSlot];
        runtime.cursorItem = left;
        runtime.cursorItemCount = static_cast<std::int32_t>(left.occupied);
        left.id = Kernel::EmptyOwnItemId;
        left.scalar1Low = 0;
    }
    if (auto dressed = Dress(context.services, "0x59bf23"); !dressed.HasValue())
        return dressed;
    // 0x59bf28..0x59bf50.
    runtime.cursorGrid = Kernel::CursorGrid::Inventory;
    runtime.slot78a6758 = static_cast<std::int32_t>(LeftHandSlot);
    runtime.items.moveTarget = 0;
    if (runtime.ui.field78abb39 != 0)
        return {};
    return SendTheCursorItem(context, static_cast<std::uint8_t>(RightHandSlot));
}

Core::Expected<bool, std::string> CheckTheArrows(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    std::int32_t right = EmptyHand;
    std::int32_t left = EmptyHand;
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        right = Signed(world.OwnCharacter().equipment[RightHandSlot].id);
        left = Signed(world.OwnCharacter().equipment[LeftHandSlot].id);
    }
    // 0x561d27..0x561d59: 0x811 is not a crossbow here (it is in 0x561840).
    constexpr std::int32_t SecondBowOfTheLeft = 0x811;
    const bool crossbow = InRange(right, FirstCrossbow, LastCrossbow) || right == FirstLateCrossbow ||
                          InRange(right, SecondBowOfTheLeft + 1, LastLateCrossbow);
    std::size_t ammunitionSlot = 0;
    std::int32_t ammunition = 0;
    std::uint16_t wanted = 0;
    if (crossbow)
    {
        ammunitionSlot = LeftHandSlot;
        ammunition = left;
        wanted = Bolts;
    }
    else if (IsABowOfTheLeft(left))
    {
        ammunitionSlot = RightHandSlot;
        ammunition = right;
        wanted = Arrows;
    }
    else
    {
        return true;
    }
    // 0x561d5f..0x561e81 (the crossbow, which closes with 0x40b4d0) and 0x561eb4..0x561f55 (the bow, with 0x40f370):
    // the other access, closed after 0x561840.
    const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    if (ammunition == static_cast<std::int32_t>(wanted) &&
        world.OwnCharacter().equipment[ammunitionSlot].durability != 0)
        return true;
    if (auto arrows = UpdateTheArrows(context); !arrows.HasValue())
        return Core::Unexpected(arrows.Error());
    return false;
}

void HoverTheEquipment(const InventoryMoveContext& context, std::size_t slot, std::int32_t left, std::int32_t top,
                       float width)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    ItemState& item = world.OwnCharacter().equipment.at(slot);
    // 0x5c35bf..0x5c38ba: +0x26 against the strength (Q-C475), +0x20, +0x22 and +0x1e. The two accesses it opens inside
    // nest in 0x5bec50's and draw no rand().
    const auto strength = static_cast<std::uint16_t>(own.word2a + own.strength);
    const auto agility = static_cast<std::uint16_t>(own.word2c + own.agility);
    const auto energy = static_cast<std::uint16_t>(own.word30 + own.energy);
    const bool missing =
        item.word26 > strength || item.word20 > agility || item.word22 > energy || item.word1e > strength;
    item.warning = missing ? RefusedMark : FitsMark;
    runtime.ui.hoveredItem = Ui::HoveredItem{.place = Ui::HoveredItem::Place::Equipment, .index = slot};
    runtime.ui.field78aba27 = 0;
    runtime.items.hoveredCopy = item;
    runtime.ui.field78abb28 = 0;
    runtime.ui.field78abb2c = static_cast<std::int32_t>(slot);
    // 0x5c3acc..0x5c3ae3: _ftol of the width, / 2 signed.
    runtime.ui.skillTooltipX = left + Math::FtolLow(static_cast<double>(width)) / 2;
    runtime.ui.skillTooltipY = top;
}

namespace
{
// 0x5c007c..0x5c1d8a: the item from another grid to the equipment, with the target of 0x77f3cc8. From the warehouse
// (0x78a7070), with its lock (0x6c932f) and without 0x78abb1c, the move waits for the password (2, [0x78a6758], 0 and
// the target), the keypad is shuffled, 0x78abb20 goes to 1 and what was typed to 0 (0x5c0088..0x5c015c); otherwise,
// the 24 from the warehouse to the equipment (0x5c0161..0x5c0f61). From the chaos box (0x7d2d380), the 24 from 3
// (0x5c0f66..0x5c1d72). From the trainer box, 0x449d50 (0x5c1d80): 0x449d80(5, slot, 0, target). The trade and the
// personal shop go on at 0x5c1d90: the 24 from 1, with 0x78abac8 at 0x96 without 0x78abac1, before testing the send
// lock.
Core::Expected<void, std::string> DropFromOtherGridOnTheEquipment(const InventoryMoveContext& context)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    const auto source = static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff);
    const auto target = static_cast<std::uint8_t>(runtime.items.moveTarget & 0xff);
    switch (runtime.cursorGrid)
    {
    case Kernel::CursorGrid::NpcGrid:
    {
        Kernel::WarehouseLock& lock = runtime.warehouseLock;
        if (lock.locked != 0 && lock.field78abb1c == 0)
        {
            lock.pendingMove = Kernel::PendingWarehouseMove{.slot = WarehouseMoveGrid,
                                                            .second = runtime.slot78a6758,
                                                            .third = InventoryMoveGrid,
                                                            .fourth = runtime.items.moveTarget};
            ShuffleTheKeypad(context.random, lock.keypad);
            runtime.ui.field78abb20 = 1;
            lock.typedNumber = {};
            return {};
        }
        return SendTheCursorItemBetween(context, WarehouseMoveGrid, source, InventoryMoveGrid, target);
    }
    case Kernel::CursorGrid::ChaosBox:
        return SendTheCursorItemBetween(context, ChaosBoxMoveGrid, source, InventoryMoveGrid, target);
    case Kernel::CursorGrid::TrainerBox:
        return SendTheCursorItemBetween(context, TrainerBoxMoveGrid, source, InventoryMoveGrid, target);
    default:
        // 0x5c1d90..0x5c1da3: even with a send pending, the own OK decides the wait first.
        if (runtime.trade.ownOk == 0)
            runtime.trade.okWait = Kernel::TradeOkWait;
        return SendTheCursorItemBetween(context, TradeGridFlag, source, InventoryGridFlag, target);
    }
}
} // namespace

Core::Expected<void, std::string> DropOnTheEquipment(const InventoryMoveContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const auto fits = FitsTheSlot(context, slot);
    if (!fits.HasValue())
        return Core::Unexpected(fits.Error());
    ItemState& place = world.OwnCharacter().equipment.at(slot);
    if (!fits.Value())
    {
        // 0x5bf0ba..0x5bf0e7.
        place.warning = RefusedMark;
        if (!runtime.mouse.pendingClick)
            return {};
        runtime.mouse.pendingClick = false;
        if (runtime.ui.field78abb39 != 0)
            return {};
        return ReturnTheCursorItem(context);
    }
    // 0x5bf1e1..0x5bf294.
    place.warning = FitsMark;
    if (!runtime.mouse.pendingClick)
        return {};
    runtime.ui.field78abaac = 1;
    runtime.mouse.pendingClick = false;
    runtime.items.moveTarget = static_cast<std::int32_t>(slot);
    const ItemState& cursor = runtime.cursorItem;
    const std::int32_t type = Signed(cursor.id);
    const bool weapon = (type >= FirstOneHanded && type < OneHandedEnd) || (type >= FirstStaff && type < StavesEnd);
    if (slot == LeftHandSlot && weapon && world.OwnCharacter().equipment[RightHandSlot].id == Kernel::EmptyOwnItemId)
        runtime.items.moveTarget = 0;
    if (runtime.cursorGrid != Kernel::CursorGrid::Inventory)
        return DropFromOtherGridOnTheEquipment(context);
    const auto record = ItemRecordOf(context.services.items, cursor.id, "0x5bf248");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const Kernel::ActorState& hero = HeroOf(world);
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(hero.characterClass);
    if (std::to_integer<std::uint8_t>(record.Value()[ItemEquipSlotOffset]) == PetSlot && cursor.id == HornOfDoom &&
        heroClass != Kernel::CharacterClass::MagicGladiator && heroClass != Kernel::CharacterClass::DarkLord &&
        (hero.characterClass & ClassUpperMask) == 0)
    {
        if (auto warned = Message(context.services, FenrirText, Ui::ErrorMessage, "0x5bf279"); !warned.HasValue())
            return warned;
    }
    if (runtime.ui.field78abb39 != 0)
        return {};
    return SendTheCursorItem(context, static_cast<std::uint8_t>(runtime.items.moveTarget & 0xff));
}

namespace
{
// 0x5d82a8..0x5d8cd3: the cursor's jewel on `under`, the item of the cell under the mouse (a copy, with its source's
// column and row). The target is its source + 12; the jewel's slot, [0x78a6758].
Core::Expected<void, std::string> UseTheJewel(const InventoryMoveContext& context, const GridDrop& drop,
                                              const ItemState& under)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    const std::uint16_t jewel = runtime.cursorItem.id;
    const std::int32_t type = Signed(under.id);
    // 0x5d82ce: SAR and AND 0xf of the +4 dword, the same as the unsigned shift.
    const std::uint32_t level = LevelOf(under);
    const std::int32_t target = under.gridRow * Columns + under.gridColumn + FirstGridSlot;
    bool accepted = type <= LastJeweledType || type == JeweledType1a1e;
    if (type == Bolts || type == Arrows)
        accepted = false;
    if (jewel == JewelOfBless)
    {
        if (level >= BlessLevelEnd)
            accepted = false;
        if (type == BlessDialogType && under.durability != BlessDialogDurability)
        {
            // 0x5d8335..0x5d8372: the jewel's cell and the target for the dialog, which 0x6282dc uses.
            runtime.dialogBox.jewelCell = runtime.slot78a6758 - FirstGridSlot;
            runtime.dialogBox.jewelTarget = target;
            return Ui::OpenTextDialog(runtime.dialogBox, runtime.dialogs, context.services.texts, 1, BlessDialogText,
                                      BlessDialog);
        }
    }
    else if (jewel == JewelOfSoul && level >= SoulLevelEnd)
        accepted = false;
    if (!accepted)
        return {};
    // 0x5d837f..0x5d8398: the target goes into 0x77f3cc8 before the queries.
    runtime.items.moveTarget = target;
    if (drop.panels == nullptr)
        return Core::Unexpected(std::string("0x5d838c: las consultas de 0x659290 sin las ventanas"));
    return UseInventoryItemOn(context, *drop.panels,
                              InventoryUse{.slot = runtime.slot78a6758, .target = target, .where = "0x5d83d7"});
}
} // namespace

namespace
{
// The C1 04 3F 03 of the open own shop, with the C3's two rand() before (0x5cc2f7, 0x5d50b3).
Core::Expected<void, std::string> CloseTheOwnShop(const InventoryMoveContext& context, std::string_view where)
{
    context.random.Discard(2);
    if (!context.services.sendGamePacket)
        return Core::Unexpected(std::format("{}: el C1 04 3F 03 sin la sesión", where));
    context.services.sendGamePacket(Protocol::PersonalShop::WriteCloseShop());
    return {};
}

// 0x5ce4fe..0x5cf3a0: from the trade grid (0x78ab9b8 at 0x78a92a8) to the inventory slot `target`. 0x449d50 only does
// something with the trainer box (0x723c80). With the lock released, the 24 from grid 1; then, with the own OK at 0,
// the OK wait (0x5cf379..0x5cf396).
Core::Expected<bool, std::string> FromTheTradeGrid(const InventoryMoveContext& context, std::int32_t target)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    if (runtime.ui.field78abb39 == 0)
    {
        if (auto sent =
                SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff), TradeGridFlag, InventoryGridFlag);
            !sent.HasValue())
            return Core::Unexpected(sent.Error());
    }
    if (runtime.trade.ownOk == 0)
        runtime.trade.okWait = Kernel::TradeOkWait;
    return true;
}

// 0x5cc2cf..0x5cd67f: from the personal shop (0x78ab0b8) to the inventory slot `target`. Outside the own one,
// nothing; with it open, the C1 04 3F 03 in C3 (0x5cc2f7); with the lock released, the 24 from grid 4 to 0
// (0x5cc818).
Core::Expected<bool, std::string> FromTheShopGrid(const InventoryMoveContext& context, std::int32_t target)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    const Kernel::PersonalShopState& shops = runtime.personalShop;
    if (shops.mode != Kernel::OwnShopView)
        return true;
    if (shops.ownOpen != 0)
    {
        if (auto closed = CloseTheOwnShop(context, "0x5cc2f7"); !closed.HasValue())
            return Core::Unexpected(closed.Error());
    }
    if (runtime.ui.field78abb39 != 0)
        return true;
    if (auto sent =
            SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff), ShopGridFlag, InventoryGridFlag);
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

// 0x5ca385..0x5ca453: the footprint marks inside the grid of 8 columns and `rows` rows: fits (2), the jewel (4) or
// does not fit (3). Returns whether it set the jewel's ([ebp+0xf]).
bool MarkTheFootprint(const ItemState& cursor, std::span<ItemState> cells, std::int32_t rows, GridCell cell,
                      ItemFootprint footprint, bool fits)
{
    const bool jewel = cursor.id == JewelOfBless || cursor.id == JewelOfSoul || cursor.id == JewelOfLife ||
                       cursor.id == JewelOfCreation;
    bool jewelMark = false;
    for (std::int32_t row = cell.row; row < cell.row + footprint.height; ++row)
    {
        for (std::int32_t column = cell.column; column < cell.column + footprint.width; ++column)
        {
            if (row >= rows || column >= Columns)
                continue;
            ItemState& marked = cells[static_cast<std::size_t>(row * Columns + column)];
            if (fits)
                marked.warning = FitsMark;
            else if (jewel)
            {
                marked.warning = JewelMark;
                jewelMark = true;
            }
            else
                marked.warning = RefusedMark;
        }
    }
    return jewelMark;
}
} // namespace

namespace
{
// 0x5d8cd7..0x5d8cf6: at the end it restores the physical mouse and consumes 0x7d368a1. A negative cell leaves
// earlier.
struct AutomaticMoveReset
{
    bool& pending;
    ~AutomaticMoveReset()
    {
        pending = false;
    }
};
} // namespace

Core::Expected<bool, std::string> DropOnTheInventoryGrid(const InventoryMoveContext& context, const GridDrop& drop)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const ItemState& cursor = runtime.cursorItem;
    const auto footprint = ItemFootprintOf(context.services.items, cursor.id, "0x5ca250 (0x5ca295)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    const GridCell cell = CellUnderTheMouse(runtime.ui.automaticMove ? runtime.ui.automaticMouseX : drop.mouseX,
                                            runtime.ui.automaticMove ? runtime.ui.automaticMouseY : drop.mouseY,
                                            drop.left, drop.top, footprint.Value());
    if (cell.column < 0 || cell.row < 0)
        return false;
    const AutomaticMoveReset reset{runtime.ui.automaticMove};
    // 0x5ca339..0x5ca364: with 0x724580 at 3, 0x44acd0 lets any grid other than the trainer's through.
    std::span<ItemState> cells(world.Inventory().cells);
    const bool fits = ItemFitsInTheGrid(cursor, cells, Columns, Rows, cell, footprint.Value());
    const bool jewelMark = MarkTheFootprint(cursor, cells, Rows, cell, footprint.Value(), fits);
    // 0x5ca456..0x5ca46c: the click or the warehouse's automatic move.
    if (!runtime.mouse.pendingClick && !runtime.ui.automaticMove)
        return fits;
    if (!fits)
    {
        // 0x5d825b..0x5d82a2: with the jewel mark, the inventory grid (the last argument at 0), the inventory open and
        // Bless, Soul or Life, it goes on the item; otherwise 0x5d8cd7 gives false. From 0x5d8cd3 (with 0x7d368a1 at 0)
        // it gives true.
        if (!jewelMark || !drop.inventoryOpen ||
            (cursor.id != JewelOfBless && cursor.id != JewelOfSoul && cursor.id != JewelOfLife))
            return false;
        auto under = CellAt(cells, cell.row * Columns + cell.column, "0x5d82b8");
        if (!under.HasValue())
            return Core::Unexpected(under.Error());
        if (auto jeweled = UseTheJewel(context, drop, *under.Value()); !jeweled.HasValue())
            return Core::Unexpected(jeweled.Error());
        return true;
    }
    if (!drop.inventoryOpen)
        return true;
    const std::int32_t target = cell.row * Columns + cell.column + FirstGridSlot;
    runtime.items.moveTarget = target;
    if (runtime.cursorGrid == Kernel::CursorGrid::NpcGrid)
    {
        // 0x5cb386..0x5cb455: with the warehouse lock (0x6c932f) and without 0x78abb1c, the move waits for the password
        // (2, [0x78a6758], 0 and the target), the keypad is shuffled, 0x78abb20 at 1 and what was typed at 0.
        Kernel::WarehouseLock& lock = runtime.warehouseLock;
        if (lock.locked != 0 && lock.field78abb1c == 0)
        {
            lock.pendingMove = Kernel::PendingWarehouseMove{
                .slot = WarehouseMoveGrid, .second = runtime.slot78a6758, .third = InventoryMoveGrid, .fourth = target};
            ShuffleTheKeypad(context.random, lock.keypad);
            runtime.ui.field78abb20 = 1;
            lock.typedNumber = {};
            return true;
        }
        // 0x5cb45a..0x5cc2ca: the 24 from the warehouse to the inventory.
        if (auto sent = SendTheCursorItemBetween(context, WarehouseMoveGrid,
                                                 static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff),
                                                 InventoryMoveGrid, static_cast<std::uint8_t>(target & 0xff));
            !sent.HasValue())
            return Core::Unexpected(sent.Error());
        return true;
    }
    if (runtime.cursorGrid == Kernel::CursorGrid::ChaosBox)
    {
        // 0x5cd684..0x5ce4f9: the 24 from the chaos box to the inventory.
        if (auto sent = SendTheCursorItemBetween(context, ChaosBoxMoveGrid,
                                                 static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff),
                                                 InventoryMoveGrid, static_cast<std::uint8_t>(target & 0xff));
            !sent.HasValue())
            return Core::Unexpected(sent.Error());
        return true;
    }
    if (runtime.cursorGrid == Kernel::CursorGrid::TrainerBox)
    {
        // 0x5ce4fe..0x5ce516: 0x449d50, the 24 from the trainer box to the inventory (0x449d80(5, slot, 0, target)).
        if (auto sent = SendTheCursorItemBetween(context, TrainerBoxMoveGrid,
                                                 static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff),
                                                 InventoryMoveGrid, static_cast<std::uint8_t>(target & 0xff));
            !sent.HasValue())
            return Core::Unexpected(sent.Error());
        return true;
    }
    if (runtime.cursorGrid == Kernel::CursorGrid::OwnTrade)
        return FromTheTradeGrid(context, target);
    if (runtime.cursorGrid == Kernel::CursorGrid::PersonalShop)
        return FromTheShopGrid(context, target);
    if (runtime.cursorGrid != Kernel::CursorGrid::Inventory)
        return Core::Unexpected(std::string("0x5cb37a: el ítem de la grilla del otro en el comercio (0x78a5a20), que "
                                            "MuRet no levanta, al inventario"));
    // 0x5ca4b3..0x5ca54a: to another slot, or to the same one with something that stacks.
    bool moves = runtime.slot78a6758 != target;
    auto under = CellAt(cells, target - FirstGridSlot, "0x5ca4cf");
    if (!under.HasValue())
        return Core::Unexpected(under.Error());
    const ItemState& there = *under.Value();
    bool direct = false;
    if (there.id == cursor.id)
    {
        const std::int32_t type = Signed(cursor.id);
        if (InRange(type, FirstPotion, LastPotion))
            moves = true;
        if ((cursor.id == Bolts || cursor.id == Arrows) && there.scalar1Low == cursor.scalar1Low)
            moves = true;
        direct = cursor.id == StackedAlone;
    }
    if (!direct && !moves)
    {
        if (auto returned = ReturnTheCursorItem(context); !returned.HasValue())
            return Core::Unexpected(returned.Error());
        return true;
    }
    if (runtime.ui.field78abb39 != 0)
        return true;
    if (auto sent = SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff)); !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> DropOnOtherGrid(const InventoryMoveContext& context, const OtherGridDrop& drop)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::NpcGrids& grids = runtime.npcGrids;
    const bool chaosBox = drop.grid == Kernel::CursorGrid::ChaosBox;
    const bool trainerBox = drop.grid == Kernel::CursorGrid::TrainerBox;
    const std::span<ItemState> cells = OtherGridCells(grids, drop.grid);
    const std::int32_t rows = chaosBox || trainerBox
                                  ? Kernel::ChaosBoxRows
                                  : static_cast<std::int32_t>(Kernel::NpcGridCellCount) / Kernel::NpcGridColumns;
    const std::uint8_t kind = chaosBox ? ChaosBoxMoveGrid : (trainerBox ? TrainerBoxMoveGrid : WarehouseMoveGrid);
    const ItemState& cursor = runtime.cursorItem;
    const auto footprint = ItemFootprintOf(context.services.items, cursor.id, "0x5ca250 (0x5ca295)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    const GridCell cell = CellUnderTheMouse(runtime.ui.automaticMove ? runtime.ui.automaticMouseX : drop.mouseX,
                                            runtime.ui.automaticMove ? runtime.ui.automaticMouseY : drop.mouseY,
                                            drop.left, drop.top, footprint.Value());
    if (cell.column < 0 || cell.row < 0)
        return false;
    const AutomaticMoveReset reset{runtime.ui.automaticMove};
    // 0x5ca314..0x5ca364: with 0x724580 at 3, 0x44acd0 with a grid other than the chaos box; if it does not allow it,
    // no 0x5c9b40.
    bool allowed = true;
    if (chaosBox)
    {
        // 0x5ca31d..0x5ca337: with the mix not at 0 and the Castle Siege list closed, [ebp − 0x2d] at 0 without
        // 0x5c9b40: it does not fit and the footprint stays marked (Q-C921).
        if (grids.chaosMixState != 0 && runtime.panels.delegated.castleSiegeList == 0)
            allowed = false;
    }
    else if (runtime.panels.delegated.trainer == TrainerWithBox && trainerBox)
        allowed = std::ranges::find(TrainerBoxItems, cursor.id) != TrainerBoxItems.end();
    const bool fits =
        allowed && ItemFitsInTheGrid(cursor, cells, Kernel::NpcGridColumns, rows, cell, footprint.Value());
    // 0x5ca385..0x5ca453: the footprint marks inside the grid.
    const bool jewel = cursor.id == JewelOfBless || cursor.id == JewelOfSoul || cursor.id == JewelOfLife ||
                       cursor.id == JewelOfCreation;
    for (std::int32_t row = cell.row; row < cell.row + footprint.Value().height; ++row)
    {
        for (std::int32_t column = cell.column; column < cell.column + footprint.Value().width; ++column)
        {
            if (row >= rows || column >= Kernel::NpcGridColumns)
                continue;
            ItemState& marked = cells[static_cast<std::size_t>(row * Kernel::NpcGridColumns + column)];
            marked.warning = fits ? FitsMark : (jewel ? JewelMark : RefusedMark);
        }
    }
    // 0x5ca456..0x5ca471: without the click, or without fitting (the jewel on an item is only for type 0, 0x5d8266).
    if (!runtime.mouse.pendingClick && !runtime.ui.automaticMove)
        return fits;
    if (!fits)
        return false;
    // 0x5cf3a5..0x5cf40b.
    const std::int32_t type = Signed(cursor.id);
    if (InRange(type, FirstUnmovedTicket, LastUnmovedTicket) || cursor.id == FirstUnmovedOrb ||
        cursor.id == SecondUnmovedOrb ||
        (cursor.id == UnmovedAtThirteen && (cursor.scalar1Low & LevelBits) == ThirteenBits))
        return true;
    // 0x5d1665..0x5d167c and 0x5d3342..0x5d3359: the target without the 12.
    const std::int32_t target = cell.row * Kernel::NpcGridColumns + cell.column;
    runtime.items.moveTarget = target;
    const std::uint8_t source = runtime.cursorGrid == Kernel::CursorGrid::Inventory ? InventoryMoveGrid : kind;
    if (auto sent = SendTheCursorItemBetween(context, source, static_cast<std::uint8_t>(runtime.slot78a6758 & 0xff),
                                             kind, static_cast<std::uint8_t>(target & 0xff));
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> DropOnTheTradeGrid(const InventoryMoveContext& context, const GridDrop& drop)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const ItemState& cursor = runtime.cursorItem;
    const auto footprint = ItemFootprintOf(context.services.items, cursor.id, "0x5ca250 (0x5ca295)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    const GridCell cell = CellUnderTheMouse(runtime.ui.automaticMove ? runtime.ui.automaticMouseX : drop.mouseX,
                                            runtime.ui.automaticMove ? runtime.ui.automaticMouseY : drop.mouseY,
                                            drop.left, drop.top, footprint.Value());
    if (cell.column < 0 || cell.row < 0)
        return false;
    const AutomaticMoveReset reset{runtime.ui.automaticMove};
    // 0x5ca339..0x5ca364: with 0x724580 at 3, 0x44acd0 lets any grid other than the trainer's through.
    // 0x5c9b40 with 0x78a92a8 (0x5c9c5c): no stacking.
    const std::span<ItemState> cells(runtime.trade.ownGrid);
    const bool fits =
        TheFootprintIsEmpty(cells, Kernel::TradeGridColumns, Kernel::TradeGridRows, cell, footprint.Value());
    static_cast<void>(MarkTheFootprint(cursor, cells, Kernel::TradeGridRows, cell, footprint.Value(), fits));
    // 0x5ca456..0x5ca46c: the click or the warehouse's automatic move.
    if (!runtime.mouse.pendingClick && !runtime.ui.automaticMove)
        return fits;
    // 0x5d825b: the jewel on an item is only for the inventory (the last argument at 0); 0x5d8cd7 gives false.
    if (!fits)
        return false;
    // 0x5cf3a5..0x5cf40b (07 Q-C963). At 0x5cf3b5 a JMP (eb 12) skips the comparison with 0x1c15 and what followed it:
    // the 0x1c15 passes (*static*).
    const std::int32_t type = Signed(cursor.id);
    if (InRange(type, FirstUntradable, LastUntradable) || cursor.id == Untradable1a13 || cursor.id == WizardsRing)
        return true;
    if (cursor.id == Untradable1c0b && (cursor.scalar1Low & UntradableLevelBits) == UntradableLevel)
        return true;
    // 0x5cf41a..0x5cf42c: the target, without the 12.
    const std::int32_t target = cell.row * Kernel::TradeGridColumns + cell.column;
    runtime.items.moveTarget = target;
    const auto targetSlot = static_cast<std::uint8_t>(target & 0xff);
    if (runtime.cursorGrid == Kernel::CursorGrid::Inventory)
    {
        // 0x5cf438..0x5cf94a: the own OK at 0 and the C1 04 3C 00 in C3, before checking the lock.
        runtime.trade.ownOk = 0;
        context.random.Discard(2);
        if (!context.services.sendGamePacket)
            return Core::Unexpected(std::string("0x5cf438: el C1 04 3C sin la sesión"));
        context.services.sendGamePacket(Protocol::Social::WriteTradeOkButton(0));
        if (runtime.ui.field78abb39 != 0)
            return true;
        if (auto sent = SendTheCursorItem(context, targetSlot, InventoryGridFlag, TradeGridFlag); !sent.HasValue())
            return Core::Unexpected(sent.Error());
        return true;
    }
    // 0x5d07fa..0x5d1657: from the same grid (or another with no branch of its own), only the lock and the 24 from grid
    // 1 to 1.
    if (runtime.ui.field78abb39 != 0)
        return true;
    if (auto sent = SendTheCursorItem(context, targetSlot, TradeGridFlag, TradeGridFlag); !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> DropOnTheShopGrid(const InventoryMoveContext& context, const GridDrop& drop,
                                                    PriceDialogOpener openThePriceDialog)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const ItemState& cursor = runtime.cursorItem;
    const auto footprint = ItemFootprintOf(context.services.items, cursor.id, "0x5ca250 (0x5ca295)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    const GridCell cell = CellUnderTheMouse(runtime.ui.automaticMove ? runtime.ui.automaticMouseX : drop.mouseX,
                                            runtime.ui.automaticMove ? runtime.ui.automaticMouseY : drop.mouseY,
                                            drop.left, drop.top, footprint.Value());
    if (cell.column < 0 || cell.row < 0)
        return false;
    const AutomaticMoveReset reset{runtime.ui.automaticMove};
    // 0x5ca339..0x5ca364: with 0x724580 at 3, 0x44acd0 lets any grid other than the trainer's through.
    // 0x5c9b40 with 0x78ab0b8: no stacking.
    const std::span<ItemState> cells(world.Inventory().secondCells);
    const bool fits = TheFootprintIsEmpty(cells, ShopGridColumns, ShopGridRows, cell, footprint.Value());
    static_cast<void>(MarkTheFootprint(cursor, cells, ShopGridRows, cell, footprint.Value(), fits));
    if (!runtime.mouse.pendingClick && !runtime.ui.automaticMove)
        return fits;
    // 0x5d825b: the jewel on an item is only for the inventory; 0x5d8cd7 gives false.
    if (!fits)
        return false;
    // 0x5cf3a5..0x5cf40b, as in the trade (07 Q-C963).
    const std::int32_t type = Signed(cursor.id);
    if (InRange(type, FirstUntradable, LastUntradable) || cursor.id == Untradable1a13 || cursor.id == WizardsRing)
        return true;
    if (cursor.id == Untradable1c0b && (cursor.scalar1Low & UntradableLevelBits) == UntradableLevel)
        return true;
    // 0x5d504f..0x5d5063: the target, from 0x4c.
    const std::int32_t target = cell.row * ShopGridColumns + cell.column + FirstSecondSlot;
    runtime.items.moveTarget = target;
    Kernel::PersonalShopState& shops = runtime.personalShop;
    if (runtime.cursorGrid == Kernel::CursorGrid::Inventory)
    {
        // 0x5d506b..0x5d5093: with the own one, the cursor item to the dialogs' item and the price dialog.
        if (shops.mode != Kernel::OwnShopView)
            return true;
        runtime.items.dialogItem = cursor;
        if (openThePriceDialog == nullptr)
            return Core::Unexpected(std::string("0x5d5093: 0x5eba70 sin la tienda que lo presta"));
        openThePriceDialog(runtime);
        return true;
    }
    // 0x5d5098..0x5d509e and 0x5d64c3: to the same slot, 0x5be150.
    if (runtime.slot78a6758 == target)
    {
        if (auto returned = ReturnTheCursorItem(context); !returned.HasValue())
            return Core::Unexpected(returned.Error());
        return true;
    }
    if (shops.ownOpen != 0)
    {
        if (auto closed = CloseTheOwnShop(context, "0x5d50b3"); !closed.HasValue())
            return Core::Unexpected(closed.Error());
    }
    // 0x5d5608..: with the lock released, the 24 from grid 4 to 4.
    if (runtime.ui.field78abb39 != 0)
        return true;
    if (auto sent = SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff), ShopGridFlag, ShopGridFlag);
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<void, std::string> DropOnTheGround(const InventoryMoveContext& context, const GroundDrop& drop)
{
    const Kernel::WorldRuntime& runtime = context.world.Runtime();
    const ItemState& cursor = runtime.cursorItem;
    const std::int32_t type = Signed(cursor.id);
    const std::uint32_t level = LevelOf(cursor);
    // 0x5df449..0x5df544: the pets, the jewels, the wings, Dark Horse, Dark Raven, Cape of Lord, +0x1c % 4 at 1 or 2,
    // the eight loose ones, a level over 4 below the wings and +0x1b & 0x3f.
    const std::uint32_t kind = cursor.flags1c % 4u;
    const bool kept = InRange(type, GuardianAngel, HornOfDinorant) || cursor.id == JewelOfBless ||
                      cursor.id == JewelOfSoul || cursor.id == JewelOfLife || cursor.id == JewelOfCreation ||
                      InRange(type, FirstWing, LastWing) || cursor.id == DarkHorseHorn || cursor.id == DarkRaven ||
                      cursor.id == CapeOfLord || kind == 1 || kind == 2 ||
                      std::ranges::find(KeptOnTheGround, cursor.id) != KeptOnTheGround.end() ||
                      (level > MaxDroppedLevel && type < FirstWing) || (cursor.flags1b & DroppedFlagsMask) != 0;
    if (kept)
    {
        if (auto warned = Message(context.services, KeptText, Ui::ErrorMessage, "0x5e0701 (0x5e06f5)");
            !warned.HasValue())
            return warned;
        return ReturnTheCursorItem(context);
    }
    if (InRange(type, FirstStackedBox, LastBox))
    {
        if (auto warned = Message(context.services, BoxText, Ui::ErrorMessage, "0x5e0701 (0x5df556)");
            !warned.HasValue())
            return warned;
        return ReturnTheCursorItem(context);
    }
    // 0x5df567..0x5df585 → 0x5e06b6: the jewel bundles and the Jewel of Guardian. With the inventory open and the mouse
    // to its right, only 0x5be150; otherwise, the same notice 269 first.
    if (cursor.id == BlessBundle || cursor.id == SoulBundle || cursor.id == JewelOfGuardian)
    {
        if (!drop.inventoryOpen || drop.mouseX <= runtime.hud.inventoryX)
        {
            if (auto warned = Message(context.services, KeptText, Ui::ErrorMessage, "0x5e0701 (0x5e06d9)");
                !warned.HasValue())
                return warned;
        }
        return ReturnTheCursorItem(context);
    }
    return ThrowToTheGround(context, drop);
}

namespace
{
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
    if (auto placed = PlaceItemInOtherGrid(resources.world.Runtime().trade.ownGrid, Kernel::TradeGridColumns, slot,
                                           bytes, resources, "0x5bc740, la grilla de 0x78a92a8");
        !placed.HasValue())
        return placed;
    ReviewTheHeroAfterThePlacement(resources);
    return {};
}

// 0x4d1d70..0x4d1d85: the 3D that arrived with the lock (0x5767968), with the lock now released.
Core::Expected<void, std::string> ReplayTheTradeResult(const Kernel::WorldEntryResources& resources,
                                                       TradeResultApplier applyTheTradeResult)
{
    Kernel::TradeState& trade = resources.world.Runtime().trade;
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
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    if (result.result == Protocol::Items::ItemMoveRejected)
    {
        const InventoryServices services = InventoryServicesOf(resources);
        return ReturnTheCursorItem(
            InventoryMoveContext{.world = resources.world, .random = resources.cloth.random, .services = services});
    }
    MoveTheShopPrice(runtime.personalShop, runtime.slot78a6758, result.slot);
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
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
        if (auto placed = PlaceMovedItemInOtherGrid(runtime.npcGrids.grid, Kernel::NpcGridColumns, result.slot,
                                                    result.item, resources, "0x4d1d0a, 0x5bc740(0x78a7070)");
            !placed.HasValue())
            return placed;
        break;
    case 3:
        // 0x4d1d20..0x4d1d34: 0x5bc740(0x7d2d380, 8, 4, slot, data, 0), the chaos box.
        if (auto placed = PlaceMovedItemInOtherGrid(runtime.npcGrids.chaosBox, Kernel::NpcGridColumns, result.slot,
                                                    result.item, resources, "0x4d1d34, 0x5bc740(0x7d2d380)");
            !placed.HasValue())
            return placed;
        break;
    case 5:
        // 0x4d1d4a..0x4d1d55: 0x44ad70(slot, data, 0), 0x5bc740(0x723c80, 8, 4, slot, data, 0), the trainer box.
        if (auto placed = PlaceMovedItemInOtherGrid(runtime.npcGrids.trainerBox, Kernel::NpcGridColumns, result.slot,
                                                    result.item, resources, "0x4d1d55, 0x5bc740(0x723c80)");
            !placed.HasValue())
            return placed;
        break;
    default:
        break;
    }
    runtime.RequestSound(ItemMoveSound);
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
    resources.world.Runtime().ui.field78abb39 = 0;
    if (auto placed = PlaceTheMovedItem(result, resources); !placed.HasValue())
        return placed;
    return ReplayTheTradeResult(resources, applyTheTradeResult);
}

Core::Expected<void, std::string> ApplyItemDelete(const Protocol::Items::ItemDelete& deleted,
                                                  const Kernel::WorldEntryResources& resources)
{
    if (deleted.slot != Protocol::Items::NoItemToDelete)
    {
        Kernel::WorldRuntime& runtime = resources.world.Runtime();
        const InventoryServices services = InventoryServicesOf(resources);
        const InventoryMoveContext context{
            .world = resources.world, .random = resources.cloth.random, .services = services};
        if (deleted.slot >= FirstSecondGridSlot && runtime.personalShop.mode == Kernel::OtherShopView)
        {
            // 0x4c5ee3: viewing another's shop, 0x5bd750 with the own one's copy (0x78a6768, from the slot − 0x4c).
            if (auto removed = RemoveFromTheGrid(context, runtime.personalShop.ownGridBackup,
                                                 deleted.slot - FirstSecondSlot, "0x5bd750, la grilla de 0x78a6768");
                !removed.HasValue())
                return removed;
        }
        else
        {
            // 0x4c5eea..0x4c5f1d: otherwise, with the cursor item lifted from that shop cell (its column and its row +
            // 0x4c), 0x5be150 first.
            const ItemState& cursor = runtime.cursorItem;
            if (deleted.slot >= FirstSecondGridSlot && runtime.cursorItemCount > 0 &&
                runtime.cursorGrid == Kernel::CursorGrid::PersonalShop &&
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
        resources.world.Runtime().ui.field5767954 = 0;
    return {};
}

Core::Expected<void, std::string> ApplyDurability(const Protocol::Items::Durability& durability,
                                                  const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    if (durability.slot < FirstInventoryGridSlot)
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, resources.cloth.random, Models::OwnRecordCloseRandoms);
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
        runtime.ui.field5767954 = 0;
    return {};
}

Core::Expected<void, std::string> ApplyLifeRefill(const Protocol::Items::LifeRefill& refill, Kernel::WorldState& world,
                                                  Crt::CrtRandom& random)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    const Models::LogicalAccess own(runtime.ownRecordDepth, random, Models::OwnRecordCloseRandoms);
    switch (refill.place)
    {
    case Protocol::Items::EndTheWaitPlace:
        runtime.ui.field5767954 = 0;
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
    const Models::LogicalAccess own(world.Runtime().ownRecordDepth, random, Models::OwnRecordCloseRandoms);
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
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
    if (auto placed = PlaceMovedItem(put.slot, put.item, resources); !placed.HasValue())
        return placed;
    runtime.RequestSound(ItemPutSound);
    return {};
}

Core::Expected<void, std::string> ApplyDropResult(const Protocol::Items::DropResult& result,
                                                  const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const InventoryServices services = InventoryServicesOf(resources);
    const InventoryMoveContext context{.world = world, .random = resources.cloth.random, .services = services};
    if (result.result == Protocol::Items::DropRejected)
    {
        // 0x4d13e0..0x4d13e5.
        if (auto returned = ReturnTheCursorItem(context); !returned.HasValue())
            return returned;
        runtime.items.floor.pendingDrop = -1;
        return {};
    }
    if (result.slot < FirstInventoryGridSlot)
    {
        // 0x4d10f2..0x4d13c5: all with the record open, also 0x512a30 and 0x443d40.
        const auto place = static_cast<std::size_t>(result.slot);
        Kernel::ActorState& hero = HeroOf(world);
        const Models::LogicalAccess own(runtime.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        ItemState& item = world.OwnCharacter().equipment.at(place);
        // 0x4d11b8..0x4d11df: the raven of +0x430.
        if (place == LeftHandSlot && item.id == DarkRaven)
            hero.darkSpirit.reset();
        // 0x4d11e8..0x4d11f5: unlike 0x5bd750, +0x3c at 0 and +0x44's notice at 0.
        item.id = Kernel::EmptyOwnItemId;
        item.occupied = 0;
        item.warning = 0;
        if (auto dressed = Dress(services, "0x4d11f9"); !dressed.HasValue())
            return dressed;
        if (place == PetSlot)
            Kernel::TurnOffHelpersOf(world.Helpers(), runtime.hero);
    }
    else if (auto removed = RemoveInventoryItem(context, result.slot); !removed.HasValue())
        return removed;
    // 0x4d13c7..0x4d13d1.
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
    runtime.items.floor.pendingDrop = -1;
    return {};
}

void ApplyShortDropResult(const Protocol::Items::ShortDropResult& result, Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    if (result.result && *result.result != Protocol::Items::DropRejected)
    {
        // 0x4d13c7.
        runtime.cursorItemCount = 0;
        runtime.cursorItem.occupied = 0;
    }
    // 0x4d13d1 and 0x4d13e5.
    runtime.items.floor.pendingDrop = -1;
}

Core::Expected<void, std::string> ApplyEquipmentChange(const Protocol::Items::EquipmentChange& change,
                                                       const Kernel::WorldEntryResources& resources,
                                                       const Actors::IHelperHooks& helpers)
{
    // 0x5139f0 with 0x5110d0's index (400 with none, which exists in the 401 array) checks the type (+2) and, if it is
    // not a player, returns without touching anything (0x513a12).
    const std::size_t index = Kernel::ActorWithKey(resources.world, change.key);
    if (resources.world.Actors()[index].type != Tables::PlayerSkeletonModel)
        return {};
    return Actors::ApplyCharacterSet(index, change.equipment, resources, helpers);
}
} // namespace Client::Items
