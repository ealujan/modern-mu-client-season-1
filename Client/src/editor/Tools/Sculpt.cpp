#include "Tools/Sculpt.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Document/CellCommands.h"
#include "Document/DocumentState.h"
#include "Terrain/TerrainDefines.h"
#include "Tools/Brush.h"
#include "Tools/StrokeCopy.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <span>

namespace Client::Tools
{
namespace
{
constexpr int Side = static_cast<int>(Data::Terrain::TerrainSide);

bool IsValid(const SculptBrush& brush)
{
    if (!(brush.radius > 0.0f) || !(brush.strength >= 0.0f))
    {
        return false;
    }
    const bool towardsAValue =
        brush.mode == SculptMode::Smooth || brush.mode == SculptMode::Flatten || brush.mode == SculptMode::Set;
    return !towardsAValue || brush.strength <= 1.0f;
}

int NearestVertex(float coordinate)
{
    return std::clamp(static_cast<int>(std::lround(coordinate / Terrain::CellSize)), 0, Side - 1);
}

float MeanAround(const StrokeCopy& heights, int x, int y)
{
    float sum = 0.0f;
    int count = 0;
    for (int row = std::max(y - 1, 0); row <= std::min(y + 1, Side - 1); ++row)
    {
        for (int column = std::max(x - 1, 0); column <= std::min(x + 1, Side - 1); ++column)
        {
            sum += heights.At(column, row);
            ++count;
        }
    }
    return sum / static_cast<float>(count);
}
} // namespace

ToolResult Sculpt(const Document::World& world, const SculptBrush& brush, std::span<const glm::vec2> path)
{
    if (!Document::HasLayer(world, Document::CellLayer::Heights))
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    if (!IsValid(brush))
    {
        return Core::Unexpected(ToolError::InvalidBrush);
    }
    const Document::CellRect bounds = DabBounds(path, brush.radius, true);
    StrokeCopy heights(world, Document::CellLayer::Heights);
    float target = static_cast<float>(brush.target);
    if (brush.mode == SculptMode::Flatten && !path.empty())
    {
        target = heights.At(NearestVertex(path.front().x), NearestVertex(path.front().y));
    }
    for (const glm::vec2 point : path)
    {
        const StrokeCopy before = brush.mode == SculptMode::Smooth ? heights : StrokeCopy();
        const Document::CellRect dab = DabBounds(std::span(&point, 1), brush.radius, true);
        for (int y = dab.top; y < dab.bottom; ++y)
        {
            for (int x = dab.left; x < dab.right; ++x)
            {
                const float weight = BrushWeight(SquaredDistance(VertexPosition(x, y), point), brush.radius);
                if (weight == 0.0f)
                {
                    continue;
                }
                float& height = heights.At(x, y);
                const float step = std::min(1.0f, brush.strength * weight);
                switch (brush.mode)
                {
                case SculptMode::Raise:
                    height += brush.strength * weight;
                    break;
                case SculptMode::Lower:
                    height -= brush.strength * weight;
                    break;
                case SculptMode::Smooth:
                    height += (MeanAround(before, x, y) - height) * step;
                    break;
                case SculptMode::Flatten:
                case SculptMode::Set:
                    height += (target - height) * step;
                    break;
                }
            }
        }
    }
    const Document::CellPatch patch = heights.Patch(bounds);
    return CellsChange(world.number, std::span(&patch, 1), "Sculpt");
}
} // namespace Client::Tools
