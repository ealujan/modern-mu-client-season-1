#include "Checks/RunChecks.h"

#include "Checks/FindingCodes.h"
#include "Document/CellCommands.h"
#include "Document/Document.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/CheckHelpers.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::Checks::NewFindings;
using Client::Checks::RunChecks;
using Client::Document::CellLayer;
using Client::Document::CellPatch;
using Client::Document::CellRect;
using Client::Document::CellsCommand;
using Client::Document::Document;
using Client::Document::ReadCells;
using Client::ServerData::MonsterSpawn;
using Client::ServerData::ServerGate;
using Client::Tests::CodesOf;
using Client::Tests::SmallInstall;
namespace Codes = Client::Checks::Codes;

TEST(RunChecksTest, TheSmallInstallIsClean)
{
    EXPECT_TRUE(RunChecks(SmallInstall()).empty());
}

TEST(RunChecksTest, AFindingTheOriginalsHaveIsNotNew)
{
    auto original = SmallInstall();
    original.worlds.at(1).objects->objects[1].position[0] = 30000.0f;
    auto current = SmallInstall();
    current.worlds.at(1).objects->objects[1].position[0] = 30000.0f;

    const auto findings = RunChecks(current);

    ASSERT_EQ(findings.size(), 1U);
    EXPECT_TRUE(NewFindings(findings, RunChecks(original)).empty());
}

TEST(RunChecksTest, AWallUnderAnAreaSpawnIsNew)
{
    const auto original = RunChecks(SmallInstall());
    Document document(SmallInstall());
    constexpr CellRect Area{100, 100, 110, 110};
    std::vector<CellPatch> patches;
    for (const CellLayer layer : {CellLayer::ClientAttributes, CellLayer::ServerAttributes})
    {
        CellPatch patch{layer, Area, ReadCells(document.State().worlds.at(1), layer, Area), {}};
        patch.after.assign(patch.before.size(), std::uint8_t{0x04});
        patches.push_back(std::move(patch));
    }
    document.Execute(std::make_unique<CellsCommand>(std::uint8_t{1}, std::move(patches), "Wall"));

    const auto added = NewFindings(RunChecks(document.State()), original);

    EXPECT_EQ(CodesOf(added), std::vector<std::string_view>{Codes::SpawnAreaBlocked});
}

TEST(RunChecksTest, RenumberedRowsKeepTheirIdentity)
{
    auto original = SmallInstall();
    MonsterSpawn unknown = original.spawns.Sections()[0].spawns[0];
    unknown.type = 999;
    original.spawns.SetSpawn(0, 0, unknown);
    auto current = SmallInstall();
    current.spawns.SetSpawn(0, 0, unknown);
    current.spawns.InsertSpawn(0, 0, {.type = 1, .map = 0, .distance = 0, .x = 10, .y = 10, .direction = 1});

    const auto findings = RunChecks(current);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::SpawnTypeUnknown});
    EXPECT_TRUE(NewFindings(findings, RunChecks(original)).empty());
}

TEST(RunChecksTest, ARepeatedFindingBeyondTheOriginalsCountIsNew)
{
    auto original = SmallInstall();
    MonsterSpawn unknown = original.spawns.Sections()[0].spawns[0];
    unknown.type = 999;
    original.spawns.SetSpawn(0, 0, unknown);
    auto current = SmallInstall();
    current.spawns.SetSpawn(0, 0, unknown);
    current.spawns.InsertSpawn(0, 1, unknown);

    EXPECT_EQ(NewFindings(RunChecks(current), RunChecks(original)).size(), 1U);
}
TEST(RunChecksTest, AnEditBesideAnOriginalFindingKeepsItOld)
{
    auto original = SmallInstall();
    MonsterSpawn truncated = original.spawns.Sections()[1].spawns[0];
    truncated.direction = -2;
    original.spawns.SetSpawn(1, 0, truncated);
    auto current = SmallInstall();
    truncated.count = 4;
    current.spawns.SetSpawn(1, 0, truncated);

    const auto findings = RunChecks(current);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::SpawnValueTruncated});
    EXPECT_TRUE(NewFindings(findings, RunChecks(original)).empty());
}

TEST(RunChecksTest, AnEditBesideAnOriginalGateFindingKeepsItOld)
{
    auto original = SmallInstall();
    ServerGate gate = original.serverGates.Gates()[1];
    gate.map = 25;
    original.serverGates.SetGate(1, gate);
    auto current = SmallInstall();
    gate.level = 10;
    current.serverGates.SetGate(1, gate);

    EXPECT_TRUE(NewFindings(RunChecks(current), RunChecks(original)).empty());
}

TEST(RunChecksTest, AnEditThatBreaksTheSameRuleAgainIsNew)
{
    auto original = SmallInstall();
    MonsterSpawn truncated = original.spawns.Sections()[1].spawns[0];
    truncated.direction = -2;
    original.spawns.SetSpawn(1, 0, truncated);
    auto current = SmallInstall();
    truncated.direction = -3;
    current.spawns.SetSpawn(1, 0, truncated);

    EXPECT_EQ(NewFindings(RunChecks(current), RunChecks(original)).size(), 1U);
}
} // namespace
