#include "Skills/HeroSkillSupport.h"

#include "Core/Expected.h"
#include "Core/Ranges.h"
#include "Protocol/Movement/Movement.h"
#include "Models/LogicalAccess.h"
#include "Combat/ActorCombat.h"
#include "Kernel/ActorState.h"
#include "Skills/HeroSkillCasts.h"
#include "Skills/HeroSkills.h"
#include "Kernel/WorldState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Protocol/Skills/Skill.h"
#include "Actors/WalkPath.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Items/InventoryMoves.h"
#include "Math/Ftol.h"
#include "Tables/SkillTable.h"
#include "Tables/ModelSlot.h"
#include "Terrain/WorldTerrain.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Skills
{
namespace
{
constexpr std::string_view SilentName = "webzen";
} // namespace

bool HasTheSilentName(const Kernel::WorldState& world)
{
    // The name as 0x58a15d's strlen sees it: the ten bytes of +0x1d9, +0x1e3 and, since MuRet has no +0x1e4, a 0.
    const Kernel::ActorState& published = world.Hero();
    std::string name;
    bool ended = false;
    for (const std::byte letter : published.name)
    {
        if (letter == std::byte{0})
        {
            ended = true;
            break;
        }
        name.push_back(static_cast<char>(letter));
    }
    if (!ended && published.byte1e3 != 0)
        name.push_back(static_cast<char>(published.byte1e3));
    return name.find(SilentName) != std::string::npos;
}

Core::Expected<void, std::string> SendTheTurn(std::uint8_t x, std::uint8_t y, float angle,
                                              const HeroSkillContext& context, std::string_view where)
{
    const std::array<Protocol::Movement::Cell, 1> cell{{{x, y}}};
    auto turn = Protocol::Movement::WriteWalk(cell, cell[0], angle);
    if (!turn.HasValue())
        return Core::Unexpected(std::format("{}: el rumbo del D3 de girar no se puede escribir", where));
    SendTheSkillPacket(context, std::move(turn).Value());
    return {};
}

Combat::ActorCombatContext CombatContextOf(const HeroSkillContext& context)
{
    return Combat::ActorCombatContext{.world = context.world,
                                      .monsterSkills = context.monsterSkills,
                                      .random = context.random,
                                      .playerSkeleton = context.playerSkeleton,
                                      .models = context.models,
                                      .items = context.items,
                                      .terrain = context.terrain,
                                      .dynamicLighting = context.dynamicLighting,
                                      .faunaModels = context.faunaModels};
}

std::size_t SlotOf(const Kernel::WorldState& world, const Kernel::ActorState& actor)
{
    const auto actors = world.Actors();
    for (std::size_t slot = 0; slot < actors.size(); ++slot)
    {
        if (&actors[slot] == &actor)
            return slot;
    }
    return actors.size();
}

std::optional<std::uint8_t> LowByteOf(double value)
{
    const auto truncated = Math::OriginalFtolLow(value);
    if (!truncated)
        return std::nullopt;
    return static_cast<std::uint8_t>(*truncated & 0xff);
}

SkillCell ReadTheHeroCell(Kernel::ActorState& hero, const HeroSkillContext& context)
{
    const std::uint8_t y = Models::ReadProtected(hero.cellY, hero.cellYAccesses, context.random);
    const std::uint8_t x = Models::ReadProtected(hero.cellX, hero.cellXAccesses, context.random);
    return {x, y};
}

Core::Expected<void, std::string> WalkToward(Kernel::ActorState& hero, std::int32_t goalX, std::int32_t goalY,
                                             float distance, bool withType, const HeroSkillContext& context,
                                             std::string_view where)
{
    const SkillCell start = ReadTheHeroCell(hero, context);
    constexpr std::int32_t LastCell = 0xff;
    if (!Core::IsWithin(goalX, 0, LastCell) || !Core::IsWithin(goalY, 0, LastCell))
        return {};
    const Terrain::WorldTerrain& terrain = Terrain::TerrainOrEmpty(context.terrain);
    if (!terrain.attributes)
        return Core::Unexpected(std::format("{}: falta TerrainWall para el camino de la skill", where));
    // 0x4eac0a..0x4eac41: the Crywolf altar flag, which does not count with a nonzero distance (0x4eadd4).
    const auto path =
        Actors::FindThePath(context.world, terrain.attributes->cells, {start.x, start.y},
                            {static_cast<std::uint8_t>(goalX), static_cast<std::uint8_t>(goalY)}, distance);
    if (!path)
        return {};
    hero.path = *path;
    hero.movement = 1;
    if (withType)
        hero.movementType = 5;
    return {};
}

Core::Expected<void, std::string> TurnThePublishedHero(const HeroSkillContext& context, std::string_view where)
{
    Kernel::ActorState& published = context.world.Hero();
    const std::uint8_t x = Models::ReadProtected(published.cellX, published.cellXAccesses, context.random);
    const std::uint8_t y = Models::ReadProtected(published.cellY, published.cellYAccesses, context.random);
    return SendTheTurn(x, y, published.angles.z, context, where);
}

Core::Expected<void, std::string> StrikeTheTarget(std::uint8_t skill, const Kernel::ActorState& target,
                                                  const HeroSkillContext& context, std::string_view where)
{
    if (HasTheSilentName(context.world))
        return {};
    const auto passes = PassesTheSkillBrake(skill, context, where);
    if (!passes.HasValue())
        return Core::Unexpected(passes.Error());
    if (passes.Value())
        SendTheSkillPacket(context, Protocol::Skills::WriteMagicAttack(skill, target.key));
    return {};
}

std::uint8_t ReadTheSlotSkill(const HeroSkillContext& context, std::size_t slot)
{
    Kernel::WorldState& world = context.world;
    const Models::LogicalAccess own(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    return Kernel::OwnSkillByte(world.OwnCharacter(), slot);
}

Core::Expected<std::int32_t, std::string> Ftol(double value, std::string_view where)
{
    const auto truncated = Math::OriginalFtolLow(value);
    if (!truncated)
        return Core::Unexpected(std::format("{}: fuera del perfil de ftol", where));
    return *truncated;
}

std::uint8_t TowardsTheTarget(std::int32_t x, std::int32_t y, std::int32_t targetX, std::int32_t targetY)
{
    constexpr std::int32_t MinimumOffset = -8;
    constexpr std::int32_t MaximumOffset = 7;
    constexpr std::uint8_t OffsetBias = 8;
    constexpr unsigned HighNibble = 4;
    constexpr std::uint8_t LowNibbleMask = 0xf;
    const auto minus = [](std::int32_t left, std::int32_t right)
    { return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(left) - static_cast<std::uint32_t>(right)); };
    const auto dx = static_cast<std::uint8_t>(std::clamp(minus(targetX, x), MinimumOffset, MaximumOffset));
    const auto dy = static_cast<std::uint8_t>(std::clamp(minus(targetY, y), MinimumOffset, MaximumOffset));
    const auto high = static_cast<std::uint8_t>(static_cast<std::uint8_t>(dx + OffsetBias) << HighNibble);
    const auto low = static_cast<std::uint8_t>(static_cast<std::uint8_t>(dy - OffsetBias) & LowNibbleMask);
    return static_cast<std::uint8_t>(high | low);
}

Models::LogicalAccess OwnAccess(const HeroSkillContext& context)
{
    return Models::LogicalAccess(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
}

Models::LogicalAccess EntryAccess(const HeroSkillContext& context, std::uint8_t skill)
{
    return Models::LogicalAccess(context.world.SkillDepths()[skill], context.random,
                                 static_cast<std::uint16_t>(Tables::SkillRecordSize));
}

Core::Expected<bool, std::string> TheQuiverHasArrows(const HeroSkillContext& context)
{
    return Items::CheckTheArrows(Items::InventoryMoveContext{.world = context.world,
                                                             .items = context.itemsState,
                                                             .random = context.random,
                                                             .services = Items::ServicesOrNone(context.inventory)});
}

bool Riding(const Kernel::ActorState& actor, Tables::ModelSlot mount)
{
    return Tables::ModelSlot{actor.pet.model} == mount && actor.safeZone == 0;
}
} // namespace Client::Skills
