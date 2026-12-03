#include "ServerData/ServerMaps.h"

#include "Maps/MapId.h"

#include <array>
#include <cstdint>
#include <optional>

namespace Client::ServerData
{
namespace
{
struct LoadedMaps
{
    Maps::MapId first{};
    Maps::MapId last{};
    std::uint8_t number = 0;
};

constexpr std::array<LoadedMaps, 7> SharedFiles{{
    {Maps::FirstBloodCastleMap, Maps::LastBloodCastleMap, 12},
    {Maps::FirstChaosCastleMap, Maps::LastChaosCastleMap, 19},
    {Maps::FirstKalimaMap, Maps::FirstKalimaMap, 25},
    {Maps::CastleSiegeMap, Maps::CastleSiegeMap, 31},
    {Maps::LandOfTrialsMap, Maps::LandOfTrialsMap, 32},
    {Maps::AidaMap, Maps::AidaMap, 34},
    {Maps::CrywolfMap, Maps::CrywolfMap, 35},
}};
} // namespace

std::optional<std::uint8_t> ServerAttributesNumber(int map) noexcept
{
    const Maps::MapId id{map};
    if (id >= Maps::LorenciaMap && id <= Maps::IcarusMap)
    {
        return static_cast<std::uint8_t>(map + 1);
    }
    for (const LoadedMaps& maps : SharedFiles)
    {
        if (id >= maps.first && id <= maps.last)
        {
            return maps.number;
        }
    }
    return std::nullopt;
}
} // namespace Client::ServerData
