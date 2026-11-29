#pragma once

#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <map>
#include <vector>

// Every present file of a state as its writer gives it: "reverts to the same bytes" compares two of these.
namespace Client::Tests
{
using WrittenFileMap = std::map<Document::DocumentFile, std::vector<std::byte>>;

[[nodiscard]] WrittenFileMap WrittenFiles(const Document::DocumentState& state);
} // namespace Client::Tests
