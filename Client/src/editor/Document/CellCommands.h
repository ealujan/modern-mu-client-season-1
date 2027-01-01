#pragma once

#include "Data/Terrain/TerrainGrid.h"
#include "Document/Command.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// A world's per-cell layers changed as rectangles of bytes. Heights and the alpha are per vertex in the game and per
// cell in the files: here they are all cells of the 256 × 256 grid.
namespace Client::Document
{
enum class CellLayer : std::uint8_t
{
    Heights,
    Tiles1,
    Tiles2,
    Alpha,
    // The byte the game reads; a two-byte file's high bytes never change.
    ClientAttributes,
    ServerAttributes,
};

// The place of (x, y) in a layer.
[[nodiscard]] inline std::size_t CellOf(int x, int y)
{
    return static_cast<std::size_t>(y) * Data::Terrain::TerrainSide + static_cast<std::size_t>(x);
}

// Half-open, inside 0..256.
struct CellRect
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;

    friend bool operator==(const CellRect&, const CellRect&) = default;
};

// Row by row.
struct CellPatch
{
    CellLayer layer = CellLayer::Heights;
    CellRect rect;
    std::vector<std::uint8_t> before;
    std::vector<std::uint8_t> after;
};

[[nodiscard]] bool HasLayer(const World& world, CellLayer layer);

// Row by row; the layer must be present.
[[nodiscard]] std::vector<std::uint8_t> ReadCells(const World& world, CellLayer layer, CellRect rect);

class CellsCommand final : public Command
{
public:
    CellsCommand(std::uint8_t world, std::vector<CellPatch> patches, std::string description);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

    [[nodiscard]] const std::vector<CellPatch>& Patches() const;

private:
    [[nodiscard]] DocumentChange Files() const;

    std::uint8_t m_world;
    std::vector<CellPatch> m_patches;
    std::string m_description;
};
} // namespace Client::Document
