#pragma once

#include "Models/LogicalAccess.h"
#include "Ui/GameHudContext.h"

namespace Client::Ui
{
// An access to the own record ([0x7681eb4]): opens for free and, if it leaves it at 0, closes with 3848 rand().
[[nodiscard]] inline Models::LogicalAccess OwnAccess(GameHudContext& context)
{
    return Models::LogicalAccess(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
}
} // namespace Client::Ui
