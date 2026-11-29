#pragma once

#include "Checks/Finding.h"
#include "Document/DocumentState.h"

#include <span>
#include <vector>

// Every check of an install, and the findings the originals do not have (decision 4 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Checks
{
[[nodiscard]] std::vector<Finding> RunChecks(const Document::DocumentState& state);

// Whether each finding of `current` is beyond those of `original` with the same code and identity, counted one for
// one.
[[nodiscard]] std::vector<bool> NewMarks(std::span<const Finding> current, std::span<const Finding> original);
// The findings NewMarks marks.
[[nodiscard]] std::vector<Finding> NewFindings(std::span<const Finding> current, std::span<const Finding> original);
} // namespace Client::Checks
