#include "Project/RoundTrip.h"

#include "Data/DataError.h"
#include "Project/ProjectManifest.h"
#include "editor/support/CopyOrigins.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::Project::Origins;
using Client::Project::RoundTripFolders;
using Client::Tests::CopyOrigins;
using Client::Tests::TemporaryFolder;

TEST(RoundTripTest, TheCopiedOriginsComeBackTheSame)
{
    const TemporaryFolder temporary("round-trip");
    const Origins origins = CopyOrigins(temporary.Path());

    const auto report = RoundTripFolders(origins.clientData, origins.serverData);

    ASSERT_TRUE(report.HasValue());
    EXPECT_TRUE(report.Value().different.empty());
    EXPECT_TRUE(report.Value().unreadable.empty());
    EXPECT_EQ(report.Value().same,
              (std::vector<std::string>{
                  "client/Gate.bmd", "client/World7/EncTerrain7.att", "client/World7/EncTerrain7.map",
                  "client/World7/EncTerrain7.obj", "client/World7/TerrainHeight.OZB", "client/world1/EncTerrain1.att",
                  "client/world1/EncTerrain1.map", "client/world1/EncTerrain1.obj", "client/world1/TerrainHeight.OZB",
                  "server/MonsterSetBase.txt", "server/Terrain1.att", "server/Terrain7.att", "server/gate.txt"}));
}

TEST(RoundTripTest, ReportsAFileThatDoesNotRead)
{
    const TemporaryFolder temporary("round-trip-unreadable");
    const Origins origins = CopyOrigins(temporary.Path());
    std::ofstream(origins.serverData / "gate.txt", std::ios::binary) << "// \xFF\r\n1 1 0 1 1 2 2 0 0 0\r\n";

    const auto report = RoundTripFolders(origins.clientData, origins.serverData);

    ASSERT_TRUE(report.HasValue());
    EXPECT_EQ(report.Value().unreadable,
              (std::vector<std::pair<std::string, DataError>>{{"server/gate.txt", DataError::InvalidData}}));
}

TEST(RoundTripTest, WithoutTheServerReadsOnlyTheClient)
{
    const TemporaryFolder temporary("round-trip-client");
    const Origins origins = CopyOrigins(temporary.Path());

    const auto report = RoundTripFolders(origins.clientData, std::nullopt);

    ASSERT_TRUE(report.HasValue());
    EXPECT_EQ(report.Value().same.size(), 9U);
}
} // namespace
