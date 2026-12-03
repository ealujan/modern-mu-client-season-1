#pragma once

#include "Kernel/WorldState.h"
#include "Session/RuntimeStates.h"

#include <memory>
#include <utility>

namespace Client::Tests
{
// The modules' states back to how the world starts them. The fresh copy is built on the heap: RuntimeStates passes
// 250 KB, too much for MSVC Debug's 1 MB stack.
inline void ResetStates(Kernel::WorldState& world)
{
    world.States() = std::move(*std::make_unique<Session::RuntimeStates>());
}
} // namespace Client::Tests
