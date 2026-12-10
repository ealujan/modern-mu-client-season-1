// Lorencia's terrain and objects for the Godot lab (labs/godot-mu/README.md), read through MuRet's own readers
// (Client/src/engine/Data and the client's list of Lorencia's models) and written as plain arrays and JSON that the
// Godot project loads without importing: the heights in world units, the two tile layers and their alpha, the
// painted light, the tiles and the grass as RGBA, and every object with the model file it draws.
#include "Assets/LorenciaModelFiles.h"
#include "Core/Expected.h"
#include "Data/DataFile.h"
#include "Data/DataPath.h"
#include "Data/Models/ModelFiles.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainLight.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Textures/OzjTexture.h"
#include "Data/Textures/OztTexture.h"
#include "Data/Textures/Texture.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
namespace Terrain = Client::Data::Terrain;
namespace Textures = Client::Data::Textures;

constexpr std::uint8_t LorenciaWorld = 1;
constexpr std::string_view WorldFolder = "World1\\";
constexpr std::uintmax_t MaxFileBytes = 16u * 1024u * 1024u;
constexpr float ByteScale = 255.0f;
constexpr std::uint8_t Opaque = 0xFF;
// The tiles of layer 1 and 2, by index (Client/src/game/Terrain/WorldTerrain.cpp, TileNames).
constexpr std::array<std::string_view, 14> TileNames{
    "TileGrass01", "TileGrass02", "TileGround01", "TileGround02", "TileGround03", "TileWater01", "TileWood01",
    "TileRock01",  "TileRock02",  "TileRock03",   "TileRock04",   "TileRock05",   "TileRock06",  "TileRock07",
};

std::optional<std::vector<std::byte>> ReadData(const std::filesystem::path& dataRoot, std::string_view relative)
{
    std::error_code error;
    const auto path = Client::Data::ResolveDataPath(dataRoot, relative, error);
    if (!path)
        return std::nullopt;
    auto read = Client::Data::ReadDataFile(*path, MaxFileBytes);
    if (!read.HasValue())
        return std::nullopt;
    std::vector<std::byte> bytes(read.Value().size());
    std::ranges::transform(read.Value(), bytes.begin(), [](char value) { return static_cast<std::byte>(value); });
    return bytes;
}

std::string WorldFile(std::string_view name)
{
    return std::string(WorldFolder) + std::string(name);
}

template <typename T> void WriteArray(const std::filesystem::path& path, std::span<const T> values)
{
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(values.data()), static_cast<std::streamsize>(values.size_bytes()));
}

std::uint8_t ToByte(float unit)
{
    return static_cast<std::uint8_t>(std::lround(std::clamp(unit, 0.0f, 1.0f) * ByteScale));
}

bool ExportTerrain(const std::filesystem::path& dataRoot, const std::filesystem::path& out)
{
    const auto mappingFile = ReadData(dataRoot, WorldFile("EncTerrain1.map"));
    const auto heightsFile = ReadData(dataRoot, WorldFile("TerrainHeight.OZB"));
    const auto lightFile = ReadData(dataRoot, WorldFile("TerrainLight.OZJ"));
    if (!mappingFile || !heightsFile || !lightFile)
        return false;
    auto mapping = Terrain::LoadTerrainMapping(*mappingFile, LorenciaWorld);
    auto heights = Terrain::LoadTerrainHeights(*heightsFile, LorenciaWorld);
    auto light = Terrain::LoadTerrainLight(*lightFile);
    if (!mapping.HasValue() || !heights.HasValue() || !light.HasValue())
        return false;
    std::vector<std::uint8_t> alpha(Terrain::TerrainCellCount);
    std::vector<std::uint8_t> colors;
    colors.reserve(Terrain::TerrainCellCount * Terrain::TerrainLightChannels);
    for (std::size_t cell = 0; cell < Terrain::TerrainCellCount; ++cell)
    {
        alpha[cell] = ToByte(mapping.Value()->alpha[cell]);
        for (const float channel : light.Value()->cells[cell])
            colors.push_back(ToByte(channel));
    }
    WriteArray(out / "heights.f32", std::span<const float>(heights.Value()->cells));
    WriteArray(out / "layer1.u8", std::span<const std::uint8_t>(mapping.Value()->layer1));
    WriteArray(out / "layer2.u8", std::span<const std::uint8_t>(mapping.Value()->layer2));
    WriteArray(out / "alpha.u8", std::span<const std::uint8_t>(alpha));
    WriteArray(out / "light.rgb8", std::span<const std::uint8_t>(colors));
    return true;
}

