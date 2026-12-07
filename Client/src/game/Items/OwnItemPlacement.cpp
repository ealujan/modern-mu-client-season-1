#include "Items/OwnItemPlacement.h"

#include "Actors/In/ActionReply.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Kernel/PetStats.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemRecord.h"
#include "Maps/MapId.h"
#include "Protocol/Items/InventoryList.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Models/Skeleton.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorEquipment.h"
#include "Actors/HelperHooks.h"
#include "Kernel/ActorState.h"
#include "Assets/ModelIds.h"
#include "Monsters/MonsterCreation.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Player/OwnStatHelpers.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WorldState.h"
#include "Kernel/ItemState.h"
#include "Effects/ModelEffects.h"
#include "Assets/FaunaModels.h"
#include "Terrain/WorldTerrain.h"
#include "Tables/ItemCode.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Items
{
namespace
{
namespace Codes = Tables::ItemCodes;
namespace ItemModels = Tables::ItemModels;

using Kernel::ItemState;

// 0x5bc8a0..0x5bc8ad and 0x420d1a..0x420d22: on maps 18 to 23 it creates no pets or raven.
using Maps::IsChaosCastle;
// The slots 0x5bc740 checks after 0x512a30 (0x5bc897, 0x5bca53, 0x5bca6c and 0x5bca71).
constexpr std::uint8_t LeftHandSlot = 1;
constexpr std::uint8_t PetSlot = 8;
constexpr std::uint8_t FirstRingSlot = 10;
constexpr std::uint8_t SecondRingSlot = 11;
// Horn of Doom (0x1a25) is the one that dresses Fenrir.
constexpr Tables::ItemCode GuardianAngel = Codes::GuardianAngel;
constexpr Tables::ItemCode HornOfUnilia = Codes::HornOfUnilia;
constexpr Tables::ItemCode HornOfDinorant = Codes::HornOfDinorant;
constexpr Tables::ItemCode DarkHorse = Codes::DarkHorse;
constexpr Tables::ItemCode DarkRaven = Codes::DarkRaven;
constexpr Tables::ItemCode WizardsRing = Codes::WizardsRing;
constexpr Tables::ItemCode HornOfDoom = Codes::HornOfDoom;
// The helpers 0x443fa0 creates with each one (0x5bc8dc, 0x5bc94a, 0x5bc95d, 0x5bc9a0 and 0x5bc9ec..0x5bca07):
// Fenrir's, 0x14a with the item's +0x1b at 1, 0x14c with 2 and 0x14b with another.
constexpr Tables::ModelSlot GuardianAngelHelper = ItemModels::GuardianAngel;
constexpr Tables::ModelSlot UniliaHelper = Assets::Rider01Model;
constexpr Tables::ModelSlot DinorantHelper = Assets::Rider02Model;
constexpr Tables::ModelSlot FenrirFirstHelper = Assets::FirstFenrirModel;
constexpr Tables::ModelSlot FenrirSecondHelper = Assets::ThirdFenrirModel;
constexpr Tables::ModelSlot FenrirOtherHelper = Assets::SecondFenrirModel;
constexpr std::uint8_t FenrirFirstKind = 1;
constexpr std::uint8_t FenrirSecondKind = 2;
// 0x5bca8d..0x5bca93: D+4 & ~7 at 0x18, level 3.
constexpr std::uint32_t LevelBitsMask = ~std::uint32_t{7};
constexpr std::uint32_t LevelThreeBits = 0x18;
// The hero's +0x360: with 1 to 3, slot 10's ring is not checked (0x5bca76..0x5bca82); the level 3 one sets it to 4.
constexpr std::uint8_t FirstRingLayer = 1;
constexpr std::uint8_t LastRingLayer = 3;
constexpr std::uint8_t WizardsRingLayer = 4;
// 0x4225d0, which 0x54bf40 calls at 0x54cc5c and only does something with the Dark Horse: option 0x96 (0x4225f2)
// with 5 + the own record's agility (+0x1a) / 20 + 2 · the horse's level ([0x72397c]).
constexpr std::uint8_t DarkHorseOption = 0x96;
constexpr std::uint32_t AgilityDivisor = 20;
constexpr std::uint32_t HorseLevelFactor = 2;
constexpr std::uint32_t DarkHorseOptionBase = 5;
// The upper 24 bits of the scalars 0x5bc740 pushes with the data's low byte.
constexpr std::uint32_t UpperBits = ~std::uint32_t{0xff};

std::uint32_t Byte(InventoryItemBytes bytes, std::size_t index)
{
    return std::to_integer<std::uint32_t>(bytes[index]);
}

// The Item.bmd record (*[0x7758550] + type · 0x54), whose width and height 0x5bcc38 and 0x5bcc4f read.
Core::Expected<Tables::ItemRecord, std::string>
ItemRecordOf(std::uint16_t type, const Kernel::WorldEntryResources& resources, std::string_view where)
{
    if (resources.items == nullptr)
    {
        return Core::Unexpected(std::format("{}: lee *[0x7758550] (Item.bmd) y no está cargado", where));
    }
    const std::optional<Tables::ItemRecord> record = Tables::ItemRecordAt(*resources.items, type);
    if (!record)
    {
        return Core::Unexpected(std::format("{}: el tipo {:#x} lee fuera de Item.bmd", where, type));
    }
    return *record;
}
} // namespace

// 0x4225ec..0x422606: the loop that looks for 0x96.
std::uint8_t DarkHorseOptionPlace(const ItemState& item)
{
    for (std::uint8_t index = 0; index < item.optionCount; ++index)
    {
        if (item.OptionTag(index) == DarkHorseOption)
            return index != 0 ? index : item.optionCount;
    }
    return item.optionCount;
}

void AddTheDarkHorseOption(ItemState& item, const Kernel::WorldEntryResources& resources)
{
    AddTheDarkHorseOption(item, resources.world, resources.world.OwnRecordDepth(), resources.cloth.random);
}

// 0x4225d0(item) from 0x54cc5c, with the Dark Horse (0x4225dc). It looks for option 0x96 from the first; at the first
// it does not take it (0x422600: with the index at 0 it goes on as if it were absent, Q-C415). With it, it rewrites
// its value; without it, it appends it at the end. The value, with the own record open (0x40b240/0x40ad90 and
// 0x40b440, and 0x40b4d0 closes it, with its 3848 rand() if left with no accesses): (+0x1a / 20 signed, over the
// unsigned word) + 2 · the low byte of [0x72397c] + 5, in one byte. The tag goes after closing (0x42281c, 0x42291c).
void AddTheDarkHorseOption(ItemState& item, const Kernel::WorldState& world, std::uint8_t& ownRecordDepth,
                           Crt::CrtRandom& random)
{
    const std::uint8_t index = DarkHorseOptionPlace(item);
    const bool found = index != item.optionCount;
    {
        const Models::LogicalAccess access(ownRecordDepth, random, Models::OwnRecordCloseRandoms);
        // OptionTag stops with a diagnostic if the index goes past the nine ItemState keeps.
        static_cast<void>(item.OptionTag(index));
        const std::uint32_t agility = world.OwnCharacter().agility;
        const auto level = static_cast<std::uint8_t>(world.PetStats()[Kernel::DarkHorsePetStats].level);
        item.optionBytes[Kernel::ItemOptionValueOffset + index] =
            static_cast<std::uint8_t>((agility / AgilityDivisor) + (HorseLevelFactor * level) + DarkHorseOptionBase);
    }
    item.optionBytes[index] = DarkHorseOption;
    if (!found)
    {
        ++item.optionCount;
    }
}

namespace
{
// 0x54bf40(item, B1, B3, B4) from 0x5bc740. contextWord is [0x7681eb0] + 0xe, the own record's level, which is only
// valid with the record open: closed, the last close left rand() & 0xff in each byte (Q-C125), and the level is those
// of +0xe (Q-C202).
Core::Expected<void, std::string> InitializeInventoryItem(ItemState& item, Kernel::ItemInitializationScalars scalars,
                                                          const Kernel::WorldEntryResources& resources,
                                                          std::string_view where)
{
    const auto record = ItemRecordOf(item.id, resources, std::format("{}, 0x54bf40", where));
    if (!record.HasValue())
    {
        return Core::Unexpected(record.Error());
    }
    std::uint16_t level = resources.world.OwnCharacter().level;
    if (Kernel::ReadsTheContextWord(item.id, scalars.b3) && resources.world.OwnRecordDepth() == 0)
    {
        constexpr std::uint16_t LevelOffset = 0xe;
        const std::optional<std::uint16_t> left = Models::OwnRecordWordLeftAt(resources.cloth.random, LevelOffset);
        if (!left)
        {
            return Core::Unexpected(std::format("{}: 0x54bf40 lee el nivel de [0x7681eb0] + 0xe (0x54cd97) con el "
                                                "registro propio cerrado y sin un cierre que lo haya dejado (Q-C202): "
                                                "no corre 0x54bf40",
                                                where));
        }
        level = *left;
    }
    Kernel::InitializeItemState(item, record.Value(), scalars, level,
                                [&resources](ItemState& horse) { AddTheDarkHorseOption(horse, resources); });
    return {};
}

// 0x5bc840..0x5bc873: what it writes in an equipment slot before 0x54bf40.
void WriteEquipmentFields(ItemState& item, std::uint16_t type, InventoryItemBytes bytes)
{
    item.durability = static_cast<std::uint8_t>(Byte(bytes, 2));
    item.flags1c = static_cast<std::uint8_t>(Byte(bytes, 4));
    item.id = type;
    item.flags1b = static_cast<std::uint8_t>(Byte(bytes, 3));
    item.occupied = 1;
}

// 0x5bc8b3..0x5bca0c: the helper of each pet of slot 8; Horn of Doom picks Fenrir's by the item's +0x1b
// (0x5bc9d6..0x5bca07). The others create nothing.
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
    case Number(DarkHorse):
        return Assets::DarkHorseModel;
    case Number(HornOfDoom):
        if (item.flags1b == FenrirFirstKind)
        {
            return FenrirFirstHelper;
        }
        return item.flags1b == FenrirSecondKind ? FenrirSecondHelper : FenrirOtherHelper;
    default:
        return std::nullopt;
    }
}

