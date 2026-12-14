#include "Core/TextCodec.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include "Core/WideText.h"

#include <optional>

#include <windows.h>
#endif

namespace
{
using Client::Core::Decode;
using Client::Core::Encode;
using Client::Core::TextEncoding;

constexpr std::size_t NoLimit = std::numeric_limits<std::size_t>::max();

std::vector<std::byte> BytesOf(std::string_view text)
{
    const auto bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

std::string TextOf(const std::vector<std::byte>& bytes)
{
    std::string text;
    for (const std::byte byte : bytes)
    {
        text.push_back(static_cast<char>(std::to_integer<unsigned char>(byte)));
    }
    return text;
}

std::string DecodeText(TextEncoding encoding, std::string_view bytes)
{
    return Decode(encoding, BytesOf(bytes));
}

std::string Utf8Of(char32_t codePoint)
{
    std::string text;
    if (codePoint <= 0x7f)
    {
        text.push_back(static_cast<char>(codePoint));
    }
    else if (codePoint <= 0x7ff)
    {
        text.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
        text.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    }
    else
    {
        text.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
        text.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        text.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    }
    return text;
}

// Only the XP table matters here: a BMP letter, without a limit.
std::string EncodeXp(std::string_view utf8)
{
    return TextOf(Encode(TextEncoding::Windows1252, utf8, NoLimit).Value().bytes);
}

TEST(TextCodecTest, Windows1252DecodesTheWindowsExtensionRange)
{
    // Checked against the native Windows XP probe's decode1252.csv.
    constexpr std::array<char32_t, 32> Expected = {
        0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
        0x2039, 0x0152, 0x008d, 0x017d, 0x008f, 0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
        0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178,
    };

    for (std::size_t offset = 0; offset < Expected.size(); ++offset)
    {
        const std::string byte(1, static_cast<char>(0x80U + offset));
        EXPECT_EQ(DecodeText(TextEncoding::Windows1252, byte), Utf8Of(Expected[offset])) << offset;
    }
}

TEST(TextCodecTest, Windows1252KeepsAsciiAndUpperRangeIdentity)
{
    for (unsigned int value = 0; value <= 0xffU; ++value)
    {
        if (value >= 0x80U && value < 0xa0U)
        {
            continue;
        }
        const std::string byte(1, static_cast<char>(value));
        EXPECT_EQ(DecodeText(TextEncoding::Windows1252, byte), Utf8Of(static_cast<char32_t>(value))) << value;
    }
}

TEST(TextCodecTest, Windows1252EncodesNativeDefaultFitExamples)
{
    EXPECT_EQ(EncodeXp("\xc3\xa9"), "\xe9");
    EXPECT_EQ(EncodeXp("\xe2\x82\xac"), "\x80");
    EXPECT_EQ(EncodeXp("\xce\x91"), "?");
    EXPECT_EQ(EncodeXp("\xef\xbc\xa1"), "A");
}

TEST(TextCodecTest, Windows1252MatchesTheFullNativeBmpEncodingTableHash)
{
    std::uint64_t hash = 14695981039346656037ULL;
    for (std::uint32_t unit = 0; unit <= 0xffffU; ++unit)
    {
        // A surrogate is not UTF-8; the table sends it to '?'.
        const bool surrogate = unit >= 0xd800U && unit <= 0xdfffU;
        const std::string encoded = surrogate ? "?" : EncodeXp(Utf8Of(static_cast<char32_t>(unit)));
        ASSERT_EQ(encoded.size(), 1U) << unit;
        hash ^= static_cast<unsigned char>(encoded.front());
        hash *= 1099511628211ULL;
    }

    EXPECT_EQ(hash, 0x5bbef6816f8b8f6dULL);
}

TEST(TextCodecTest, Windows1252EncodesACombiningAccentWithBestFit)
{
    EXPECT_EQ(EncodeXp("e\xcc\x81"), std::string("e\xb4", 2));
}

TEST(TextCodecTest, Windows1252EncodesALetterOutsideTheBmpAsTwoQuestionMarks)
{
    const auto encoded = Encode(TextEncoding::Windows1252, "\xf0\x9f\x98\x80", NoLimit).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "??");
    EXPECT_EQ(encoded.replaced, 2U);
}

TEST(TextCodecTest, EncodeRejectsMalformedUtf8)
{
    EXPECT_FALSE(Encode(TextEncoding::Windows1252, "A\xc3", NoLimit).HasValue());
    EXPECT_FALSE(Encode(TextEncoding::Windows1252, "A\x80", NoLimit).HasValue());
    EXPECT_FALSE(Encode(TextEncoding::Windows1252, "\xed\xa0\x80", NoLimit).HasValue());
    EXPECT_FALSE(Encode(TextEncoding::Utf8, "A\xc3", NoLimit).HasValue());
}

TEST(TextCodecTest, EncodeRejectsMalformedUtf8AfterTheCut)
{
    EXPECT_FALSE(Encode(TextEncoding::Windows1252, "abc\xFF", 2).HasValue());
    EXPECT_FALSE(Encode(TextEncoding::Utf8, "abc\xFF", 2).HasValue());
}

TEST(TextCodecTest, Windows1252DecodesAndRoundTripsEveryByte)
{
    std::string bytes;
    for (unsigned int value = 0; value <= 0xffU; ++value)
    {
        bytes.push_back(static_cast<char>(value));
    }

    const std::string decoded = DecodeText(TextEncoding::Windows1252, bytes);

    EXPECT_EQ(EncodeXp(decoded), bytes);
    EXPECT_EQ(DecodeText(TextEncoding::Windows1252, "\x80\x81\xff"), "\xe2\x82\xac\xc2\x81\xc3\xbf");
}

TEST(TextCodecTest, Windows1252BestFitsALetterTheCodePageLacks)
{
    const auto encoded = Encode(TextEncoding::Windows1252, "\xc5\x81ukasz", 10).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "Lukasz");
    EXPECT_EQ(encoded.replaced, 0U);
    EXPECT_FALSE(encoded.cut);
}

