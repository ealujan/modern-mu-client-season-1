#include "Items/InventoryMoves.h"
#include "Items/ItemsState.h"
#include "Kernel/HelperTable.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/PetStats.h"
#include "Render/CanvasTransform.h"
#include "Tables/ItemRecord.h"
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
#include "Kernel/WorldState.h"
#include "Actors/TransitionHero.h"
#include "Tables/ModelSlot.h"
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
#include "Tables/PlayerActions.h"
#include "Assets/ModelIds.h"
#include "Tables/ItemCode.h"
#include "Tables/KalimaLevels.h"
#include "Render/ReferenceScreen.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Items
{
namespace
{
namespace Codes = Tables::ItemCodes;
namespace ItemModels = Tables::ItemModels;
using Tables::FirstCodeOf;
using Tables::IsBowCode;
using Tables::IsCrossbowCode;
using Tables::IsCrossbowOrLaterCode;
using Tables::ItemGroup;
using Tables::LastCodeOf;

using Kernel::ItemState;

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
// +0x44: fits (2), does not fit (3) and the jewel that could go on another item (4).
// 0x5cf3c9..0x5cf40b: what goes to no grid other than the inventory: 0x1c17 to 0x1c1a, 0x1a13, 0x1a14 and the 0x1c0b
// of level 13 (+4 & 0x78 at 0x68).
constexpr Tables::ItemCode FirstUnmovedTicket = Codes::ScrollOfTheEmperor;
constexpr Tables::ItemCode LastUnmovedTicket = Codes::SoulShardOfWizard;
constexpr Tables::ItemCode FirstUnmovedOrb = Codes::AbsoluteWeaponOfArchangel;
constexpr Tables::ItemCode SecondUnmovedOrb = Codes::WizardsRing;
constexpr Tables::ItemCode UnmovedAtThirteen = Codes::BoxOfLuck;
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
constexpr Tables::ItemCode FirstUntradable = Codes::ScrollOfTheEmperor;
constexpr Tables::ItemCode LastUntradable = Codes::SoulShardOfWizard;
constexpr Tables::ItemCode Untradable1a13 = Codes::AbsoluteWeaponOfArchangel;
constexpr Tables::ItemCode Untradable1c0b = Codes::BoxOfLuck;
constexpr std::uint32_t UntradableLevelBits = 0x78;
constexpr std::uint32_t UntradableLevel = 0x68;

constexpr std::size_t RightHandSlot = 0;
constexpr std::size_t FirstRingSlot = 10;
constexpr std::size_t SecondRingSlot = 11;
constexpr std::uint8_t NoEquipSlot = 0;

constexpr Tables::ItemCode GuardianAngel = Codes::GuardianAngel;
constexpr Tables::ItemCode HornOfUnilia = Codes::HornOfUnilia;
constexpr Tables::ItemCode HornOfDinorant = Codes::HornOfDinorant;
constexpr Tables::ItemCode DarkHorseHorn = Codes::DarkHorse;
constexpr Tables::ItemCode WizardsRing = Codes::WizardsRing;
constexpr Tables::ItemCode HornOfDoom = Codes::HornOfDoom;
// The helpers of 0x5be50e..0x5be5ea, the same ones 0x5bc740 creates.
constexpr Tables::ModelSlot GuardianAngelHelper = ItemModels::GuardianAngel;
constexpr Tables::ModelSlot UniliaHelper = Assets::Rider01Model;
constexpr Tables::ModelSlot DinorantHelper = Assets::Rider02Model;
constexpr Tables::ModelSlot DarkHorseHelper = Assets::DarkHorseModel;
constexpr Tables::ModelSlot FenrirFirstHelper = Assets::FirstFenrirModel;
constexpr Tables::ModelSlot FenrirSecondHelper = Assets::ThirdFenrirModel;
constexpr Tables::ModelSlot FenrirOtherHelper = Assets::SecondFenrirModel;
constexpr std::uint8_t FenrirFirstKind = 1;
constexpr std::uint8_t FenrirSecondKind = 2;
// +4 & ~7 at 0x18: the ring's level 3; (+4 >> 3) & 0xf, the level.
constexpr std::uint32_t LevelBitsMask = ~std::uint32_t{7};
constexpr std::uint32_t LevelThreeBits = 0x18;
// The hero's +0x360: 1 to 3 leave slot 10's ring unchecked; 0x5be65c and 0x5bcaa7 set it to 4.
constexpr std::uint8_t FirstRingLayer = 1;
constexpr std::uint8_t LastRingLayer = 3;
constexpr std::uint8_t WizardsRingLayer = 4;
// The tail of 0x5bc740 with the last argument at 0: below 6 it drops the layer; above 3, +0x360 at 0.
constexpr std::uint8_t LayerLimit = 6;

// The stackable ones (0x5c9b40 and 0x5ca4c9..0x5ca542); the arrows and bolts only with the same level.
constexpr Tables::ItemCode FirstPotion = FirstCodeOf(ItemGroup::Potions);
constexpr Tables::ItemCode LastPotion = Codes::Antidote;
constexpr Tables::ItemCode Bolts = Codes::Bolt;
constexpr Tables::ItemCode Arrows = Codes::Arrow;
constexpr Tables::ItemCode StackedAlone = Codes::SymbolOfKundun;
constexpr Tables::ItemCode FirstStackedBox = Codes::SplinterOfArmor;
constexpr Tables::ItemCode LastStackedBox = Codes::ClawOfBeast;
// The jewels marked with 4 (0x5ca3fc..0x5ca418); the first three go on another item (0x5d82a8).
constexpr Tables::ItemCode JewelOfBless = Codes::JewelOfBless;
constexpr Tables::ItemCode JewelOfSoul = Codes::JewelOfSoul;
constexpr Tables::ItemCode JewelOfLife = Codes::JewelOfLife;
constexpr Tables::ItemCode JewelOfCreation = Codes::JewelOfCreation;
// 0x5d82d4..0x5d82fb: the jewel goes on the types up to 0x1806 and 0x1a1e, except the bolts and the arrows.
constexpr Tables::ItemCode LastJeweledType = Codes::WingsOfDarkness;
constexpr Tables::ItemCode JeweledType1a1e = Codes::CapeOfLord;
// 0x5d8305 and 0x5d8313: Bless up to level 5; Soul up to 8.
constexpr std::uint32_t BlessLevelEnd = 6;
constexpr std::uint32_t SoulLevelEnd = 9;
// 0x5d8324..0x5d8366: Bless on the 0x1a25 without durability 0xff opens dialog 0xa9 with text 1865.
constexpr Tables::ItemCode BlessDialogType = Codes::HornOfDoom;
constexpr std::uint8_t BlessDialogDurability = 0xff;
constexpr std::int32_t BlessDialogText = 0x749;
constexpr std::int32_t BlessDialog = 0xa9;

// 0x5bee04..0x5bf2a0, the equipment test.
constexpr std::uint8_t ClassUpperMask = 0xf8;
constexpr Tables::ItemCode FirstBow = FirstCodeOf(ItemGroup::Bows);
constexpr Tables::ItemCode BowsEnd = FirstCodeOf(ItemGroup::Staffs);
constexpr Tables::ItemCode FirstPetForbidden = Codes::BlueFeather;
constexpr Tables::ItemCode LastPetForbidden = Codes::AbsoluteWeaponOfArchangel;
// 0x5bf03f: 0x1a5 is 13 · 32 + 5, the Dark Raven with 32 types per group; with Item.bmd's 512 it is 0x1a05, and 0x1a5
// is an empty type of group 0 (Q-C775). The requirement is the raven's level ([0x723968]) · 15 + 0xb9.
constexpr Tables::ItemCode OldDarkRaven{0x1a5};
constexpr std::uint32_t RavenLeadershipPerLevel = 15;
constexpr std::uint32_t RavenLeadershipBase = 0xb9;
constexpr std::uint8_t FirstLevelCheckedSlot = 7;
constexpr std::uint8_t LastLevelCheckedSlot = 11;
using Maps::AtlansMap;
using Maps::IcarusMap;
using Maps::IsChaosCastle;
constexpr std::uint32_t CrywolfLockFlag = 0x200000;
constexpr Tables::PlayerAction FirstRidingAction = Tables::FirstEmoteAction;
constexpr Tables::PlayerAction LastRidingAction = 0xc8;
constexpr Tables::ItemCode FirstOneHanded = FirstCodeOf(ItemGroup::Swords);
constexpr Tables::ItemCode OneHandedEnd = FirstCodeOf(ItemGroup::Spears);
constexpr Tables::ItemCode FirstStaff = FirstCodeOf(ItemGroup::Staffs);
constexpr Tables::ItemCode StavesEnd = FirstCodeOf(ItemGroup::Shields);
constexpr std::int32_t WideItem = 2;
// In the repo's Text.bmd, 1862 and 1915 are empty.
constexpr std::size_t FenrirText = 1862;
constexpr std::size_t KeptText = 269;
constexpr std::size_t BoxText = 1915;
constexpr std::size_t ArrowsText = 251;
constexpr std::size_t EquippedArrowsText = 250;

// 0x5579e0 and 0x561840: the left-hand bows shoot arrows and the right-hand crossbows shoot bolts. −1, no cell.
constexpr Tables::ItemCode FirstCrossbow = Codes::Crossbow;
constexpr Tables::ItemCode LastCrossbow = Codes::AquaGoldCrossbow;
constexpr Tables::ItemCode FirstLateCrossbow = Codes::SaintCrossbow;
constexpr Tables::ItemCode LastLateCrossbow = LastCodeOf(ItemGroup::Bows);
constexpr std::int32_t NoArrowCell = -1;
constexpr Tables::ItemCode EmptyHand = Tables::SignedNoItem;
// 0x5df4de..0x5df544: the eight loose types that are not dropped, the extra level and the +0x1b bits;
// 0x5df54a..0x5df554, the boxes that warn with 1915.
constexpr std::array<Tables::ItemCode, 8> KeptOnTheGround{Codes::DivineSwordOfArchangel,
                                                          Codes::DivineStaffOfArchangel,
                                                          Codes::DivineCrossbowOfArchangel,
                                                          Codes::DivineScepterOfArchangel,
                                                          Codes::JewelOfChaos,
                                                          Codes::BlueFeather,
                                                          Codes::Fruit,
                                                          Codes::AbsoluteWeaponOfArchangel};
constexpr std::uint32_t MaxDroppedLevel = 4;
constexpr Tables::ItemCode LastBox = Codes::HornOfDoom;
// 0x402b30: the item's jewel, 2 and 3 for the Bless and Soul bundles (+1); 0x5df574 sends them with JGE to 0x5e06b6,
// like the Jewel of Guardian (0x5df57c).
constexpr Tables::ItemCode BlessBundle = Codes::JewelOfBlessPlus1;
constexpr Tables::ItemCode SoulBundle = Codes::JewelOfSoulPlus1;
constexpr Tables::ItemCode JewelOfGuardian = Codes::JewelOfGuardian;

// 0x5c2c8b..0x5c2d25: what is not taken off in Icarus without something else that flies (the wings from 0x1800 to
// 0x1806 and Cape of Lord in 7; Guardian Angel, Imp, Horn of Dinorant and Dark Horse in 8) nor in Chaos Castle
// (0x1a02..0x1a05).
constexpr Tables::ItemCode FirstWing = FirstCodeOf(ItemGroup::Wings);
constexpr Tables::ItemCode LastWing = Codes::WingsOfDarkness;
constexpr Tables::ItemCode CapeOfLord = Codes::CapeOfLord;
constexpr Tables::ItemCode Imp = Codes::Imp;
constexpr std::size_t WingSlot = 7;

// 0x449c00.
constexpr std::int32_t TrainerWithBox = 3;
// 0x44acd0: the only ones that go into the trainer box, the jewel of chaos, the mix ones and 0x1a1f.
constexpr std::array<Tables::ItemCode, 6> TrainerBoxItems{Codes::JewelOfChaos,    Codes::JewelOfBless,
                                                          Codes::JewelOfSoul,     Codes::JewelOfLife,
                                                          Codes::JewelOfCreation, Codes::Spirit};

// CL9 milestone 5. 0x5df62f: the Castle Siege list in mode 3 goes along with the inventory.
constexpr std::int32_t CastleSiegeListMode = 3;
// 0x5df7a4..0x5df8ad: the hero levels the level 2 and 1 rings need, with notice 923 (0x7700b80).
constexpr std::int32_t HighRingLevel = 80;
constexpr std::int32_t LowRingLevel = 40;
constexpr std::size_t RingLevelText = 923;
// 0x5dfa55: the one 0x4379f0 checks before it is dropped.
constexpr Tables::ItemCode EventTicket = Codes::LostMap;
// 0x5e069d.
constexpr std::int32_t DropMouseUpdateTimeMax = 6;
// 0x5a2bd3: the "cannot use" text (0x76dfd54); 0x5a2bf7: the use wait; 0x5a32aa..0x5a32c4: 0x41ed10's sounds (CL10),
// in lastSoundId.
constexpr std::size_t UseRefusedText = 474;
constexpr std::int32_t UseWait = 10;
constexpr Audio::SoundId FirstPotionSound{0x21};
constexpr Audio::SoundId PotionSound{0x20};
constexpr Tables::ItemCode LastSoundedPotion = Codes::Ale;

Tables::ItemCode Signed(std::uint16_t type)
{
    return Tables::SignedItemCode(type);
}

// The Item.bmd record (*[0x7758550] + type · 0x54).
Core::Expected<Tables::ItemRecord, std::string> ItemRecordOf(const Tables::ItemTable* items, std::uint16_t type,
                                                             std::string_view where)
{
    if (items == nullptr)
        return Core::Unexpected(std::format("{}: lee *[0x7758550] (Item.bmd) y no está cargado", where));
    const std::optional<Tables::ItemRecord> record = Tables::ItemRecordAt(*items, type);
    if (!record)
        return Core::Unexpected(std::format("{}: el tipo {:#x} lee fuera de Item.bmd", where, type));
    return *record;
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
    Tables::ItemCode right = EmptyHand;
    Tables::ItemCode left = EmptyHand;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
        if (Kernel::BaseClassOf(record.characterClass) != Kernel::CharacterClass::Elf)
            return NoArrowCell;
        right = Signed(record.equipment[RightHandSlot].id);
        left = Signed(record.equipment[LeftHandSlot].id);
    }
    std::optional<Tables::ItemCode> wanted;
    if (IsBowCode(left))
        wanted = Arrows;
    else if (IsCrossbowOrLaterCode(right))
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
                if (Number(Signed(cell.id)) >= 0)
                    return Core::Unexpected(std::format(
                        "0x557c62: sin arco ni ballesta, 0x5579e0 busca el tipo [ebp-0xc], la cuenta de la búsqueda "
                        "del registro propio en la tabla de protección (Q-C772), y la casilla {} ({:#x}) puede serlo",
                        index, cell.id));
                continue;
            }
            if (Tables::ItemCode{cell.id} == *wanted)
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
    auto cell = CellAt(context.world.Inventory().cells, index, where);
    if (!cell.HasValue())
        return Core::Unexpected(cell.Error());
    context.world.Cursor().item = *cell.Value();
    context.world.Cursor().count = static_cast<std::int32_t>(cell.Value()->occupied);
    context.world.Cursor().slot78a6758 = index + FirstGridSlot;
    if (auto removed = RemoveInventoryItem(context, index + FirstGridSlot); !removed.HasValue())
        return removed;
    context.items.moveTarget = target;
    if (context.world.GameUi().field78abb39 == 0)
    {
        if (auto sent = SendTheCursorItem(context, target); !sent.HasValue())
            return sent;
    }
    return Message(context.services, EquippedArrowsText, Ui::SystemMessage, where);
}

