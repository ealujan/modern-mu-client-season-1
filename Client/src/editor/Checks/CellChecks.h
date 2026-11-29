#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <vector>

// ATTRIBUTE_SIDES_DIFFER and DATA_ERROR_CELL.
namespace Client::Checks
{
void CheckCells(const Document::DocumentState& state, std::vector<Finding>& findings);
} // namespace Client::Checks
