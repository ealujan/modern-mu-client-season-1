#include "Maps/MapNames.h"
#include "Maps/MapId.h"

#include <gtest/gtest.h>

#include <cstdint>

// 0x5f0b40: Text.bmd's text with the map's name, in the order of its comparisons.
namespace
{
using Client::Maps::MapNameText;

TEST(MapNamesTest, TheEventMapsShareTheirText)
{
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x0a}), 55u);
    for (std::int32_t map = 0x0b; map <= 0x11; ++map)
        EXPECT_EQ(MapNameText(Client::Maps::MapId{map}), 56u) << map;
    for (std::int32_t map = 0x12; map <= 0x17; ++map)
        EXPECT_EQ(MapNameText(Client::Maps::MapId{map}), 57u) << map;
    for (std::int32_t map = 0x18; map <= 0x1d; ++map)
        EXPECT_EQ(MapNameText(Client::Maps::MapId{map}), 58u) << map;
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x24}), 58u);
}

TEST(MapNamesTest, TheLateMapsHaveTheirOwnTextAndTheRestFollowThirty)
{
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x1e}), 669u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x1f}), 59u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x20}), 39u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x21}), 1850u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x22}), 1851u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0}), 30u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{2}), 32u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{9}), 39u);
    EXPECT_EQ(MapNameText(Client::Maps::MapId{0x23}), 65u);
}
} // namespace
