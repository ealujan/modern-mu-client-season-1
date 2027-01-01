#pragma once

#include "Maps/MapId.h"

#include <string>

namespace Client::Maps
{
// How an error names a map.
[[nodiscard]] inline std::string MapText(MapId map)
{
    return "mapa " + std::to_string(Number(map));
}
} // namespace Client::Maps
