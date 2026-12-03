#pragma once

#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Skills/AttackStep.h"

namespace Client::Tests
{
// The attack step's states of `world`, as Session::CharacterStepHooks hands them over.
inline Skills::AttackStates AttackStatesOf(Kernel::WorldState& world)
{
    Session::RuntimeStates& runtime = world.States();
    return Skills::AttackStates{.skills = runtime.skills, .guild = runtime.guild};
}
} // namespace Client::Tests