// Each tile as RGBA, at the power-of-2 size the client uploads.
nlohmann::json ExportTiles(const std::filesystem::path& dataRoot, const std::filesystem::path& out)
{
    nlohmann::json tiles = nlohmann::json::array();
    for (std::size_t index = 0; index < TileNames.size(); ++index)
    {
        const auto file = ReadData(dataRoot, WorldFile(std::string(TileNames[index]) + ".OZJ"));
        if (!file)
            continue;
        auto texture = Textures::LoadOzjTexture(*file);
        if (!texture.HasValue())
            continue;
        const Textures::Texture& rgb = texture.Value();
        constexpr std::size_t Rgb = Textures::BytesPerPixel(Textures::PixelFormat::Rgb);
        constexpr std::size_t Rgba = Textures::BytesPerPixel(Textures::PixelFormat::Rgba);
        std::vector<std::uint8_t> rgba;
        rgba.reserve(rgb.pixels.size() / Rgb * Rgba);
        for (std::size_t pixel = 0; pixel + Rgb <= rgb.pixels.size(); pixel += Rgb)
            rgba.insert(rgba.end(), {rgb.pixels[pixel], rgb.pixels[pixel + 1], rgb.pixels[pixel + 2], Opaque});
        const std::string name = std::string(TileNames[index]) + ".rgba";
        WriteArray(out / name, std::span<const std::uint8_t>(rgba));
        tiles.push_back({{"index", index},
                         {"name", TileNames[index]},
                         {"file", name},
                         {"width", rgb.textureWidth},
                         {"height", rgb.textureHeight}});
    }
    return tiles;
}

// The grass the client stands on grass cells (World1\\TileGrass01.OZT, Client/src/game/Terrain/TerrainCells.cpp), as
// RGBA.
nlohmann::json ExportGrass(const std::filesystem::path& dataRoot, const std::filesystem::path& out)
{
    const auto file = ReadData(dataRoot, WorldFile("TileGrass01.OZT"));
    if (!file)
        return nullptr;
    auto texture = Textures::LoadOztTexture(*file);
    if (!texture.HasValue() || texture.Value().format != Textures::PixelFormat::Rgba)
        return nullptr;
    WriteArray(out / "grass.rgba", std::span<const std::uint8_t>(texture.Value().pixels));
    return {{"file", "grass.rgba"}, {"width", texture.Value().textureWidth}, {"height", texture.Value().textureHeight}};
}

std::map<std::int16_t, std::string> LorenciaModelPaths()
{
    std::map<std::int16_t, std::string> paths;
    for (const Client::Data::Models::ModelFile& file : Client::Assets::LorenciaModelFiles())
    {
        std::string folder(file.folder);
        std::ranges::replace(folder, '\\', '/');
        paths[static_cast<std::int16_t>(file.model)] =
            folder + Client::Data::Models::ModelFileName(file.name, file.number);
    }
    return paths;
}

std::optional<nlohmann::json> ExportObjects(const std::filesystem::path& dataRoot)
{
    const auto file = ReadData(dataRoot, WorldFile("EncTerrain1.obj"));
    if (!file)
        return std::nullopt;
    auto objects = Terrain::LoadTerrainObjects(*file, LorenciaWorld);
    if (!objects.HasValue())
        return std::nullopt;
    const auto paths = LorenciaModelPaths();
    nlohmann::json list = nlohmann::json::array();
    for (const Terrain::TerrainObject& object : objects.Value())
    {
        const auto path = paths.find(object.type);
        if (path == paths.end())
            continue;
        list.push_back({{"type", object.type},
                        {"model", path->second},
                        {"position", object.position},
                        {"angle", object.angle},
                        {"scale", object.scale}});
    }
    // In place: nlohmann 3.12 can also convert a json to an optional, and GCC warns that the two compete.
    return std::optional<nlohmann::json>{std::in_place, std::move(list)};
}
} // namespace

int main(int argc, char** argv)
{
    constexpr int ExpectedArguments = 3;
    if (argc != ExpectedArguments)
    {
        std::fputs("usage: GodotMuExport <Data folder> <output folder>\n", stderr);
        return 2;
    }
    const std::filesystem::path dataRoot = argv[1];
    const std::filesystem::path out = argv[2];
    std::filesystem::create_directories(out);
    if (!ExportTerrain(dataRoot, out))
    {
        std::fputs("cannot read Lorencia's terrain\n", stderr);
        return 1;
    }
    const auto objects = ExportObjects(dataRoot);
    if (!objects)
    {
        std::fputs("cannot read Lorencia's objects\n", stderr);
        return 1;
    }
    const nlohmann::json world{{"side", Terrain::TerrainSide},
                               {"tiles", ExportTiles(dataRoot, out)},
                               {"grass", ExportGrass(dataRoot, out)},
                               {"objects", *objects}};
    std::ofstream(out / "lorencia.json") << world.dump(1);
    std::printf("%zu objects, %zu tiles\n", objects->size(), world["tiles"].size());
    return 0;
}
