#include "Core/MixedText.h"

#include "support/RecordedBytes.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
using Client::Core::ReadMixed;

TEST(MixedTextTest, ReadsBothEncodingsOfATextTheSame)
{
    EXPECT_EQ(ReadMixed("Operaci\xf3n "), "Operación ");
    EXPECT_EQ(ReadMixed("Operación "), "Operación ");
    EXPECT_EQ(ReadMixed("\x80"), "€");
}

TEST(MixedTextTest, OneTextMayHaveBoth)
{
    EXPECT_EQ(ReadMixed("\xf1"
                        "é"),
              "ñé");
    EXPECT_EQ(ReadMixed("Ж \xbfqu\xe9?"), "Ж ¿qué?");
}

TEST(MixedTextTest, ASequenceCutShortIsItsBytesLetters)
{
    EXPECT_EQ(ReadMixed("\xc3"), "Ã");
    EXPECT_EQ(ReadMixed("\xe2\x82"
                        "a"),
              "â‚a");
}

// What a harness writes of the state is today's recording, before and after its source is UTF-8.
TEST(RecordedBytesTest, EachByteIsItself)
{
    for (int byte = 0x01; byte <= 0xff; ++byte)
    {
        const std::string state(1, static_cast<char>(byte));
        EXPECT_EQ(Client::Tests::RecordedBytes(state), state) << byte;
    }
}

TEST(RecordedBytesTest, AUtf8TextIsItsWindows1252Bytes)
{
    EXPECT_EQ(Client::Tests::RecordedBytes("¿qu\xe9? €"), "\xbfqu\xe9? \x80");
}
} // namespace
