#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <vector>

// OBJECT_MODEL_MISSING, OBJECT_OUTSIDE_GRID and TOO_MANY_OBJECTS.
namespace Client::Checks
{
void CheckObjects(const Document::DocumentState& state, std::vector<Finding>& findings);
} // namespace Client::Checks