Core::Expected<void, std::string> AfterDressingThePet(const ItemState& item,
                                                      const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::ActorState& hero = world.Hero();
    const Tables::ItemCode type{item.id};
    if (type == HornOfDoom)
    {
        // 0x5bc9d6..0x5bc9db: the item's byte +0x1b to +0x31b, the pet's, before creating it.
        hero.pet.flags1b = item.flags1b;
    }
    const std::optional<Tables::ModelSlot> helper = HelperOfThePet(item);
    if (!helper)
    {
        return {};
    }
    // 0x443fa0(helper, hero + 0x10, hero, 0, 0), with the shared rand(): 0x1c12 draws three for its place
    // (0x443f21..0x443f8c), between 0x512a30's tail and 0x5bcaae's record close.
    if (resources.helperHooks == nullptr)
    {
        return Core::Unexpected(std::string("0x5bc740 (0x5bc8cc): 0x443fa0 sin las mascotas que lo prestan"));
    }
    if (auto created = resources.helperHooks->CreateTheHelper(Tables::Word(*helper), hero.position, world.HeroIndex());
        !created.HasValue())
    {
        return Core::Unexpected(std::format("0x5bc740 (0x5bc8cc), 0x443fa0: {}", created.Error()));
    }
    // 0x5bc967..0x5bca46: other than 0x1c12, with the published hero's +0x3e2 at 0, 0x518cf0(0x61e, hero + 0x10,
    // hero + 0x1c, hero + 0xf4, 1, hero, −1, 0, 0, 0, 0) creates the decal on the hero, even if 0x443fa0 created
    // nothing. No rand(); with the table full, none.
    if (type != GuardianAngel && hero.safeZone == 0)
    {
        static_cast<void>(world.Map().effects.CreatePetSummon(hero.position, hero.angles, hero.light, &hero));
    }
    return {};
}

