#pragma once

#include "CastleSiege/CastleReceiveContext.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"

namespace Client::Tests
{
// The castle's states of `world`, as Session::GamePanelSet hands them over.
inline CastleSiege::CastleStates CastleStatesOf(Kernel::WorldState& world)
{
    Session::RuntimeStates& runtime = world.States();
    return CastleSiege::CastleStates{.castle = runtime.castleSiege, .chat = runtime.chat};
}
} // namespace Client::Tests
