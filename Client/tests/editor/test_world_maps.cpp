#include "Tools/WorldMaps.h"

#include <gtest/gtest.h>

#include <vector>

namespace
{
using Client::Tools::ServerMapsOfWorld;

TEST(WorldMapsTest, BloodCastleIsSevenMaps)
{
    EXPECT_EQ(ServerMapsOfWorld(12), (std::vector<int>{11, 12, 13, 14, 15, 16, 17}));
}

TEST(WorldMapsTest, LorenciaIsMapZero)
{
    EXPECT_EQ(ServerMapsOfWorld(1), std::vector<int>{0});
}

TEST(WorldMapsTest, AWorldTheServerLacksHasNone)
{
    EXPECT_TRUE(ServerMapsOfWorld(26).empty());
}
} // namespace
