#pragma once

#include "GameApi.h"
#include "Kernel/IPacketSender.h"

#include <cstdint>

// Talking to an NPC and leaving it: without a GameServer open, a warning and nothing. The rand() of the C3's padding
// and serial are drawn by the caller before.
namespace Client::Npc::Out
{
// The C3 30 of arriving at an NPC (0x5650c0).
GAME_API void SendTalk(const Kernel::IPacketSender& sender, std::int16_t key);
// The C1 03 31 in clear of 0x419900, on closing the quests' window, and of closing an event's NPC (0x658a18 and
// 0x658c0e).
GAME_API void SendWindowClose(const Kernel::IPacketSender& sender);
} // namespace Client::Npc::Out
