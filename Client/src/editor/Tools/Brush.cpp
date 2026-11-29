#include "Tools/Brush.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/CellCommands.h"
#include "Document/Command.h"
#include "Terrain/TerrainDefines.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tools
{
namespace
{
constexpr int Side = static_cast<int>(Data::Terrain::TerrainSide);
constexpr float HalfACell = Terrain::CellSize / 2.0f;

int Clipped(float index)
{
    return std::clamp(static_cast<int>(std::floor(index)), 0, Side);
}
} // namespace

float BrushWeight(float squaredDistance, float radius) noexcept
{
    const float squaredRadius = radius * radius;
    if (!(squaredDistance < squaredRadius))
    {
        return 0.0f;
    }
    const float falloff = 1.0f - squaredDistance / squaredRadius;
    return falloff * falloff;
}

Document::CellRect DabBounds(std::span<const glm::vec2> path, float radius, bool vertices)
{
    const float offset = vertices ? 0.0f : HalfACell;
    Document::CellRect bounds{Side, Side, 0, 0};
    for (const glm::vec2 point : path)
    {
        bounds.left = std::min(bounds.left, Clipped((point.x - radius - offset) / Terrain::CellSize));
        bounds.top = std::min(bounds.top, Clipped((point.y - radius - offset) / Terrain::CellSize));
        bounds.right = std::max(bounds.right, Clipped((point.x + radius - offset) / Terrain::CellSize + 1.0f));
        bounds.bottom = std::max(bounds.bottom, Clipped((point.y + radius - offset) / Terrain::CellSize + 1.0f));
    }
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom)
    {
        return {};
    }
    return bounds;
}

glm::vec2 VertexPosition(int x, int y) noexcept
{
    return {static_cast<float>(x) * Terrain::CellSize, static_cast<float>(y) * Terrain::CellSize};
}

glm::vec2 CellCenter(int x, int y) noexcept
{
    return VertexPosition(x, y) + glm::vec2{HalfACell, HalfACell};
}

float SquaredDistance(glm::vec2 a, glm::vec2 b) noexcept
{
    const glm::vec2 difference = a - b;
    return difference.x * difference.x + difference.y * difference.y;
}

ToolResult CellsChange(std::uint8_t world, std::span<const Document::CellPatch> patches, const char* description)
{
    std::vector<Document::CellPatch> changed;
    for (const Document::CellPatch& patch : patches)
    {
        if (patch.before != patch.after)
        {
            changed.push_back(patch);
        }
    }
    if (changed.empty())
    {
        return std::unique_ptr<Document::Command>();
    }
    return std::unique_ptr<Document::Command>(
        std::make_unique<Document::CellsCommand>(world, std::move(changed), std::string(description)));
}
} // namespace Client::Tools
