#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Movement/Movement.h"

#include <cstdint>
#include <span>
#include <string>

// What the hero asks of the GameServer to walk, turn, sit and change maps (04, "Caminar y pegar" and "Los cambios de
// mapa"). The caller decides when it is due; without a GameServer open, a warning and nothing.
namespace Client::Movement::Out
{
// The D3 of the path, which fails when the path or the angle cannot be written.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendWalk(const Kernel::IPacketSender& sender,
                                                                  std::span<const Protocol::Movement::Cell> path,
                                                                  Protocol::Movement::Cell target, float angle);
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendFacing(const Kernel::IPacketSender& sender,
                                                                    std::uint8_t direction);
// The C1 18 of sitting down (0x4f2416..0x4f2bea) and of the emote (0x576a60 and the cases of 0x576eb0).
GAME_API void SendAction(const Kernel::IPacketSender& sender, std::uint8_t direction, std::uint8_t action);
GAME_API void RequestGate(const Kernel::IPacketSender& sender, std::uint8_t gate);
GAME_API void ConfirmTeleport(const Kernel::IPacketSender& sender);
GAME_API void RequestCrywolfState(const Kernel::IPacketSender& sender);
// The B9 02 of 0x42a760 on loading map 30.
GAME_API void RequestCastleSiegeState(const Kernel::IPacketSender& sender);
} // namespace Client::Movement::Out
