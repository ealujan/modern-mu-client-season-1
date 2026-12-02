#pragma once

#include "Effects/ActorEffectHooks.h"
#include "Kernel/WorldState.h"

#include <memory>

namespace Client::Tests
{
// What App::GameClient lends its world before the first frame: the effect spawner (Kernel::IEffectSpawner).
inline void LendTheWorldPorts(Kernel::WorldState& world)
{
    static const Joints::EffectSpawner spawner;
    world.LendEffectSpawner(spawner);
}

inline std::unique_ptr<Kernel::WorldState> LentWorld()
{
    auto world = std::make_unique<Kernel::WorldState>();
    LendTheWorldPorts(*world);
    return world;
}
} // namespace Client::Tests
