#include "Maps/WorldLoadIdentity.h"
#include "Maps/MapId.h"

#include <array>
#include <bit>
#include <cstdint>

namespace Client::Maps
{
namespace
{
struct FolderRange
{
    MapId first;
    MapId last;
    std::int32_t folder;
};

// 05 § La carpeta de cada mapa, 0x61a5e4..0x61a61d: signed comparisons after 0x616ec0.
constexpr std::array<FolderRange, 4> EventRanges = {{
    {.first = FirstBloodCastleMap, .last = LastBloodCastleMap, .folder = 12},
    {.first = FirstKalimaMap, .last = LastKalimaMap, .folder = 25},
    {.first = SeventhKalimaMap, .last = SeventhKalimaMap, .folder = 25},
    {.first = FirstChaosCastleMap, .last = LastChaosCastleMap, .folder = 19},
}};

// 05 § La carpeta de cada mapa, 0x61a56c..0x61a57d: both DWORDs must be 32.
constexpr MapId MapWithTheFolderOfNine = SecondDevilSquareMap;
constexpr MapId MapNine = DevilSquareMap;
} // namespace

MapId MapAtWorldLoadStart(MapId argumentMap, MapId observedMap)
{
    if (argumentMap == MapWithTheFolderOfNine && observedMap == MapWithTheFolderOfNine)
    {
        return MapNine;
    }
    return observedMap;
}

std::int32_t WorldFolderAfterModels(MapId observedMap)
{
    for (const FolderRange& range : EventRanges)
    {
        if (observedMap >= range.first && observedMap <= range.last)
        {
            return range.folder;
        }
    }
    // 0x61a5ec: the DWORD increment keeps the wrap; it is not a C++ signed sum.
    const std::uint32_t folder = std::bit_cast<std::uint32_t>(Number(observedMap)) + std::uint32_t{1};
    return std::bit_cast<std::int32_t>(folder);
}
} // namespace Client::Maps
