#include "Checks/RunChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/CheckHelpers.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <string_view>
#include <vector>

namespace
{
using Client::Checks::CellPlace;
using Client::Checks::Place;
using Client::Checks::RunChecks;
using Client::Checks::SpawnPlace;
using Client::Data::Terrain::CellIndex;
using Client::ServerData::MonsterSpawn;
using Client::Tests::CodesOf;
using Client::Tests::PaintBothCopies;
using Client::Tests::SmallInstall;
namespace Codes = Client::Checks::Codes;

TEST(CellChecksTest, SidesThatDifferAreReported)
{
    auto state = SmallInstall();
    state.worlds.at(1).serverAttributes->cells[CellIndex(50, 60)] = 0x04;

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::AttributeSidesDiffer});
    EXPECT_EQ(findings[0].place, Place(CellPlace{1, 50, 60}));
}

TEST(CellChecksTest, OtherBitsMayDiffer)
{
    auto state = SmallInstall();
    state.worlds.at(1).attributes->cells[CellIndex(50, 60)] = 0x10;

    EXPECT_TRUE(RunChecks(state).empty());
}

TEST(CellChecksTest, TheDataErrorCellIsChecked)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 135, 123, 136, 124, 0);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::DataErrorCell});
    EXPECT_EQ(findings[0].place, Place(CellPlace{1, 135, 123}));
}

TEST(CellChecksTest, AHighByteBreaksTheDataErrorCell)
{
    auto state = SmallInstall();
    state.worlds.at(1).attributes->highBytes.emplace().fill(0);
    state.worlds.at(1).attributes->highBytes->at(CellIndex(135, 123)) = 1;

    EXPECT_EQ(CodesOf(RunChecks(state)), std::vector<std::string_view>{Codes::DataErrorCell});
}

TEST(CellChecksTest, ColumnTwoFiftyFiveIsBlockedOnTheServer)
{
    auto state = SmallInstall();
    MonsterSpawn spawn = state.spawns.Sections()[1].spawns[0];
    spawn.x = 255;
    spawn.x2 = 255;
    state.spawns.SetSpawn(1, 0, spawn);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::SpawnAreaBlocked});
    EXPECT_EQ(findings[0].place, Place(SpawnPlace{1, 0}));
}
} // namespace
