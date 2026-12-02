#pragma once

#include "Actors/In/MovementReplies.h"
#include "Combat/BlastEffectCalls.h"
#include "Combat/DamageNumbers.h"

namespace Client::Tests
{
// What the session's route lends the D7 (Session/Route.h).
inline Actors::In::DamageReplyCreators DamageCreators()
{
    return {.number = &Combat::CreateDamageNumber, .shield = &Combat::CreateBlastEffectOutsideTheStep};
}
} // namespace Client::Tests
