#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"

#include <cstdint>
#include <string>

// What the events' windows and Chaos Castle send: without a GameServer open, a warning and nothing.
namespace Client::Events::Out
{
// The C1 03 97 of SendMove with 0x78abb00 at 1 or 2, in clear.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendEventWindowLeave(const Kernel::IPacketSender& sender);
// The C1 06 AF 02 x y of 0x4fbee8 in Chaos Castle, with the XOR of 32.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendChaosCastleReposition(const Kernel::IPacketSender& sender,
                                                                                   std::uint8_t x, std::uint8_t y);
} // namespace Client::Events::Out
