#pragma once

#include "GameApi.h"
#include "Kernel/IPacketSender.h"

#include <cstdint>

// The quests' requests, in C3: without a GameServer open, a warning and nothing. The rand() of the padding and the
// serial are drawn by the caller before.
namespace Client::Quests::Out
{
// The C3 A0 of 0x63693a and 0x5676a6.
GAME_API void RequestQuestList(const Kernel::IPacketSender& sender);
// The C3 A2 of 0x419bd0 and 0x41a9e0.
GAME_API void SendSetQuest(const Kernel::IPacketSender& sender, std::uint8_t quest, std::uint8_t state);
} // namespace Client::Quests::Out
