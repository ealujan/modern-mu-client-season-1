#include "Tools/SpawnPlacement.h"

#include "Document/Document.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <limits>
#include <utility>

namespace
{
using Client::Document::Document;
using Client::ServerData::MonsterSpawn;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;
using Client::Tools::DeleteSpawn;
using Client::Tools::MoveSpawn;
using Client::Tools::PickedSpawn;
using Client::Tools::PlaceSpawn;
using Client::Tools::ToolError;

constexpr MonsterSpawn Guard{.type = 4, .map = 0, .distance = 0, .x = 150, .y = 151, .direction = 3};

TEST(SpawnPlacementTest, PlacesAtTheEndOfItsSection)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    auto placed = PlaceSpawn(document.State(), 0, Guard);
    ASSERT_TRUE(placed.HasValue());
    ASSERT_NE(placed.Value(), nullptr);
    document.Execute(std::move(placed).Value());

    const auto& spawns = document.State().spawns.Sections()[0].spawns;
    ASSERT_EQ(spawns.size(), 2U);
    EXPECT_EQ(spawns[0].x, 120);
    EXPECT_EQ(spawns[1], Guard);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(SpawnPlacementTest, AnUnknownSectionIsIndexOutOfRange)
{
    const auto state = SmallInstall();

    const auto result = PlaceSpawn(state, state.spawns.Sections().size(), Guard);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::IndexOutOfRange);
}

TEST(SpawnPlacementTest, ACellOutsideTheGridIsRefused)
{
    const auto state = SmallInstall();
    MonsterSpawn outside = Guard;
    outside.x = 256;

    const auto result = PlaceSpawn(state, 0, outside);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
}

TEST(SpawnPlacementTest, AnAreaCornerOutsideTheGridIsRefused)
{
    const auto state = SmallInstall();
    MonsterSpawn outside = Guard;
    outside.x2 = -1;

    const auto result = PlaceSpawn(state, 1, outside);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
}

TEST(SpawnPlacementTest, MovingAnAreaMovesItsRectangle)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    auto moved = MoveSpawn(document.State(), {1, 0}, 5, -2);
    ASSERT_TRUE(moved.HasValue());
    ASSERT_NE(moved.Value(), nullptr);
    document.Execute(std::move(moved).Value());

    EXPECT_EQ(document.State().spawns.Sections()[1].spawns[0], (MonsterSpawn{3, 0, 30, 105, 98, 115, 108, -1, 5}));
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(SpawnPlacementTest, MovingAFixedSpawnOnlyMovesItsCell)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    auto moved = MoveSpawn(document.State(), {0, 0}, -2, -5);
    ASSERT_TRUE(moved.HasValue());
    ASSERT_NE(moved.Value(), nullptr);
    document.Execute(std::move(moved).Value());

    EXPECT_EQ(document.State().spawns.Sections()[0].spawns[0],
              (MonsterSpawn{.type = 1, .map = 0, .distance = 0, .x = 118, .y = 115, .direction = 2}));
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(SpawnPlacementTest, AMoveOffTheGridIsRefused)
{
    const auto state = SmallInstall();

    const auto result = MoveSpawn(state, {1, 0}, 146, 0);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
}

TEST(SpawnPlacementTest, AnExtremeOffsetIsRefused)
{
    const auto state = SmallInstall();

    const auto result = MoveSpawn(state, {1, 0}, std::numeric_limits<int>::max(), 0);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
}

TEST(SpawnPlacementTest, DeletingAMissingRowIsIndexOutOfRange)
{
    const auto state = SmallInstall();

    const auto result = DeleteSpawn(state, PickedSpawn{1, 1});

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::IndexOutOfRange);
}

TEST(SpawnPlacementTest, DeleteRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    auto deleted = DeleteSpawn(document.State(), {0, 0});
    ASSERT_TRUE(deleted.HasValue());
    ASSERT_NE(deleted.Value(), nullptr);
    document.Execute(std::move(deleted).Value());

    EXPECT_TRUE(document.State().spawns.Sections()[0].spawns.empty());
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}
} // namespace
