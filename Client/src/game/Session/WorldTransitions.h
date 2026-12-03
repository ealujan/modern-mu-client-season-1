#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <cstdint>
#include <string>

namespace Client::Protocol::Movement
{
struct Teleport;
struct Regen;
} // namespace Client::Protocol::Movement
namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Session
{
class IWorldTransitionPublisher;
// 06, «Los cambios de mapa»: a synchronous load inside the handler, without changing the scene.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyTeleport(const Protocol::Movement::Teleport& reply,
                                                                       std::uint16_t playerKey,
                                                                       const Kernel::WorldEntryResources& resources,
                                                                       IWorldTransitionPublisher& publisher);
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyRegen(const Protocol::Movement::Regen& reply,
                                                                    std::uint16_t playerKey,
                                                                    const Kernel::WorldEntryResources& resources);
} // namespace Client::Session
