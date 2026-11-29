#include "Tools/Placement.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Document.h"
#include "Tools/Brush.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::TerrainObject;
using Client::Document::Document;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;
using Client::Tools::CopyObjects;
using Client::Tools::DeleteObjects;
using Client::Tools::GroundHeight;
using Client::Tools::MoveObjects;
using Client::Tools::PlaceObject;
using Client::Tools::Snap;
using Client::Tools::SnapToGrid;
using Client::Tools::ToolError;
using Client::Tools::ToolResult;

const std::vector<TerrainObject>& Objects(const Document& document)
{
    return document.State().worlds.at(1).objects->objects;
}

void Execute(Document& document, ToolResult command)
{
    ASSERT_TRUE(command.HasValue());
    ASSERT_NE(command.Value(), nullptr);
    document.Execute(std::move(command).Value());
}

TEST(PlacementTest, GroundHeightIsTheGamesHeight)
{
    const auto state = SmallInstall();

    EXPECT_EQ(GroundHeight(state.worlds.at(1), 1234.0f, 5678.0f), std::optional<float>(150.0f));
}

TEST(PlacementTest, SnapsToTheGrid)
{
    EXPECT_EQ(SnapToGrid({1049.0f, 1151.0f}, 100.0f), glm::vec2(1000.0f, 1200.0f));
    EXPECT_EQ(SnapToGrid({1049.0f, 1151.0f}, 0.0f), glm::vec2(1049.0f, 1151.0f));
}

TEST(PlacementTest, PlacesAnObjectOnTheGround)
{
    Document document(SmallInstall());
    const TerrainObject rock{.type = 7, .position = {1049.0f, 1151.0f, 0.0f}, .angle = {}, .scale = 1.0f};

    Execute(document, PlaceObject(document.State().worlds.at(1), rock, Snap{true, 100.0f}));

    ASSERT_EQ(Objects(document).size(), 3U);
    EXPECT_EQ(Objects(document)[2].position, (std::array<float, 3>{1000.0f, 1200.0f, 150.0f}));
    EXPECT_EQ(Objects(document)[2].type, 7);
}

TEST(PlacementTest, MovesObjectsByAnOffset)
{
    Document document(SmallInstall());
    const std::vector<std::size_t> both{0, 1};

    Execute(document, MoveObjects(document.State().worlds.at(1), both, {100.0f, -50.0f, 10.0f}, Snap{}));

    EXPECT_EQ(Objects(document)[0].position, (std::array<float, 3>{1150.0f, 1000.0f, 160.0f}));
    EXPECT_EQ(Objects(document)[1].position, (std::array<float, 3>{2150.0f, 2000.0f, 160.0f}));
}

TEST(PlacementTest, CopiesObjects)
{
    Document document(SmallInstall());
    const std::vector<std::size_t> secondThenFirst{1, 0};

    Execute(document, CopyObjects(document.State().worlds.at(1), secondThenFirst, {10.0f, 0.0f, 0.0f}, Snap{}));

    ASSERT_EQ(Objects(document).size(), 4U);
    EXPECT_EQ(Objects(document)[2].type, 5);
    EXPECT_EQ(Objects(document)[2].position[0], 2060.0f);
    EXPECT_EQ(Objects(document)[3].type, 3);
    EXPECT_EQ(Objects(document)[3].position[0], 1060.0f);
}

TEST(PlacementTest, DeletesObjectsFromTheHighestIndex)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    const std::vector<std::size_t> repeated{0, 1, 0};

    Execute(document, DeleteObjects(document.State().worlds.at(1), repeated));

    EXPECT_TRUE(Objects(document).empty());
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(PlacementTest, AnIndexOutOfRangeIsRefused)
{
    const auto state = SmallInstall();
    const std::vector<std::size_t> outside{5};

    const auto moved = MoveObjects(state.worlds.at(1), outside, {}, Snap{});
    const auto deleted = DeleteObjects(state.worlds.at(1), std::vector<std::size_t>{2});

    ASSERT_FALSE(moved.HasValue());
    EXPECT_EQ(moved.Error(), ToolError::IndexOutOfRange);
    ASSERT_FALSE(deleted.HasValue());
    EXPECT_EQ(deleted.Error(), ToolError::IndexOutOfRange);
}
} // namespace
