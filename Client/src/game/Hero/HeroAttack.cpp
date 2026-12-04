#include "Hero/HeroAttack.h"

#include "Actors/ActionSend.h"
#include "Audio/SoundId.h"
#include "Kernel/GuildDirectory.h"
#include "Sound/SoundIds.h"
#include "Maps/MapId.h"
#include "Models/Animation.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Kernel/CharacterClass.h"
#include "Pathfinding/PathCell.h"
#include "Actors/WalkPath.h"
#include "Protocol/Combat/Combat.h"
#include "Protocol/Movement/Movement.h"
#include "Models/LogicalAccess.h"
#include "Math/OriginalAngles.h"
#include "Combat/ActorCombat.h"
#include "Combat/Attackable.h"
#include "Kernel/ActorState.h"
#include "Movement/GameMovementState.h"
#include "Skills/HeroSkillCasts.h"
#include "Skills/HeroSkills.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Skills/Skill55cbc0.h"
#include "Skills/Skill55faa0.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Pathfinding/TerrainWalls.h"
#include "Terrain/WorldTerrain.h"
#include "Terrain/TerrainDefines.h"
#include "Tables/SkillTable.h"
#include "Tables/ItemCode.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Hero
{
namespace
{
constexpr std::uint8_t ArrivalAttack = 3;
constexpr std::uint8_t ArrivalObject = 4;
constexpr std::uint8_t ArrivalSkillUse = 5;
constexpr std::uint16_t UniriaModel = static_cast<std::uint16_t>(Tables::ItemModels::HornOfUnilia);
constexpr std::uint16_t DinorantModel = static_cast<std::uint16_t>(Tables::ItemModels::HornOfDinorant);
constexpr std::uint16_t DarkHorseModel = static_cast<std::uint16_t>(Tables::ItemModels::DarkHorse);
constexpr std::uint16_t FenrirModel = static_cast<std::uint16_t>(Tables::ItemModels::HornOfDoom);
constexpr std::uint32_t LastSkill = static_cast<std::uint32_t>(Tables::SkillCount - 1);
constexpr std::int32_t LastCell = 0xff;
using Terrain::CellSize;                                                          // [0x6b86b4], 100
constexpr float HalfCell = std::bit_cast<float>(std::uint32_t{0x42480000});       // [0x6b86b0], 50
constexpr float CastReach = std::bit_cast<float>(std::uint32_t{0x42f00001});      // [0x6ba448], 120.0000076
constexpr float WalkReach = std::bit_cast<float>(std::uint32_t{0x3f99999a});      // [0x6b8bb0], 1.2
constexpr float CellReciprocal = std::bit_cast<float>(std::uint32_t{0x3c23d70a}); // [0x6b86c0], 0.01
// 0x6c8ff0: with this name the hero does not send the D7.
constexpr std::string_view NoAttackName = "webzen";

// 0x5650ef..0x565100: table 0x56ab20 by +0x379 − 1.
std::string_view ArrivalCaseOf(std::int32_t type)
{
    switch (type)
    {
    case 1:
        return "0x566755: levantar el ítem del piso al llegar (+0x379 en 1) lo hace ArriveAtTheTarget (Movement)";
    case 2:
        return "0x5674c8: hablar con el NPC al llegar (+0x379 en 2) lo hace ArriveAtTheTarget (Movement)";
    default:
        return {};
    }
}

// 0x565107..0x56526a: the range, in cells, by the weapons (the own record's types, +0xb6c the right one and +0xbb4 the
// left one) and +0x376.
float AttackRange(const Kernel::ActorState& hero, const HeroArrivalContext& context)
{
    Kernel::WorldState& world = context.combat.world;
    std::int32_t right = 0;
    std::int32_t left = 0;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), context.combat.random, Models::OwnRecordCloseRandoms);
        left = std::bit_cast<std::int16_t>(world.OwnCharacter().equipment[1].id);
        right = std::bit_cast<std::int16_t>(world.OwnCharacter().equipment[0].id);
    }
    float range = 1.8f;
    if (right >= 0x600 && right < 0x800)
        range = 2.2f;
    if ((right >= 0x808 && right < 0x80f) || right == 0x810 || (right >= 0x812 && right < 0xa00))
        range = 6.0f;
    if ((left >= 0x800 && left < 0x807) || left == 0x811 || left == 0x814 || left == 0x815)
        range = 6.0f;
    if (hero.word376 == 9)
        range = 7.0f;
    return range;
}

