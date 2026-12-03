#include "Terrain/TerrainAttributeQuery.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Math/Ftol.h"
#include "Terrain/ITerrainAttributeQuerySource.h"
#include "Terrain/TerrainAttributeNeighbours.h"

#include <cstddef>
#include <cstdint>

namespace Client::Terrain
{
namespace
{
// 0x5f82c0: the native base of the same WORD layer as TerrainAttributes::cells.
constexpr std::uint32_t AttributeBase = 0x07d0d348;
constexpr unsigned RowShift = 8;
constexpr unsigned WordShift = 1;
constexpr std::uint32_t HighHalfMask = 0xffff0000;
constexpr std::uint32_t AttributeBytes = Data::Terrain::TerrainCellCount * sizeof(std::uint16_t);

// 0x5f82c3..0x5f82ee: the row and then the column, each with its own read of the factor.
std::uint32_t QueriedAddress(float x, float y, float rowScale, float columnScale)
{
    const double productY = static_cast<double>(y) * static_cast<double>(rowScale);
    const auto row = static_cast<std::uint32_t>(Math::FtolLow(productY));
    const double productX = static_cast<double>(x) * static_cast<double>(columnScale);
    const auto column = static_cast<std::uint32_t>(Math::FtolLow(productX));
    const std::uint32_t index = (row << RowShift) + column;
    return AttributeBase - (index << WordShift);
}
} // namespace

Core::Expected<std::uint32_t, TerrainAttributeQueryError> TerrainAttributeQueryAt(ITerrainAttributeQuerySource& source,
                                                                                  float x, float y)
{
    const float rowScale = source.ReadScale();
    const float columnScale = source.ReadScale();
    const std::uint32_t address = QueriedAddress(x, y, rowScale, columnScale);
    const auto& attributes = source.Attributes();
    // The native wrap first; only then is what the port can represent checked.
    const std::uint32_t offset = address - AttributeBase;
    if (offset >= AttributeBytes)
    {
        return Core::Unexpected(TerrainAttributeQueryError::UnrepresentedAddress);
    }
    const auto cell = static_cast<std::size_t>(offset >> WordShift);
    const std::uint16_t word = attributes.cells[cell];
    return (address & HighHalfMask) | word;
}
Core::Expected<std::uint32_t, TerrainAttributeQueryError>
TerrainAttributeQueryAt(const Data::Terrain::TerrainAttributes& attributes, float x, float y)
{
    class FixedQuery final : public ITerrainAttributeQuerySource
    {
    public:
        explicit FixedQuery(const Data::Terrain::TerrainAttributes& value) : m_attributes(value) {}
        float ReadScale() override
        {
            return TerrainAttributeQueryScale;
        }
        const Data::Terrain::TerrainAttributes& Attributes() override
        {
            return m_attributes;
        }

    private:
        const Data::Terrain::TerrainAttributes& m_attributes;
    };
    FixedQuery source(attributes);
    return TerrainAttributeQueryAt(source, x, y);
}

Core::Expected<std::uint32_t, TerrainAttributeQueryError>
TerrainAttributeQueryAt(const Data::Terrain::TerrainAttributes& attributes,
                        const TerrainAttributeNeighbours& neighbours, float x, float y, std::uint16_t tested)
{
    const std::uint32_t address = QueriedAddress(x, y, TerrainAttributeQueryScale, TerrainAttributeQueryScale);
    const std::uint32_t offset = address - AttributeBase;
    if (offset < AttributeBytes)
    {
        return (address & HighHalfMask) | attributes.cells[static_cast<std::size_t>(offset >> WordShift)];
    }
    const auto word = TerrainAttributeNeighbourAt(neighbours, address, tested);
    if (!word.HasValue())
    {
        return Core::Unexpected(TerrainAttributeQueryError::UnrepresentedAddress);
    }
    return (address & HighHalfMask) | word.Value();
}
} // namespace Client::Terrain