Core::Expected<void, std::string> ReplaceTheHeroRaven(const Kernel::WorldEntryResources& resources)
{
    // 0x5bca62: 0x420cf0 releases the raven of +0x430 (0x421d60) and, outside maps 18 to 23, creates it again.
    if (resources.helperHooks == nullptr)
    {
        return Core::Unexpected(std::string("0x5bc740 (0x5bca62): 0x420cf0 sin las mascotas que lo prestan"));
    }
    if (auto raven = resources.helperHooks->ReplaceTheRaven(resources.world.Hero(), resources); !raven.HasValue())
    {
        return Core::Unexpected(std::format("0x5bc740 (0x5bca62), {}", raven.Error()));
    }
    return {};
}

// 0x5bc88b..0x5bcaa7, with the hero it rereads from 0x743a170: what it creates or releases after dressing it.
Core::Expected<void, std::string> AfterTheDressing(std::uint8_t slot, const ItemState& item,
                                                   const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::ActorState& hero = world.Hero();
    const Tables::ItemCode type{item.id};
    if (slot == PetSlot && !IsChaosCastle(world.CurrentMap()))
        return AfterDressingThePet(item, resources);
    if (slot == LeftHandSlot && type == DarkRaven)
        return ReplaceTheHeroRaven(resources);
    // 0x5bca6c..0x5bcaa7: slot 11, or 10 with +0x360 outside 1 to 3, with the level 3 Wizard's Ring: 0x414340 releases
    // the layer at +0x364 and +0x360 stays at 4.
    const bool ring = slot == SecondRingSlot ||
                      (slot == FirstRingSlot && (hero.byte360 < FirstRingLayer || hero.byte360 > LastRingLayer));
    if (ring && type == WizardsRing && (item.scalar1Low & LevelBitsMask) == LevelThreeBits)
    {
        Kernel::ReleaseTheLayer(hero);
        hero.byte360 = WizardsRingLayer;
    }
    return {};
}

