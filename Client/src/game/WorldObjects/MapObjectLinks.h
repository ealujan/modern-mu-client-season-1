#pragma once

#include "Maps/MapId.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Client::WorldObjects
{
// Which links of the world objects' per-map chains MuRet has read for a map id: the step's (0x604ab0, through
// 0x605a62) and the draw's (0x6046a0: 0x6002e0 and 0x602ed0). A map without its link cuts with that address.
struct MapObjectLinks
{
    bool stepRead = false;
    bool drawRead = false;
};

inline constexpr std::size_t MapIdCount = 256;

namespace Detail
{
[[nodiscard]] consteval std::array<MapObjectLinks, MapIdCount> ReadMapObjectLinks()
{
    std::array<MapObjectLinks, MapIdCount> links{};
    const auto read = [&links](Maps::MapId map, bool step, bool draw)
    { links[static_cast<std::size_t>(Maps::Number(map))] = {.stepRead = step, .drawRead = draw}; };
    for (const Maps::MapId map :
         {Maps::LorenciaMap, Maps::DungeonMap, Maps::DeviasMap, Maps::NoriaMap, Maps::LostTowerMap, Maps::ArenaMap,
          Maps::AtlansMap, Maps::TarkanMap, Maps::DevilSquareMap, Maps::IcarusMap, Maps::CastleSiegeMap,
          Maps::LandOfTrialsMap, Maps::AidaMap, Maps::CrywolfMap, Maps::CharacterSelectMap})
        read(map, true, true);
    for (std::int32_t number = 0; number < static_cast<std::int32_t>(MapIdCount); ++number)
    {
        const Maps::MapId map{number};
        if (Maps::IsBloodCastle(map) || Maps::IsChaosCastle(map) || Maps::IsKalimaMap(map))
            read(map, true, true);
    }
    // 0x604ab0 steps the login's objects; their draw by 0x6046a0 is not read.
    read(Maps::LoginMap, true, false);
    return links;
}
} // namespace Detail

inline constexpr std::array<MapObjectLinks, MapIdCount> ObjectLinksByMap = Detail::ReadMapObjectLinks();

[[nodiscard]] constexpr MapObjectLinks ObjectLinksOf(std::uint8_t map)
{
    return ObjectLinksByMap[map];
}
} // namespace Client::WorldObjects
