#pragma once

#include "Maps/MapId.h"

namespace Client::Maps
{
// 0x4eff8d..0x4eff9f (DAT_006c9dd0): how far 0x4eff40 leans a shadow.
[[nodiscard]] constexpr float ShadowSpreadOf(MapId map)
{
    constexpr float Spread = 2000.0f;
    constexpr float CastleSiegeSpread = 2500.0f;
    return map == CastleSiegeMap ? CastleSiegeSpread : Spread;
}

// Maps 10, 24 to 29 and 36, where 0x50bc16, 0x60073c, 0x6009a9 and 0x6028dc skip it.
[[nodiscard]] constexpr bool HasNoShadows(MapId map)
{
    return map == IcarusMap || IsKalimaMap(map);
}
} // namespace Client::Maps
