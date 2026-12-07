#include "Kernel/ModelEffectArguments.h"
#include "Tables/ItemCode.h"
#include "CastleSiege/CastleWeaponEffects.h"
#include "Actors/In/ActionReply.h"
#include "Actors/ActorActions.h"
#include "Kernel/ActorSearch.h"
#include "Core/Expected.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Network/PacketWriter.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Opcodes.h"
#include "Protocol/Outgoing.h"
#include "Models/Cloth.h"
#include "Actors/ActionSend.h"
#include "Actors/ActorShock.h"
#include "Kernel/ActorState.h"
#include "Monsters/MonsterCreation.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Camera/GameCamera.h"
#include "Effects/ModelEffects.h"
#include "Effects/SiegeStoneEffects.h"
#include "Terrain/SiegeTerrain.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/WorldTerrain.h"
#include "Audio/SoundId.h"
#include <glm/ext/vector_float3.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::CastleSiege
{
namespace
{
namespace ItemModels = Tables::ItemModels;

using Result = Core::Expected<void, std::string>;
Result Fire(std::uint8_t kind, const glm::vec3& origin, const glm::vec3& target, const glm::vec3& light,
            std::int32_t subtype, std::uint8_t hi, std::uint8_t lo, const Kernel::WorldEntryResources& resources)
{
    if (kind != 1 && kind != 2)
        return {};
    auto& hero = resources.world.Hero();
    const Kernel::ModelEffectArguments arguments{.type = kind == 1 ? Effects::SiegeStoneEffect
                                                                   : Effects::SiegeIceStoneEffect,
                                                 .position = origin,
                                                 .angles = target,
                                                 .light = light,
                                                 .subtype = subtype,
                                                 .owner = &hero,
                                                 .key = 1,
                                                 .byte89 = lo,
                                                 .byte88 = hi};
    const auto created =
        Effects::CreateSiegeStone(arguments, resources.world.Map().effects, hero.position, resources.cloth.random);
    if (!created.HasValue())
        return Core::Unexpected(created.Error());
    return {};
}
bool InRange(const glm::vec3& a, const glm::vec3& b, float radius)
{
    const double dx = static_cast<double>(a.x) - b.x, dy = static_cast<double>(a.y) - b.y;
    return !(std::sqrt(dx * dx + dy * dy) > radius);
}
Result KnockDownTheHero(const glm::vec3& point, float radius, const Kernel::WorldEntryResources& resources)
{
    auto& hero = resources.world.Hero();
    constexpr std::uint8_t Knockdown = 137;
    if (hero.animation.action == Knockdown || !InRange(point, hero.position, radius))
        return {};
    const bool fenrir = Tables::ModelSlot{hero.pet.model} == ItemModels::HornOfDoom;
    if (auto set =
            Actors::SetMonsterAction(hero, fenrir ? Actors::FenrirHitActionOf(hero) : Knockdown, 0x4295f0, resources);
        !set.HasValue())
        return set;
    // 0x429724 sends 0x5d to the wire even though the Fenrir's local action is picked with 0x4e9cd0.
    const auto direction = Actors::ActionDirection(hero.angles.z);
    if (!direction)
        return Core::Unexpected(std::string("4295f0: ángulodeacciónfuera de_ftol"));
    if (resources.sendGamePacket)
        resources.sendGamePacket(Protocol::Movement::WriteAction(*direction, fenrir ? 0x5d : Knockdown));
    return {};
}
Result KnockDownTheActors(const glm::vec3& point, float radius, const Kernel::WorldEntryResources& resources)
{
    auto actors = resources.world.Actors();
    for (std::size_t slot = 0; slot < 400; ++slot)
    {
        auto& actor = actors[slot];
        if (!actor.alive || actor.kind != 0x80 || !Tables::IsPlayerType(actor.type) || actor.animation.action == 137 ||
            !InRange(point, actor.position, radius))
            continue;
        if (auto set = Actors::SetMonsterAction(actor, 137, 0x429e40, resources); !set.HasValue())
            return set;
    }
    return {};
}
} // namespace
Core::Expected<void, std::string> ApplyTheSiegeWeaponFire(std::uint16_t key, std::uint8_t kind, std::uint8_t mode,
                                                          std::uint8_t x, std::uint8_t y,
                                                          const Kernel::WorldEntryResources& resources)
{
    const auto slot = Kernel::ActorWithKey(resources.world, key);
    // WorldState keeps the sentinel slot 400 that 0x5110d0 returns; no actor 0 is made up.
    auto& actor = resources.world.Actors()[slot];
    if (auto set = Actors::SetMonsterAction(actor, 1, 0x44eec6, resources); !set.HasValue())
        return set;
    const bool aimed = mode == 1;
    const glm::vec3 target{static_cast<float>(x * 100), static_cast<float>(y * 100), 100};
    if (auto fired = Fire(kind, {actor.position.x, actor.position.y, 500}, target, actor.light, aimed ? 1 : 0,
                          aimed ? static_cast<std::uint8_t>(key >> 8) : 0, aimed ? static_cast<std::uint8_t>(key) : 0,
                          resources);
        !fired.HasValue())
        return fired;
    resources.world.RequestSound(Audio::SoundId{0x1ea});
    return {};
}
Core::Expected<void, std::string> ApplyTheSiegeWeaponImpact(std::uint8_t kind, std::uint8_t x, std::uint8_t y,
                                                            const Kernel::WorldEntryResources& resources)
{
    const glm::vec3 target{static_cast<float>(x * 100), static_cast<float>(y * 100), 100};
    if (auto fired = Fire(kind, kind == 1 ? glm::vec3{9200, 3000, 500} : glm::vec3{9400, 19000, 500}, target,
                          resources.world.Hero().light, 0, 0, 0, resources);
        !fired.HasValue())
        return fired;
    auto& hero = resources.world.Hero();
    const Kernel::ModelEffectArguments wave{.type = Effects::ShockWaveEffect,
                                            .position = target,
                                            .angles = hero.angles,
                                            .light = {1, .3f, .1f},
                                            .subtype = 6};
    static_cast<void>(resources.world.Map().effects.CreateCastleShockWave(wave, resources.cloth.random));
    resources.world.RequestSound(Audio::SoundId{0x1ea});
    return {};
}
Effects::SiegeStoneStepServices SiegeStoneServicesOf(const Kernel::WorldEntryResources& resources)
{
    auto& world = resources.world;
    Effects::SiegeStoneStepServices services{
        .effects = &world.Map().effects,
        .lighting = Kernel::DynamicLightingOf(resources),
        .hero = &world.Hero(),
        .cameraTarget = &resources.cameraInput.effectTarget,
        .cameraShake = &resources.cameraInput.shake,
        .collide = [&world](Effects::ModelEffect& projectile, float radius, float height, bool mark)
        { return Effects::CollideTheSiegeObject(projectile, world.Map().objects, radius, height, mark); },
        .heroAction = [&resources](const glm::vec3& point, float radius)
        { return KnockDownTheHero(point, radius, resources); },
        .actorsAction = [&resources](const glm::vec3& point, float radius)
        { return KnockDownTheActors(point, radius, resources); },
        .notify =
            [&resources](std::uint8_t hi, std::uint8_t lo)
        {
            if (resources.sendGamePacket)
                resources.sendGamePacket(Protocol::Xor32C1(
                    Network::PacketWriter::C1(Protocol::SiegeWeaponOpcode, Protocol::SiegeWeapon::UseSubcode)
                        .PutU8(hi)
                        .PutU8(lo)));
        },
        .deform = [terrain = Kernel::WritableTerrainOf(resources)](float x, float y, std::int32_t tx,
                                                                   std::int32_t ty) -> Core::Expected<void, std::string>
        {
            if (terrain == nullptr)
                return Core::Unexpected(std::string("0x5283df: no hay terreno que hundir"));
            return Terrain::DeformTheSiegeTerrain(*terrain, x, y, tx, ty);
        },
        .sound = [&world](Audio::SoundId sound, const glm::vec3& position)
        { world.RequestSound(sound, position, false); }};
    const auto& terrain = Kernel::TerrainOf(resources);
    if (terrain.heights && terrain.attributes)
        services.terrainHeight = [&terrain, &resources](float x, float y)
        { return Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes, x, y, resources.camera.fixedHeight); };
    return services;
}
} // namespace Client::CastleSiege
