#include "Checks/CellChecks.h"

#include "Checks/AttributeCells.h"
#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Document/DocumentState.h"
#include "Maps/WorldFolder.h"
#include "ServerData/AttributeBits.h"
#include "ServerData/ServerAttributesFile.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Client::Checks
{
namespace
{
struct DataErrorCell
{
    std::uint8_t map = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    std::uint16_t value = 0;
};

// Q-C26: the jump table at 0x5f863c, one cell of each of the first five maps, compared as a WORD.
constexpr std::array<DataErrorCell, 5> DataErrorCells{{
    {0, 135, 123, 5},
    {1, 227, 120, 4},
    {2, 208, 55, 5},
    {3, 186, 119, 5},
    {4, 193, 75, 5},
}};
constexpr int HighByteShift = 8;

std::string CellName(std::uint8_t world, std::uint8_t x, std::uint8_t y)
{
    return "World" + std::to_string(world) + " cell " + std::to_string(x) + " " + std::to_string(y);
}

void CheckSides(std::uint8_t number, const Document::World& world, std::vector<Finding>& findings)
{
    if (!world.attributes || !world.serverAttributes)
    {
        return;
    }
    for (std::size_t y = 0; y < Data::Terrain::TerrainSide; ++y)
    {
        for (std::size_t x = 0; x < Data::Terrain::TerrainSide; ++x)
        {
            const auto cellX = static_cast<std::uint8_t>(x);
            const auto cellY = static_cast<std::uint8_t>(y);
            const std::size_t cell = Data::Terrain::CellIndex(cellX, cellY);
            if (((world.attributes->cells[cell] ^ world.serverAttributes->cells[cell]) &
                 ServerData::SharedAttributeBits) != 0)
            {
                findings.push_back({Codes::AttributeSidesDiffer, Severity::Warning, CellPlace{number, cellX, cellY},
                                    CellName(number, cellX, cellY) +
                                        ": the client's and the server's copy differ in 0x01, 0x04 or 0x08",
                                    CellName(number, cellX, cellY)});
            }
        }
    }
}

void CheckDataErrorCells(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    for (const DataErrorCell& expected : DataErrorCells)
    {
        const Data::Terrain::TerrainAttributesFile* attributes = ClientAttributesOf(state, expected.map);
        if (attributes == nullptr)
        {
            continue;
        }
        const std::size_t cell = Data::Terrain::CellIndex(expected.x, expected.y);
        const int high = attributes->highBytes ? (*attributes->highBytes)[cell] : 0;
        if ((attributes->cells[cell] | (high << HighByteShift)) != expected.value)
        {
            const auto world = static_cast<std::uint8_t>(Maps::WorldFolderNumber(expected.map));
            findings.push_back({Codes::DataErrorCell, Severity::Error, CellPlace{world, expected.x, expected.y},
                                CellName(world, expected.x, expected.y) + " must be " + std::to_string(expected.value) +
                                    " or the game stops with \"Data error\"",
                                CellName(world, expected.x, expected.y)});
        }
    }
}
} // namespace

void CheckCells(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    for (const auto& [number, world] : state.worlds)
    {
        CheckSides(number, world, findings);
    }
    CheckDataErrorCells(state, findings);
}
} // namespace Client::Checks
