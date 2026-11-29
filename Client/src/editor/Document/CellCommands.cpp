#include "Document/CellCommands.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace Client::Document
{
namespace
{
using Data::Terrain::TerrainLayer;

constexpr int Side = static_cast<int>(Data::Terrain::TerrainSide);

bool IsInsideTheGrid(CellRect rect)
{
    return rect.left >= 0 && rect.top >= 0 && rect.left <= rect.right && rect.top <= rect.bottom &&
           rect.right <= Side && rect.bottom <= Side;
}

std::size_t CellOf(int x, int y)
{
    return static_cast<std::size_t>(y) * Data::Terrain::TerrainSide + static_cast<std::size_t>(x);
}

template <typename WorldType> auto& LayerOf(WorldType& world, CellLayer layer)
{
    switch (layer)
    {
    case CellLayer::Heights:
        assert(world.heights != nullptr);
        return world.heights->heights;
    case CellLayer::Tiles1:
        assert(world.mapping != nullptr);
        return world.mapping->layer1;
    case CellLayer::Tiles2:
        assert(world.mapping != nullptr);
        return world.mapping->layer2;
    case CellLayer::Alpha:
        assert(world.mapping != nullptr);
        return world.mapping->alpha;
    case CellLayer::ClientAttributes:
        assert(world.attributes != nullptr);
        return world.attributes->cells;
    case CellLayer::ServerAttributes:
        break;
    }
    assert(world.serverAttributes != nullptr);
    return world.serverAttributes->cells;
}

FileKind FileOf(CellLayer layer)
{
    switch (layer)
    {
    case CellLayer::Heights:
        return FileKind::Heights;
    case CellLayer::Tiles1:
    case CellLayer::Tiles2:
    case CellLayer::Alpha:
        return FileKind::Mapping;
    case CellLayer::ClientAttributes:
        return FileKind::Attributes;
    case CellLayer::ServerAttributes:
        break;
    }
    return FileKind::ServerAttributes;
}

void WriteCells(TerrainLayer<std::uint8_t>& layer, CellRect rect, const std::vector<std::uint8_t>& cells)
{
    assert(IsInsideTheGrid(rect));
    assert(cells.size() == static_cast<std::size_t>((rect.right - rect.left) * (rect.bottom - rect.top)));
    std::size_t at = 0;
    for (int y = rect.top; y < rect.bottom; ++y)
    {
        for (int x = rect.left; x < rect.right; ++x)
        {
            layer[CellOf(x, y)] = cells[at++];
        }
    }
}

World& WorldIn(DocumentState& state, std::uint8_t number)
{
    const auto world = state.worlds.find(number);
    assert(world != state.worlds.end());
    return world->second;
}
} // namespace

bool HasLayer(const World& world, CellLayer layer)
{
    switch (layer)
    {
    case CellLayer::Heights:
        return world.heights != nullptr;
    case CellLayer::Tiles1:
    case CellLayer::Tiles2:
    case CellLayer::Alpha:
        return world.mapping != nullptr;
    case CellLayer::ClientAttributes:
        return world.attributes != nullptr;
    case CellLayer::ServerAttributes:
        break;
    }
    return world.serverAttributes != nullptr;
}

std::vector<std::uint8_t> ReadCells(const World& world, CellLayer layer, CellRect rect)
{
    assert(IsInsideTheGrid(rect));
    const TerrainLayer<std::uint8_t>& cells = LayerOf(world, layer);
    std::vector<std::uint8_t> read;
    read.reserve(static_cast<std::size_t>((rect.right - rect.left) * (rect.bottom - rect.top)));
    for (int y = rect.top; y < rect.bottom; ++y)
    {
        for (int x = rect.left; x < rect.right; ++x)
        {
            read.push_back(cells[CellOf(x, y)]);
        }
    }
    return read;
}

CellsCommand::CellsCommand(std::uint8_t world, std::vector<CellPatch> patches, std::string description)
    : m_world(world), m_patches(std::move(patches)), m_description(std::move(description))
{
}

DocumentChange CellsCommand::Apply(DocumentState& state)
{
    World& world = WorldIn(state, m_world);
    for (const CellPatch& patch : m_patches)
    {
        WriteCells(LayerOf(world, patch.layer), patch.rect, patch.after);
    }
    return Files();
}

DocumentChange CellsCommand::Revert(DocumentState& state)
{
    World& world = WorldIn(state, m_world);
    for (const CellPatch& patch : std::views::reverse(m_patches))
    {
        WriteCells(LayerOf(world, patch.layer), patch.rect, patch.before);
    }
    return Files();
}

DocumentChange CellsCommand::Files() const
{
    DocumentChange change;
    for (const CellPatch& patch : m_patches)
    {
        change = Merged(std::move(change), {{{FileOf(patch.layer), m_world}}});
    }
    return change;
}

std::string CellsCommand::Describe() const
{
    return m_description;
}

const std::vector<CellPatch>& CellsCommand::Patches() const
{
    return m_patches;
}
} // namespace Client::Document