std::uint8_t ReadTheCell(std::uint8_t& depth, std::uint8_t cell, Crt::CrtRandom& random)
{
    const Models::LogicalAccess access(depth, random, Models::SmallLogicalCloseRandoms);
    return cell;
}

Core::Expected<std::uint8_t, std::string> DirectionOf(float yaw, std::string_view where)
{
    const auto direction = Protocol::Movement::DirectionFromAngle(yaw);
    if (!direction.HasValue())
        return Core::Unexpected(std::format("{}: el rumbo del héroe fuera del perfil ftol", where));
    return direction.Value();
}

// 0x5653bb..0x56601e: in range.
Core::Expected<void, std::string> HitTheTarget(Kernel::ActorState& hero, std::int32_t target,
                                               const HeroArrivalContext& context)
{
    Kernel::WorldState& world = context.combat.world;
    auto& random = context.combat.random;
    world.Mouse().updateTime = world.Mouse().updateTimeMax;
    if (auto attacked = Combat::SetActorAttack(hero, context.combat); !attacked.HasValue())
        return attacked;
    hero.byte381 = 1;
    hero.attackPosition = world.Actors()[static_cast<std::size_t>(target)].position;
    hero.angles.z = static_cast<float>(
        Math::CreateAngle(hero.position.x, hero.position.y, hero.attackPosition.x, hero.attackPosition.y));
    // 0x56544c..0x56548b: the published hero's cell, X with 0x40b570/0x40b800 and Y with 0x4e7e40.
    Kernel::ActorState& published = world.Hero();
    const std::uint8_t x = ReadTheCell(published.cellXAccesses, published.cellX, random);
    const std::uint8_t y = ReadTheCell(published.cellYAccesses, published.cellY, random);
    // 0x56548b..0x565954: C1 06 D3 X Y (heading << 4), the one-step turn, through the socket.
    if (const auto turn = DirectionOf(published.angles.z, "0x565700"); !turn.HasValue())
        return Core::Unexpected(turn.Error());
    if (context.sendWalk)
    {
        const std::array<Protocol::Movement::Cell, 1> cell{{{x, y}}};
        context.sendWalk(cell, cell[0], published.angles.z);
    }
    hero.movement = 0;
    // 0x565954..0x56599f: opens and closes the cell's X and Y.
    static_cast<void>(ReadTheCell(hero.cellXAccesses, hero.cellX, random));
    static_cast<void>(ReadTheCell(hero.cellYAccesses, hero.cellY, random));
    hero.attackTarget = static_cast<std::uint16_t>(target);
    const auto direction = DirectionOf(published.angles.z, "0x5659cd");
    if (!direction.HasValue())
        return Core::Unexpected(direction.Error());
    // 0x5659e6..0x565a47: with "webzen" in the published hero's name, it does not hit.
    if (Combat::CNameOf(published).find(NoAttackName) != std::string::npos)
        return {};
    if (!context.sendAttack)
        return {};
    context.sendAttack(world.Actors()[static_cast<std::size_t>(target)].key, Protocol::Combat::AttackAction,
                       direction.Value());
    return {};
}

