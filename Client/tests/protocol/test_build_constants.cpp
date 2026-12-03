#include "Protocol/Session/BuildConstants.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

// Client::Protocol::BuildConstants: build c32bbd5f's version and serial.
namespace
{
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::VersionSize;

// 0x6c8284 stores the version with each byte plus its index plus 1, and 0x4c1e20 compares the hello's byte i with the
// stored one minus i minus 1: 0x32 - 0 - 1 is '1', 0x32 - 1 - 1 is '0', and so on.
TEST(BuildConstantsTest, TheVersionIsTheOneStoredAt0x6c8284)
{
    const std::array<std::uint8_t, VersionSize> stored{0x32, 0x32, 0x35, 0x34, 0x3E};

    for (std::size_t i = 0; i < VersionSize; ++i)
    {
        EXPECT_EQ(static_cast<std::size_t>(ClientVersion[i]), stored[i] - i - 1) << "byte " << i;
    }
}
} // namespace
