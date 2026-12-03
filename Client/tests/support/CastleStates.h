#pragma once

#include "CastleSiege/CastleReceiveContext.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"

namespace Client::Tests
{
// The castle's states of `world`, as Session::GamePanelSet hands them over.
inline CastleSiege::CastleStates CastleStatesOf(Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    return CastleSiege::CastleStates{.castle = runtime.castleSiege, .chat = runtime.chat};
}
} // namespace Client::Tests
