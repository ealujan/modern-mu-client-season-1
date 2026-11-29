#include "Tools/PaintAttributes.h"

#include "Core/Expected.h"
#include "Document/CellCommands.h"
#include "Document/DocumentState.h"
#include "ServerData/AttributeBits.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Client::Tools
{
namespace
{
bool IsValid(const AttributeBrush& brush)
{
    const auto painted = static_cast<std::uint8_t>(brush.set | brush.clear);
    return brush.radius > 0.0f && (painted & ~PaintableAttributeBits) == 0 && (brush.set & brush.clear) == 0;
}

bool TakesIn(std::span<const glm::vec2> path, int x, int y, float radius)
{
    for (const glm::vec2 point : path)
    {
        if (SquaredDistance(CellCenter(x, y), point) < radius * radius)
        {
            return true;
        }
    }
    return false;
}

template <typename Paint>
Document::CellPatch PaintedCells(const Document::World& world, Document::CellLayer layer, Document::CellRect rect,
                                 std::span<const glm::vec2> path, float radius, Paint paint)
{
    Document::CellPatch patch{layer, rect, Document::ReadCells(world, layer, rect), {}};
    patch.after = patch.before;
    std::size_t at = 0;
    for (int y = rect.top; y < rect.bottom; ++y)
    {
        for (int x = rect.left; x < rect.right; ++x, ++at)
        {
            if (TakesIn(path, x, y, radius))
            {
                patch.after[at] = paint(patch.after[at]);
            }
        }
    }
    return patch;
}
} // namespace

ToolResult PaintAttributes(const Document::World& world, const AttributeBrush& brush, std::span<const glm::vec2> path)
{
    const bool client = brush.sides != AttributeSides::Server;
    const bool server = brush.sides != AttributeSides::Client;
    if ((client && !Document::HasLayer(world, Document::CellLayer::ClientAttributes)) ||
        (server && !Document::HasLayer(world, Document::CellLayer::ServerAttributes)))
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    if (!IsValid(brush))
    {
        return Core::Unexpected(ToolError::InvalidBrush);
    }
    const Document::CellRect rect = DabBounds(path, brush.radius, false);
    std::vector<Document::CellPatch> patches;
    if (client)
    {
        patches.push_back(PaintedCells(world, Document::CellLayer::ClientAttributes, rect, path, brush.radius,
                                       [&brush](std::uint8_t cell)
                                       { return static_cast<std::uint8_t>((cell | brush.set) & ~brush.clear); }));
    }
    if (server)
    {
        patches.push_back(PaintedCells(world, Document::CellLayer::ServerAttributes, rect, path, brush.radius,
                                       [&brush](std::uint8_t cell)
                                       { return ServerData::ServerCellAfterStroke(cell, brush.set, brush.clear); }));
    }
    return CellsChange(world.number, patches, "Paint attributes");
}
} // namespace Client::Tools