// 0x561b13..0x561bcd: a hand's type as 0x561840 reads it after its close. With the record still open, the field;
// with no accesses, what that close left at its offset (0x561aed, Q-C202).
Tables::ItemCode HandAfterTheClose(const InventoryMoveContext& context, std::uint16_t field, std::uint16_t offset)
{
    if (context.world.OwnRecordDepth() != 0)
        return Signed(field);
    return Signed(Models::OwnRecordWordLeftAt(context.random, offset).value_or(field));
}

// 0x561840: with −1 from 0x5579e0, text 251 with type 2 (0x561c31). Otherwise it opens the record, checks whether it
// is an elf with an empty cursor and closes it (3848 rand() if left with no accesses, inlined), and only then reads
// the hands: with the bow on the left and the right empty, the arrows go to the right (0); with a crossbow from 0x808
// to 0x80e on the right, or from 0x810 to 0x9ff with the left empty, to the left (1), even if it is taken. If the
// close left the record with no accesses, the hands are what it left in it (Q-C202).
Core::Expected<void, std::string> UpdateTheArrows(const InventoryMoveContext& context)
{
    const auto found = FindTheArrows(context);
    if (!found.HasValue())
        return Core::Unexpected(found.Error());
    if (found.Value() == NoArrowCell)
        return Message(context.services, ArrowsText, Ui::ErrorMessage, "0x561c31");
    Kernel::WorldState& world = context.world;
    bool equips = false;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        equips = Kernel::BaseClassOf(world.OwnCharacter().characterClass) == Kernel::CharacterClass::Elf &&
                 world.Cursor().count == 0;
    }
    if (!equips)
        return {};
    constexpr std::uint16_t RightHandOffset = 0xb6c, LeftHandOffset = 0xbb4;
    const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
    const Tables::ItemCode right{HandAfterTheClose(context, record.equipment[RightHandSlot].id, RightHandOffset)};
    const Tables::ItemCode left{HandAfterTheClose(context, record.equipment[LeftHandSlot].id, LeftHandOffset)};
    if (IsBowCode(left) && right == EmptyHand)
        return EquipTheArrows(context, found.Value(), static_cast<std::uint8_t>(RightHandSlot), "0x561b99");
    if (InClosedRange(right, FirstCrossbow, LastCrossbow) ||
        (InClosedRange(right, FirstLateCrossbow, LastLateCrossbow) && left == EmptyHand))
        return EquipTheArrows(context, found.Value(), static_cast<std::uint8_t>(LeftHandSlot), "0x561c23");
    return {};
}

