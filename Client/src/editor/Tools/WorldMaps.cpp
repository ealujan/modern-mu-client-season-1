#include "Tools/WorldMaps.h"

#include "ServerData/ServerMaps.h"

#include <cstdint>
#include <limits>
#include <vector>

namespace Client::Tools
{
std::vector<int> ServerMapsOfWorld(std::uint8_t world)
{
    std::vector<int> maps;
    for (int map = 0; map <= std::numeric_limits<std::uint8_t>::max(); ++map)
    {
        if (ServerData::ServerAttributesNumber(map) == world)
        {
            maps.push_back(map);
        }
    }
    return maps;
}
} // namespace Client::Tools
