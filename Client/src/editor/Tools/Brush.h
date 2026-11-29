#pragma once

#include "Core/Expected.h"
#include "Document/CellCommands.h"
#include "Document/Command.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <memory>
#include <span>

// What every brush shares (decision 6 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md): positions in
// world units, heights and the alpha per vertex at (100x, 100y), tiles and attributes per cell at its center.
namespace Client::Tools
{
enum class ToolError : std::uint8_t
{
    LayerMissing,
    InvalidBrush,
    IndexOutOfRange,
    OutsideTheGrid,
    NoFreeNumber,
    InvalidValue,
};

// A null command: the intent changes nothing.
using ToolResult = Core::Expected<std::unique_ptr<Document::Command>, ToolError>;

// (1 - d²/r²)² inside the radius, 0 on it and outside.
[[nodiscard]] float BrushWeight(float squaredDistance, float radius) noexcept;

// The vertices or cells a dab of `radius` at each point of `path` can reach, clipped to the grid.
[[nodiscard]] Document::CellRect DabBounds(std::span<const glm::vec2> path, float radius, bool vertices);

[[nodiscard]] glm::vec2 VertexPosition(int x, int y) noexcept;
[[nodiscard]] glm::vec2 CellCenter(int x, int y) noexcept;

[[nodiscard]] float SquaredDistance(glm::vec2 a, glm::vec2 b) noexcept;

// A cell layer's rectangle as one patch, or a null command when `after` is what the world holds.
[[nodiscard]] ToolResult CellsChange(std::uint8_t world, std::span<const Document::CellPatch> patches,
                                     const char* description);
} // namespace Client::Tools
