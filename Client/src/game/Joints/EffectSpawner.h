#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/EffectSpawner.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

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

namespace Client::Kernel
{
struct ActorState;
enum class JointOwnerKind : std::uint8_t;
struct JointRequest;
struct JointState;
struct ModelEffectArguments;
class WorldState;
} // namespace Client::Kernel

// The one Kernel::IEffectSpawner: each slot with the function of game/Joints or game/Effects it names. It keeps no
// state, so whoever builds a pass, a step or a world entry can own one.
namespace Client::Joints
{
class GAME_API EffectSpawner final : public Kernel::IEffectSpawner
{
public:
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    SpawnJoint(std::span<Kernel::JointState> joints, const Kernel::JointRequest& request, Crt::CrtRandom& random,
               Kernel::JointOwnerKind owner) const override;
    bool KillTheEffectsOf(Effects::ModelEffects& effects, std::int16_t type, const void* owner,
                          std::int32_t subtype) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnSkillFlare(Effects::ModelEffects& effects, const glm::vec3& position,
                                                             const glm::vec3& angles, const glm::vec3& light,
                                                             std::int32_t subtype, void* owner) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnFullSetFlare(Effects::ModelEffects& effects,
                                                               const glm::vec3& position, const glm::vec3& angles,
                                                               const glm::vec3& light, void* owner) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnIceShard(Effects::ModelEffects& effects, const glm::vec3& position,
                                                           const glm::vec3& angles, const glm::vec3& light,
                                                           Crt::CrtRandom& random) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnDebris(Effects::ModelEffects& effects, std::int16_t type,
                                                         const glm::vec3& position, const glm::vec3& angles,
                                                         const glm::vec3& light, Crt::CrtRandom& random,
                                                         std::int32_t subtype) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnStoneChip(Effects::ModelEffects& effects, std::int16_t type,
                                                            const glm::vec3& position, const glm::vec3& angles,
                                                            const glm::vec3& light,
                                                            Crt::CrtRandom& random) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnSkinShell(Effects::ModelEffects& effects,
                                                            const Kernel::ModelEffectArguments& arguments,
                                                            Crt::CrtRandom& random) const override;
    [[nodiscard]] std::optional<std::size_t> SpawnSiegeEffect(Effects::ModelEffects& effects,
                                                              const Kernel::ModelEffectArguments& arguments,
                                                              Crt::CrtRandom& random) const override;
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    SpawnBlastEffect(Effects::ModelEffects& effects, const Kernel::ModelEffectArguments& arguments,
                     Crt::CrtRandom& random) const override;
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    SpawnBoneSpirals(Effects::ModelEffects& effects, std::span<Kernel::JointState> joints,
                     const Kernel::ModelEffectArguments& arguments, std::int32_t key, std::int32_t bone,
                     Crt::CrtRandom& random) const override;
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    SpawnHighEffect(const Kernel::ModelEffectArguments& arguments, Kernel::WorldState& world, Crt::CrtRandom& random,
                    float worldClock) const override;
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    SpawnWizardEffect(Kernel::WorldState& world, Crt::CrtRandom& random, const Kernel::WizardEffectScene& scene,
                      const Kernel::ModelEffectArguments& arguments, glm::vec3* callerLight) const override;
    [[nodiscard]] Core::Expected<void, std::string> PutTheSkullOn(Kernel::ActorState& actor, Kernel::WorldState& world,
                                                                  Crt::CrtRandom& random,
                                                                  std::uint32_t address) const override;
    [[nodiscard]] bool IsTheGuildMarkDue(const Kernel::ActorState& actor, float worldClock) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    RaiseTheGuildMark(Kernel::ActorState& actor, const glm::vec3& bonePoint, Effects::ModelEffects& effects,
                      Particles::Particles& particles, Crt::CrtRandom& random, float worldClock) const override;
};
} // namespace Client::Joints
