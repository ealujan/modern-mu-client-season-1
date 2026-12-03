#pragma once

#include "Core/Expected.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace Client::Assets
{
class FaunaModels;
} // namespace Client::Assets

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Effects
{
class ModelEffects;
} // namespace Client::Effects

namespace Client::Particles
{
class Particles;
} // namespace Client::Particles

namespace Client::Terrain
{
struct TerrainLighting;
struct WorldTerrain;
} // namespace Client::Terrain

namespace Client::Kernel
{
struct ActorState;
enum class JointOwnerKind : std::uint8_t;
struct JointRequest;
struct JointState;
struct ModelEffectArguments;
class WorldState;

// What the wizards' effects read from the scene besides the world (Effects::WizardSceneParts): the terrain's heights,
// the camera's fixed height, the dynamic light and the models a creation loads.
struct WizardEffectScene
{
    const Terrain::WorldTerrain* terrain = nullptr;
    float fixedHeight = 1200.0f;
    Terrain::TerrainLighting* dynamicLighting = nullptr;
    Assets::FaunaModels* faunaModels = nullptr;
};

// One way for the modules under game/Joints and game/Effects to spawn a joint (0x530860) or a model effect (0x518cf0)
// and to kill one (0x518ac0). The tables and the global rand() are the caller's. Joints::EffectSpawner fills every slot
// with the function it names and keeps no state.
class IEffectSpawner
{
public:
    virtual ~IEffectSpawner() = default;

    // Joints::CreateFaunaJoint into `joints`: the slot it took, or nothing with the table full. `owner` says what is
    // behind the request's `ownerContext` (Kernel/JointRequest.h).
    [[nodiscard]] virtual Core::Expected<std::optional<std::size_t>, std::string>
    SpawnJoint(std::span<JointState> joints, const JointRequest& request, Crt::CrtRandom& random,
               JointOwnerKind owner) const = 0;
    // Effects::KillModelEffectsOf.
    virtual bool KillTheEffectsOf(Effects::ModelEffects& effects, std::int16_t type, const void* owner,
                                  std::int32_t subtype) const = 0;
    // Effects::ModelEffects::CreateSkillFlare.
    [[nodiscard]] virtual std::optional<std::size_t> SpawnSkillFlare(Effects::ModelEffects& effects,
                                                                     const glm::vec3& position, const glm::vec3& angles,
                                                                     const glm::vec3& light, std::int32_t subtype,
                                                                     void* owner) const = 0;
    // Effects::ModelEffects::CreateFullSetFlare.
    [[nodiscard]] virtual std::optional<std::size_t> SpawnFullSetFlare(Effects::ModelEffects& effects,
                                                                       const glm::vec3& position,
                                                                       const glm::vec3& angles, const glm::vec3& light,
                                                                       void* owner) const = 0;
    // Effects::ModelEffects::CreateIceShard.
    [[nodiscard]] virtual std::optional<std::size_t> SpawnIceShard(Effects::ModelEffects& effects,
                                                                   const glm::vec3& position, const glm::vec3& angles,
                                                                   const glm::vec3& light,
                                                                   Crt::CrtRandom& random) const = 0;
    // Effects::ModelEffects::CreateDebris.
    [[nodiscard]] virtual std::optional<std::size_t> SpawnDebris(Effects::ModelEffects& effects, std::int16_t type,
                                                                 const glm::vec3& position, const glm::vec3& angles,
                                                                 const glm::vec3& light, Crt::CrtRandom& random,
                                                                 std::int32_t subtype) const = 0;
    // Effects::ModelEffects::CreateStoneChip: the brake's pebble (0x506a8c..0x506ab7).
    [[nodiscard]] virtual std::optional<std::size_t> SpawnStoneChip(Effects::ModelEffects& effects, std::int16_t type,
                                                                    const glm::vec3& position, const glm::vec3& angles,
                                                                    const glm::vec3& light,
                                                                    Crt::CrtRandom& random) const = 0;
    // Effects::CreateSkinShell.
    [[nodiscard]] virtual std::optional<std::size_t> SpawnSkinShell(Effects::ModelEffects& effects,
                                                                    const ModelEffectArguments& arguments,
                                                                    Crt::CrtRandom& random) const = 0;
    // Effects::CreateSiegeVertexEffect: the siege's fragments and the stones of 0x13c (0x51d2a9, 0x51d5b8).
    [[nodiscard]] virtual std::optional<std::size_t> SpawnSiegeEffect(Effects::ModelEffects& effects,
                                                                      const ModelEffectArguments& arguments,
                                                                      Crt::CrtRandom& random) const = 0;
    // Effects::CreateBlastModelEffect, without an owner read live (+0x108) and without services.
    [[nodiscard]] virtual Core::Expected<std::optional<std::size_t>, std::string>
    SpawnBlastEffect(Effects::ModelEffects& effects, const ModelEffectArguments& arguments,
                     Crt::CrtRandom& random) const = 0;
    // 0x518cf0 with the 0x62c/1 (0x51f32e): the prefix (Effects::ModelEffects::Begin) and three 0x62c joints, /5, /6
    // and /7 of width 20, from the effect's position and angles, owned by `arguments.owner` (an ActorState), with the
    // seventh and eighth arguments whole as key and skill (the bone they follow). With the table full, nothing.
    [[nodiscard]] virtual Core::Expected<std::optional<std::size_t>, std::string>
    SpawnBoneSpirals(Effects::ModelEffects& effects, std::span<JointState> joints,
                     const ModelEffectArguments& arguments, std::int32_t key, std::int32_t bone,
                     Crt::CrtRandom& random) const = 0;
    // Effects::CreateHighModelEffect, with the world, its rand() and its clock.
    [[nodiscard]] virtual Core::Expected<std::optional<std::size_t>, std::string>
    SpawnHighEffect(const ModelEffectArguments& arguments, WorldState& world, Crt::CrtRandom& random,
                    float worldClock) const = 0;
    // Effects::CreateWizardModelEffect in the world's table, with the services of Effects::WizardEffectServicesOf: the
    // world's particles and `scene`.
    [[nodiscard]] virtual Core::Expected<std::optional<std::size_t>, std::string>
    SpawnWizardEffect(WorldState& world, Crt::CrtRandom& random, const WizardEffectScene& scene,
                      const ModelEffectArguments& arguments, glm::vec3* callerLight) const = 0;
    // Effects::PutTheSkullOn.
    [[nodiscard]] virtual Core::Expected<void, std::string>
    PutTheSkullOn(ActorState& actor, WorldState& world, Crt::CrtRandom& random, std::uint32_t address) const = 0;
    // Effects::GuildMarkIsDue.
    [[nodiscard]] virtual bool IsTheGuildMarkDue(const ActorState& actor, float worldClock) const = 0;
    // Effects::RaiseTheGuildMark.
    [[nodiscard]] virtual Core::Expected<void, std::string>
    RaiseTheGuildMark(ActorState& actor, const glm::vec3& bonePoint, Effects::ModelEffects& effects,
                      Particles::Particles& particles, Crt::CrtRandom& random, float worldClock) const = 0;
};
} // namespace Client::Kernel
