#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"

#include <cstdint>
#include <string>

// What the hero sends to hit: without a GameServer open, a warning and nothing.
namespace Client::Combat::Out
{
// The D7 to hit (0x5650c0), with the XOR of 32, which FoxAnti turns into A4.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
SendAttack(const Kernel::IPacketSender& sender, std::uint16_t key, std::uint8_t action, std::uint8_t direction);
// The DF of the cell of the elf who walks before hitting (0x59cf88).
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendElfCell(const Kernel::IPacketSender& sender,
                                                                     std::uint8_t x, std::uint8_t y);
} // namespace Client::Combat::Out