// 0x56535b..0x566299: the Y (+0x420) and the X (+0x41c), each with 0x40b570 and 0x40b800, and PathFinding2(X, Y,
// target, +0x3e8, 0) with the distance range (0x4eac00, where the altar flag does not count): the goal is the cells
// within range of the target. With a path, +0x378 to 1 and nothing else: without SendMove, the server does not see the
// path until the D3 of turning on arrival (07). Without a path, nothing.
Core::Expected<void, std::string> WalkIntoRange(Kernel::ActorState& hero, std::int32_t targetX, std::int32_t targetY,
                                                float range, const HeroArrivalContext& context)
{
    auto& random = context.combat.random;
    const std::uint8_t y = ReadTheCell(hero.cellYAccesses, hero.cellY, random);
    const std::uint8_t x = ReadTheCell(hero.cellXAccesses, hero.cellX, random);
    // The target's cell off the grid, which the A* takes as a linear index (the next row, or outside the 65536 WORDs):
    // MuRet discards the approach, with the two rand() of the reads (07, Q-C1179).
    if (targetX < 0 || targetX > LastCell || targetY < 0 || targetY > LastCell)
        return {};
    const Terrain::WorldTerrain& terrain = Terrain::TerrainOrEmpty(context.combat.terrain);
    if (!terrain.attributes)
        return Core::Unexpected(std::string("0x566272: falta TerrainWall para el camino hasta el alcance"));
    const Pathfinding::PathCell target{static_cast<std::uint8_t>(targetX), static_cast<std::uint8_t>(targetY)};
    // 0x566272: PathFinding2 first computes the Crywolf altar flag (0x4eac0a..0x4eac41), which does not count with a
    // nonzero range (0x4eadd4).
    const auto path = Actors::FindThePath(context.combat.world, terrain.attributes->cells, {x, y}, target, range);
    if (!path)
        return {};
    hero.path = *path;
    hero.movement = 1;
    return {};
}

// 0x56610d..0x566127: the skill − 1 through tables 0x56ab4c and 0x56ab34.
enum class ArrivalSkillKind : std::uint8_t
{
    None,
    OnItsTarget,    // 0x56629a: 0x55cbc0
    AtTheTarget,    // 0x566143: 0x55b6f0
    ElfOnItsTarget, // 0x56642c and 0x5665c3: 0x55faa0
    OnUniria,       // 0x56612e: 0x2f, with the published hero on Uniria, as 0x566143
};

ArrivalSkillKind ArrivalSkillKindOf(std::uint32_t skill)
{
    switch (skill)
    {
    case 0x1:
    case 0x2:
    case 0x3:
    case 0x4:
    case 0x7:
    case 0xb:
    case 0x11:
    case 0x2d:
    case 0x49:
        return ArrivalSkillKind::OnItsTarget;
    case 0x13:
    case 0x14:
    case 0x15:
    case 0x16:
    case 0x17:
    case 0x2b:
    case 0x2c:
    case 0x31:
    case 0x39:
    case 0x3c:
    case 0x3d:
    case 0x4a:
        return ArrivalSkillKind::AtTheTarget;
    case 0x1a:
    case 0x1b:
    case 0x1c:
    case 0x2e:
    case 0x33:
        return ArrivalSkillKind::ElfOnItsTarget;
    case 0x2f:
        return ArrivalSkillKind::OnUniria;
    default:
        return ArrivalSkillKind::None;
    }
}

Skills::HeroSkillContext SkillContextOf(const HeroArrivalContext& context)
{
    return Skills::HeroSkillContext{.world = context.combat.world,
                                    .movement = context.movement,
                                    .itemsState = context.itemsState,
                                    .guild = context.guild,
                                    .monsterSkills = context.combat.monsterSkills,
                                    .random = context.combat.random,
                                    .skills = context.skills,
                                    .playerSkeleton = context.combat.playerSkeleton,
                                    .items = context.combat.items,
                                    .models = context.combat.models,
                                    .tickCount = context.tickCount,
                                    .inventory = context.inventory,
                                    .worldTime = context.worldTime,
                                    .controlDown = context.controlDown,
                                    .send = context.sendSkill,
                                    .terrain = context.combat.terrain,
                                    .dynamicLighting = context.combat.dynamicLighting,
                                    .faunaModels = context.combat.faunaModels};
}

