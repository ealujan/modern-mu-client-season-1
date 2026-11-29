#pragma once

#include "Document/DocumentState.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <span>

// The attribute brush: each cell it takes in becomes (c | set) & ~clear on the client, and
// ServerData::ServerCellAfterStroke on the server. 0x02 and 0x80 are never painted: the game sets them itself.
namespace Client::Tools
{
inline constexpr std::uint8_t PaintableAttributeBits = 0x7D;

enum class AttributeSides : std::uint8_t
{
    Both,
    Client,
    Server,
};

struct AttributeBrush
{
    std::uint8_t set = 0;
    std::uint8_t clear = 0;
    float radius = 0.0f;
    AttributeSides sides = AttributeSides::Both;
};

ToolResult PaintAttributes(const Document::World& world, const AttributeBrush& brush, std::span<const glm::vec2> path);
} // namespace Client::Tools
