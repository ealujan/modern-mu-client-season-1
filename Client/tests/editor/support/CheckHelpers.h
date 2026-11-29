#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <cstdint>
#include <string_view>
#include <vector>

// What the check tests share: the codes of a run, and walls painted on both copies of the small install's World 1.
namespace Client::Tests
{
[[nodiscard]] std::vector<std::string_view> CodesOf(const std::vector<Checks::Finding>& findings);

// Cells [left, right) × [top, bottom) of World 1 get `value` on the client's and the server's copy.
void PaintBothCopies(Document::DocumentState& state, int left, int top, int right, int bottom, std::uint8_t value);
} // namespace Client::Tests
