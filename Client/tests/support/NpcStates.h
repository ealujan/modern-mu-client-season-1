#pragma once

#include "CastleSiege/CastleSiegeState.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindows.h"

namespace Client::Tests
{
// The NPC windows' states of `world`, as Session::GamePanelSet hands them over.
inline Npc::NpcWindowStates NpcStatesOf(Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    return Npc::NpcWindowStates{.npc = runtime.npcWindows,
                                .items = runtime.items,
                                .chaosMix = runtime.chaosMix,
                                .taxes = runtime.castleSiege.taxes};
}
} // namespace Client::Tests
