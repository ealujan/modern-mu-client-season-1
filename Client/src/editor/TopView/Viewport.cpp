#include "TopView/Viewport.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Terrain/TerrainDefines.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>

namespace Client::TopView
{
namespace
{
constexpr float Side = static_cast<float>(Data::Terrain::TerrainSide);
constexpr float MinPixelsPerCell = 0.5f;
constexpr float MaxPixelsPerCell = 64.0f;
} // namespace

Viewport::Viewport(glm::vec2 size) : m_size(size)
{
    Fit();
}

void Viewport::Resize(glm::vec2 size)
{
    m_size = size;
}

glm::vec2 Viewport::ToWorld(glm::vec2 pixel) const
{
    return (pixel - m_size / 2.0f) / m_pixelsPerCell * Terrain::CellSize + m_center;
}

glm::vec2 Viewport::ToPixel(glm::vec2 world) const
{
    return (world - m_center) / Terrain::CellSize * m_pixelsPerCell + m_size / 2.0f;
}

float Viewport::PixelsPerCell() const
{
    return m_pixelsPerCell;
}

void Viewport::ZoomAt(glm::vec2 pixel, float factor)
{
    if (!(factor > 0.0f))
    {
        return;
    }
    const glm::vec2 world = ToWorld(pixel);
    m_pixelsPerCell = std::clamp(m_pixelsPerCell * factor, MinPixelsPerCell, MaxPixelsPerCell);
    m_center += world - ToWorld(pixel);
}

void Viewport::Pan(glm::vec2 pixels)
{
    m_center -= pixels / m_pixelsPerCell * Terrain::CellSize;
}

void Viewport::CenterOn(glm::vec2 world)
{
    m_center = world;
}

void Viewport::Fit()
{
    const float fit = std::min(m_size.x, m_size.y) / Side;
    m_pixelsPerCell = fit > 0.0f ? fit : MinPixelsPerCell;
    const float middle = Side * Terrain::CellSize / 2.0f;
    CenterOn({middle, middle});
}
} // namespace Client::TopView
