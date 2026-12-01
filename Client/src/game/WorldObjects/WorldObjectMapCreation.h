#pragma once

#include "WorldObjects/WorldObjects.h"
#include "Kernel/WorldObject.h"

#include <optional>

namespace Client::WorldObjects
{
// 0x606660's default chain: each handler keeps its guard/return and reads the map on entry. Unsupported is an
// integration gate; it does not vouch for the missing transitive behavior.
[[nodiscard]] std::optional<WorldObjectCreationError>
ApplyDefaultWorldObjectCreation(Kernel::WorldObject& object, WorldObjectCreationContext& context);
} // namespace Client::WorldObjects
