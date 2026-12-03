#pragma once

#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Skills/AttackStep.h"

namespace Client::Tests
{
// The attack step's states of `world`, as Session::CharacterStepHooks hands them over.
inline Skills::AttackStates AttackStatesOf(Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    return Skills::AttackStates{.skills = runtime.skills, .guild = runtime.guild};
}
} // namespace Client::Tests
