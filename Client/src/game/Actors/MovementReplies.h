#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/PlayerKey.h"

#include <string>

namespace Client::Protocol::Movement
{
struct Walk;
struct Damage;
} // namespace Client::Protocol::Movement
namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Actors
{
// 06, "Lo que llega": D3 and D7 keep the protected coordinates and the CRT's order.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyWalkReply(const Protocol::Movement::Walk& reply,
                                                                        Kernel::PlayerKey player,
                                                                        const Kernel::WorldEntryResources& resources);
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyDamageReply(const Protocol::Movement::Damage& reply,
                                                                          Kernel::PlayerKey player,
                                                                          const Kernel::WorldEntryResources& resources);
} // namespace Client::Actors
