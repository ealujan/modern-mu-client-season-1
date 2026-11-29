#include "Tools/StrokeCopy.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/CellCommands.h"
#include "Document/DocumentState.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Client::Tools
{
namespace
{
constexpr int Side = static_cast<int>(Data::Terrain::TerrainSide);
constexpr long LargestByte = 255;

std::size_t IndexOf(int x, int y)
{
    assert(x >= 0 && x < Side && y >= 0 && y < Side);
    return static_cast<std::size_t>(y) * Data::Terrain::TerrainSide + static_cast<std::size_t>(x);
}
} // namespace

StrokeCopy::StrokeCopy(const Document::World& world, Document::CellLayer layer) : m_world(&world), m_layer(layer)
{
    const std::vector<std::uint8_t> bytes = Document::ReadCells(world, layer, {0, 0, Side, Side});
    m_values.assign(bytes.begin(), bytes.end());
}

float StrokeCopy::At(int x, int y) const
{
    return m_values[IndexOf(x, y)];
}

float& StrokeCopy::At(int x, int y)
{
    return m_values[IndexOf(x, y)];
}

Document::CellPatch StrokeCopy::Patch(Document::CellRect rect) const
{
    assert(m_world != nullptr);
    Document::CellPatch patch{m_layer, rect, Document::ReadCells(*m_world, m_layer, rect), {}};
    patch.after.reserve(patch.before.size());
    for (int y = rect.top; y < rect.bottom; ++y)
    {
        for (int x = rect.left; x < rect.right; ++x)
        {
            patch.after.push_back(static_cast<std::uint8_t>(std::clamp(std::lround(At(x, y)), 0L, LargestByte)));
        }
    }
    return patch;
}
} // namespace Client::Tools