// 0x5be4f0..0x5be5f2: the helper of each pet that goes back to slot 8.
std::optional<Tables::ModelSlot> HelperOfThePet(const ItemState& item)
{
    switch (Number(Tables::ItemCode{item.id}))
    {
    case Number(GuardianAngel):
        return GuardianAngelHelper;
    case Number(HornOfUnilia):
        return UniliaHelper;
    case Number(HornOfDinorant):
        return DinorantHelper;
    case Number(DarkHorseHorn):
        return DarkHorseHelper;
    case Number(HornOfDoom):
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
    const ItemState cursor = world.Cursor().item;
    const std::int32_t slot = world.Cursor().slot78a6758;
    if (slot >= FirstGridSlot)
        return ReturnToAGrid(world.Inventory().cells, slot - FirstGridSlot, cursor, footprint, "0x5be150 (0x5beb7f)");
    if (slot < 0)
        return Core::Unexpected(std::format("0x5be150: el lugar {} de 0x78a6758 no es del equipo", slot));
    const auto place = static_cast<std::size_t>(slot);
    Kernel::ActorState& hero = HeroOf(world);
    bool lookAtTheRing = true;
    if (place == PetSlot)
    {
        const std::optional<Tables::ModelSlot> helper = HelperOfThePet(cursor);
        lookAtTheRing = helper.has_value();
        if (helper)
        {
            if (context.services.helpers == nullptr)
                return Core::Unexpected(std::string("0x5be150: 0x443fa0 sin las mascotas que lo prestan"));
            if (auto created =
                    context.services.helpers->CreateTheHelper(Tables::Word(*helper), hero.position, world.HeroIndex());
                !created.HasValue())
                return Core::Unexpected(std::format("0x5be150, 0x443fa0: {}", created.Error()));
        }
    }
    else if (place == LeftHandSlot)
    {
        lookAtTheRing = Tables::ItemCode{cursor.id} == DarkRaven;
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
    const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    world.OwnCharacter().equipment.at(place) = cursor;
    return {};
}
} // namespace

Kernel::ActorState& HeroOf(Kernel::WorldState& world)
{
    return world.Hero();
}

bool IsLevelThreeWizardsRing(const ItemState& item)
{
    return Tables::ItemCode{item.id} == WizardsRing && (item.scalar1Low & LevelBitsMask) == LevelThreeBits;
}

Core::Expected<ItemState*, std::string> CellAt(std::span<ItemState> cells, std::int32_t index, std::string_view where)
{
    if (index < 0 || index >= static_cast<std::int32_t>(cells.size()))
        return Core::Unexpected(
            std::format("{}: la casilla {} está fuera de las {} de la grilla (Q-C200)", where, index, cells.size()));
    return &cells[static_cast<std::size_t>(index)];
}

Core::Expected<void, std::string> Dress(const InventoryServices& services, std::string_view where)
{
    if (!services.dressTheHero)
        return Core::Unexpected(std::format("{}: 0x512a30 sin el héroe publicado ni Player.bmd", where));
    if (auto dressed = services.dressTheHero(); !dressed.HasValue())
        return Core::Unexpected(std::format("{}, 0x512a30: {}", where, dressed.Error()));
    return {};
}

void ReviewTheHeroAfterThePlacement(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::ActorState& hero = HeroOf(world);
    const Models::LogicalAccess own(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
    const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
    if (record.equipment[PetSlot].id == Kernel::EmptyOwnItemId)
        Kernel::TurnOffHelpersOf(world.Helpers(), world.HeroIndex());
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

Core::Expected<void, std::string> UseInventoryItem(const InventoryMoveContext& context, Ui::PanelRegistry& panels,
                                                   std::int32_t cell)
{
    return UseInventoryItemOn(context, panels, InventoryUse{.slot = cell + FirstGridSlot, .where = "0x5af520"});
}

Core::Expected<void, std::string> UseInventoryItemOn(const InventoryMoveContext& context, Ui::PanelRegistry& panels,
                                                     const InventoryUse& use)
{
    // 0x5af520 (or inlined): !IsOpen(0x40) && !IsOpen(0x80) && !IsOpen(0x20), in that order.
    if (panels.IsOpen(Ui::WarehousePanel) || panels.IsOpen(Ui::ClosedPanel) || panels.IsOpen(Ui::TradePanel))
        return Message(context.services, UseRefusedText, Ui::ErrorMessage, use.where);
    if (context.world.GameUi().field5767954 > 0)
        return {};
    context.world.GameUi().field5767954 = UseWait;
    context.random.Discard(2);
    if (!context.services.sendUseItem)
        return Core::Unexpected(std::format("{}: el C1 06 26 (como 0x5a30dc y 0x5c5e4a) sin la sesión", use.where));
    const Protocol::Items::UseItem packet{.slot = static_cast<std::uint8_t>(use.slot & 0xff),
                                          .target = static_cast<std::uint8_t>(use.target & 0xff),
                                          .kind = context.world.GameUi().field78abb26};
    if (auto sent = context.services.sendUseItem(packet); !sent.HasValue())
        return sent;
    // 0x5a3296..0x5a32c9 (and 0x5c6030, 0x5d8c9a): the type of the cell slot − 12 after the send. With a slot outside
    // the grid, the original only reads the memory next to it (0x78a9bb0 + 0x48 · (slot − 12)) and the packet is
    // already out: MuRet does not make it up and records no sound.
    const std::span<const ItemState> cells(context.world.Inventory().cells);
    const std::int32_t cell = use.slot - FirstGridSlot;
    if (cell < 0 || cell >= static_cast<std::int32_t>(cells.size()))
        return {};
    const Tables::ItemCode type = Signed(cells[static_cast<std::size_t>(cell)].id);
    if (type == FirstPotion)
        context.world.RequestSound(FirstPotionSound);
    else if (type > FirstPotion && type <= LastSoundedPotion)
        context.world.RequestSound(PotionSound);
    return {};
}

namespace
{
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
void TakeIntoTheCursor(Kernel::CursorItem& cursor, const ItemState& item, std::int32_t slot,
                       Kernel::CursorGrid grid = Kernel::CursorGrid::Inventory)
{
    cursor.item = item;
    cursor.count = static_cast<std::int32_t>(item.occupied);
    cursor.grid = grid;
    cursor.slot78a6758 = slot;
}

// With an item in the cursor, nothing is under the mouse (0x5c52f4.. and 0x5c2d67..).
void ForgetTheHoveredItem(const InventoryMoveContext& context)
{
    context.items.hoveredCopy.id = Kernel::EmptyOwnItemId;
    context.world.GameUi().hoveredItem = {};
    context.world.GameUi().field78abb28 = 0;
}

bool TheSlotTakesIt(Kernel::WorldState& world, Tables::ItemRecord record, std::size_t slot)
{
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    const Kernel::ActorState& hero = HeroOf(world);
    const ItemState& cursor = world.Cursor().item;
    // 0x5bee1a
    const std::uint8_t equipSlot = record.EquipmentSlot();
    const Tables::ItemCode right = Signed(own.equipment[RightHandSlot].id);
    const Tables::ItemCode left = Signed(own.equipment[LeftHandSlot].id);
    const Tables::ItemCode type = Signed(cursor.id);
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(hero.characterClass);
    const auto isBowOrCrossbow = [](Tables::ItemCode hand)
    { return hand >= FirstBow && hand < BowsEnd && hand != Arrows && hand != Bolts; };
    bool ok = true;
    bool skipToTheRequirements = false;
    if (equipSlot != slot && slot != LeftHandSlot && slot != SecondRingSlot)
        ok = false;
    else
    {
        // 0x5bee96
        ok = heroClass != Kernel::CharacterClass::DarkLord ||
             record.ClassRequirement(Tables::ItemClassColumn::DarkLord) != 0;
        bool failed = (slot == LeftHandSlot && equipSlot != NoEquipSlot && equipSlot != LeftHandSlot) ||
                      (slot == SecondRingSlot && equipSlot != FirstRingSlot && equipSlot != SecondRingSlot);
        if (!failed &&
            (heroClass == Kernel::CharacterClass::DarkLord || heroClass == Kernel::CharacterClass::DarkWizard) &&
            slot != RightHandSlot && equipSlot == NoEquipSlot)
            failed = true;
        if (failed)
            ok = false;
        else if (Tables::ItemCode{cursor.id} == Arrows && slot == LeftHandSlot)
        {
            ok = false;
            skipToTheRequirements = true;
        }
        else if (heroClass == Kernel::CharacterClass::Elf && slot != RightHandSlot && equipSlot == NoEquipSlot &&
                 (type < FirstBow || type > BowsEnd))
            ok = false;
        else if (Tables::ItemCode{cursor.id} != Arrows && Tables::ItemCode{cursor.id} != Bolts &&
                 heroClass != Kernel::CharacterClass::MagicGladiator && (slot == RightHandSlot || slot == LeftHandSlot))
        {
            if (isBowOrCrossbow(right))
                ok = false;
            else if (isBowOrCrossbow(left))
                ok = false;
        }
    }
    if (!skipToTheRequirements && InClosedRange(type, FirstPetForbidden, LastPetForbidden))
        ok = false;
    return ok;
}

bool MeetsTheRequirements(Kernel::WorldState& world, std::uint8_t equipSlot)
{
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    const ItemState& cursor = world.Cursor().item;
    // 0x5bef8a..0x5bf00f: the requirements against the own record, in words that wrap around.
    const auto sum = [](std::uint16_t a, std::uint16_t b) { return static_cast<std::uint16_t>(a + b); };
    if (cursor.requiredStrength > sum(own.word2a, own.strength) ||
        cursor.requiredAgility > sum(own.word2c, own.agility) || cursor.requiredEnergy > sum(own.word30, own.energy) ||
        cursor.requiredVitality > sum(own.word2e, own.vitality) ||
        cursor.requiredLeadership > sum(own.word36, own.leadership) || cursor.requiredLevel > own.level)
        return false;
    // 0x5bf013..0x5bf04a: 0x4221a0 copies the 20 bytes at 0x725a44 − type · 20 with any type, and only 0x1a5 looks at
    // them: 0x725a44 − 0x1a5 · 20 is 0x723960, 0x421db0's pet 0 (the raven), and +8 its level. The dword · 15 + 0xb9,
    // in 16 bits (the upper word does not reach), against the leadership (+0x20) without additions.
    if (Tables::ItemCode{cursor.id} == OldDarkRaven)
    {
        const auto required = static_cast<std::uint16_t>(
            (world.PetStats()[Kernel::RavenPetStats].level * RavenLeadershipPerLevel + RavenLeadershipBase) & 0xffffu);
        if (required > own.leadership)
            return false;
    }
    if (equipSlot >= FirstLevelCheckedSlot && equipSlot <= LastLevelCheckedSlot && cursor.requiredLevel > own.level)
        return false;
    return true;
}

bool TheMapForbidsIt(Kernel::WorldState& world, std::uint8_t equipSlot)
{
    const Kernel::ActorState& hero = HeroOf(world);
    const ItemState& cursor = world.Cursor().item;
    const Tables::ItemCode type = Signed(cursor.id);
    // 0x5bf084..0x5bf185: the map, Crywolf and the mount.
    const Maps::MapId map = world.CurrentMap();
    const bool horn = InClosedRange(type, HornOfUnilia, DarkHorseHorn) || Tables::ItemCode{cursor.id} == HornOfDoom;
    if (equipSlot == PetSlot && (map == AtlansMap || IsChaosCastle(map)) &&
        InClosedRange(type, HornOfUnilia, HornOfDinorant))
        return true;
    bool lookAtTheMount = false;
    if (equipSlot == PetSlot && map == IcarusMap)
    {
        if (Tables::ItemCode{cursor.id} == HornOfUnilia)
            return true;
        lookAtTheMount = true;
    }
    else if (IsChaosCastle(map))
        lookAtTheMount = false;
    else
        lookAtTheMount = true;
    // 0x5bf0f6..0x5bf112: 0x435a00 and the hero's 0x200000 in +0x7c.
    const bool crywolfLock = Protocol::Events::CrywolfIsReadyOrStarted(world.Crywolf().stage) &&
                             (hero.flags7c & CrywolfLockFlag) == CrywolfLockFlag;
    if (lookAtTheMount && !crywolfLock)
    {
        if (equipSlot == PetSlot && horn && hero.animation.action >= FirstRidingAction &&
            hero.animation.action <= LastRidingAction)
            return true;
    }
    else if ((equipSlot == PetSlot && horn) || (equipSlot == LeftHandSlot && Tables::ItemCode{cursor.id} == DarkRaven))
        return true;
    return false;
}

// 0x5bee04..0x5bf1db.
Core::Expected<bool, std::string> FitsTheSlot(const InventoryMoveContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    const ItemState& cursor = world.Cursor().item;
    const auto record = ItemRecordOf(context.services.items, cursor.id, "0x5bed9e");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const std::uint8_t equipSlot = record.Value().EquipmentSlot();
    bool ok = TheSlotTakesIt(world, record.Value(), slot);
    if (!MeetsTheRequirements(world, equipSlot))
        ok = false;
    if (TheMapForbidsIt(world, equipSlot))
        return false;
    // 0x5bf18c..0x5bf1db.
    if (!ok)
        return false;
    if (equipSlot == slot || (equipSlot == FirstRingSlot && slot == SecondRingSlot))
        return true;
    if (equipSlot != NoEquipSlot || slot != LeftHandSlot)
        return false;
    return record.Value().Width() < WideItem;
}

// 0x5df58b..0x5df6c8: the windows keep the item when the mouse is to their right.
bool WindowKeepsTheItem(const Kernel::WorldState& world, Ui::PanelRegistry& panels, const GroundDrop& drop)
{
    bool over = drop.inventoryOpen && drop.mouseX >= world.Hud().inventoryX;
    if (panels.IsOpen(Ui::NpcShopPanel) && drop.mouseX >= world.GameUi().npcWindowX)
        over = true;
    if (panels.IsOpen(Ui::WarehousePanel) && drop.mouseX >= world.GameUi().npcWindowX)
        over = true;
    if (panels.IsOpen(Ui::ChaosBoxPanel))
    {
        if (drop.mouseX >= world.GameUi().npcWindowX)
            over = true;
    }
    else if (panels.IsOpen(Ui::CastleSiegeListPanel) &&
             world.Panels().delegated.castleSiegeListMode == CastleSiegeListMode)
    {
        // 0x6689d0: the signed WORD mark and the published hero's guild master state.
        const Kernel::ActorState& hero = world.Hero();
        constexpr std::uint8_t GuildMaster = 0x80;
        if (std::bit_cast<std::int16_t>(hero.word1f2) >= 0 && hero.guildStatus == GuildMaster &&
            drop.mouseX >= world.GameUi().npcWindowX)
            over = true;
    }
    if (panels.IsOpen(Ui::TradePanel) && drop.mouseX >= world.Hud().tradeX)
        over = true;
    if (panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel))
        over = true;
    if (panels.IsOpen(Ui::TrainerPanel) && drop.mouseX >= world.GameUi().npcWindowX)
        over = true;
    return over;
}

// 0x5df6c8..0x5dfa52: the wizard's ring, with the own record open (3848 rand() when closing it with no accesses).
// Level 2 needs 80 and level 1 needs 40 ([0x7681eb0] + 0xe), with notice 923 (sprintf with the level) of type 1;
// level 3 is not dropped, with no notice. Returns whether it goes on.
Core::Expected<bool, std::string> CheckTheWizardsRing(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    const ItemState& cursor = world.Cursor().item;
    std::optional<std::int32_t> required;
    bool throws = true;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        if (Tables::ItemCode{cursor.id} == WizardsRing)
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

// 0x4379f0: [(first + level) · 8 + 0x6b8b10] is the minimum of row first + level − 1 of 0x6b8b18 (first is 0, or
// KalimaCount for classes 3 and 4). The map's level has four bits: level 0, and from 8 for classes 3 and 4 or 15 for
// the others, read .rdata floats before or after the table, which refuse the drop in 8 of those 9 cases. MuRet
// refuses it in all (07 Q-C1844). The other classes' levels 8 to 14 read the rows of 3 and 4, inside the table, as the
// original does.
std::optional<std::int32_t> TicketMinimumLevel(std::size_t firstRow, std::uint8_t mapLevel)
{
    const std::size_t row = firstRow + std::size_t{mapLevel};
    if (row == 0 || row > Tables::KalimaLevels.size())
        return std::nullopt;
    return Tables::KalimaLevels[row - 1].minimum;
}

Core::Expected<bool, std::string> CheckTheEntryTicket(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    if (Tables::ItemCode{world.Cursor().item.id} != EventTicket)
        return true;
    const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    constexpr std::size_t SpecialClassOffset = Tables::KalimaCount;
    constexpr Maps::MapId FirstEventMap = Maps::FirstKalimaMap;
    constexpr Maps::MapId LastEventMap = Maps::LastKalimaMap;
    constexpr Maps::MapId FinalEventMap = Maps::SeventhKalimaMap;
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(world.Hero().characterClass);
    const std::size_t offset =
        heroClass == Kernel::CharacterClass::MagicGladiator || heroClass == Kernel::CharacterClass::DarkLord
            ? SpecialClassOffset
            : 0;
    const std::int32_t level = world.OwnCharacter().level;
    const std::optional<std::int32_t> lowest = TicketMinimumLevel(offset, LevelOf(world.Cursor().item));
    if (!lowest || level < *lowest || (world.CurrentMap() >= FirstEventMap && world.CurrentMap() <= LastEventMap) ||
        world.CurrentMap() == FinalEventMap)
        return false;
    // 0x437a20(1), with the nested access: the close consumes no rand() while the caller's goes on.
    const Models::LogicalAccess nested(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    if (world.Hero().safeZone != 0)
    {
        if (auto shown = Message(context.services, 1238, Ui::ErrorMessage, "0x437b9b"); !shown.HasValue())
            return Core::Unexpected(shown.Error());
        return false;
    }
    const std::int32_t minimum = Tables::KalimaLevels[offset].minimum;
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
    const Protocol::Items::Drop thrown{.x = cell.Value()->x,
                                       .y = cell.Value()->y,
                                       .slot = static_cast<std::uint8_t>(context.world.Cursor().slot78a6758 & 0xff)};
    if (auto sent = context.services.sendDrop(thrown); !sent.HasValue())
        return sent;
    // 0x5e0685..0x5e069d.
    context.items.floor.pendingDrop = context.world.Cursor().slot78a6758;
    context.world.Mouse().updateTime = 0;
    context.world.Mouse().updateTimeMax = DropMouseUpdateTimeMax;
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
            const Core::PixelSize screen = resources.screen ? resources.screen() : Render::ReferenceScreen;
            return Chat::AddGameMessage(resources.world, Kernel::ChatOf(resources), *resources.textMeasure, screen, {},
                                        *text, type);
        },
        .sendItemMove = {},
        .texts = resources.texts,
        .chatLine = [&resources](std::string_view text, std::int32_t type) -> Core::Expected<void, std::string>
        {
            if (resources.textMeasure == nullptr)
                return Core::Unexpected(std::string("sin el medidor de los textos"));
            const Core::PixelSize screen = resources.screen ? resources.screen() : Render::ReferenceScreen;
            return Chat::AddGameMessage(resources.world, Kernel::ChatOf(resources), *resources.textMeasure, screen, {},
                                        text, type);
        },
        .helpers = resources.helperHooks};
}

Core::Expected<ItemFootprint, std::string> ItemFootprintOf(const Tables::ItemTable* items, std::uint16_t type,
                                                           std::string_view where)
{
    const auto record = ItemRecordOf(items, type, where);
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    return ItemFootprint{.width = record.Value().Width(), .height = record.Value().Height()};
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
    const Tables::ItemCode type = Signed(cursor.id);
    if (InClosedRange(type, FirstPotion, LastPotion))
        return true;
    if ((Tables::ItemCode{cursor.id} == Bolts || Tables::ItemCode{cursor.id} == Arrows) &&
        under.scalar1Low == cursor.scalar1Low)
        return true;
    return Tables::ItemCode{cursor.id} == StackedAlone || InClosedRange(type, FirstStackedBox, LastStackedBox);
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
    Kernel::ActorState& hero = HeroOf(world);
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        ItemState& item = world.OwnCharacter().equipment.at(place);
        if (item.id == Kernel::EmptyOwnItemId)
            return {};
        // 0x5bdbc5..0x5bdbd8: the raven of +0x430.
        if (place == LeftHandSlot && Tables::ItemCode{item.id} == DarkRaven)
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
        Kernel::TurnOffHelpersOf(world.Helpers(), world.HeroIndex());
        hero.pet.model = Kernel::EmptyOwnItemId;
        hero.pet.flags1b = 0;
    }
    return {};
}

Core::Expected<void, std::string> ReturnTheCursorItem(const InventoryMoveContext& context)
{
    if (context.world.Cursor().count <= 0)
        return {};
    // 0x5be166..0x5be18e: the type's width and height. From 0x5be191, by 0x78ab9b8's grid: the own trade grid and the
    // shop's (from the slot − 0x4c) have their branch; with the NPC shop's and the warehouse's or the chaos box
    // (0x5be25d.. and 0x5be324..) the copy returns to its footprint from [0x78a6758] (signed column and row, by 8).
    // With the others (the inventory, the other's in the trade, or none) it goes on at 0x5be4b4, where 0x449c80 does
    // the same with the trainer box and gives 0 with the others.
    const auto footprint =
        ItemFootprintOf(context.services.items, context.world.Cursor().item.id, "0x5be150 (0x5be183)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    Kernel::WorldState& world = context.world;
    const auto returned = [&]() -> Core::Expected<void, std::string>
    {
        switch (context.world.Cursor().grid)
        {
        case Kernel::CursorGrid::OwnTrade:
            return ReturnToAGrid(context.world.Trade().ownGrid, context.world.Cursor().slot78a6758,
                                 context.world.Cursor().item, footprint.Value(), "0x5be150 (0x5be205)");
        case Kernel::CursorGrid::PersonalShop:
            return ReturnToAGrid(world.Inventory().secondCells, context.world.Cursor().slot78a6758 - FirstSecondSlot,
                                 context.world.Cursor().item, footprint.Value(), "0x5be150 (0x5be459)");
        case Kernel::CursorGrid::NpcGrid:
        case Kernel::CursorGrid::ChaosBox:
        case Kernel::CursorGrid::TrainerBox:
            return ReturnToAGrid(OtherGridCells(context.world.NpcGrids(), context.world.Cursor().grid),
                                 context.world.Cursor().slot78a6758, context.world.Cursor().item, footprint.Value(),
                                 "0x5be150 (0x5be2d9)");
        default:
            return ReturnToTheSlot(context, footprint.Value());
        }
    }();
    if (!returned.HasValue())
        return returned;
    context.world.Cursor().count = 0;
    context.world.Cursor().item.occupied = 0;
    if (auto dressed = Dress(context.services, "0x5be150 (0x5bebea)"); !dressed.HasValue())
        return dressed;
    context.world.RequestSound(ItemMoveSound);
    return {};
}

Core::Expected<void, std::string> SendTheCursorItem(const InventoryMoveContext& context, std::uint8_t targetSlot,
                                                    std::uint8_t sourceFlag, std::uint8_t targetFlag)
{
    return SendTheCursorItemBetween(context, sourceFlag,
                                    static_cast<std::uint8_t>(context.world.Cursor().slot78a6758 & 0xff), targetFlag,
                                    targetSlot);
}

Core::Expected<void, std::string> SendTheCursorItemBetween(const InventoryMoveContext& context, std::uint8_t sourceGrid,
                                                           std::uint8_t sourceSlot, std::uint8_t targetGrid,
                                                           std::uint8_t targetSlot)
{
    if (context.world.GameUi().field78abb39 != 0)
        return {};
    context.world.GameUi().field78abb39 = 1;
    // The C3's padding and serial (0x40b0a0).
    context.random.Discard(2);
    const ItemState& cursor = context.world.Cursor().item;
    const auto byte = [](std::uint32_t value) { return static_cast<std::byte>(value & 0xffu); };
    const Protocol::Items::ItemMove move{
        .sourceFlag = sourceGrid,
        .sourceSlot = sourceSlot,
        .item = {byte(cursor.id), byte(cursor.scalar1Low), byte(cursor.durability), byte(cursor.flags1b),
                 byte(cursor.flags1c), byte((static_cast<std::uint32_t>(Number(Signed(cursor.id))) >> 5) & 0xf0u),
                 byte(0)},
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
    world.Mouse().pendingClick = false;
    const ItemState& hovered = world.Inventory().cells.at(cell);
    const std::int32_t topLeft = hovered.gridRow * Columns + hovered.gridColumn;
    auto source = CellAt(world.Inventory().cells, topLeft, "0x5c52b1");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(context.world.Cursor(), *source.Value(), topLeft + FirstGridSlot);
    if (auto removed = RemoveInventoryItem(context, topLeft + FirstGridSlot); !removed.HasValue())
        return removed;
    ForgetTheHoveredItem(context);
    return {};
}

Core::Expected<void, std::string> PickUpFromOtherGrid(const InventoryMoveContext& context, Kernel::CursorGrid grid,
                                                      std::size_t cell)
{
    const std::span<ItemState> cells = OtherGridCells(context.world.NpcGrids(), grid);
    context.world.Mouse().pendingClick = false;
    const ItemState& hovered = cells[cell];
    const std::int32_t topLeft = hovered.gridRow * Columns + hovered.gridColumn;
    auto source = CellAt(cells, topLeft, "0x5c52b1");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(context.world.Cursor(), *source.Value(), topLeft, grid);
    // 0x5c5348: 0x5bd750(slot, grid, 8) with a slot from 0 to 11 does not touch the equipment: it goes down the other
    // grids' branch.
    if (auto removed = RemoveFromTheGrid(context, cells, topLeft, "0x5bd750 (0x5bddf5)"); !removed.HasValue())
        return removed;
    ForgetTheHoveredItem(context);
    return {};
}

Core::Expected<void, std::string> PickUpFromTheTradeGrid(const InventoryMoveContext& context, std::size_t cell)
{
    context.world.Mouse().pendingClick = false;
    const std::span<ItemState> cells(context.world.Trade().ownGrid);
    if (cell >= cells.size())
        return Core::Unexpected(std::format("0x5c52b1: la casilla {} está fuera de la grilla del comercio", cell));
    const ItemState& hovered = cells[cell];
    // 0x5c5342..0x5c5348: 0x5bd750 with 0x5c4110's 8 columns, the same as RemoveFromTheGrid.
    static_assert(Kernel::TradeGridColumns == Columns);
    const std::int32_t topLeft = hovered.gridRow * Kernel::TradeGridColumns + hovered.gridColumn;
    auto source = CellAt(cells, topLeft, "0x5c52b1 (0x5c52cd)");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(context.world.Cursor(), *source.Value(), topLeft, Kernel::CursorGrid::OwnTrade);
    if (auto removed = RemoveFromTheGrid(context, cells, topLeft, "0x5bd750, la grilla de 0x78a92a8");
        !removed.HasValue())
        return removed;
    ForgetTheHoveredItem(context);
    return {};
}

Core::Expected<void, std::string> PickUpForTheShop(const InventoryMoveContext& context, std::int32_t slot,
                                                   Kernel::CursorGrid grid)
{
    Kernel::WorldState& world = context.world;
    world.Mouse().pendingClick = false;
    // 0x5c5200..0x5c5213: the copy of the cell of 0x5c4110's grid (the shop's or the inventory's).
    auto source = slot >= FirstSecondSlot
                      ? CellAt(world.Inventory().secondCells, slot - FirstSecondSlot, "0x5c5110 (0x5c520b)")
                      : CellAt(world.Inventory().cells, slot - FirstGridSlot, "0x5c5110 (0x5c51c9)");
    if (!source.HasValue())
        return Core::Unexpected(source.Error());
    TakeIntoTheCursor(context.world.Cursor(), *source.Value(), slot, grid);
    // 0x5c5219..0x5c521f: 0x5bd750(slot, 0x78a9bb0, columns), which picks the grid by the slot.
    return RemoveInventoryItem(context, slot);
}

Core::Expected<void, std::string> PickUpFromTheEquipment(const InventoryMoveContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    ItemState& item = world.OwnCharacter().equipment.at(slot);
    if (world.Panels().repairMode != 0)
        return Core::Unexpected(
            std::format("0x5c2dd5: el caller debe reparar el {:#x} del lugar {} antes de levantarlo", item.id, slot));
    world.Mouse().pendingClick = false;
    const Tables::ItemCode type = Signed(item.id);
    const auto isWingOrCape = [](Tables::ItemCode id)
    { return InClosedRange(id, FirstWing, LastWing) || id == CapeOfLord; };
    if (world.CurrentMap() == IcarusMap)
    {
        // 0x5c2c90..0x5c2d0a: in Icarus, with only one thing that flies, that one is not taken off.
        const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        std::int32_t swimming = isWingOrCape(Signed(own.equipment[WingSlot].id)) ? 1 : 0;
        const Tables::ItemCode pet{own.equipment[PetSlot].id};
        if (pet == GuardianAngel || pet == Imp || pet == HornOfDinorant || pet == DarkHorseHorn)
            ++swimming;
        if (swimming <= 1 && (isWingOrCape(type) || Tables::ItemCode{item.id} == HornOfDinorant ||
                              Tables::ItemCode{item.id} == DarkHorseHorn))
            return {};
    }
    else if (IsChaosCastle(world.CurrentMap()) && InClosedRange(type, HornOfUnilia, DarkRaven))
        return {};
    // 0x5c2d2b..0x5c2d5c: +0x3c stays as it was.
    TakeIntoTheCursor(context.world.Cursor(), item, static_cast<std::int32_t>(slot));
    item.id = Kernel::EmptyOwnItemId;
    item.scalar1Low = 0;
    item.flags1b = 0;
    item.flags1c = 0;
    if (auto dressed = Dress(context.services, "0x5c2d62"); !dressed.HasValue())
        return dressed;
    world.GameUi().hoveredItem = {};
    context.items.hoveredCopy.id = Kernel::EmptyOwnItemId;
    world.GameUi().field78abb28 = 0;
    world.GameUi().field78abb2c = static_cast<std::int32_t>(slot) + FirstGridSlot;
    world.RequestSound(ItemMoveSound);
    if (slot == PetSlot)
        Kernel::TurnOffHelpersOf(world.Helpers(), world.HeroIndex());
    else if (slot == LeftHandSlot && Tables::ItemCode{world.Cursor().item.id} == DarkRaven)
        HeroOf(world).darkSpirit.reset();
    return {};
}

Core::Expected<void, std::string> MoveTheLeftWeaponToTheRight(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    {
        // 0x59bd3e..0x59bf17: opens the own record and closes it with its count (3848 rand() with no other accesses).
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        ItemState& left = world.OwnCharacter().equipment[LeftHandSlot];
        world.Cursor().item = left;
        world.Cursor().count = static_cast<std::int32_t>(left.occupied);
        left.id = Kernel::EmptyOwnItemId;
        left.scalar1Low = 0;
    }
    if (auto dressed = Dress(context.services, "0x59bf23"); !dressed.HasValue())
        return dressed;
    // 0x59bf28..0x59bf50.
    world.Cursor().grid = Kernel::CursorGrid::Inventory;
    world.Cursor().slot78a6758 = static_cast<std::int32_t>(LeftHandSlot);
    context.items.moveTarget = 0;
    if (world.GameUi().field78abb39 != 0)
        return {};
    return SendTheCursorItem(context, static_cast<std::uint8_t>(RightHandSlot));
}

Core::Expected<bool, std::string> CheckTheArrows(const InventoryMoveContext& context)
{
    Kernel::WorldState& world = context.world;
    Tables::ItemCode right = EmptyHand;
    Tables::ItemCode left = EmptyHand;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        right = Signed(world.OwnCharacter().equipment[RightHandSlot].id);
        left = Signed(world.OwnCharacter().equipment[LeftHandSlot].id);
    }
    // 0x561d27..0x561d59: 0x811 is not a crossbow here (it is in 0x561840).
    const bool crossbow = IsCrossbowCode(right);
    std::size_t ammunitionSlot = 0;
    Tables::ItemCode ammunition{};
    Tables::ItemCode wanted{};
    if (crossbow)
    {
        ammunitionSlot = LeftHandSlot;
        ammunition = left;
        wanted = Bolts;
    }
    else if (IsBowCode(left))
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
    const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    if (ammunition == wanted && world.OwnCharacter().equipment[ammunitionSlot].durability != 0)
        return true;
    if (auto arrows = UpdateTheArrows(context); !arrows.HasValue())
        return Core::Unexpected(arrows.Error());
    return false;
}

void HoverTheEquipment(const InventoryMoveContext& context, std::size_t slot, std::int32_t left, std::int32_t top,
                       float width)
{
    Kernel::WorldState& world = context.world;
    const Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    ItemState& item = world.OwnCharacter().equipment.at(slot);
    // 0x5c35bf..0x5c38ba: +0x26 against the strength (Q-C475), +0x20, +0x22 and +0x1e. The two accesses it opens inside
    // nest in 0x5bec50's and draw no rand().
    const auto strength = static_cast<std::uint16_t>(own.word2a + own.strength);
    const auto agility = static_cast<std::uint16_t>(own.word2c + own.agility);
    const auto energy = static_cast<std::uint16_t>(own.word30 + own.energy);
    const bool missing = item.requiredLeadership > strength || item.requiredAgility > agility ||
                         item.requiredEnergy > energy || item.requiredStrength > strength;
    item.warning = missing ? RefusedMark : FitsMark;
    world.GameUi().hoveredItem = Ui::HoveredItem{.place = Ui::HoveredItem::Place::Equipment, .index = slot};
    world.GameUi().field78aba27 = 0;
    context.items.hoveredCopy = item;
    world.GameUi().field78abb28 = 0;
    world.GameUi().field78abb2c = static_cast<std::int32_t>(slot);
    // 0x5c3acc..0x5c3ae3: _ftol of the width, / 2 signed.
    world.GameUi().skillTooltipX = left + Math::FtolLow(static_cast<double>(width)) / 2;
    world.GameUi().skillTooltipY = top;
    // The equipment is the character window's, on the right canvas (ADR 0031).
    world.GameUi().tooltipCanvas = Render::Canvas::Right;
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
    const auto source = static_cast<std::uint8_t>(context.world.Cursor().slot78a6758 & 0xff);
    const auto target = static_cast<std::uint8_t>(context.items.moveTarget & 0xff);
    switch (context.world.Cursor().grid)
    {
    case Kernel::CursorGrid::NpcGrid:
    {
        Kernel::WarehouseLock& lock = context.world.WarehouseLock();
        if (lock.locked != 0 && lock.field78abb1c == 0)
        {
            lock.pendingMove = Kernel::PendingWarehouseMove{.slot = WarehouseMoveGrid,
                                                            .second = context.world.Cursor().slot78a6758,
                                                            .third = InventoryMoveGrid,
                                                            .fourth = context.items.moveTarget};
            ShuffleTheKeypad(context.random, lock.keypad);
            context.world.GameUi().field78abb20 = 1;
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
        if (context.world.Trade().ownOk == 0)
            context.world.Trade().okWait = Kernel::TradeOkWait;
        return SendTheCursorItemBetween(context, TradeGridFlag, source, InventoryGridFlag, target);
    }
}
} // namespace

Core::Expected<void, std::string> DropOnTheEquipment(const InventoryMoveContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    const auto fits = FitsTheSlot(context, slot);
    if (!fits.HasValue())
        return Core::Unexpected(fits.Error());
    ItemState& place = world.OwnCharacter().equipment.at(slot);
    if (!fits.Value())
    {
        // 0x5bf0ba..0x5bf0e7.
        place.warning = RefusedMark;
        if (!world.Mouse().pendingClick)
            return {};
        world.Mouse().pendingClick = false;
        if (world.GameUi().field78abb39 != 0)
            return {};
        return ReturnTheCursorItem(context);
    }
    // 0x5bf1e1..0x5bf294.
    place.warning = FitsMark;
    if (!world.Mouse().pendingClick)
        return {};
    world.GameUi().field78abaac = 1;
    world.Mouse().pendingClick = false;
    context.items.moveTarget = static_cast<std::int32_t>(slot);
    const ItemState& cursor = world.Cursor().item;
    const Tables::ItemCode type = Signed(cursor.id);
    const bool weapon = (type >= FirstOneHanded && type < OneHandedEnd) || (type >= FirstStaff && type < StavesEnd);
    if (slot == LeftHandSlot && weapon && world.OwnCharacter().equipment[RightHandSlot].id == Kernel::EmptyOwnItemId)
        context.items.moveTarget = 0;
    if (world.Cursor().grid != Kernel::CursorGrid::Inventory)
        return DropFromOtherGridOnTheEquipment(context);
    const auto record = ItemRecordOf(context.services.items, cursor.id, "0x5bf248");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const Kernel::ActorState& hero = HeroOf(world);
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(hero.characterClass);
    if (record.Value().EquipmentSlot() == PetSlot && Tables::ItemCode{cursor.id} == HornOfDoom &&
        heroClass != Kernel::CharacterClass::MagicGladiator && heroClass != Kernel::CharacterClass::DarkLord &&
        (hero.characterClass & ClassUpperMask) == 0)
    {
        if (auto warned = Message(context.services, FenrirText, Ui::ErrorMessage, "0x5bf279"); !warned.HasValue())
            return warned;
    }
    if (world.GameUi().field78abb39 != 0)
        return {};
    return SendTheCursorItem(context, static_cast<std::uint8_t>(context.items.moveTarget & 0xff));
}

namespace
{
// 0x5d82a8..0x5d8cd3: the cursor's jewel on `under`, the item of the cell under the mouse (a copy, with its source's
// column and row). The target is its source + 12; the jewel's slot, [0x78a6758].
Core::Expected<void, std::string> UseTheJewel(const InventoryMoveContext& context, const GridDrop& drop,
                                              const ItemState& under)
{
    const Tables::ItemCode jewel{context.world.Cursor().item.id};
    const Tables::ItemCode type = Signed(under.id);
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
            context.world.DialogBox().jewelCell = context.world.Cursor().slot78a6758 - FirstGridSlot;
            context.world.DialogBox().jewelTarget = target;
            return Ui::OpenTextDialog(context.world.DialogBox(), context.world.Dialogs(), context.services.texts, 1,
                                      BlessDialogText, BlessDialog);
        }
    }
    else if (jewel == JewelOfSoul && level >= SoulLevelEnd)
        accepted = false;
    if (!accepted)
        return {};
    // 0x5d837f..0x5d8398: the target goes into 0x77f3cc8 before the queries.
    context.items.moveTarget = target;
    if (drop.panels == nullptr)
        return Core::Unexpected(std::string("0x5d838c: las consultas de 0x659290 sin las ventanas"));
    return UseInventoryItemOn(
        context, *drop.panels,
        InventoryUse{.slot = context.world.Cursor().slot78a6758, .target = target, .where = "0x5d83d7"});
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
    if (context.world.GameUi().field78abb39 == 0)
    {
        if (auto sent =
                SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff), TradeGridFlag, InventoryGridFlag);
            !sent.HasValue())
            return Core::Unexpected(sent.Error());
    }
    if (context.world.Trade().ownOk == 0)
        context.world.Trade().okWait = Kernel::TradeOkWait;
    return true;
}

// 0x5cc2cf..0x5cd67f: from the personal shop (0x78ab0b8) to the inventory slot `target`. Outside the own one,
// nothing; with it open, the C1 04 3F 03 in C3 (0x5cc2f7); with the lock released, the 24 from grid 4 to 0
// (0x5cc818).
Core::Expected<bool, std::string> FromTheShopGrid(const InventoryMoveContext& context, std::int32_t target)
{
    const Kernel::PersonalShopState& shops = context.world.PersonalShop();
    if (shops.mode != Kernel::OwnShopView)
        return true;
    if (shops.ownOpen != 0)
    {
        if (auto closed = CloseTheOwnShop(context, "0x5cc2f7"); !closed.HasValue())
            return Core::Unexpected(closed.Error());
    }
    if (context.world.GameUi().field78abb39 != 0)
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
    const bool jewel = Tables::ItemCode{cursor.id} == JewelOfBless || Tables::ItemCode{cursor.id} == JewelOfSoul ||
                       Tables::ItemCode{cursor.id} == JewelOfLife || Tables::ItemCode{cursor.id} == JewelOfCreation;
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

struct DropPlace
{
    ItemFootprint footprint;
    GridCell cell;
};

// The cursor item's footprint and the cell under the mouse (or under the automatic move's); none when the cell is
// negative.
template <typename Drop>
Core::Expected<std::optional<DropPlace>, std::string> PlaceUnderTheMouse(const InventoryMoveContext& context,
                                                                         const Drop& drop)
{
    Kernel::WorldState& world = context.world;
    const auto footprint = ItemFootprintOf(context.services.items, world.Cursor().item.id, "0x5ca250 (0x5ca295)");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    const GridCell cell = CellUnderTheMouse(world.GameUi().automaticMove ? world.GameUi().automaticMouseX : drop.mouseX,
                                            world.GameUi().automaticMove ? world.GameUi().automaticMouseY : drop.mouseY,
                                            drop.left, drop.top, footprint.Value());
    if (cell.column < 0 || cell.row < 0)
        return std::optional<DropPlace>{};
    return std::optional<DropPlace>{DropPlace{.footprint = footprint.Value(), .cell = cell}};
}

// 0x5d825b..0x5d82a2: with the jewel mark, the inventory grid (the last argument at 0), the inventory open and Bless,
// Soul or Life, it goes on the item; otherwise 0x5d8cd7 gives false. From 0x5d8cd3 (with 0x7d368a1 at 0) it gives
// true.
Core::Expected<bool, std::string> UseTheJewelOnTheCell(const InventoryMoveContext& context, const GridDrop& drop,
                                                       std::span<ItemState> cells, std::int32_t index, bool jewelMark)
{
    const ItemState& cursor = context.world.Cursor().item;
    if (!jewelMark || !drop.inventoryOpen ||
        (Tables::ItemCode{cursor.id} != JewelOfBless && Tables::ItemCode{cursor.id} != JewelOfSoul &&
         Tables::ItemCode{cursor.id} != JewelOfLife))
        return false;
    auto under = CellAt(cells, index, "0x5d82b8");
    if (!under.HasValue())
        return Core::Unexpected(under.Error());
    if (auto jeweled = UseTheJewel(context, drop, *under.Value()); !jeweled.HasValue())
        return Core::Unexpected(jeweled.Error());
    return true;
}

Core::Expected<bool, std::string> FromTheWarehouse(const InventoryMoveContext& context, std::int32_t target)
{
    Kernel::WorldState& world = context.world;
    // 0x5cb386..0x5cb455: with the warehouse lock (0x6c932f) and without 0x78abb1c, the move waits for the password
    // (2, [0x78a6758], 0 and the target), the keypad is shuffled, 0x78abb20 at 1 and what was typed at 0.
    Kernel::WarehouseLock& lock = world.WarehouseLock();
    if (lock.locked != 0 && lock.field78abb1c == 0)
    {
        lock.pendingMove = Kernel::PendingWarehouseMove{.slot = WarehouseMoveGrid,
                                                        .second = world.Cursor().slot78a6758,
                                                        .third = InventoryMoveGrid,
                                                        .fourth = target};
        ShuffleTheKeypad(context.random, lock.keypad);
        world.GameUi().field78abb20 = 1;
        lock.typedNumber = {};
        return true;
    }
    // 0x5cb45a..0x5cc2ca: the 24 from the warehouse to the inventory.
    if (auto sent = SendTheCursorItemBetween(context, WarehouseMoveGrid,
                                             static_cast<std::uint8_t>(world.Cursor().slot78a6758 & 0xff),
                                             InventoryMoveGrid, static_cast<std::uint8_t>(target & 0xff));
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> FromTheBox(const InventoryMoveContext& context, std::uint8_t box, std::int32_t target)
{
    if (auto sent =
            SendTheCursorItemBetween(context, box, static_cast<std::uint8_t>(context.world.Cursor().slot78a6758 & 0xff),
                                     InventoryMoveGrid, static_cast<std::uint8_t>(target & 0xff));
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

// 0x5ca4b3..0x5ca54a: to another slot, or to the same one with something that stacks.
Core::Expected<bool, std::string> WithinTheInventory(const InventoryMoveContext& context, std::span<ItemState> cells,
                                                     std::int32_t target)
{
    Kernel::WorldState& world = context.world;
    const ItemState& cursor = world.Cursor().item;
    bool moves = world.Cursor().slot78a6758 != target;
    auto under = CellAt(cells, target - FirstGridSlot, "0x5ca4cf");
    if (!under.HasValue())
        return Core::Unexpected(under.Error());
    const ItemState& there = *under.Value();
    bool direct = false;
    if (there.id == cursor.id)
    {
        const Tables::ItemCode type = Signed(cursor.id);
        if (InClosedRange(type, FirstPotion, LastPotion))
            moves = true;
        if ((Tables::ItemCode{cursor.id} == Bolts || Tables::ItemCode{cursor.id} == Arrows) &&
            there.scalar1Low == cursor.scalar1Low)
            moves = true;
        direct = Tables::ItemCode{cursor.id} == StackedAlone;
    }
    if (!direct && !moves)
    {
        if (auto returned = ReturnTheCursorItem(context); !returned.HasValue())
            return Core::Unexpected(returned.Error());
        return true;
    }
    if (world.GameUi().field78abb39 != 0)
        return true;
    if (auto sent = SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff)); !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> MoveToTheInventory(const InventoryMoveContext& context, std::span<ItemState> cells,
                                                     std::int32_t target)
{
    const Kernel::CursorGrid grid = context.world.Cursor().grid;
    if (grid == Kernel::CursorGrid::NpcGrid)
        return FromTheWarehouse(context, target);
    // 0x5cd684..0x5ce4f9: the 24 from the chaos box to the inventory.
    if (grid == Kernel::CursorGrid::ChaosBox)
        return FromTheBox(context, ChaosBoxMoveGrid, target);
    // 0x5ce4fe..0x5ce516: 0x449d50, the 24 from the trainer box to the inventory (0x449d80(5, slot, 0, target)).
    if (grid == Kernel::CursorGrid::TrainerBox)
        return FromTheBox(context, TrainerBoxMoveGrid, target);
    if (grid == Kernel::CursorGrid::OwnTrade)
        return FromTheTradeGrid(context, target);
    if (grid == Kernel::CursorGrid::PersonalShop)
        return FromTheShopGrid(context, target);
    if (grid != Kernel::CursorGrid::Inventory)
        return Core::Unexpected(std::string("0x5cb37a: el ítem de la grilla del otro en el comercio (0x78a5a20), que "
                                            "MuRet no levanta, al inventario"));
    return WithinTheInventory(context, cells, target);
}

bool TheGridAllows(Kernel::WorldState& world, Kernel::CursorGrid grid, const ItemState& cursor)
{
    // 0x5ca31d..0x5ca337: with the mix not at 0 and the Castle Siege list closed, [ebp − 0x2d] at 0 without 0x5c9b40:
    // it does not fit and the footprint stays marked (Q-C921).
    if (grid == Kernel::CursorGrid::ChaosBox)
        return world.NpcGrids().chaosMixState == 0 || world.Panels().delegated.castleSiegeList != 0;
    if (world.Panels().delegated.trainer == TrainerWithBox && grid == Kernel::CursorGrid::TrainerBox)
        return std::ranges::find(TrainerBoxItems, Tables::ItemCode{cursor.id}) != TrainerBoxItems.end();
    return true;
}

// 0x5cf3a5..0x5cf40b (07 Q-C963). At 0x5cf3b5 a JMP (eb 12) skips the comparison with 0x1c15 and what followed it: the
// 0x1c15 passes (*static*).
bool StaysOutOfTheTrade(const ItemState& cursor)
{
    const Tables::ItemCode type = Signed(cursor.id);
    if (InClosedRange(type, FirstUntradable, LastUntradable) || Tables::ItemCode{cursor.id} == Untradable1a13 ||
        Tables::ItemCode{cursor.id} == WizardsRing)
        return true;
    return Tables::ItemCode{cursor.id} == Untradable1c0b &&
           (cursor.scalar1Low & UntradableLevelBits) == UntradableLevel;
}
} // namespace

Core::Expected<bool, std::string> DropOnTheInventoryGrid(const InventoryMoveContext& context, const GridDrop& drop)
{
    Kernel::WorldState& world = context.world;
    const ItemState& cursor = world.Cursor().item;
    const auto place = PlaceUnderTheMouse(context, drop);
    if (!place.HasValue())
        return Core::Unexpected(place.Error());
    if (!place.Value())
        return false;
    const auto [footprint, cell] = *place.Value();
    const AutomaticMoveReset reset{world.GameUi().automaticMove};
    // 0x5ca339..0x5ca364: with 0x724580 at 3, 0x44acd0 lets any grid other than the trainer's through.
    std::span<ItemState> cells(world.Inventory().cells);
    const bool fits = ItemFitsInTheGrid(cursor, cells, Columns, Rows, cell, footprint);
    const bool jewelMark = MarkTheFootprint(cursor, cells, Rows, cell, footprint, fits);
    // 0x5ca456..0x5ca46c: the click or the warehouse's automatic move.
    if (!world.Mouse().pendingClick && !world.GameUi().automaticMove)
        return fits;
    if (!fits)
        return UseTheJewelOnTheCell(context, drop, cells, cell.row * Columns + cell.column, jewelMark);
    if (!drop.inventoryOpen)
        return true;
    const std::int32_t target = cell.row * Columns + cell.column + FirstGridSlot;
    context.items.moveTarget = target;
    return MoveToTheInventory(context, cells, target);
}

Core::Expected<bool, std::string> DropOnOtherGrid(const InventoryMoveContext& context, const OtherGridDrop& drop)
{
    Kernel::WorldState& world = context.world;
    const bool chaosBox = drop.grid == Kernel::CursorGrid::ChaosBox;
    const bool trainerBox = drop.grid == Kernel::CursorGrid::TrainerBox;
    const std::span<ItemState> cells = OtherGridCells(world.NpcGrids(), drop.grid);
    const std::int32_t rows = chaosBox || trainerBox
                                  ? Kernel::ChaosBoxRows
                                  : static_cast<std::int32_t>(Kernel::NpcGridCellCount) / Kernel::NpcGridColumns;
    const std::uint8_t kind = chaosBox ? ChaosBoxMoveGrid : (trainerBox ? TrainerBoxMoveGrid : WarehouseMoveGrid);
    const ItemState& cursor = world.Cursor().item;
    const auto place = PlaceUnderTheMouse(context, drop);
    if (!place.HasValue())
        return Core::Unexpected(place.Error());
    if (!place.Value())
        return false;
    const auto [footprint, cell] = *place.Value();
    const AutomaticMoveReset reset{world.GameUi().automaticMove};
    // 0x5ca314..0x5ca364: with 0x724580 at 3, 0x44acd0 with a grid other than the chaos box; if it does not allow it,
    // no 0x5c9b40.
    const bool fits = TheGridAllows(world, drop.grid, cursor) &&
                      ItemFitsInTheGrid(cursor, cells, Kernel::NpcGridColumns, rows, cell, footprint);
    // 0x5ca385..0x5ca453: the footprint marks inside the grid.
    static_assert(Kernel::NpcGridColumns == Columns);
    static_cast<void>(MarkTheFootprint(cursor, cells, rows, cell, footprint, fits));
    // 0x5ca456..0x5ca471: without the click, or without fitting (the jewel on an item is only for type 0, 0x5d8266).
    if (!world.Mouse().pendingClick && !world.GameUi().automaticMove)
        return fits;
    if (!fits)
        return false;
    // 0x5cf3a5..0x5cf40b.
    const Tables::ItemCode type = Signed(cursor.id);
    if (InClosedRange(type, FirstUnmovedTicket, LastUnmovedTicket) || Tables::ItemCode{cursor.id} == FirstUnmovedOrb ||
        Tables::ItemCode{cursor.id} == SecondUnmovedOrb ||
        (Tables::ItemCode{cursor.id} == UnmovedAtThirteen && (cursor.scalar1Low & LevelBits) == ThirteenBits))
        return true;
    // 0x5d1665..0x5d167c and 0x5d3342..0x5d3359: the target without the 12.
    const std::int32_t target = cell.row * Kernel::NpcGridColumns + cell.column;
    context.items.moveTarget = target;
    const std::uint8_t source = world.Cursor().grid == Kernel::CursorGrid::Inventory ? InventoryMoveGrid : kind;
    if (auto sent =
            SendTheCursorItemBetween(context, source, static_cast<std::uint8_t>(world.Cursor().slot78a6758 & 0xff),
                                     kind, static_cast<std::uint8_t>(target & 0xff));
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> DropOnTheTradeGrid(const InventoryMoveContext& context, const GridDrop& drop)
{
    Kernel::WorldState& world = context.world;
    const ItemState& cursor = world.Cursor().item;
    const auto place = PlaceUnderTheMouse(context, drop);
    if (!place.HasValue())
        return Core::Unexpected(place.Error());
    if (!place.Value())
        return false;
    const auto [footprint, cell] = *place.Value();
    const AutomaticMoveReset reset{world.GameUi().automaticMove};
    // 0x5ca339..0x5ca364: with 0x724580 at 3, 0x44acd0 lets any grid other than the trainer's through.
    // 0x5c9b40 with 0x78a92a8 (0x5c9c5c): no stacking.
    const std::span<ItemState> cells(world.Trade().ownGrid);
    const bool fits = TheFootprintIsEmpty(cells, Kernel::TradeGridColumns, Kernel::TradeGridRows, cell, footprint);
    static_cast<void>(MarkTheFootprint(cursor, cells, Kernel::TradeGridRows, cell, footprint, fits));
    // 0x5ca456..0x5ca46c: the click or the warehouse's automatic move.
    if (!world.Mouse().pendingClick && !world.GameUi().automaticMove)
        return fits;
    // 0x5d825b: the jewel on an item is only for the inventory (the last argument at 0); 0x5d8cd7 gives false.
    if (!fits)
        return false;
    if (StaysOutOfTheTrade(cursor))
        return true;
    // 0x5cf41a..0x5cf42c: the target, without the 12.
    const std::int32_t target = cell.row * Kernel::TradeGridColumns + cell.column;
    context.items.moveTarget = target;
    const auto targetSlot = static_cast<std::uint8_t>(target & 0xff);
    if (world.Cursor().grid == Kernel::CursorGrid::Inventory)
    {
        // 0x5cf438..0x5cf94a: the own OK at 0 and the C1 04 3C 00 in C3, before checking the lock.
        world.Trade().ownOk = 0;
        context.random.Discard(2);
        if (!context.services.sendGamePacket)
            return Core::Unexpected(std::string("0x5cf438: el C1 04 3C sin la sesión"));
        context.services.sendGamePacket(Protocol::Social::WriteTradeOkButton(0));
        if (world.GameUi().field78abb39 != 0)
            return true;
        if (auto sent = SendTheCursorItem(context, targetSlot, InventoryGridFlag, TradeGridFlag); !sent.HasValue())
            return Core::Unexpected(sent.Error());
        return true;
    }
    // 0x5d07fa..0x5d1657: from the same grid (or another with no branch of its own), only the lock and the 24 from grid
    // 1 to 1.
    if (world.GameUi().field78abb39 != 0)
        return true;
    if (auto sent = SendTheCursorItem(context, targetSlot, TradeGridFlag, TradeGridFlag); !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<bool, std::string> DropOnTheShopGrid(const InventoryMoveContext& context, const GridDrop& drop,
                                                    PriceDialogOpener openThePriceDialog)
{
    Kernel::WorldState& world = context.world;
    const ItemState& cursor = world.Cursor().item;
    const auto place = PlaceUnderTheMouse(context, drop);
    if (!place.HasValue())
        return Core::Unexpected(place.Error());
    if (!place.Value())
        return false;
    const auto [footprint, cell] = *place.Value();
    const AutomaticMoveReset reset{world.GameUi().automaticMove};
    // 0x5ca339..0x5ca364: with 0x724580 at 3, 0x44acd0 lets any grid other than the trainer's through.
    // 0x5c9b40 with 0x78ab0b8: no stacking.
    const std::span<ItemState> cells(world.Inventory().secondCells);
    const bool fits = TheFootprintIsEmpty(cells, ShopGridColumns, ShopGridRows, cell, footprint);
    static_cast<void>(MarkTheFootprint(cursor, cells, ShopGridRows, cell, footprint, fits));
    if (!world.Mouse().pendingClick && !world.GameUi().automaticMove)
        return fits;
    // 0x5d825b: the jewel on an item is only for the inventory; 0x5d8cd7 gives false.
    if (!fits)
        return false;
    // 0x5cf3a5..0x5cf40b, as in the trade (07 Q-C963).
    if (StaysOutOfTheTrade(cursor))
        return true;
    // 0x5d504f..0x5d5063: the target, from 0x4c.
    const std::int32_t target = cell.row * ShopGridColumns + cell.column + FirstSecondSlot;
    context.items.moveTarget = target;
    Kernel::PersonalShopState& shops = world.PersonalShop();
    if (world.Cursor().grid == Kernel::CursorGrid::Inventory)
    {
        // 0x5d506b..0x5d5093: with the own one, the cursor item to the dialogs' item and the price dialog.
        if (shops.mode != Kernel::OwnShopView)
            return true;
        context.items.dialogItem = cursor;
        if (openThePriceDialog == nullptr)
            return Core::Unexpected(std::string("0x5d5093: 0x5eba70 sin la tienda que lo presta"));
        openThePriceDialog(world);
        return true;
    }
    // 0x5d5098..0x5d509e and 0x5d64c3: to the same slot, 0x5be150.
    if (world.Cursor().slot78a6758 == target)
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
    if (world.GameUi().field78abb39 != 0)
        return true;
    if (auto sent = SendTheCursorItem(context, static_cast<std::uint8_t>(target & 0xff), ShopGridFlag, ShopGridFlag);
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return true;
}

Core::Expected<void, std::string> DropOnTheGround(const InventoryMoveContext& context, const GroundDrop& drop)
{
    const ItemState& cursor = context.world.Cursor().item;
    const Tables::ItemCode type = Signed(cursor.id);
    const std::uint32_t level = LevelOf(cursor);
    // 0x5df449..0x5df544: the pets, the jewels, the wings, Dark Horse, Dark Raven, Cape of Lord, +0x1c % 4 at 1 or 2,
    // the eight loose ones, a level over 4 below the wings and +0x1b & 0x3f.
    const std::uint32_t kind = cursor.flags1c % 4u;
    const bool kept = InClosedRange(type, GuardianAngel, HornOfDinorant) ||
                      Tables::ItemCode{cursor.id} == JewelOfBless || Tables::ItemCode{cursor.id} == JewelOfSoul ||
                      Tables::ItemCode{cursor.id} == JewelOfLife || Tables::ItemCode{cursor.id} == JewelOfCreation ||
                      InClosedRange(type, FirstWing, LastWing) || Tables::ItemCode{cursor.id} == DarkHorseHorn ||
                      Tables::ItemCode{cursor.id} == DarkRaven || Tables::ItemCode{cursor.id} == CapeOfLord ||
                      kind == 1 || kind == 2 ||
                      std::ranges::find(KeptOnTheGround, Tables::ItemCode{cursor.id}) != KeptOnTheGround.end() ||
                      (level > MaxDroppedLevel && type < FirstWing) || (cursor.flags1b & Kernel::ExcellentBits) != 0;
    if (kept)
    {
        if (auto warned = Message(context.services, KeptText, Ui::ErrorMessage, "0x5e0701 (0x5e06f5)");
            !warned.HasValue())
            return warned;
        return ReturnTheCursorItem(context);
    }
    if (InClosedRange(type, FirstStackedBox, LastBox))
    {
        if (auto warned = Message(context.services, BoxText, Ui::ErrorMessage, "0x5e0701 (0x5df556)");
            !warned.HasValue())
            return warned;
        return ReturnTheCursorItem(context);
    }
    // 0x5df567..0x5df585 → 0x5e06b6: the jewel bundles and the Jewel of Guardian. With the inventory open and the mouse
    // to its right, only 0x5be150; otherwise, the same notice 269 first.
    if (Tables::ItemCode{cursor.id} == BlessBundle || Tables::ItemCode{cursor.id} == SoulBundle ||
        Tables::ItemCode{cursor.id} == JewelOfGuardian)
    {
        if (!drop.inventoryOpen || drop.mouseX <= context.world.Hud().inventoryX)
        {
            if (auto warned = Message(context.services, KeptText, Ui::ErrorMessage, "0x5e0701 (0x5e06d9)");
                !warned.HasValue())
                return warned;
        }
        return ReturnTheCursorItem(context);
    }
    return ThrowToTheGround(context, drop);
}

void ApplyShortDropResult(const Protocol::Items::ShortDropResult& result, ItemsState& items, Kernel::WorldState& world)
{
    if (result.result && *result.result != Protocol::Items::DropRejected)
    {
        // 0x4d13c7.
        world.Cursor().count = 0;
        world.Cursor().item.occupied = 0;
    }
    // 0x4d13d1 and 0x4d13e5.
    items.floor.pendingDrop = -1;
}
} // namespace Client::Items
