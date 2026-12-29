#include "Core/MixedText.h"

#include <gtest/gtest.h>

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
} // namespace
