#include "Maps/MapNames.h"
#include "Maps/MapId.h"

#include <cstddef>
#include <cstdint>

namespace Client::Maps
{
std::size_t MapNameText(MapId map)
{
    constexpr std::int32_t FirstMapText = 30;
    if (map == CrywolfMap)
        return 1851;
    if (map == AidaMap)
        return 1850;
    if (map == CastleSiegeMap)
        return 669;
    if (map == LandOfTrialsMap)
        return 59;
    if (map >= FirstChaosCastleMap && map <= LastChaosCastleMap)
        return 57;
    if ((map >= FirstKalimaMap && map <= LastKalimaMap) || map == SeventhKalimaMap)
        return 58;
    if (map >= FirstBloodCastleMap && map <= LastBloodCastleMap)
        return 56;
    if (map == IcarusMap)
        return 55;
    if (map == SecondDevilSquareMap)
        return 39;
    return static_cast<std::size_t>(FirstMapText + Number(map));
}
} // namespace Client::Maps
