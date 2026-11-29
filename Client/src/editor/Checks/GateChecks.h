#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <vector>

// GATE_TARGET_MISSING, GATE_MAP_NOT_LOADED, GATE_TARGET_BLOCKED and GATE_ONE_SIDE, on gate.txt and on Gate.bmd.
namespace Client::Checks
{
void CheckGates(const Document::DocumentState& state, std::vector<Finding>& findings);
} // namespace Client::Checks
