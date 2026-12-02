#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/CastleSiege/CastleBattle.h"
#include "CastleSiege/CastleReceiveContext.h"

#include <string>

namespace Client::CastleSiege
{
struct CastleBattleState;
}

// The incoming castle battle packets (CL9 milestone 13; 04 § Castle Siege, la batalla): what 0x4e2b10 and its
// functions do with B9 01/02/03/05, BA, BB and B2 20 on WorldRuntime::castleSiege, the characters and the panels.
// None looks at the map, the scene or the encryption flag, and none takes rand() beyond what the panel registry opens.
namespace Client::CastleSiege::In
{
// 0x4e2b10 with a battle packet: B9 01 (0x4e0750), 02 (0x4e0790), 03 (0x4e07f0) and 05 (0x4e0860); BA (0x4cf1b0),
// BB (0x4e0f30) and B2 20 (0x4e04e0). What belongs to another wave or milestone stops, with its address.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyCastleBattlePacket(const Protocol::CastleSiege::CastleBattlePacket& packet, const CastleReceiveContext& context);
} // namespace Client::CastleSiege::In
