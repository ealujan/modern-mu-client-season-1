#include "ServerData/ServerMaps.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

namespace
{
using Client::ServerData::ServerAttributesNumber;

TEST(ServerMapsTest, FollowsMyDllsTable)
{
    EXPECT_EQ(ServerAttributesNumber(0), std::optional<std::uint8_t>(std::uint8_t{1}));
    EXPECT_EQ(ServerAttributesNumber(10), std::optional<std::uint8_t>(std::uint8_t{11}));
    EXPECT_EQ(ServerAttributesNumber(11), std::optional<std::uint8_t>(std::uint8_t{12}));
    EXPECT_EQ(ServerAttributesNumber(17), std::optional<std::uint8_t>(std::uint8_t{12}));
    EXPECT_EQ(ServerAttributesNumber(18), std::optional<std::uint8_t>(std::uint8_t{19}));
    EXPECT_EQ(ServerAttributesNumber(23), std::optional<std::uint8_t>(std::uint8_t{19}));
    EXPECT_EQ(ServerAttributesNumber(24), std::optional<std::uint8_t>(std::uint8_t{25}));
    EXPECT_EQ(ServerAttributesNumber(25), std::nullopt);
    EXPECT_EQ(ServerAttributesNumber(29), std::nullopt);
    EXPECT_EQ(ServerAttributesNumber(30), std::optional<std::uint8_t>(std::uint8_t{31}));
    EXPECT_EQ(ServerAttributesNumber(31), std::optional<std::uint8_t>(std::uint8_t{32}));
    EXPECT_EQ(ServerAttributesNumber(32), std::nullopt);
    EXPECT_EQ(ServerAttributesNumber(33), std::optional<std::uint8_t>(std::uint8_t{34}));
    EXPECT_EQ(ServerAttributesNumber(34), std::optional<std::uint8_t>(std::uint8_t{35}));
    EXPECT_EQ(ServerAttributesNumber(35), std::nullopt);
    EXPECT_EQ(ServerAttributesNumber(-1), std::nullopt);
}
} // namespace
