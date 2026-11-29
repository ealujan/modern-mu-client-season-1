#include "Checks/RunChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/CheckHelpers.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
using Client::Checks::FilePlace;
using Client::Checks::Place;
using Client::Checks::RunChecks;
using Client::Checks::SpawnPlace;
using Client::Document::DocumentState;
using Client::Document::FileKind;
using Client::ServerData::MonsterSpawn;
using Client::Tests::CodesOf;
using Client::Tests::PaintBothCopies;
using Client::Tests::SmallInstall;
namespace Codes = Client::Checks::Codes;

constexpr std::size_t Fixed = 0;
constexpr std::size_t Area = 1;
constexpr std::size_t Spot = 2;
constexpr unsigned char Wall = 0x04;

MonsterSpawn SpawnOf(const DocumentState& state, std::size_t section)
{
    return state.spawns.Sections()[section].spawns[0];
}

std::vector<std::string_view> Only(std::string_view code)
{
    return {code};
}

TEST(SpawnChecksTest, AnUnknownTypeIsReported)
{
    auto state = SmallInstall();
    MonsterSpawn spawn = SpawnOf(state, Fixed);
    spawn.type = 999;
    state.spawns.SetSpawn(Fixed, 0, spawn);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), Only(Codes::SpawnTypeUnknown));
    EXPECT_EQ(findings[0].place, Place(SpawnPlace{Fixed, 0}));
}

TEST(SpawnChecksTest, AMapTheServerDoesNotLoadIsReported)
{
    auto state = SmallInstall();
    MonsterSpawn spawn = SpawnOf(state, Fixed);
    spawn.map = 25;
    state.spawns.SetSpawn(Fixed, 0, spawn);

    ASSERT_EQ(CodesOf(RunChecks(state)), Only(Codes::SpawnMapNotLoaded));
}

TEST(SpawnChecksTest, AValueTheTableTruncatesIsReported)
{
    auto state = SmallInstall();
    MonsterSpawn spawn = SpawnOf(state, Fixed);
    spawn.distance = 300;
    state.spawns.SetSpawn(Fixed, 0, spawn);

    ASSERT_EQ(CodesOf(RunChecks(state)), Only(Codes::SpawnValueTruncated));
}

TEST(SpawnChecksTest, ADirectionOfMinusTwoIsTruncated)
{
    auto state = SmallInstall();
    MonsterSpawn spawn = SpawnOf(state, Fixed);
    spawn.direction = -2;
    state.spawns.SetSpawn(Fixed, 0, spawn);

    ASSERT_EQ(CodesOf(RunChecks(state)), Only(Codes::SpawnValueTruncated));
}

TEST(SpawnChecksTest, AnAreaWithNoFreeCellIsReported)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 100, 100, 110, 110, Wall);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), Only(Codes::SpawnAreaBlocked));
    EXPECT_EQ(findings[0].place, Place(SpawnPlace{Area, 0}));
}

TEST(SpawnChecksTest, AnAreaWithOneFreeCellIsFine)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 100, 100, 110, 110, Wall);
    PaintBothCopies(state, 109, 109, 110, 110, 0);

    EXPECT_TRUE(RunChecks(state).empty());
}

TEST(SpawnChecksTest, ARandomSpotLooksSixCellsAway)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 124, 124, 137, 137, Wall);
    PaintBothCopies(state, 124, 136, 125, 137, 0);

    EXPECT_TRUE(RunChecks(state).empty());

    PaintBothCopies(state, 124, 136, 125, 137, Wall);
    const auto findings = RunChecks(state);
    ASSERT_EQ(CodesOf(findings), Only(Codes::SpawnAreaBlocked));
    EXPECT_EQ(findings[0].place, Place(SpawnPlace{Spot, 0}));
}

TEST(SpawnChecksTest, AFixedSpawnOnABlockedCellIsFine)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 120, 120, 121, 121, Wall);

    EXPECT_TRUE(RunChecks(state).empty());
}

TEST(SpawnChecksTest, MoreMonstersThanTheTableHoldsAreReported)
{
    auto state = SmallInstall();
    MonsterSpawn spawn = SpawnOf(state, Area);
    spawn.count = 8188;
    state.spawns.SetSpawn(Area, 0, spawn);
    EXPECT_TRUE(RunChecks(state).empty());

    spawn.count = 8189;
    state.spawns.SetSpawn(Area, 0, spawn);
    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), Only(Codes::TooManySpawns));
    EXPECT_EQ(findings[0].place, Place(FilePlace{{FileKind::Spawns, 0}}));
}
} // namespace
