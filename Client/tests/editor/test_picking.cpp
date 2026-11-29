#include "Tools/Picking.h"

#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTableFile.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <variant>
#include <vector>

namespace
{
using Client::ServerData::MonsterSpawn;
using Client::Tables::GateRecord;
using Client::Tests::SmallInstall;
using Client::Tools::ObjectsIn;
using Client::Tools::Pick;
using Client::Tools::PickAt;
using Client::Tools::PickedGate;
using Client::Tools::PickedObject;
using Client::Tools::PickedSpawn;

TEST(PickingTest, PicksTheNearestObjectWithinReach)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {2000.0f, 2050.0f}, 1500.0f), Pick(PickedObject{1}));
    EXPECT_EQ(PickAt(state, 1, {2000.0f, 2050.0f}, 50.0f), Pick(PickedObject{1}));
}

TEST(PickingTest, PicksNothingOutOfReach)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {2000.0f, 2050.0f}, 49.0f), Pick(std::monostate{}));
}

TEST(PickingTest, TheLowestObjectIndexWinsATie)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {1550.0f, 1550.0f}, 1000.0f), Pick(PickedObject{0}));
}

TEST(PickingTest, ASpawnWinsATie)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[0].position = {12050.0f, 12050.0f, 0.0f};

    EXPECT_EQ(PickAt(state, 1, {12050.0f, 12050.0f}, 0.0f), Pick(PickedSpawn{0, 0}));
}

TEST(PickingTest, AnObjectInsideAGateWinsOverTheGate)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[0].position = {14050.0f, 14050.0f, 0.0f};

    EXPECT_EQ(PickAt(state, 1, {14050.0f, 14050.0f}, 0.0f), Pick(PickedObject{0}));
}

TEST(PickingTest, AnObjectInsideAnAreaSpawnWinsOverTheArea)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[0].position = {10550.0f, 10050.0f, 0.0f};

    EXPECT_EQ(PickAt(state, 1, {10560.0f, 10050.0f}, 150.0f), Pick(PickedObject{0}));
}

TEST(PickingTest, TheSmallestRectangleAroundThePointWins)
{
    auto state = SmallInstall();
    MonsterSpawn area = state.spawns.Sections()[1].spawns[0];
    area.x = 0;
    area.y = 0;
    area.x2 = 255;
    area.y2 = 255;
    state.spawns.SetSpawn(1, 0, area);

    EXPECT_EQ(PickAt(state, 1, {12299.0f, 12001.0f}, 0.0f), Pick(PickedGate{1}));
    EXPECT_EQ(PickAt(state, 1, {20000.0f, 20000.0f}, 0.0f), Pick(PickedSpawn{1, 0}));
}

TEST(PickingTest, TheSmallestGateSideWinsOverAnEarlierGate)
{
    auto state = SmallInstall();
    state.clientGates.gates[2] = GateRecord{2, 0, 122, 121, 121, 121, 0, 1, 0};

    EXPECT_EQ(PickAt(state, 1, {12150.0f, 12150.0f}, 0.0f), Pick(PickedGate{2}));
}

TEST(PickingTest, FullRangeAreaDoesNotOutrankASmallGate)
{
    auto state = SmallInstall();
    MonsterSpawn area = state.spawns.Sections()[1].spawns[0];
    area.x = std::numeric_limits<int>::min();
    area.y = std::numeric_limits<int>::min();
    area.x2 = std::numeric_limits<int>::max();
    area.y2 = std::numeric_limits<int>::max();
    state.spawns.SetSpawn(1, 0, area);

    EXPECT_EQ(PickAt(state, 1, {12299.0f, 12001.0f}, 0.0f), Pick(PickedGate{1}));
}

TEST(PickingTest, AGateCanBePickedWithZeroReach)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {12299.0f, 12001.0f}, 0.0f), Pick(PickedGate{1}));
}

TEST(PickingTest, APointOutsideTheGateIsNotInside)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {12310.0f, 12001.0f}, 20.0f), Pick(std::monostate{}));
}

TEST(PickingTest, AGatesFarEdgeBelongsToTheNextCell)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {12300.0f, 12001.0f}, 0.0f), Pick(std::monostate{}));
}

TEST(PickingTest, TheClientSideOfAGateCanBePickedOnItsOwnMap)
{
    auto state = SmallInstall();
    state.worlds[12].number = 12;
    state.clientGates.gates[2] = GateRecord{2, 13, 40, 42, 41, 42, 0, 1, 0};

    EXPECT_EQ(PickAt(state, 12, {4150.0f, 4250.0f}, 0.0f), Pick(PickedGate{2}));
    EXPECT_EQ(PickAt(state, 1, {4150.0f, 4250.0f}, 0.0f), Pick(std::monostate{}));
    EXPECT_EQ(PickAt(state, 1, {14050.0f, 14050.0f}, 0.0f), Pick(PickedGate{2}));
}

TEST(PickingTest, AnAreaSpawnIncludesItsLastCell)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {11099.0f, 10001.0f}, 0.0f), Pick(PickedSpawn{1, 0}));
}

TEST(PickingTest, AnAreaSpawnsFarEdgeBelongsToTheNextCell)
{
    const auto state = SmallInstall();

    EXPECT_EQ(PickAt(state, 1, {11100.0f, 10001.0f}, 0.0f), Pick(std::monostate{}));
}

TEST(PickingTest, IgnoresSpawnsOfAnotherWorld)
{
    auto state = SmallInstall();
    state.worlds[12].number = 12;
    MonsterSpawn spawn = state.spawns.Sections()[2].spawns[0];
    spawn.map = 17;
    state.spawns.SetSpawn(2, 0, spawn);

    EXPECT_EQ(PickAt(state, 1, {13050.0f, 13050.0f}, 0.0f), Pick(std::monostate{}));
    EXPECT_EQ(PickAt(state, 12, {13050.0f, 13050.0f}, 0.0f), Pick(PickedSpawn{2, 0}));
}

TEST(PickingTest, ObjectsInARectangle)
{
    const auto state = SmallInstall();

    EXPECT_EQ(ObjectsIn(state.worlds.at(1), {2100.0f, 2050.0f}, {1050.0f, 1000.0f}), (std::vector<std::size_t>{0, 1}));
}

TEST(PickingTest, ANaNObjectIsNeverPicked)
{
    auto state = SmallInstall();
    auto& world = state.worlds.at(1);
    world.objects->objects[0].position[0] = std::numeric_limits<float>::quiet_NaN();

    EXPECT_EQ(PickAt(state, 1, {1050.0f, 1050.0f}, 100.0f), Pick(std::monostate{}));
    EXPECT_EQ(ObjectsIn(world, {1000.0f, 1000.0f}, {2100.0f, 2100.0f}), std::vector<std::size_t>{1});
}
} // namespace
