#pragma once

#include "Actors/MovementReplies.h"
#include "Combat/BlastEffectCalls.h"
#include "Combat/DamageNumbers.h"

namespace Client::Tests
{
// What the session's route lends the D7 (Session/Route.h).
inline Actors::DamageReplyCreators DamageCreators()
{
    return {.number = &Combat::CreateDamageNumber, .shield = &Combat::CreateBlastEffectOutsideTheStep};
}
} // namespace Client::Tests
