#pragma once

#include "GameApi.h"
#include "Kernel/IPacketSender.h"

// The party's requests: without a GameServer open, a warning and nothing.
namespace Client::Party::Out
{
// The C1 03 42 of 0x6599a0(4), on opening the party's window, in clear.
GAME_API void RequestPartyList(const Kernel::IPacketSender& sender);
} // namespace Client::Party::Out
