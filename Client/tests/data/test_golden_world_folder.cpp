#include "Maps/WorldFolder.h"

#include "Data/DataPath.h"
#include "support/GoldenDir.h"
#include "support/TerrainFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

// WorldFolder's folders against the lab's Data\ (Client/tests/support/GoldenDir.h): each world it has is some map's
// folder, and each map of OriginalMaps finds its terrain, except the one the lab lacks.
namespace
{
using Client::Data::ResolveDataPath;
using Client::Maps::OriginalMaps;
using Client::Maps::WorldFolder;
using Client::Maps::WorldFolderNumber;
using Client::Tests::LabWorlds;

using GoldenWorldFolder = Client::Tests::GoldenDataTest;

// The only OriginalMaps map whose folder the lab lacks: 35, World36 (09).
constexpr std::uint8_t MapWithoutLabWorld = 35;

// The path 0x61a560 asks for the terrain: "Data\%s\EncTerrain%d.map" (0x6d12e8), with the folder and the same N.
std::string TerrainFile(std::uint8_t map)
{
    return WorldFolder(map) + "\\EncTerrain" + std::to_string(WorldFolderNumber(map)) + ".map";
}

TEST_F(GoldenWorldFolder, EveryLabWorldIsTheFolderOfAMap)
{
    for (const std::uint8_t world : LabWorlds)
    {
        const bool someMap = std::any_of(OriginalMaps.begin(), OriginalMaps.end(),
                                         [world](std::uint8_t map) { return WorldFolderNumber(map) == world; });
        EXPECT_TRUE(someMap) << "World" << int{world} << " no es la carpeta de ningún mapa";
        EXPECT_TRUE(DataFile("World" + std::to_string(world)).has_value()) << "World" << int{world};
    }
}

TEST_F(GoldenWorldFolder, EveryMapFindsItsTerrain)
{
    std::vector<std::uint8_t> missing;
    for (const std::uint8_t map : OriginalMaps)
    {
        std::error_code error;
        const std::optional<std::filesystem::path> path = ResolveDataPath(m_dataRoot, TerrainFile(map), error);
        ASSERT_FALSE(error) << "mapa " << int{map} << ": " << error.message();
        if (!path.has_value())
        {
            missing.push_back(map);
        }
    }

    // If the lab adds World36, or lacks another, the test says so.
    const std::vector<std::uint8_t> expected{MapWithoutLabWorld};
    EXPECT_EQ(missing, expected);
}
} // namespace
