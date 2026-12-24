#include "Core/WideText.h"

#include <gtest/gtest.h>

#include <string>

// Windows only: WideText.h declares nothing elsewhere.
namespace
{
using Client::Core::Utf16FromUtf8;
using Client::Core::Utf8FromUtf16;

TEST(WideTextTest, RoundTripsLettersOfEveryWidth)
{
    // n-tilde, euro sign, a CJK letter and an emoji
    const std::string utf8 = "\xC3\xB1\xE2\x82\xAC\xE6\xBC\xA2\xF0\x9F\x98\x80";
    const auto wide = Utf16FromUtf8(utf8);
    ASSERT_TRUE(wide.has_value());
    EXPECT_EQ(wide->size(), 5U); // the emoji is a surrogate pair
    EXPECT_EQ(Utf8FromUtf16(*wide), utf8);
}

TEST(WideTextTest, RejectsALoneSurrogate)
{
    EXPECT_FALSE(Utf8FromUtf16(std::wstring(1, static_cast<wchar_t>(0xD800))).has_value());
}

TEST(WideTextTest, RejectsATruncatedUtf8Sequence)
{
    EXPECT_FALSE(Utf16FromUtf8("\xC3").has_value());
}

TEST(WideTextTest, EmptyInputGivesEmptyString)
{
    EXPECT_EQ(Utf16FromUtf8(""), std::wstring());
    EXPECT_EQ(Utf8FromUtf16(L""), std::string());
}
} // namespace
