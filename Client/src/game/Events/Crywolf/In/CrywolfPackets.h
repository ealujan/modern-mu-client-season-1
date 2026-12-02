#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Events/Events.h"

#include <string>

namespace Client::Kernel
{
struct WorldRuntime;
} // namespace Client::Kernel

namespace Client::Events::In
{
struct EventPacketContext;
struct EventPacketResult;
} // namespace Client::Events::In

// What Crywolf's BD do on arrival (CL9 milestone 11, 04 § Los eventos): its state and stage, the altars, the contract,
// the timer, the boss, the rank and the results, with the events' context and result (Events/In/EventPackets.h).
namespace Client::Events::Crywolf::In
{
[[nodiscard]] GAME_API Core::Expected<Events::In::EventPacketResult, std::string>
ApplyCrywolfPacket(const Protocol::Events::CrywolfPacket& packet, const Events::In::EventPacketContext& context);

// 0x42fdc0: the Crywolf interface globals to their initial value, the state and the stage at 0, the arrival's chosen
// NPC (0x6c8e54, Kernel::ChosenNpc) and the second of the chosen targets (0x6c8e2c) at −1. Called by the
// return to the selection (0x4c363a) and BD 00 with stage 6.
GAME_API void ResetTheCrywolfInterface(Kernel::WorldRuntime& runtime);
} // namespace Client::Events::Crywolf::In
