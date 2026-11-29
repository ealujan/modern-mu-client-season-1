#include "Project/WorldTiles.h"

#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "support/GoldenDir.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace
{
using Client::Project::Origins;
using Client::Project::ProjectErrorKind;
using Client::Project::ReadWorldTiles;
using Client::Tests::RepoDataDir;
using Client::Tests::TemporaryFolder;

TEST(WorldTilesTest, ReadsLorenciasNineTiles)
{
    constexpr std::array<std::string_view, 14> Paths{
        "World1\\TileGrass01.jpg",  "World1\\TileGrass02.jpg", "World1\\TileGround01.jpg", "World1\\TileGround02.jpg",
        "World1\\TileGround03.jpg", "World1\\TileWater01.jpg", "World1\\TileWood01.jpg",   "World1\\TileRock01.jpg",
        "World1\\TileRock02.jpg",   "World1\\TileRock03.jpg",  "World1\\TileRock04.jpg",   "World1\\TileRock05.jpg",
        "World1\\TileRock06.jpg",   "World1\\TileRock07.jpg",
    };
    const auto result = ReadWorldTiles(Origins{RepoDataDir(), {}}, 1);
    ASSERT_TRUE(result.HasValue()) << result.Error().message;

    const auto& tiles = result.Value();
    ASSERT_EQ(tiles.paths.size(), Paths.size());
    ASSERT_EQ(tiles.textures.size(), Paths.size());
    for (std::size_t value = 0; value < Paths.size(); ++value)
    {
        EXPECT_EQ(tiles.paths[value], Paths[value]);
        EXPECT_EQ(tiles.textures[value].has_value(), value < 9U) << Paths[value];
    }
}

TEST(WorldTilesTest, AMissingTileIsEmpty)
{
    const TemporaryFolder folder("missing-tile");
    ASSERT_TRUE(std::filesystem::create_directory(folder.Path() / "world1"));

    const auto result = ReadWorldTiles(Origins{folder.Path(), {}}, 1);
    ASSERT_TRUE(result.HasValue()) << result.Error().message;
    ASSERT_FALSE(result.Value().textures.empty());
    EXPECT_FALSE(result.Value().textures.front().has_value());
}

TEST(WorldTilesTest, AnUnreadableFolderIsIo)
{
    const TemporaryFolder folder("unreadable-world");
    const auto path = folder.Path() / "World1";
    ASSERT_TRUE(std::ofstream(path).put('!').good());

    const auto result = ReadWorldTiles(Origins{folder.Path(), {}}, 1);
    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error().kind, ProjectErrorKind::Io);
    EXPECT_EQ(result.Error().path, path);
}
} // namespace
