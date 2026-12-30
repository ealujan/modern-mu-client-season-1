#include "Core/Letters.h"

#include <gtest/gtest.h>

#include <string_view>

namespace
{
using Client::Core::FirstLetters;
using Client::Core::LetterEnd;
using Client::Core::LettersIn;

TEST(LettersTest, ALetterIsAUtf8SequenceOrAByteOfNone)
{
    EXPECT_EQ(LetterEnd("é", 0), 2U);
    EXPECT_EQ(LetterEnd("\xe9z", 0), 1U);
    EXPECT_EQ(LetterEnd("a€b", 1), 4U);
    EXPECT_EQ(LetterEnd("😀", 0), 4U);
    // The end of a sequence with no beginning, and the beginning of one with no end.
    EXPECT_EQ(LetterEnd("\xa9", 0), 1U);
    EXPECT_EQ(LetterEnd("\xe2\x82", 0), 1U);
}

TEST(LettersTest, BothEncodingsOfATextHaveTheSameLetters)
{
    EXPECT_EQ(LettersIn("Operaci\xf3n "), 10U);
    EXPECT_EQ(LettersIn("Operación "), 10U);
    EXPECT_EQ(LettersIn("\xf1"
                        "é"),
              2U);
    EXPECT_EQ(LettersIn(""), 0U);
}

TEST(LettersTest, TheFirstLettersNeverCutOne)
{
    EXPECT_EQ(FirstLetters("ñandú", 2), "ña");
    EXPECT_EQ(FirstLetters("\xf1"
                           "and\xfa",
                           2),
              "\xf1"
              "a");
    EXPECT_EQ(FirstLetters("ñandú", 5), "ñandú");
    EXPECT_EQ(FirstLetters("ñandú", 9), "ñandú");
    EXPECT_EQ(FirstLetters("ñandú", 0), "");
}
} // namespace
