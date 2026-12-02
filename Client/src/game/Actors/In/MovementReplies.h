#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/PlayerKey.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace Client::Protocol::Movement
{
struct Walk;
struct Damage;
} // namespace Client::Protocol::Movement
namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt
namespace Client::Kernel
{
class WorldState;
struct ActorState;
struct ModelEffectArguments;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Actors::In
{
// What the D7 creates through Combat, which the session's route lends.
struct DamageReplyCreators
{
    // 0x548e40 (Combat::CreateDamageNumber): the numbers that rise.
    void (*number)(Kernel::WorldState& world, const glm::vec3& position, std::int32_t amount, const glm::vec3& light,
                   float scale, bool rise) = nullptr;
    // 0x518cf0 outside the step (Combat::CreateBlastEffectOutsideTheStep): the shield 0x109 of 0x4cb3b0.
    Core::Expected<std::optional<std::size_t>, std::string> (*shield)(const Kernel::ModelEffectArguments& arguments,
                                                                      Kernel::ActorState* owner,
                                                                      Kernel::WorldState& world,
                                                                      Crt::CrtRandom& random) = nullptr;
};

// 06, "Lo que llega": D3 and D7 keep the protected coordinates and the CRT's order.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyWalkReply(const Protocol::Movement::Walk& reply,
                                                                        Kernel::PlayerKey player,
                                                                        const Kernel::WorldEntryResources& resources);
// Without either creator, the D7 (0x4caae0) stops before touching anything.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyDamageReply(const Protocol::Movement::Damage& reply,
                                                                          Kernel::PlayerKey player,
                                                                          const Kernel::WorldEntryResources& resources,
                                                                          const DamageReplyCreators& creators);
} // namespace Client::Actors::In
