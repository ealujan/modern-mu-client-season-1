#pragma once

#include "Document/DocumentState.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <span>

// The tile brush. Base: the cells it takes in get `tile` in layer 1. Overlay: they get `tile` in layer 2, and each
// vertex of weight w moves its alpha towards 255 (strength above 0) or 0 (below 0) by min(1, |s|·w), -1 ≤ s ≤ 1 and
// not 0.
namespace Client::Tools
{
enum class TileLayer : std::uint8_t
{
    Base,
    Overlay,
};

struct TileBrush
{
    TileLayer layer = TileLayer::Base;
    std::uint8_t tile = 0;
    float radius = 0.0f;
    float strength = 0.0f;
};

ToolResult PaintTiles(const Document::World& world, const TileBrush& brush, std::span<const glm::vec2> path);
} // namespace Client::Tools
