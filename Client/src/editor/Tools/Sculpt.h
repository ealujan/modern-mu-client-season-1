#pragma once

#include "Document/DocumentState.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <span>

// The height brush. Per dab and vertex of weight w: Raise h += s·w, Lower h -= s·w (s ≥ 0, in height bytes); Set
// h += (target - h)·min(1, s·w); Flatten the same with the target the byte at the vertex nearest path[0] before the
// stroke; Smooth h += (m - h)·min(1, s·w), m the mean of the 3 × 3 vertices around it inside the grid as the dab
// found them (0 ≤ s ≤ 1 for the last three). Rounded once, at the end.
namespace Client::Tools
{
enum class SculptMode : std::uint8_t
{
    Raise,
    Lower,
    Smooth,
    Flatten,
    Set,
};

struct SculptBrush
{
    SculptMode mode = SculptMode::Raise;
    float radius = 0.0f;
    float strength = 0.0f;
    std::uint8_t target = 0;
};

ToolResult Sculpt(const Document::World& world, const SculptBrush& brush, std::span<const glm::vec2> path);
} // namespace Client::Tools
