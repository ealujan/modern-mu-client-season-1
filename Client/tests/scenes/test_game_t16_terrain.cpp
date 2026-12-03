#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/TerrainPicking.h"
#include "Terrain/TerrainPickingSegment.h"
#include "Terrain/TerrainPickingState.h"
#include "Terrain/TerrainPickingTarget.h"
#include "Terrain/WorldTerrain.h"
#include "support/GoldenDir.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace
{
class GameT16TerrainContract : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<int>
{
};

// Reader and picking of the real terrain: it does NOT claim that the matching scene loads or walks. It keeps rows 5/35
// as missing files and lets 30/34 be studied without inventing their .att selector.
TEST_P(GameT16TerrainContract, ArchivedCornersFeedPickingAndHeightWithoutClaimingACompleteScene)
{
    const auto map = static_cast<std::uint8_t>(GetParam());
    const auto terrain = Client::Terrain::LoadWorldTerrain(m_dataRoot, map);
    if (map == 5 || map == 35)
    {
        ASSERT_FALSE(terrain.HasValue());
        EXPECT_NE(terrain.Error().find(map == 5 ? "World6" : "World36"), std::string::npos);
        RecordProperty("scope", "missing archive; Q-C180 quit/notice remains separate");
        return;
    }
    ASSERT_TRUE(terrain.HasValue()) << terrain.Error();
    const auto& attributes = *terrain.Value().attributes;
    const auto& heights = *terrain.Value().heights;
    // Interior 012 with weights 1/4, 1/2, 1/4: a geometric oracle independent of the picker.
    constexpr std::uint8_t X = 13;
    constexpr std::uint8_t Y = 13;
    constexpr float HitX = 1375;
    constexpr float HitY = 1325;
    const Client::Terrain::TerrainView view{.heights = &heights, .attributes = &attributes, .map = map};
    Client::Terrain::TerrainPickingState state;
    Client::Terrain::TerrainPickingTarget target;
    const Client::Terrain::TerrainPickingSegment ray{{HitX, HitY, 1600}, {HitX, HitY, -400}};
    const Client::Terrain::TerrainRange range{12, 12, 12, 12};
    const Client::Terrain::TerrainPolygon polygon{.everything = true};
    const auto picked = Client::Terrain::PickTerrainTarget(state, target, view, range, polygon, ray);
    ASSERT_TRUE(picked.HasValue()) << picked.Error();
    ASSERT_TRUE(picked.Value());
    EXPECT_EQ(target.x, X);
    EXPECT_EQ(target.y, Y);
    EXPECT_FLOAT_EQ(state.hit.x, HitX);
    EXPECT_FLOAT_EQ(state.hit.y, HitY);
    const std::array<std::size_t, 3> triangle{Client::Data::Terrain::CellIndex(X, Y),
                                              Client::Data::Terrain::CellIndex(X + 1, Y),
                                              Client::Data::Terrain::CellIndex(X + 1, Y + 1)};
    std::array<double, 3> z{};
    for (std::size_t i = 0; i < triangle.size(); ++i)
        z[i] = (attributes.cells[triangle[i]] & Client::Terrain::FixedHeightBit) != 0 ? view.fixedHeight
                                                                                      : heights.cells[triangle[i]];
    EXPECT_NEAR(state.hit.z, (z[0] + 2 * z[1] + z[2]) / 4, 0.0002);
    // At a vertex, the bilinear height has an exact oracle even if it differs from the triangulation.
    constexpr float InsideVertexBias = 0.01f;
    const float vertexX = static_cast<float>(X) * 100 + InsideVertexBias;
    const float vertexY = static_cast<float>(Y) * 100 + InsideVertexBias;
    EXPECT_NEAR(Client::Terrain::TerrainHeightAt(heights, attributes, vertexX, vertexY), z[0], 0.01);
    RecordProperty("scope", "archived terrain kernel; scene coverage in GameT16SceneMatrix");
}

using GameT16CastleHeight = Client::Tests::GoldenDataTest;
TEST_F(GameT16CastleHeight, TheArchivedCastleBit40UsesTheSharedFixedHeight)
{
    const auto terrain = Client::Terrain::LoadWorldTerrain(m_dataRoot, 30);
    ASSERT_TRUE(terrain.HasValue()) << terrain.Error();
    const auto& attributes = *terrain.Value().attributes;
    const auto& heights = *terrain.Value().heights;
    bool checked = false;
    for (std::size_t cell = 0; cell < attributes.cells.size(); ++cell)
    {
        if ((attributes.cells[cell] & Client::Terrain::FixedHeightBit) == 0)
            continue;
        const float x = static_cast<float>(cell % 256) * 100 + 50;
        const float y = static_cast<float>(cell / 256) * 100 + 50;
        EXPECT_DOUBLE_EQ(Client::Terrain::TerrainHeightAt(heights, attributes, x, y, 1201), 1201);
        checked = true;
    }
    EXPECT_TRUE(checked);
    RecordProperty("scope", "real castle archive height; selector42a760 and complete scene remain boundaries");
}

INSTANTIATE_TEST_SUITE_P(AllMaps0Through36, GameT16TerrainContract, ::testing::Range(0, 37),
                         [](const ::testing::TestParamInfo<int>& mapParameter)
                         { return "Map" + std::to_string(mapParameter.param); });
} // namespace
