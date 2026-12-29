#include "Network/WireText.h"

#include "Core/TextCodec.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
using Client::Core::TextEncoding;
using Client::Network::ToWire;
using Client::Network::WireText;

TEST(WireTextTest, TheBytesAreShownWithTheServersEncoding)
{
    const WireText text("a\xf1o");
    EXPECT_EQ(text.Bytes(), "a\xf1o");
    EXPECT_EQ(text.Shown(TextEncoding::Windows1252), "a\xc3\xb1o");
    // U+0441, the Cyrillic es.
    EXPECT_EQ(text.Shown(TextEncoding::Windows1251), "a\xd1\x81o");
}

TEST(WireTextTest, ATypedTextStopsBeforeTheLetterThatDoesNotFit)
{
    const std::string typed = "\xc3\xb1"
                              "and\xc3\xba";
    EXPECT_EQ(ToWire(typed, TextEncoding::Windows1252, 3).Value().Bytes(), "\xf1"
                                                                           "an");
    EXPECT_EQ(ToWire(typed, TextEncoding::Utf8, 2).Value().Bytes(), "\xc3\xb1");
    EXPECT_EQ(ToWire("\xd0\x96", TextEncoding::Windows1252, 10).Value().Bytes(), "?");
    EXPECT_FALSE(ToWire("a\xf1o", TextEncoding::Windows1252, 10).HasValue());
}
} // namespace