// 0x56601f..0x566754: case 5.
// 0x56601f..0x566106: with the byte at 0x7758580, the 0x7758584 slot of the own record; otherwise 0x7758584 whole.
// The record is opened and closed either way.
std::uint32_t PendingSkillOf(Kernel::WorldState& world, Crt::CrtRandom& random,
                             const Movement::WeaponSkillRequest& request)
{
    const Models::LogicalAccess own(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    return (request.active & 0xffu) != 0 ? Kernel::OwnSkillByte(world.OwnCharacter(), request.slot) : request.slot;
}

bool IsInRange(const Kernel::ActorState& hero, std::int32_t cellX, std::int32_t cellY, float range,
               bool castsAtTheTarget)
{
    const double dx = static_cast<double>(hero.position.x) -
                      (static_cast<double>(cellX) * static_cast<double>(CellSize) + static_cast<double>(HalfCell));
    const double dy = static_cast<double>(hero.position.y) -
                      (static_cast<double>(cellY) * static_cast<double>(CellSize) + static_cast<double>(HalfCell));
    const double distance = std::sqrt(dx * dx + dy * dy);
    const double limit = static_cast<double>(range) * static_cast<double>(castsAtTheTarget ? CastReach : CellSize);
    return distance <= limit;
}

// 0x56634c..0x5663a7: the line of sight from the hero's logical cell (the Y and the X).
Core::Expected<void, std::string> UseTheSkillOnSight(Kernel::ActorState& hero, ArrivalSkillKind kind,
                                                     std::int32_t cellX, std::int32_t cellY,
                                                     const HeroArrivalContext& context)
{
    auto& random = context.combat.random;
    const std::uint8_t y = ReadTheCell(hero.cellYAccesses, hero.cellY, random);
    const std::uint8_t x = ReadTheCell(hero.cellXAccesses, hero.cellX, random);
    const Terrain::WorldTerrain& terrain = Terrain::TerrainOrEmpty(context.combat.terrain);
    if (!terrain.attributes)
        return Core::Unexpected(std::string("0x558800: falta TerrainWall para ver el blanco de la skill pendiente"));
    // 0x56639d: MuRet takes a line that leaves TerrainWall (0x55886d reads outside the 65536 WORDs) as no line (08,
    // P-C256).
    const auto seen = Pathfinding::CanSeeTheCell(terrain.attributes->cells, x, y, cellX, cellY);
    if (!seen || !*seen)
        return {};
    const Skills::HeroSkillContext skills = SkillContextOf(context);
    if (kind == ArrivalSkillKind::OnItsTarget)
        return Skills::UseTheSkillOnItsTarget(hero, hero, skills);
    return Skills::UseTheElfSkillOnItsTarget(hero, hero, skills);
}

Core::Expected<void, std::string> UseTheSkillOnArrival(Kernel::ActorState& hero, const HeroArrivalContext& context)
{
    Kernel::WorldState& world = context.combat.world;
    auto& random = context.combat.random;
    const Movement::WeaponSkillRequest request = context.movement.weaponSkill;
    const std::uint32_t skill = PendingSkillOf(world, random, request);
    if (skill > LastSkill)
        return Core::Unexpected(std::format("0x566108: la skill {:#x} de 0x7758584 está fuera de Skill.bmd", skill));
    const Skills::HeroSkillContext skills = SkillContextOf(context);
    const auto range = Skills::SkillRangeOf(static_cast<std::uint8_t>(skill), hero, skills);
    if (!range.HasValue())
        return Core::Unexpected(range.Error());
    ArrivalSkillKind kind = ArrivalSkillKindOf(skill);
    if (kind == ArrivalSkillKind::OnUniria)
    {
        if (world.Hero().pet.model != UniriaModel)
            return {};
        kind = ArrivalSkillKind::AtTheTarget;
    }
    if (kind == ArrivalSkillKind::None)
        return {};
    // 0x566143..0x56616d (and its pairs): the +0x389 of target 0x7758588 and the −1. The original reads +0x389 before
    // checking the −1 (Q-C1216), but with −1 or less it exits through either.
    const std::int32_t target = request.target;
    if (target <= -1)
        return {};
    if (static_cast<std::size_t>(target) >= world.Actors().size())
        return Core::Unexpected(
            std::format("0x56615b: el blanco {} de la skill pendiente está fuera del pool", target));
    const Kernel::ActorState& victim = world.Actors()[static_cast<std::size_t>(target)];
    if (victim.dying != 0)
        return {};
    // 0x566173..0x566194: the target's cell, ftol(· 0.01), at 0x77e1ba8 and 0x77e1bac.
    const auto cellX =
        Math::OriginalFtolLow(static_cast<double>(victim.position.x) * static_cast<double>(CellReciprocal));
    const auto cellY =
        Math::OriginalFtolLow(static_cast<double>(victim.position.y) * static_cast<double>(CellReciprocal));
    if (!cellX || !cellY)
        return Core::Unexpected(std::string("0x56617c: la celda del blanco de la skill fuera del perfil ftol"));
    context.movement.targetX = std::bit_cast<std::uint32_t>(*cellX);
    context.movement.targetY = std::bit_cast<std::uint32_t>(*cellY);
    // 0x566194..0x5661f0: the distance to the cell's center against the range · 120.0000076 (0x55b6f0's) or · 100, on
    // the x87. TEST AH, 1: with C0 (less or unordered) it is out; equal is in range (Q-C1216).
    const bool castsAtTheTarget = kind == ArrivalSkillKind::AtTheTarget;
    if (IsInRange(hero, *cellX, *cellY, range.Value(), castsAtTheTarget) && hero.safeZone == 0)
    {
        if (castsAtTheTarget)
            return Skills::CastTheSkillAtTheTarget(hero, hero, skills);
        return UseTheSkillOnSight(hero, kind, *cellX, *cellY, context);
    }
    // 0x56620d..0x566299: the path to the range (· 1.2 in a float, with 0x55b6f0) from the hero's logical cell.
    const float reach = castsAtTheTarget
                            ? static_cast<float>(static_cast<double>(range.Value()) * static_cast<double>(WalkReach))
                            : range.Value();
    return WalkIntoRange(hero, *cellX, *cellY, reach, context);
}

Core::Expected<void, std::string> AttackOnArrival(Kernel::ActorState& hero, const HeroArrivalContext& context)
{
    Kernel::WorldState& world = context.combat.world;
    const float range = AttackRange(hero, context);
    const std::int32_t target = context.movement.attackTarget;
    if (target == -1)
        return {};
    // 0x565278..0x5652a6: the second argument (the hero) already hitting does not hit again; from 0x22 to 0x97, only
    // with 0x8d (Q-C1162).
    const std::uint8_t action = hero.animation.action;
    if (hero.type == Tables::PlayerSkeletonModel)
    {
        if (action >= 0x22 && action <= 0x97 && action == 0x8d)
            return {};
    }
    else if (action >= 3 && action <= 4)
    {
        return {};
    }
    if (target <= -1)
        return {};
    if (static_cast<std::size_t>(target) >= world.Actors().size())
        return Core::Unexpected(std::format("0x5652b5: el blanco {} está fuera del pool", target));
    const Kernel::ActorState& victim = world.Actors()[static_cast<std::size_t>(target)];
    // 0x5652b5..0x5652e8: the target's cell, ftol(x · 0.01f) as an integer, at 0x77e1ba8 and 0x77e1bac.
    constexpr double CellScale = static_cast<double>(0.01f);
    const auto cellX = Math::OriginalFtolLow(static_cast<double>(victim.position.x) * CellScale);
    const auto cellY = Math::OriginalFtolLow(static_cast<double>(victim.position.y) * CellScale);
    if (!cellX || !cellY)
        return Core::Unexpected(std::string("0x5652d0: la celda del blanco fuera del perfil ftol"));
    context.movement.targetX = std::bit_cast<std::uint32_t>(*cellX);
    context.movement.targetY = std::bit_cast<std::uint32_t>(*cellY);
    if (hero.safeZone != 0)
        return {};
    // 0x5652fb..0x565347: the distance to the cell's center, on the x87, against the range · 100. Less, equal or
    // unordered (C0 or C3) is in range.
    const double dx = static_cast<double>(hero.position.x) - (static_cast<double>(*cellX) * 100.0 + 50.0);
    const double dy = static_cast<double>(hero.position.y) - (static_cast<double>(*cellY) * 100.0 + 50.0);
    const double distance = std::sqrt(dx * dx + dy * dy);
    const double limit = static_cast<double>(range) * 100.0;
    if (distance > limit)
    {
        // 0x565349..0x5653b6: out of range only the elf approaches, with the path to the range (0x566271).
        if (Kernel::BaseClassOf(hero.characterClass) != Kernel::CharacterClass::Elf)
            return {};
        return WalkIntoRange(hero, *cellX, *cellY, range, context);
    }
    return HitTheTarget(hero, target, context);
}

// The actions 0x4ea030 gives the hero on the object, the elf's (+0x1d4 & 7 at 2) apart.
struct ObjectActions
{
    std::uint8_t others;
    std::uint8_t elf;
};
constexpr ObjectActions NoriaSeatActions{0xc9, 0xca}; // 0x56991f and 0x569d83
constexpr ObjectActions LeanActions{0xcb, 0xcc};      // 0x56a2d9 and 0x56a2e0
constexpr ObjectActions SitActions{0xc5, 0xc7};       // 0x56a729 and 0x56a730
// 0x56aaff..0x56ab04: 0x41ed10(0x1e, the published hero, 0).
constexpr Audio::SoundId ObjectSound = Sound::DropItemSound;
constexpr std::int32_t NoriaSeat = 0x26;
constexpr std::int32_t CastleSiegeThrone = 0x4d;

// [EBP − 0x2d] (sits), [EBP − 0x2e] (leans) and the published hero's +0x24 at the object's angle (0x77f36cc).
struct ObjectUse
{
    bool sits = false;
    bool leans = false;
    bool faces = false;
};
constexpr ObjectUse Sit{.sits = true};
constexpr ObjectUse SitFacing{.sits = true, .faces = true};
constexpr ObjectUse LeanFacing{.leans = true, .faces = true};

// 0x569848..0x569d7b: by the map (0x6c9dd0) and the object's type (0x7798bf0); Lorencia's through tables 0x56aba8 and
// 0x56ab98 (type − 6) and Devias' through 0x56ac50 and 0x56ac38 (type − 0x16). Noria's 0x26 and map 30's 0x4d go
// apart.
ObjectUse ObjectUseOf(Maps::MapId map, std::int32_t type)
{
    switch (Maps::Number(map))
    {
    case Maps::Number(Maps::LorenciaMap):
        if (type == 6 || type == 0x92)
            return Sit;
        if (type == 0x91)
            return SitFacing;
        return type == 0x85 ? LeanFacing : ObjectUse{};
    case Maps::Number(Maps::DungeonMap):
        if (type == 0x3b)
            return Sit;
        return type == 0x3c ? LeanFacing : ObjectUse{};
    case Maps::Number(Maps::DeviasMap):
        if (type == 0x2d || type == 0x49)
            return Sit;
        if (type == 0x16 || type == 0x19 || type == 0x28 || type == 0x37)
            return SitFacing;
        return type == 0x5b ? LeanFacing : ObjectUse{};
    case Maps::Number(Maps::NoriaMap):
        return type == 8 ? Sit : ObjectUse{};
    case Maps::Number(Maps::AtlansMap):
        return type == 0x27 ? LeanFacing : ObjectUse{};
    case Maps::Number(Maps::TarkanMap):
        return type == 0x4e ? Sit : ObjectUse{};
    case Maps::Number(Maps::CastleSiegeMap):
        return type == 0x54 ? SitFacing : ObjectUse{};
    default:
        return {};
    }
}

// 0x4ea030(hero, action) with the actions of its model.
Core::Expected<void, std::string> SetTheObjectAction(Kernel::ActorState& hero, ObjectActions actions,
                                                     const HeroArrivalContext& context, std::string_view where)
{
    const Models::Skeleton* skeleton = Combat::ActorSkeletonOf(hero, context.combat);
    if (skeleton == nullptr)
        return Core::Unexpected(std::format("{}: 0x4ea030 sin las acciones del modelo {:#x}", where, hero.type));
    const bool elf = Kernel::BaseClassOf(hero.characterClass) == Kernel::CharacterClass::Elf;
    Models::SetAction(hero.animation, *skeleton, elf ? actions.elf : actions.others);
    return {};
}

// The C1 05 18 with the published hero's heading (+0x24), through the socket like the D3.
Core::Expected<void, std::string> SendTheObjectAction(float yaw, std::uint8_t action, const HeroArrivalContext& context,
                                                      std::string_view where)
{
    const auto direction = Actors::ActionDirection(yaw);
    if (!direction)
        return Core::Unexpected(std::format("{}: el rumbo del héroe fuera del perfil ftol", where));
    if (context.sendAction)
        context.sendAction(*direction, action);
    return {};
}

bool OnAMount(const Kernel::ActorState& hero)
{
    const std::uint16_t mount = hero.pet.model;
    return hero.safeZone == 0 &&
           (mount == FenrirModel || mount == UniriaModel || mount == DinorantModel || mount == DarkHorseModel);
}

// 0x5695b4..0x56ab0c.
std::int32_t CellsToTheObject(Kernel::ActorState& published, std::int32_t targetX, std::int32_t targetY,
                              Crt::CrtRandom& random)
{
    const std::int32_t x = ReadTheCell(published.cellXAccesses, published.cellX, random);
    const std::int32_t y = ReadTheCell(published.cellYAccesses, published.cellY, random);
    return std::abs(x - targetX) > std::abs(y - targetY)
               ? std::abs(ReadTheCell(published.cellXAccesses, published.cellX, random) - targetX)
               : std::abs(ReadTheCell(published.cellYAccesses, published.cellY, random) - targetY);
}

// 0x56994f..0x56a2a3: C1 06 D3 with the object's cell and the published hero's heading, through the socket.
Core::Expected<void, std::string> SendTheObjectTurn(float heading, std::int32_t targetX, std::int32_t targetY,
                                                    const HeroArrivalContext& context)
{
    if (const auto turn = DirectionOf(heading, "0x569bd1"); !turn.HasValue())
        return Core::Unexpected(turn.Error());
    if (context.sendWalk)
    {
        const std::array<Protocol::Movement::Cell, 1> cell{
            {{static_cast<std::uint8_t>(targetX), static_cast<std::uint8_t>(targetY)}}};
        context.sendWalk(cell, cell[0], heading);
    }
    return {};
}

Core::Expected<void, std::string> LeanOnTheObject(Kernel::ActorState& hero, float heading,
                                                  const HeroArrivalContext& context)
{
    if (auto set = SetTheObjectAction(hero, LeanActions, context, "0x56a2e6"); !set.HasValue())
        return set;
    return SendTheObjectAction(heading, Protocol::Movement::LeanOnObjectAction, context, "0x56a375");
}

Core::Expected<void, std::string> UseTheObjectOnArrival(Kernel::ActorState& hero, const HeroArrivalContext& context)
{
    Kernel::WorldState& world = context.combat.world;
    auto& random = context.combat.random;
    Kernel::ActorState& published = world.Hero();
    // 0x5695b4..0x569842: the published hero's X (+0x41c) and Y (+0x420) against the object's cell (0x77e1ba8 and
    // 0x77e1bac), and again the farther axis (Y when they tie): more than one cell away, nothing.
    const auto targetX = std::bit_cast<std::int32_t>(context.movement.targetX);
    const auto targetY = std::bit_cast<std::int32_t>(context.movement.targetY);
    if (CellsToTheObject(published, targetX, targetY, random) > 1)
        return {};
    const std::int32_t type = world.ChosenNpc().type;
    const auto objectAngle = std::bit_cast<float>(world.ChosenNpc().angle);
    // 0x5698fd..0x56a187: Noria's 0x26 faces it, seats the hero and sends the 18 with 0x82, without the D3 or the
    // sound.
    if (world.CurrentMap() == Maps::NoriaMap && type == NoriaSeat)
    {
        published.angles.z = objectAngle;
        if (auto set = SetTheObjectAction(hero, NoriaSeatActions, context, "0x569d89"); !set.HasValue())
            return set;
        return SendTheObjectAction(published.angles.z, Protocol::Movement::SittingAction, context, "0x569e25");
    }
    ObjectUse use = ObjectUseOf(world.CurrentMap(), type);
    // 0x569d36..0x569d69: map 30's 0x4d, with 0x42ac50 on the published hero.
    if (world.CurrentMap() == Maps::CastleSiegeMap && type == CastleSiegeThrone)
    {
        const auto allowed = Kernel::IsMasterOrAllied(
            world.GuildDirectory(), static_cast<std::int16_t>(published.word1f2), published.guildStatus);
        if (!allowed)
            return Core::Unexpected(std::string("0x42ac50: el gremio del héroe cae fuera de la tabla (0x787aa48)"));
        if (*allowed)
            use = SitFacing;
    }
    if (use.faces)
        published.angles.z = objectAngle;
    if (auto turned = SendTheObjectTurn(published.angles.z, targetX, targetY, context); !turned.HasValue())
        return turned;
    // 0x56a2c0: the path's count (+0x3ea).
    hero.path.count = 0;
    if (use.leans)
    {
        if (auto leaned = LeanOnTheObject(hero, published.angles.z, context); !leaned.HasValue())
            return leaned;
    }
    if (use.sits)
    {
        // 0x56a6e1..0x56a717: on a mount outside the safe zone (+0x3e2), nothing else.
        if (OnAMount(hero))
            return {};
        if (auto set = SetTheObjectAction(hero, SitActions, context, "0x56a736"); !set.HasValue())
            return set;
        if (auto sent =
                SendTheObjectAction(published.angles.z, Protocol::Movement::SitOnObjectAction, context, "0x56a7ce");
            !sent.HasValue())
            return sent;
    }
    world.RequestSound(ObjectSound, published.position);
    return {};
}

} // namespace

Core::Expected<void, std::string> InteractOnArrival(Kernel::ActorState& hero, const HeroArrivalContext& context)
{
    const std::int32_t type = static_cast<std::int8_t>(hero.movementType);
    if (type == ArrivalAttack)
        return AttackOnArrival(hero, context);
    if (type == ArrivalObject)
        return UseTheObjectOnArrival(hero, context);
    if (type == ArrivalSkillUse)
        return UseTheSkillOnArrival(hero, context);
    const std::string_view other = ArrivalCaseOf(type);
    if (other.empty())
        return {};
    return Core::Unexpected(std::string(other));
}
} // namespace Client::Hero