TEST(TextCodecTest, Windows1252CountsTheQuestionMarksItWrites)
{
    const auto encoded = Encode(TextEncoding::Windows1252, "a\xce\x91?\xce\x92", NoLimit).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "a???");
    EXPECT_EQ(encoded.replaced, 2U);
}

TEST(TextCodecTest, Windows1252CutsAtTheLimit)
{
    const auto encoded = Encode(TextEncoding::Windows1252, "abcdef", 4).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "abcd");
    EXPECT_TRUE(encoded.cut);
}

TEST(TextCodecTest, Windows1252DoesNotCutWhenTheTextFitsExactly)
{
    const auto encoded = Encode(TextEncoding::Windows1252, "abcd", 4).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "abcd");
    EXPECT_FALSE(encoded.cut);
}

TEST(TextCodecTest, Windows1252NeverWritesHalfOfALetterOutsideTheBmp)
{
    const auto encoded = Encode(TextEncoding::Windows1252, "a\xf0\x9f\x98\x80", 2).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "a");
    EXPECT_TRUE(encoded.cut);
}

TEST(TextCodecTest, Utf8CutsAtALetterBoundary)
{
    const auto encoded = Encode(TextEncoding::Utf8, "\xc3\xb1\xc3\xb1", 3).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "\xc3\xb1");
    EXPECT_TRUE(encoded.cut);
}

TEST(TextCodecTest, Utf8CopiesValidTextAndReplacesNothing)
{
    const auto encoded = Encode(TextEncoding::Utf8, "a\xf0\x9f\x98\x80\xe2\x82\xac", NoLimit).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "a\xf0\x9f\x98\x80\xe2\x82\xac");
    EXPECT_EQ(encoded.replaced, 0U);
    EXPECT_FALSE(encoded.cut);
}

TEST(TextCodecTest, Utf8DecodesValidTextUnchanged)
{
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "a\xc3\xb1\xe2\x82\xac\xf0\x9f\x98\x80"),
              "a\xc3\xb1\xe2\x82\xac\xf0\x9f\x98\x80");
}

TEST(TextCodecTest, Utf8DecodesAStrayByteAsOneReplacementCharacter)
{
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "a\x80\x62"), "a\xef\xbf\xbd\x62");
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "\xff\xfe"), "\xef\xbf\xbd\xef\xbf\xbd");
}

TEST(TextCodecTest, Utf8DecodesATruncatedSequenceAsOneReplacementCharacter)
{
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "\xe2\x82"), "\xef\xbf\xbd");
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "\xf0\x9f\x98\x61"), "\xef\xbf\xbd\x61");
}

TEST(TextCodecTest, Utf8DecodesASurrogateAsThreeReplacementCharacters)
{
    // The WHATWG example: ED A0 80 has the maximal subparts ED, A0 and 80.
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "\xed\xa0\x80"), "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
}

TEST(TextCodecTest, Utf8DecodesAnOverlongLeadAsOneReplacementCharacterEach)
{
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "\xc0\xaf"), "\xef\xbf\xbd\xef\xbf\xbd");
    EXPECT_EQ(DecodeText(TextEncoding::Utf8, "\xe0\x80\xaf"), "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
}

TEST(TextCodecTest, NamesAreFoundIgnoringAsciiCase)
{
    using Client::Core::TextEncodingNamed;
    EXPECT_EQ(TextEncodingNamed("UTF-8"), TextEncoding::Utf8);
    EXPECT_EQ(TextEncodingNamed("Windows-1252"), TextEncoding::Windows1252);
    EXPECT_EQ(TextEncodingNamed("windows-1257"), TextEncoding::Windows1257);
}

TEST(TextCodecTest, AnUnknownNameIsEmpty)
{
    using Client::Core::TextEncodingNamed;
    EXPECT_FALSE(TextEncodingNamed("latin1").has_value());
    EXPECT_FALSE(TextEncodingNamed("").has_value());
    EXPECT_FALSE(TextEncodingNamed("utf-8 ").has_value());
}

