#include "CastleSiege/CastleSiegeMap.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Kernel/WorldState.h"
#include "Terrain/WorldTerrain.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace Client::CastleSiege
{
Core::Expected<void, std::string> SetTheSiegeActive(std::uint8_t value, Kernel::WorldState& world,
                                                    Terrain::WorldTerrain* terrain,
                                                    const std::filesystem::path& dataRoot)
{
    world.CastleFlags().previousSiegeActive = world.CastleFlags().siegeActive;
    world.CastleFlags().siegeActive = value != 0;
    constexpr Maps::MapId CastleMap = Maps::CastleSiegeMap;
    if (world.CurrentMap() != CastleMap)
        return {};
    if (terrain == nullptr)
        return Core::Unexpected(std::string("0x4294c0: no hay terreno para los archivos del asedio"));
    constexpr auto Folder = "World31";
    constexpr std::int32_t PeaceAttributes = 31;
    constexpr std::int32_t WarAttributes = 312;
    const auto attributes = Terrain::ReloadWorldTerrainAttributes(
        dataRoot, Folder, world.CastleFlags().siegeActive ? WarAttributes : PeaceAttributes, *terrain,
        world.FatalDataMessage());
    const auto light = Terrain::ReloadWorldTerrainLight(
        dataRoot, Folder, world.CastleFlags().siegeActive ? "TerrainLight2" : "TerrainLight", Maps::LowByte(CastleMap),
        *terrain, world.FatalDataMessage());
    world.CastleFlags().siegeMusicTime = 0.0f;
    if (!attributes.HasValue())
        return attributes;
    return light;
}
} // namespace Client::CastleSiege
