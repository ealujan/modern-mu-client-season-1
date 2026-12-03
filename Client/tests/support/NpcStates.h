#pragma once

#include "CastleSiege/CastleSiegeState.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindows.h"

namespace Client::Tests
{
// The NPC windows' states of `world`, as Session::GamePanelSet hands them over.
inline Npc::NpcWindowStates NpcStatesOf(Kernel::WorldState& world)
{
    Session::RuntimeStates& runtime = world.States();
    return Npc::NpcWindowStates{.npc = runtime.npcWindows,
                                .items = runtime.items,
                                .chaosMix = runtime.chaosMix,
                                .taxes = runtime.castleSiege.taxes};
}
} // namespace Client::Tests
