#include "Maps/MapId.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace
{
using Client::Maps::IsBloodCastle;
using Client::Maps::IsChaosCastle;
using Client::Maps::IsKalimaMap;
using Client::Maps::Number;

static_assert(IsBloodCastle(Client::Maps::FirstBloodCastleMap) && IsBloodCastle(Client::Maps::LastBloodCastleMap));
static_assert(IsChaosCastle(Client::Maps::FirstChaosCastleMap) && IsChaosCastle(Client::Maps::LastChaosCastleMap));
static_assert(IsKalimaMap(Client::Maps::FirstKalimaMap) && IsKalimaMap(Client::Maps::LastKalimaMap));
static_assert(IsKalimaMap(Client::Maps::SeventhKalimaMap));

TEST(MapIdTest, EachMapHasTheNumberOfTheOriginal)
{
    EXPECT_EQ(Number(Client::Maps::LorenciaMap), 0);
    EXPECT_EQ(Number(Client::Maps::DungeonMap), 1);
    EXPECT_EQ(Number(Client::Maps::DeviasMap), 2);
    EXPECT_EQ(Number(Client::Maps::NoriaMap), 3);
    EXPECT_EQ(Number(Client::Maps::LostTowerMap), 4);
    EXPECT_EQ(Number(Client::Maps::ExileMap), 5);
    EXPECT_EQ(Number(Client::Maps::ArenaMap), 6);
    EXPECT_EQ(Number(Client::Maps::AtlansMap), 7);
    EXPECT_EQ(Number(Client::Maps::TarkanMap), 8);
    EXPECT_EQ(Number(Client::Maps::DevilSquareMap), 9);
    EXPECT_EQ(Number(Client::Maps::IcarusMap), 10);
    EXPECT_EQ(Number(Client::Maps::FirstBloodCastleMap), 11);
    EXPECT_EQ(Number(Client::Maps::LastBloodCastleMap), 17);
    EXPECT_EQ(Number(Client::Maps::FirstChaosCastleMap), 18);
    EXPECT_EQ(Number(Client::Maps::LastChaosCastleMap), 23);
    EXPECT_EQ(Number(Client::Maps::FirstKalimaMap), 24);
    EXPECT_EQ(Number(Client::Maps::LastKalimaMap), 29);
    EXPECT_EQ(Number(Client::Maps::CastleSiegeMap), 30);
    EXPECT_EQ(Number(Client::Maps::LandOfTrialsMap), 31);
    EXPECT_EQ(Number(Client::Maps::SecondDevilSquareMap), 32);
    EXPECT_EQ(Number(Client::Maps::AidaMap), 33);
    EXPECT_EQ(Number(Client::Maps::CrywolfMap), 34);
    EXPECT_EQ(Number(Client::Maps::SecondCrywolfMap), 35);
    EXPECT_EQ(Number(Client::Maps::SeventhKalimaMap), 36);
    EXPECT_EQ(Number(Client::Maps::CharacterSelectMap), 54);
    EXPECT_EQ(Number(Client::Maps::LoginMap), 55);
}

// The −1 before the first map, a packet's 0xff and the int stored back into a byte (the low byte, as the original's
// byte fields keep it): 256 is never map 0.
TEST(MapIdTest, NumberAndLowByteGiveTheIntAndItsByte)
{
    EXPECT_EQ(Number(Client::Maps::NoMap), -1);
    EXPECT_EQ(Client::Maps::LowByte(Client::Maps::NoMap), 0xff);
    EXPECT_EQ(Number(Client::Maps::MapId{std::uint8_t{0xff}}), 255);
    EXPECT_EQ(Client::Maps::LowByte(Client::Maps::MapId{256}), 0);
    EXPECT_FALSE(Client::Maps::MapId{256} == Client::Maps::LorenciaMap);
}

TEST(MapIdTest, BloodCastleIsMaps11To17)
{
    EXPECT_FALSE(IsBloodCastle(Client::Maps::MapId{10}));
    EXPECT_TRUE(IsBloodCastle(Client::Maps::MapId{11}));
    EXPECT_TRUE(IsBloodCastle(Client::Maps::MapId{17}));
    EXPECT_FALSE(IsBloodCastle(Client::Maps::MapId{18}));
}

TEST(MapIdTest, ChaosCastleIsMaps18To23)
{
    EXPECT_FALSE(IsChaosCastle(Client::Maps::MapId{17}));
    EXPECT_TRUE(IsChaosCastle(Client::Maps::MapId{18}));
    EXPECT_TRUE(IsChaosCastle(Client::Maps::MapId{23}));
    EXPECT_FALSE(IsChaosCastle(Client::Maps::MapId{24}));
}

TEST(MapIdTest, KalimaIsMaps24To29And36)
{
    EXPECT_TRUE(IsKalimaMap(Client::Maps::MapId{24}));
    EXPECT_TRUE(IsKalimaMap(Client::Maps::MapId{29}));
    EXPECT_FALSE(IsKalimaMap(Client::Maps::MapId{30}));
    EXPECT_FALSE(IsKalimaMap(Client::Maps::MapId{35}));
    EXPECT_TRUE(IsKalimaMap(Client::Maps::MapId{36}));
}

TEST(MapIdTest, EachPredicateHoldsOnlyInsideItsRange)
{
    for (std::int32_t map = -1; map <= 0xff; ++map)
    {
        EXPECT_EQ(IsBloodCastle(Client::Maps::MapId{map}), map >= 11 && map <= 17) << map;
        EXPECT_EQ(IsChaosCastle(Client::Maps::MapId{map}), map >= 18 && map <= 23) << map;
        EXPECT_EQ(IsKalimaMap(Client::Maps::MapId{map}), (map >= 24 && map <= 29) || map == 36) << map;
    }
}
} // namespace
