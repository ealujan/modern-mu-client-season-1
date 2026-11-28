#include "ServerData/AttributeBits.h"

#include <gtest/gtest.h>

#include <cstdint>

namespace
{
using Client::ServerData::ServerCellAfterStroke;

TEST(AttributeBitsTest, PaintsTheSafeZoneOnBothCopies)
{
    EXPECT_EQ(ServerCellAfterStroke(0x00, 0x01, 0x00), 0x01);
}

TEST(AttributeBitsTest, ClearsBothKindsOfBlockedCell)
{
    EXPECT_EQ(ServerCellAfterStroke(0x0C, 0x00, 0x0C), 0x00);
}

TEST(AttributeBitsTest, LeavesTheClientsOwnBitsOut)
{
    for (const std::uint8_t clientBit : {std::uint8_t{0x10}, std::uint8_t{0x20}, std::uint8_t{0x40}})
    {
        EXPECT_EQ(ServerCellAfterStroke(0x00, clientBit, 0x00), 0x00) << int{clientBit};
    }
}

TEST(AttributeBitsTest, KeepsTheServersOtherBits)
{
    EXPECT_EQ(ServerCellAfterStroke(0xF2, 0x01, 0x08), 0xF3);
}
} // namespace
