#include "Tools/PaintTiles.h"

#include "Core/Expected.h"
#include "Document/CellCommands.h"
#include "Document/DocumentState.h"
#include "Tools/Brush.h"
#include "Tools/StrokeCopy.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace Client::Tools
{
namespace
{
constexpr float OpaqueAlpha = 255.0f;

bool IsValid(const TileBrush& brush)
{
    if (!(brush.radius > 0.0f))
    {
        return false;
    }
    return brush.layer == TileLayer::Base ||
           (brush.strength != 0.0f && brush.strength >= -1.0f && brush.strength <= 1.0f);
}

// Every cell whose center a dab takes in gets `value`.
void PaintCells(StrokeCopy& cells, std::span<const glm::vec2> path, float radius, float value)
{
    for (const glm::vec2 point : path)
    {
        const Document::CellRect dab = DabBounds(std::span(&point, 1), radius, false);
        for (int y = dab.top; y < dab.bottom; ++y)
        {
            for (int x = dab.left; x < dab.right; ++x)
            {
                if (SquaredDistance(CellCenter(x, y), point) < radius * radius)
                {
                    cells.At(x, y) = value;
                }
            }
        }
    }
}

void BlendAlpha(StrokeCopy& alpha, std::span<const glm::vec2> path, const TileBrush& brush)
{
    const float target = brush.strength > 0.0f ? OpaqueAlpha : 0.0f;
    for (const glm::vec2 point : path)
    {
        const Document::CellRect dab = DabBounds(std::span(&point, 1), brush.radius, true);
        for (int y = dab.top; y < dab.bottom; ++y)
        {
            for (int x = dab.left; x < dab.right; ++x)
            {
                const float weight = BrushWeight(SquaredDistance(VertexPosition(x, y), point), brush.radius);
                float& value = alpha.At(x, y);
                value += (target - value) * std::min(1.0f, std::fabs(brush.strength) * weight);
            }
        }
    }
}
} // namespace

ToolResult PaintTiles(const Document::World& world, const TileBrush& brush, std::span<const glm::vec2> path)
{
    if (!Document::HasLayer(world, Document::CellLayer::Tiles1))
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    if (!IsValid(brush))
    {
        return Core::Unexpected(ToolError::InvalidBrush);
    }
    const Document::CellLayer tiles =
        brush.layer == TileLayer::Base ? Document::CellLayer::Tiles1 : Document::CellLayer::Tiles2;
    StrokeCopy cells(world, tiles);
    PaintCells(cells, path, brush.radius, static_cast<float>(brush.tile));
    std::vector<Document::CellPatch> patches{cells.Patch(DabBounds(path, brush.radius, false))};
    if (brush.layer == TileLayer::Overlay)
    {
        StrokeCopy alpha(world, Document::CellLayer::Alpha);
        BlendAlpha(alpha, path, brush);
        patches.push_back(alpha.Patch(DabBounds(path, brush.radius, true)));
    }
    return CellsChange(world.number, patches, "Paint tiles");
}
} // namespace Client::Tools
