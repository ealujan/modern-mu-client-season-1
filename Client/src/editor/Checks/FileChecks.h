#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <vector>

// FILE_NOT_WRITTEN_AS_READ: MonsterSetBase.txt and gate.txt, written and read back as the GameServer reads them.
namespace Client::Checks
{
void CheckFiles(const Document::DocumentState& state, std::vector<Finding>& findings);
} // namespace Client::Checks
