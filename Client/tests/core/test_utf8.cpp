#include "Core/Utf8.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
using Client::Core::NextUtf8CodePoint;
using Client::Core::ReplacementCodePoint;
using Client::Core::Utf8OffsetOf;

std::vector<char32_t> CodePointsOf(std::string_view text)
{
    std::vector<char32_t> codePoints;
    std::size_t offset = 0;
    while (offset < text.size())
    {
        codePoints.push_back(NextUtf8CodePoint(text, offset));
    }
    EXPECT_EQ(offset, text.size());
    return codePoints;
}

TEST(Utf8Test, ReadsALetterOfEachLength)
{
    EXPECT_EQ(CodePointsOf("añ€😀"), (std::vector<char32_t>{U'a', U'ñ', U'€', U'😀'}));
}

// The parts are Unicode's maximal ones, as Core::Decode has them (test_text_codec.cpp): a letter cut short is one, and
// a byte that cannot follow it starts the next.
TEST(Utf8Test, EachMaximalInvalidPartIsOneReplacement)
{
    EXPECT_EQ(CodePointsOf("\xe2\x82"), (std::vector<char32_t>{ReplacementCodePoint}));
    EXPECT_EQ(CodePointsOf("\xe2\x82"
                           "a"),
              (std::vector<char32_t>{ReplacementCodePoint, U'a'}));
    EXPECT_EQ(CodePointsOf("\xed\xa0\x80"),
              (std::vector<char32_t>{ReplacementCodePoint, ReplacementCodePoint, ReplacementCodePoint}));
    EXPECT_EQ(CodePointsOf("\xf1\xe1"), (std::vector<char32_t>{ReplacementCodePoint, ReplacementCodePoint}));
}

TEST(Utf8Test, AnOffsetCountsLettersNotBytes)
{
    constexpr std::string_view Text = "año€";
    EXPECT_EQ(Utf8OffsetOf(Text, 0), 0u);
    EXPECT_EQ(Utf8OffsetOf(Text, 1), 1u);
    EXPECT_EQ(Utf8OffsetOf(Text, 2), 3u);
    EXPECT_EQ(Utf8OffsetOf(Text, 3), 4u);
    EXPECT_EQ(Utf8OffsetOf(Text, 4), Text.size());
}

TEST(Utf8Test, AnOffsetPastTheEndIsTheEnd)
{
    EXPECT_EQ(Utf8OffsetOf("ñ", 5), 2u);
    EXPECT_EQ(Utf8OffsetOf("", 1), 0u);
}
} // namespace
