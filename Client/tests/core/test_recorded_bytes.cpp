#include "support/RecordedBytes.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
using Client::Tests::OfRecordedBytes;
using Client::Tests::RecordedBytes;

TEST(RecordedBytesTest, EachByteOfARecordingComesBack)
{
    for (int byte = 0x01; byte <= 0xff; ++byte)
    {
        const std::string recorded(1, static_cast<char>(byte));
        EXPECT_EQ(RecordedBytes(OfRecordedBytes(recorded)), recorded) << byte;
    }
}

TEST(RecordedBytesTest, AUtf8TextIsItsWindows1252Bytes)
{
    EXPECT_EQ(RecordedBytes("¿qué? €"), "\xbfqu\xe9? \x80");
}
} // namespace
