#include "Project/WorldTiles.h"

#include "Core/Expected.h"
#include "Data/DataPath.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Maps/WorldFolder.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Terrain/WorldTerrain.h"

#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>

namespace Client::Project
{
namespace
{
using Data::Textures::LoadTextureSet;
using Data::Textures::Texture;
using Data::Textures::TextureSetEntry;

std::optional<std::uint8_t> FirstMapOfWorld(std::uint8_t world)
{
    for (int map = 0; map <= std::numeric_limits<std::uint8_t>::max(); ++map)
    {
        const auto number = static_cast<std::uint8_t>(map);
        if (Maps::WorldFolderNumber(number) == world)
        {
            return number;
        }
    }
    return std::nullopt;
}

std::optional<Texture> ReadTile(const std::filesystem::path& folder, const Terrain::WorldTileTexture& tile)
{
    const TextureSetEntry entry{tile.path, tile.slot, tile.sampling};
    auto loaded = LoadTextureSet(folder, std::span(&entry, 1));
    if (!loaded.HasValue())
    {
        return std::nullopt;
    }
    return std::move(loaded.Value().front().texture);
}
} // namespace

Core::Expected<WorldTiles, ProjectError> ReadWorldTiles(const Origins& origins, std::uint8_t world)
{
    const std::optional<std::uint8_t> map = FirstMapOfWorld(world);
    if (!map)
    {
        return WorldTiles{};
    }

    const std::string folder = Maps::WorldFolder(*map);
    std::error_code error;
    const std::optional<std::filesystem::path> directory = Data::ResolveDataPath(origins.clientData, folder, error);
    if (directory)
    {
        std::filesystem::directory_iterator{*directory, error};
    }
    if (!directory || error)
    {
        return Core::Unexpected(ProjectError{
            ProjectErrorKind::Io, "Cannot read " + folder, directory.value_or(origins.clientData / folder), {}});
    }

    WorldTiles result;
    for (const Terrain::WorldTileTexture& tile : Terrain::WorldTileTextures(*map))
    {
        result.paths.push_back(tile.path);
        result.textures.push_back(ReadTile(origins.clientData, tile));
    }
    return result;
}
} // namespace Client::Project