TEST(TextCodecTest, EveryEncodingNameRoundTrips)
{
    using Client::Core::NameOf;
    using Client::Core::TextEncodingNamed;
    for (const TextEncoding encoding :
         {TextEncoding::Windows1252, TextEncoding::Windows1250, TextEncoding::Windows1251, TextEncoding::Windows1253,
          TextEncoding::Windows1254, TextEncoding::Windows1257, TextEncoding::Utf8})
    {
        EXPECT_EQ(TextEncodingNamed(NameOf(encoding)), encoding) << NameOf(encoding);
    }
    EXPECT_EQ(NameOf(TextEncoding::Windows1253), "windows-1253");
}

constexpr std::array<TextEncoding, 5> TablePages = {
    TextEncoding::Windows1250, TextEncoding::Windows1251, TextEncoding::Windows1253,
    TextEncoding::Windows1254, TextEncoding::Windows1257,
};

std::string AllBytes()
{
    std::string bytes;
    for (unsigned int value = 0; value <= 0xffU; ++value)
    {
        bytes.push_back(static_cast<char>(value));
    }
    return bytes;
}

TEST(TextCodecTest, TablePagesRoundTripEveryByte)
{
    const std::string bytes = AllBytes();

    for (const TextEncoding page : TablePages)
    {
        const std::string decoded = DecodeText(page, bytes);
        EXPECT_EQ(TextOf(Encode(page, decoded, NoLimit).Value().bytes), bytes) << Client::Core::NameOf(page);
    }
}

TEST(TextCodecTest, Windows1251DecodesCyrillicZhe)
{
    EXPECT_EQ(DecodeText(TextEncoding::Windows1251, "\xc6"), "\xd0\x96");
}

TEST(TextCodecTest, Windows1251EncodesCyrillicZhe)
{
    EXPECT_EQ(TextOf(Encode(TextEncoding::Windows1251, "\xd0\x96", NoLimit).Value().bytes), "\xc6");
}

TEST(TextCodecTest, TablePageWritesAQuestionMarkForALetterItLacksAndCountsIt)
{
    // No best fit here: 'e' with acute is not in windows-1251, and is not folded to 'e'.
    const auto encoded = Encode(TextEncoding::Windows1251, "a\xc3\xa9?", NoLimit).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "a??");
    EXPECT_EQ(encoded.replaced, 1U);
}

TEST(TextCodecTest, TablePageWritesOneQuestionMarkForALetterOutsideTheBmp)
{
    const auto encoded = Encode(TextEncoding::Windows1251, "\xf0\x9f\x98\x80", NoLimit).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "?");
    EXPECT_EQ(encoded.replaced, 1U);
}

TEST(TextCodecTest, TablePageCutsBeforeTheFirstLetterThatWouldPassTheLimit)
{
    const auto encoded = Encode(TextEncoding::Windows1251, "ab\xd0\x96\xd0\x96", 3).Value();

    EXPECT_EQ(TextOf(encoded.bytes), "ab\xc6");
    EXPECT_TRUE(encoded.cut);
}

TEST(TextCodecTest, Windows1253ByteAaDecodesToWindowsPrivateUseLetter)
{
    EXPECT_EQ(DecodeText(TextEncoding::Windows1253, "\xaa"), "\xef\xa3\xb9");
}

TEST(TextCodecTest, FeminineOrdinalIsMissingFromWindows1253)
{
    const auto encoded = Encode(TextEncoding::Windows1253, "\xc2\xaa", NoLimit).Value();
    EXPECT_EQ(TextOf(encoded.bytes), "?");
    EXPECT_EQ(encoded.replaced, 1U);
}

#ifdef _WIN32
TEST(TextCodecTest, TablePagesDecodeLikeMultiByteToWideChar)
{
    std::vector<std::string> mismatches;
    for (const TextEncoding page : TablePages)
    {
        const UINT codePage = static_cast<UINT>(std::stoi(std::string(Client::Core::NameOf(page).substr(8))));
        for (unsigned int value = 0; value <= 0xffU; ++value)
        {
            const char byte = static_cast<char>(value);
            wchar_t wide[2] = {};
            const int units = MultiByteToWideChar(codePage, 0, &byte, 1, wide, 2);
            const auto expected = units == 1 ? Client::Core::Utf8FromUtf16(std::wstring_view(wide, 1)) : std::nullopt;
            const std::string ours = DecodeText(page, std::string(1, byte));
            if (!expected.has_value() || ours != *expected)
            {
                mismatches.push_back("cp" + std::to_string(codePage) + " byte " + std::to_string(value) + " ours " +
                                     ours + " windows " + expected.value_or("(failed)"));
            }
        }
    }
    EXPECT_EQ(mismatches, std::vector<std::string>{});
}
#endif
} // namespace
