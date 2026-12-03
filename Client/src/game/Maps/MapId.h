#pragma once

#include <cstdint>

namespace Client::Maps
{
// The original's map number, the signed int at 0x6c9dd0. A map compares only with a map: a number or a byte becomes
// one through MapId{n}, and goes back through Number or LowByte.
enum class MapId : std::int32_t
{
};

// Before the first map is written (GameContext::CurrentMap()).
inline constexpr MapId NoMap{-1};
inline constexpr MapId LorenciaMap{0};
inline constexpr MapId DungeonMap{1};
inline constexpr MapId DeviasMap{2};
inline constexpr MapId NoriaMap{3};
inline constexpr MapId LostTowerMap{4};
inline constexpr MapId ExileMap{5};
inline constexpr MapId ArenaMap{6};
inline constexpr MapId AtlansMap{7};
inline constexpr MapId TarkanMap{8};
inline constexpr MapId DevilSquareMap{9};
inline constexpr MapId IcarusMap{10};
inline constexpr MapId FirstBloodCastleMap{11};
inline constexpr MapId LastBloodCastleMap{17};
inline constexpr MapId FirstChaosCastleMap{18};
inline constexpr MapId LastChaosCastleMap{23};
inline constexpr MapId FirstKalimaMap{24};
inline constexpr MapId LastKalimaMap{29};
inline constexpr MapId CastleSiegeMap{30};
inline constexpr MapId LandOfTrialsMap{31};
inline constexpr MapId SecondDevilSquareMap{32};
inline constexpr MapId AidaMap{33};
inline constexpr MapId CrywolfMap{34};
inline constexpr MapId SecondCrywolfMap{35};
inline constexpr MapId SeventhKalimaMap{36};
inline constexpr MapId CharacterSelectMap{54};
inline constexpr MapId LoginMap{55};

// The int the original adds, subtracts and indexes with.
[[nodiscard]] constexpr std::int32_t Number(MapId map)
{
    return static_cast<std::int32_t>(map);
}

// The int stored into a byte, as the original's byte fields and arguments keep it: −1 becomes 255.
[[nodiscard]] constexpr std::uint8_t LowByte(MapId map)
{
    return static_cast<std::uint8_t>(Number(map));
}

[[nodiscard]] constexpr bool IsBloodCastle(MapId map)
{
    return map >= FirstBloodCastleMap && map <= LastBloodCastleMap;
}

[[nodiscard]] constexpr bool IsChaosCastle(MapId map)
{
    return map >= FirstChaosCastleMap && map <= LastChaosCastleMap;
}

[[nodiscard]] constexpr bool IsKalimaMap(MapId map)
{
    return (map >= FirstKalimaMap && map <= LastKalimaMap) || map == SeventhKalimaMap;
}
} // namespace Client::Maps
