#pragma once

#include "Actors/CharacterStepHooks.h"
#include "Core/Expected.h"
#include "GameApi.h"
#include "Maps/MapId.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
struct ActorState;
struct ModelEffectArguments;
struct QueuedHealthBar;
class StepTime;
} // namespace Client::Kernel

namespace Client::Models
{
struct Skeleton;
} // namespace Client::Models

namespace Client::Monsters
{
struct MonstersState;
} // namespace Client::Monsters

// The characters' step slots (Actors/CharacterStepHooks.h), each one in the module that owns the call. They keep only
// where the monsters' state is (ModuleStates::monsters): whoever builds a step context can own one.
namespace Client::Session
{
class GAME_API CharacterStepHooks final : public Actors::ICharacterStepHooks
{
public:
    // nullptr: the name message's clock (0x4fcd65) and the phoenix's attack cases (0x4f840e, 0x4f8b92) stop.
    explicit CharacterStepHooks(Monsters::MonstersState* monsters = nullptr) : m_monsters(monsters) {}

    [[nodiscard]] Core::Expected<void, std::string> RefreshTheSiegePanel(Kernel::WorldState& world) const override;

    [[nodiscard]] Core::Expected<void, std::string>
    QueueTheGateName(const Kernel::ActorState& actor, const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    StepTheOwnTimers(const Actors::CharacterStepContext& context) const override;
    void StepTheFallingBall(Kernel::ActorState& actor, const std::function<double(float, float)>& height,
                            const Kernel::StepTime& time) const override;
    void StepTheAlpha(Kernel::ActorState& actor, const Kernel::StepTime& time) const override;

    [[nodiscard]] bool TurnTheNpc(Kernel::ActorState& actor, Maps::MapId map) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    SayTheNpcLine(const Kernel::ActorState& actor, std::size_t slot,
                  const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    SayTheNamedLine(const Kernel::ActorState& actor, std::size_t slot,
                    const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] bool IsInTheParty(const Kernel::WorldState& world, const Kernel::ActorState& actor) const override;
    [[nodiscard]] float ModelSpeedOf(std::uint16_t type, std::uint8_t action, float frame, float speed) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    FinishTheTurnedNpc(Kernel::ActorState& actor, std::size_t slot,
                       const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<Actors::ModelActionEnd, std::string>
    FinishTheModelAction(Kernel::ActorState& actor, const Models::Skeleton& skeleton, Kernel::WorldState& world,
                         Maps::MapId map, Crt::CrtRandom& random) const override;

    [[nodiscard]] Core::Expected<void, std::string>
    SetActorDie(Kernel::ActorState& actor, const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    CreateTheJoint(const Actors::StepJoint& joint, const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string> StepTheAttack(Kernel::ActorState& actor, std::size_t slot,
                                                                  const Actors::CharacterStepContext& context,
                                                                  const std::optional<glm::vec3>& flareLight,
                                                                  float leftoverSpeed) const override;
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    CreateTheBlastEffect(const Kernel::ModelEffectArguments& arguments, Kernel::ActorState* owner,
                         const Actors::CharacterStepContext& context) const override;
    void QueueTheHealthBar(const Kernel::ActorState& actor, std::deque<Kernel::QueuedHealthBar>& queue) const override;

    [[nodiscard]] Core::Expected<void, std::string>
    EmitEarlyMonsterRibbonTrails(Kernel::ActorState& actor, const Models::Skeleton* skeleton,
                                 const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    StepTheSwingsOf1abTo1b4(Kernel::ActorState& actor, std::size_t slot,
                            const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    EmitLateMonsterRibbonTrails(Kernel::ActorState& actor, const Models::Skeleton* skeleton,
                                const Actors::CharacterStepContext& context) const override;

    [[nodiscard]] Core::Expected<void, std::string>
    EmitTheFallingBallFire(const Kernel::ActorState& actor, const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    StepTheRaven(Kernel::ActorState& actor, std::size_t slot,
                 const Actors::CharacterStepContext& context) const override;

    [[nodiscard]] Core::Expected<void, std::string>
    SetTheModelHeadTarget(Kernel::ActorState& actor, const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    AddTheHandLight(const glm::vec3& position, const glm::vec3& color, std::int32_t radius,
                    const Actors::CharacterStepContext& context) const override;
    [[nodiscard]] Core::Expected<void, std::string>
    StepTheModelEffects(Kernel::ActorState& actor, std::size_t slot, const Models::Skeleton& skeleton,
                        const Actors::CharacterStepContext& context) const override;

    [[nodiscard]] Core::Expected<void, std::string>
    StepTheCastleObject(Kernel::ActorState& actor, const Actors::CharacterStepContext& context,
                        std::function<double(float, float)> height, const Models::Skeleton* skeleton) const override;

private:
    Monsters::MonstersState* m_monsters = nullptr;
};
} // namespace Client::Session
