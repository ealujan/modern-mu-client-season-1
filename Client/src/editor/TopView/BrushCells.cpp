#include "TopView/BrushCells.h"

#include "Document/CellCommands.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>

#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace Client::TopView
{
std::vector<CellWeight> BrushCells(glm::vec2 center, float radius, bool vertices)
{
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(radius) || radius <= 0.0f)
    {
        return {};
    }

    const Document::CellRect bounds = Tools::DabBounds(std::span(&center, 1), radius, vertices);
    std::vector<CellWeight> cells;
    for (int y = bounds.top; y < bounds.bottom; ++y)
    {
        for (int x = bounds.left; x < bounds.right; ++x)
        {
            const glm::vec2 position = vertices ? Tools::VertexPosition(x, y) : Tools::CellCenter(x, y);
            const float weight = Tools::BrushWeight(Tools::SquaredDistance(position, center), radius);
            if (weight > 0.0f)
            {
                cells.push_back({static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), weight});
            }
        }
    }
    return cells;
}
} // namespace Client::TopView
