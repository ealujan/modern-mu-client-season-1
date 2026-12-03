#include "Joints/EffectSpawner.h"

#include "Core/Expected.h"
#include "Joints/FaunaJointCreation.h"
#include "Joints/JointFamilies.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/EffectSpawner.h"
#include "Kernel/JointRequest.h"
#include "Kernel/ModelEffectArguments.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WorldState.h"
#include "Effects/BlastModelEffects.h"
#include "Effects/GuildMarkEffects.h"
#include "Effects/HighModelEffects.h"
#include "Effects/ModelEffects.h"
#include "Effects/SiegeVertexEffects.h"
#include "Effects/SkinShellEffects.h"
#include "Effects/SkullEffects.h"
#include "Effects/WizardEffects.h"
#include "Effects/WizardModelEffects.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>

namespace Client::Joints
{
Core::Expected<std::optional<std::size_t>, std::string> EffectSpawner::SpawnJoint(std::span<Kernel::JointState> joints,
                                                                                  const Kernel::JointRequest& request,
                                                                                  Crt::CrtRandom& random,
                                                                                  Kernel::JointOwnerKind owner) const
{
    return CreateFaunaJoint(joints, request, random, owner);
}

bool EffectSpawner::KillTheEffectsOf(Effects::ModelEffects& effects, std::int16_t type, const void* owner,
                                     std::int32_t subtype) const
{
    return Effects::KillModelEffectsOf(effects, type, owner, subtype);
}

std::optional<std::size_t> EffectSpawner::SpawnSkillFlare(Effects::ModelEffects& effects, const glm::vec3& position,
                                                          const glm::vec3& angles, const glm::vec3& light,
                                                          std::int32_t subtype, void* owner) const
{
    return effects.CreateSkillFlare(position, angles, light, subtype, owner);
}

std::optional<std::size_t> EffectSpawner::SpawnFullSetFlare(Effects::ModelEffects& effects, const glm::vec3& position,
                                                            const glm::vec3& angles, const glm::vec3& light,
                                                            void* owner) const
{
    return effects.CreateFullSetFlare(position, angles, light, owner);
}

std::optional<std::size_t> EffectSpawner::SpawnIceShard(Effects::ModelEffects& effects, const glm::vec3& position,
                                                        const glm::vec3& angles, const glm::vec3& light,
                                                        Crt::CrtRandom& random) const
{
    return effects.CreateIceShard(position, angles, light, random);
}

std::optional<std::size_t> EffectSpawner::SpawnDebris(Effects::ModelEffects& effects, std::int16_t type,
                                                      const glm::vec3& position, const glm::vec3& angles,
                                                      const glm::vec3& light, Crt::CrtRandom& random,
                                                      std::int32_t subtype) const
{
    return effects.CreateDebris(type, position, angles, light, random, subtype);
}

std::optional<std::size_t> EffectSpawner::SpawnStoneChip(Effects::ModelEffects& effects, std::int16_t type,
                                                         const glm::vec3& position, const glm::vec3& angles,
                                                         const glm::vec3& light, Crt::CrtRandom& random) const
{
    return effects.CreateStoneChip(type, position, angles, light, random);
}

std::optional<std::size_t> EffectSpawner::SpawnSkinShell(Effects::ModelEffects& effects,
                                                         const Kernel::ModelEffectArguments& arguments,
                                                         Crt::CrtRandom& random) const
{
    return Effects::CreateSkinShell(arguments, effects, random);
}

std::optional<std::size_t> EffectSpawner::SpawnSiegeEffect(Effects::ModelEffects& effects,
                                                           const Kernel::ModelEffectArguments& arguments,
                                                           Crt::CrtRandom& random) const
{
    return Effects::CreateSiegeVertexEffect(arguments, effects, random);
}

Core::Expected<std::optional<std::size_t>, std::string>
EffectSpawner::SpawnBlastEffect(Effects::ModelEffects& effects, const Kernel::ModelEffectArguments& arguments,
                                Crt::CrtRandom& random) const
{
    return Effects::CreateBlastModelEffect(effects, arguments, Effects::ModelEffectOwner{}, random,
                                           Effects::BlastEffectServices{});
}

Core::Expected<std::optional<std::size_t>, std::string>
EffectSpawner::SpawnBoneSpirals(Effects::ModelEffects& effects, std::span<Kernel::JointState> joints,
                                const Kernel::ModelEffectArguments& arguments, std::int32_t key, std::int32_t bone,
                                Crt::CrtRandom& random) const
{
    constexpr float Width = std::bit_cast<float>(0x41a00000u); // 0x51f33f, 20
    constexpr std::int32_t FirstSubtype = 5;
    constexpr std::array<std::uint32_t, 3> Calls{0x51f358, 0x51f381, 0x51f3ad};
    const std::optional<std::size_t> slot = effects.Begin(arguments);
    if (!slot)
        return slot;
    Effects::ModelEffect& effect = effects.Effects()[*slot];
    for (std::size_t index = 0; index < Calls.size(); ++index)
    {
        const Kernel::JointRequest request{.type = JointFamilies::SpiralJoint,
                                           .firstPosition = effect.transform.position,
                                           .secondPosition = effect.transform.position,
                                           .angles = effect.transform.angles,
                                           .subtype = FirstSubtype + static_cast<std::int32_t>(index),
                                           .ownerContext = arguments.owner,
                                           .scale = Width,
                                           .key = key,
                                           .skill = bone,
                                           .skillSerial = 0,
                                           .target = -1};
        if (auto created = CreateFaunaJoint(joints, request, random, Kernel::JointOwnerKind::Actor);
            !created.HasValue())
            return Core::Unexpected(std::format("{:#x}: {}", Calls[index], created.Error()));
    }
    return slot;
}

Core::Expected<std::optional<std::size_t>, std::string>
EffectSpawner::SpawnHighEffect(const Kernel::ModelEffectArguments& arguments, Kernel::WorldState& world,
                               Crt::CrtRandom& random, float worldClock) const
{
    return Effects::CreateHighModelEffect(
        arguments, Effects::HighEffectContext{.world = world, .random = random, .worldClock = worldClock});
}

Core::Expected<std::optional<std::size_t>, std::string>
EffectSpawner::SpawnWizardEffect(Kernel::WorldState& world, Crt::CrtRandom& random,
                                 const Kernel::WizardEffectScene& scene, const Kernel::ModelEffectArguments& arguments,
                                 glm::vec3* callerLight) const
{
    const Effects::WizardEffectServices services =
        Effects::WizardEffectServicesOf(world, random,
                                        Effects::WizardSceneParts{.particles = &world.Particles(),
                                                                  .terrain = scene.terrain,
                                                                  .fixedHeight = scene.fixedHeight,
                                                                  .dynamicLighting = scene.dynamicLighting,
                                                                  .faunaModels = scene.faunaModels});
    return Effects::CreateWizardModelEffect(world.Map().effects, arguments, random, services, callerLight);
}

Core::Expected<void, std::string> EffectSpawner::PutTheSkullOn(Kernel::ActorState& actor, Kernel::WorldState& world,
                                                               Crt::CrtRandom& random, std::uint32_t address) const
{
    return Effects::PutTheSkullOn(actor, world, random, address);
}

bool EffectSpawner::IsTheGuildMarkDue(const Kernel::ActorState& actor, float worldClock) const
{
    return Effects::GuildMarkIsDue(actor, worldClock);
}

Core::Expected<void, std::string>
EffectSpawner::RaiseTheGuildMark(Kernel::ActorState& actor, const glm::vec3& bonePoint, Effects::ModelEffects& effects,
                                 Particles::Particles& particles, Crt::CrtRandom& random, float worldClock) const
{
    return Effects::RaiseTheGuildMark(actor, bonePoint, effects, particles, random, worldClock);
}
} // namespace Client::Joints
