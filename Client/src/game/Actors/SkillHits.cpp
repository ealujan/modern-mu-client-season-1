#include "Actors/SkillHits.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Skills/Skill.h"
#include "Models/LogicalAccess.h"
#include "Actors/ActorName.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Terrain/TerrainAttributeNeighbours.h"
#include "Terrain/TerrainAttributeQuery.h"
#include "Terrain/WorldTerrain.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// 0x517a20, checked against the PE c32bbd5f (06, "La flecha", the skill arrows' impact).
namespace Client::Actors
{
namespace
{
using Maps::CastleSiegeMap;
constexpr double CellsPerUnit = static_cast<double>(0.01f); // 0x6b86c0
constexpr std::uint8_t MonsterKind = 2;
constexpr std::uint8_t PlayerKind = 1;
constexpr std::size_t NativeActorSlots = 400;         // 0x517bf3..0x517c00: MuRet's spare slot 400 is not walked.
constexpr std::string_view GameMasterName = "webzen"; // 0x6c8c40

using Math::D;
using Math::F32;

// 0x517bc3..0x517bda: with skill 8 or 9, the target with +0x394 at 0 gets +0x398 at 10.
void MarkTheStunned(Kernel::ActorState& actor, std::uint8_t skill)
{
    constexpr std::uint8_t FirstMarkingSkill = 8;
    constexpr std::uint8_t SecondMarkingSkill = 9;
    constexpr std::uint8_t Mark = 10;
    if ((skill == FirstMarkingSkill || skill == SecondMarkingSkill) && actor.dword394 == 0)
        actor.byte398 = Mark;
}

// 0x517b44..0x517c0b: up to five keys, from the 400 in order.
Protocol::Skills::SkillHitsSend CollectTheTargets(const SkillHitsRequest& request, Kernel::WorldState& world,
                                                  std::uint8_t skill, bool siegePlayers)
{
    Protocol::Skills::SkillHitsSend hits{};
    const auto actors = world.Actors();
    const Kernel::ActorState* hero = &world.Hero();
    for (Kernel::ActorState& actor : actors.first<NativeActorSlots>())
    {
        // 0x517b54..0x517b73: the distance is computed before checking anything.
        const double dx = D(request.point.x) - D(actor.position.x);
        const double dy = D(request.point.y) - D(actor.position.y);
        const float distance = F32(std::sqrt((dy * dy) + (dx * dx)));
        if (!actor.alive || !actor.seen || &actor == hero || actor.dying != 0)
            continue;
        if (distance > request.radius)
            continue;
        const bool chosen = actor.byte88 == PlayerKind && (actor.key == request.key || siegePlayers);
        if (actor.byte88 != MonsterKind && !chosen)
            continue;
        MarkTheStunned(actor, skill);
        hits.keys[hits.hits] = actor.key;
        ++hits.hits;
        if (hits.hits >= Protocol::Skills::MaxSkillHits)
            break;
    }
    return hits;
}
} // namespace

Core::Expected<bool, std::string> HitTheTargetsAround(const SkillHitsRequest& request, Kernel::WorldState& world,
                                                      const Terrain::WorldTerrain& terrain, Crt::CrtRandom& random,
                                                      const std::function<void(Protocol::Outgoing)>& send)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    // 0x517a44..0x517af3.
    std::uint8_t skill = 0;
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, random, Models::OwnRecordCloseRandoms);
        skill = Kernel::OwnSkillByte(world.OwnCharacter(), request.skillIndex);
    }
    // 0x517af8..0x517b3f: on map 30 with the siege (0x4294b0), bit 0x100 of the point's cell (0x5f82c0) returns 0;
    // without it, a player enters even without the key.
    bool siegePlayers = false;
    if (runtime.map == CastleSiegeMap && runtime.castleFlags.siegeActive)
    {
        const auto& attributes = terrain.attributes;
        if (!attributes)
            return Core::Unexpected(std::string("0x517b1e: faltan los atributos del punto de la skill"));
        // The 0x613 and the 0x61c/0 pass their own position, which may lie before the table (Q-C1837).
        constexpr std::uint16_t Blocked = 0x100;
        const auto query = Terrain::TerrainAttributeQueryAt(*attributes, Terrain::TerrainAttributeNeighboursOf(terrain),
                                                            request.point.x, request.point.y, Blocked);
        if (!query.HasValue())
            return Core::Unexpected(std::string("0x517b1e: 0x5f82c0 lee fuera de la tabla de atributos y de lo que "
                                                "MuRet representa antes de ella (Q-C1837)"));
        if ((query.Value() & Blocked) != 0)
            return false;
        siegePlayers = true;
    }
    Protocol::Skills::SkillHitsSend hits = CollectTheTargets(request, world, skill, siegePlayers);
    if (hits.hits == 0)
        return false;
    // 0x517c11..0x517c72.
    if (Actors::ActorNameContains(world.Hero(), GameMasterName))
        return true;
    // 0x517c74..0x5184c7: the C1 10, with the point's cell (0x517deb and 0x517eed).
    const auto x = Math::OriginalFtolLow(D(request.point.x) * CellsPerUnit);
    const auto y = Math::OriginalFtolLow(D(request.point.y) * CellsPerUnit);
    if (!x || !y)
        return Core::Unexpected(
            std::string("0x517deb: el punto de la skill por 0,01 no entra en el entero de 0x69fd3c"));
    hits.skill = skill;
    hits.x = static_cast<std::uint8_t>(*x & 0xff);
    hits.y = static_cast<std::uint8_t>(*y & 0xff);
    hits.volley = request.volley;
    hits.extra = request.extra;
    // 0x518515..0x518606: the C3's padding and serial.
    random.Discard(2);
    if (send)
        send(Protocol::Skills::WriteSkillHits(hits));
    return true;
}
} // namespace Client::Actors
