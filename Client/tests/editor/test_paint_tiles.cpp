#include "Tools/PaintTiles.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/Document.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Document::Document;
using Client::Tests::SmallInstall;
using Client::Tools::PaintTiles;
using Client::Tools::TileBrush;
using Client::Tools::TileLayer;

Document Painted(Document document, const TileBrush& brush, std::vector<glm::vec2> path)
{
    auto command = PaintTiles(document.State().worlds.at(1), brush, path);
    EXPECT_TRUE(command.HasValue());
    if (command.HasValue() && command.Value() != nullptr)
    {
        document.Execute(std::move(command).Value());
    }
    return document;
}

const auto& Mapping(const Document& document)
{
    return *document.State().worlds.at(1).mapping;
}

TEST(PaintTilesTest, PaintsTheBaseLayerInsideTheRadius)
{
    const Document document =
        Painted(Document(SmallInstall()), {TileLayer::Base, 9, 50.0f, 0.0f}, {{1050.0f, 1050.0f}});

    EXPECT_EQ(Mapping(document).layer1[CellIndex(10, 10)], 9);
    EXPECT_EQ(Mapping(document).layer1[CellIndex(11, 10)], 0);
    EXPECT_EQ(Mapping(document).layer1[CellIndex(9, 10)], 0);
    EXPECT_EQ(Mapping(document).layer1[CellIndex(10, 11)], 0);
    EXPECT_EQ(Mapping(document).layer2[CellIndex(10, 10)], 0);
}

TEST(PaintTilesTest, PaintsTheOverlayAndRaisesTheAlpha)
{
    const Document document =
        Painted(Document(SmallInstall()), {TileLayer::Overlay, 7, 100.0f, 1.0f}, {{1000.0f, 1000.0f}});

    for (const auto& [x, y] : std::array<std::array<std::uint8_t, 2>, 4>{{{9, 9}, {10, 9}, {9, 10}, {10, 10}}})
    {
        EXPECT_EQ(Mapping(document).layer2[CellIndex(x, y)], 7);
    }
    EXPECT_EQ(Mapping(document).layer2[CellIndex(11, 10)], 0);
    EXPECT_EQ(Mapping(document).alpha[CellIndex(10, 10)], 255);
    EXPECT_EQ(Mapping(document).alpha[CellIndex(11, 10)], 0);
    EXPECT_EQ(Mapping(document).layer1[CellIndex(10, 10)], 0);
}

TEST(PaintTilesTest, ANegativeStrengthLowersTheAlpha)
{
    auto state = SmallInstall();
    state.worlds.at(1).mapping->alpha.fill(255);

    const Document document =
        Painted(Document(std::move(state)), {TileLayer::Overlay, 7, 100.0f, -1.0f}, {{1000.0f, 1000.0f}});

    EXPECT_EQ(Mapping(document).alpha[CellIndex(10, 10)], 0);
    EXPECT_EQ(Mapping(document).alpha[CellIndex(11, 10)], 255);
}
} // namespace