// 0x5bc77f..0x5bcc0c: an equipment slot, with the record opened inline for the whole path and 0x5bcaae's inline close
// (0x40b4d0's loop, with its rand() at 0x5bcbd5).
Core::Expected<Actors::ActorStopResult, std::string> PlaceInEquipment(std::uint8_t slot, std::uint16_t type,
                                                                      InventoryItemBytes bytes,
                                                                      const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    const Models::LogicalAccess access(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
    ItemState& item = world.OwnCharacter().equipment[slot];
    WriteEquipmentFields(item, type, bytes);
    // 0x5bc866..0x5bc86b: B1 and B4 with the upper 24 bits of [0x7681eb4], which 0x54bf40 does not read, and B3 with
    // those of slot · 9, which with the slot from 0 to 11 are 0.
    const Kernel::ItemInitializationScalars scalars{
        .b1 = Byte(bytes, 1), .b3 = ((slot * 9u) & UpperBits) | Byte(bytes, 3), .b4 = Byte(bytes, 4)};
    if (auto initialized = InitializeInventoryItem(item, scalars, resources, "0x5bc740 (0x5bc87a)");
        !initialized.HasValue())
    {
        return Core::Unexpected(initialized.Error());
    }
    Kernel::ActorState& hero = world.Hero();
    const Models::Skeleton* player = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
    const bool isPlayer = Tables::IsPlayerType(hero.type);
    if (player == nullptr && isPlayer)
    {
        return Core::Unexpected(std::string("0x5bc740 (0x5bc886): 0x512a30 necesita Player.bmd (0x20a) para 0x4f2250"));
    }
    static const Models::Skeleton EmptySkeleton;
    const Models::Skeleton* playerSkeleton = player != nullptr ? player : &EmptySkeleton;
    const Models::Skeleton* actorSkeleton = isPlayer ? nullptr : Actors::MonsterSkeletonOf(resources, hero.type);
    // 0x4f23c1: on the flying maps the stand reads the hero's cell in the live TerrainWall.
    const Terrain::WorldTerrain& terrain = Kernel::TerrainOf(resources);
    const Actors::ActorEquipmentContext equipment{
        .own = world.OwnCharacter(),
        .ownRecordAccesses = world.OwnRecordDepth(),
        .publishedHero = hero,
        .fullSetScan = world.FullSetScan(),
        .stop =
            Actors::ActorStopContext{
                .world = world,
                .map = world.CurrentMap(),
                .scene = Kernel::SceneId::Game,
                .playerSkeleton = *playerSkeleton,
                .items = resources.items,
                .random = resources.cloth.random,
                .terrainWalls = terrain.attributes ? &terrain.attributes->cells : nullptr,
                .actorSkeleton = actorSkeleton,
                .modelSounds = Assets::FaunaModelsOrEmpty(Kernel::FaunaModelsOf(resources)).SoundActions(hero.type)},
        .itemSetTables = resources.itemSetTables,
        .itemSets = &world.ItemSets(),
        .held = Player::HeldItemOf(world.Cursor())};
    const auto dressed = Actors::ApplyActorEquipment(hero, equipment);
    if (!dressed.HasValue())
    {
        return Core::Unexpected(dressed.Error());
    }
    if (auto after = AfterTheDressing(slot, item, resources); !after.HasValue())
    {
        return Core::Unexpected(after.Error());
    }
    return dressed.Value();
}

// What each path leaves in the upper 24 bits of 0x54bf40's B1, B3 and B4: a register the original reuses.
enum class GridScalars : std::uint8_t
{
    // 0x5bcc9c, 0x5bccd5 (the two inventory grids): B1 and B3 with those of row · 8 + origin, B4 with the type's.
    Inventory,
    // 0x5bc1ee..0x5bc223 (0x5bc150, the grid at 0x78a7070): B1 and B4 with those of the slot's row, which does not go
    // past 31, and B3 with the type's.
    NpcGrid,
    // 0x5bd378..0x5bd3c7 (0x5bc740 outside 0x78a9bb0): B1 and B3 with those of cell · 9, B4 with the type's.
    Generic,
};

Kernel::ItemInitializationScalars ScalarsOf(GridScalars kind, std::int32_t rowBase, std::int32_t cell,
                                            std::uint16_t type, InventoryItemBytes bytes)
{
    const std::uint32_t typeUpper = type & UpperBits;
    switch (kind)
    {
    case GridScalars::Inventory:
    {
        const auto upper = static_cast<std::uint32_t>(rowBase) & UpperBits;
        return {.b1 = upper | Byte(bytes, 1), .b3 = upper | Byte(bytes, 3), .b4 = typeUpper | Byte(bytes, 4)};
    }
    case GridScalars::NpcGrid:
        return {.b1 = Byte(bytes, 1), .b3 = typeUpper | Byte(bytes, 3), .b4 = Byte(bytes, 4)};
    case GridScalars::Generic:
        break;
    }
    const auto upper = (static_cast<std::uint32_t>(cell) * 9u) & UpperBits;
    return {.b1 = upper | Byte(bytes, 1), .b3 = upper | Byte(bytes, 3), .b4 = typeUpper | Byte(bytes, 4)};
}

// A grid of `columns` per row from `origin`: the column and the row are the origin's (% 8 and / 8 fixed, signed, on
// all three paths). Each cell is row · columns + origin + column, unbounded: an item that goes past the last column
// continues on the row below (Q-C201), and one that goes past the last cell writes outside the grid (Q-C200).
Core::Expected<void, std::string> PlaceInGrid(std::span<ItemState> cells, std::int32_t columns, std::int32_t origin,
                                              std::uint16_t type, InventoryItemBytes bytes, GridScalars kind,
                                              const Kernel::WorldEntryResources& resources, std::string_view where)
{
    const auto record = ItemRecordOf(type, resources, where);
    if (!record.HasValue())
    {
        return Core::Unexpected(record.Error());
    }
    const std::int32_t width = record.Value().Width();
    const std::int32_t height = record.Value().Height();
    constexpr auto FixedColumns = static_cast<std::int32_t>(Kernel::InventoryColumns);
    const auto column = static_cast<std::uint8_t>(origin % FixedColumns);
    const auto row = static_cast<std::uint8_t>(origin / FixedColumns);
    for (std::int32_t y = 0; y < height; ++y)
    {
        const std::int32_t rowBase = y * columns + origin;
        for (std::int32_t x = 0; x < width; ++x)
        {
            const std::int32_t cell = rowBase + x;
            if (cell >= static_cast<std::int32_t>(cells.size()))
            {
                return Core::Unexpected(
                    std::format("{}: el tipo {:#x} ({} por {}) desde el origen {} escribe la casilla "
                                "{}, fuera de las {} de la grilla (Q-C200)",
                                where, type, width, height, origin, cell, cells.size()));
            }
            ItemState& item = cells[static_cast<std::size_t>(cell)];
            item.flags1c = static_cast<std::uint8_t>(Byte(bytes, 4));
            item.gridColumn = column;
            item.gridRow = row;
            item.durability = static_cast<std::uint8_t>(Byte(bytes, 2));
            item.id = type;
            item.flags1b = static_cast<std::uint8_t>(Byte(bytes, 3));
            item.occupied = y == 0 && x == 0 ? 1u : 0u;
            const Kernel::ItemInitializationScalars scalars = ScalarsOf(kind, rowBase, cell, type, bytes);
            if (auto initialized = InitializeInventoryItem(item, scalars, resources, where); !initialized.HasValue())
            {
                return initialized;
            }
        }
    }
    return {};
}

// 0x5bcd0b..0x5bcf94 and 0x5bd08b..0x5bd302: with [0x78a6758] under 12, it opens the own record inline, calls
// 0x54fe10 once for each WORD, +0x3e and +0x42, that is not 0 (0x5bcdd9 and 0x5bcdf0), and closes it with 0x40b4d0
// (0x5bcf8f). 0x54fe10 reads the cursor item with its globals (HeldItemOf).
Core::Expected<void, std::string> UpdateTheSpeedsAfterTheGrid(const Kernel::WorldEntryResources& resources)
{
    if (resources.world.Cursor().slot78a6758 >= static_cast<std::int32_t>(FirstInventoryGridSlot))
    {
        return {};
    }
    const Models::LogicalAccess access(resources.world.OwnRecordDepth(), resources.cloth.random,
                                       Models::OwnRecordCloseRandoms);
    Kernel::OwnCharacterRecord& own = resources.world.OwnCharacter();
    for (const std::uint16_t* word : {&own.word3e, &own.word42})
    {
        if (*word == 0)
        {
            continue;
        }
        if (auto updated =
                Player::UpdateOwnAttackAndMagicSpeeds(own, Player::HeldItemOf(resources.world.Cursor()),
                                                      resources.world.OwnRecordDepth(), resources.cloth.random);
            !updated.HasValue())
        {
            return updated;
        }
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> PlaceItemInOtherGrid(std::span<ItemState> cells, std::int32_t columns,
                                                       std::int32_t origin, InventoryItemBytes bytes,
                                                       const Kernel::WorldEntryResources& resources,
                                                       std::string_view where)
{
    const std::uint16_t type = Protocol::Items::InventoryItemType(bytes);
    if (type == Protocol::Items::NoInventoryItem)
        return {};
    const auto record = ItemRecordOf(type, resources, where);
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const std::int32_t width = record.Value().Width();
    const std::int32_t height = record.Value().Height();
    // 0x5bd352..0x5bd36d: the origin's column and row (% 8 and / 8 signed; the origin is not negative), with 8 even if
    // the grid has other columns.
    const auto column = static_cast<std::uint8_t>(origin & 7);
    const auto row = static_cast<std::uint8_t>(origin >> 3);
    for (std::int32_t y = 0; y < height; ++y)
    {
        for (std::int32_t x = 0; x < width; ++x)
        {
            const std::int32_t cell = y * columns + origin + x;
            if (cell < 0 || cell >= static_cast<std::int32_t>(cells.size()))
            {
                return Core::Unexpected(std::format("{}: el tipo {:#x} ({} por {}) desde el origen {} escribe la "
                                                    "casilla {}, fuera de las {} de la grilla (Q-C200)",
                                                    where, type, width, height, origin, cell, cells.size()));
            }
            ItemState& item = cells[static_cast<std::size_t>(cell)];
            item.flags1c = static_cast<std::uint8_t>(Byte(bytes, 4));
            item.gridColumn = column;
            item.gridRow = row;
            item.durability = static_cast<std::uint8_t>(Byte(bytes, 2));
            item.id = type;
            item.flags1b = static_cast<std::uint8_t>(Byte(bytes, 3));
            item.occupied = y == 0 && x == 0 ? 1u : 0u;
            // 0x5bd376..0x5bd3c5: B1 and B3 with the upper 24 bits of cell · 9 (what the index leaves in EAX,
            // 0x5bd378), and B4 with the type's (0x5bd384).
            const auto upper = static_cast<std::uint32_t>(cell * 9) & UpperBits;
            const Kernel::ItemInitializationScalars scalars{
                .b1 = upper | Byte(bytes, 1), .b3 = upper | Byte(bytes, 3), .b4 = (type & UpperBits) | Byte(bytes, 4)};
            if (auto initialized = InitializeInventoryItem(item, scalars, resources, where); !initialized.HasValue())
                return initialized;
        }
    }
    return {};
}

Core::Expected<std::optional<std::int32_t>, std::string>
FirstCellPastTheGrid(std::size_t cells, std::int32_t columns, std::int32_t origin, InventoryItemBytes bytes,
                     const Kernel::WorldEntryResources& resources, std::string_view where)
{
    const std::uint16_t type = Protocol::Items::InventoryItemType(bytes);
    if (type == Protocol::Items::NoInventoryItem)
        return std::optional<std::int32_t>{};
    const auto record = ItemRecordOf(type, resources, where);
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const std::int32_t width = record.Value().Width();
    const std::int32_t height = record.Value().Height();
    for (std::int32_t y = 0; y < height; ++y)
    {
        for (std::int32_t x = 0; x < width; ++x)
        {
            const std::int32_t cell = y * columns + origin + x;
            if (cell < 0 || cell >= static_cast<std::int32_t>(cells))
                return std::optional<std::int32_t>{cell};
        }
    }
    return std::optional<std::int32_t>{};
}

Core::Expected<std::optional<std::string>, std::string>
InventoryPlacementPastTheGrid(std::uint8_t slot, InventoryItemBytes bytes, const Kernel::WorldEntryResources& resources)
{
    if (slot < FirstInventoryGridSlot)
        return std::optional<std::string>{};
    const Kernel::OwnInventory& inventory = resources.world.Inventory();
    const bool first = slot < FirstSecondGridSlot;
    const std::size_t cells = first ? inventory.cells.size() : inventory.secondCells.size();
    const std::int32_t origin = first ? slot - FirstInventoryGridSlot : slot - FirstSecondGridSlot;
    const std::string_view grid = first ? "0x78a9bb0" : "0x78ab0b8";
    constexpr auto Columns = static_cast<std::int32_t>(Kernel::InventoryColumns);
    auto past =
        FirstCellPastTheGrid(cells, Columns, origin, bytes, resources, std::format("0x5bc740, la grilla de {}", grid));
    if (!past.HasValue())
        return Core::Unexpected(std::move(past).Error());
    if (!past.Value())
        return std::optional<std::string>{};
    return std::optional<std::string>{std::format("0x5bc740: el tipo {:#x} desde el lugar {} escribiría la casilla {} "
                                                  "de {}, fuera de sus {} (Q-C200)",
                                                  Protocol::Items::InventoryItemType(bytes), slot, *past.Value(), grid,
                                                  cells)};
}

Core::Expected<Actors::ActorStopResult, std::string> PlaceInventoryItem(std::uint8_t slot, InventoryItemBytes bytes,
                                                                        const Kernel::WorldEntryResources& resources)
{
    const std::uint16_t type = Protocol::Items::InventoryItemType(bytes);
    if (type == Protocol::Items::NoInventoryItem)
    {
        return Actors::ActorStopResult{};
    }
    if (slot < FirstInventoryGridSlot)
    {
        return PlaceInEquipment(slot, type, bytes, resources);
    }
    Kernel::OwnInventory& inventory = resources.world.Inventory();
    const bool first = slot < FirstSecondGridSlot;
    constexpr auto Columns = static_cast<std::int32_t>(Kernel::InventoryColumns);
    const auto placed =
        first ? PlaceInGrid(inventory.cells, Columns, slot - FirstInventoryGridSlot, type, bytes,
                            GridScalars::Inventory, resources, "0x5bc740, la grilla de 0x78a9bb0 (0x5bcc11)")
              : PlaceInGrid(inventory.secondCells, Columns, slot - FirstSecondGridSlot, type, bytes,
                            GridScalars::Inventory, resources, "0x5bc740, la grilla de 0x78ab0b8 (0x5bcf99)");
    if (!placed.HasValue())
    {
        return Core::Unexpected(placed.Error());
    }
    if (auto speeds = UpdateTheSpeedsAfterTheGrid(resources); !speeds.HasValue())
    {
        return Core::Unexpected(speeds.Error());
    }
    return Actors::ActorStopResult{};
}

Core::Expected<void, std::string> PlaceInTheNpcGrid(std::span<Kernel::ItemState> cells, std::uint8_t slot,
                                                    InventoryItemBytes bytes,
                                                    const Kernel::WorldEntryResources& resources)
{
    const std::uint16_t type = Protocol::Items::InventoryItemType(bytes);
    if (type == Protocol::Items::NoInventoryItem)
        return {};
    return PlaceInGrid(cells, static_cast<std::int32_t>(Kernel::InventoryColumns), slot, type, bytes,
                       GridScalars::NpcGrid, resources, "0x5bc150, la grilla de 0x78a7070");
}
bool DiscardGridOverflow(std::size_t cells, std::int32_t columns, std::int32_t origin, InventoryItemBytes bytes,
                         const Kernel::WorldEntryResources& resources, std::string_view where)
{
    const auto past = FirstCellPastTheGrid(cells, columns, origin, bytes, resources, where);
    if (!past.HasValue() || !past.Value())
        return false;
    resources.log.Warning("Q-C200: se descarta el paquete {}: la casilla {} cae fuera de la grilla", where,
                          *past.Value());
    return true;
}

bool DiscardInventoryOverflow(std::uint8_t slot, InventoryItemBytes bytes, const Kernel::WorldEntryResources& resources)
{
    const auto past = InventoryPlacementPastTheGrid(slot, bytes, resources);
    if (!past.HasValue() || !past.Value())
        return false;
    resources.log.Warning("Q-C200: se descarta el paquete de inventario: {}", *past.Value());
    return true;
}
} // namespace Client::Items
