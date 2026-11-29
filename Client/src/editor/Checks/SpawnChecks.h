#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <vector>

// SPAWN_TYPE_UNKNOWN, SPAWN_MAP_NOT_LOADED, SPAWN_VALUE_TRUNCATED, SPAWN_AREA_BLOCKED and TOO_MANY_SPAWNS, with the
// GameServer's rules (decision 5 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Checks
{
void CheckSpawns(const Document::DocumentState& state, std::vector<Finding>& findings);
} // namespace Client::Checks
