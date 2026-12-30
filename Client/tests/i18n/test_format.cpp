#include "I18n/Catalog.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{
using Client::I18n::Format;

TEST(FormatTest, ReplacesNumberedPlaceholders)
{
    const std::vector<std::string> arguments{"Dark Knight", "400"};

    EXPECT_EQ(Format("{1} - {0}", arguments), "400 - Dark Knight");
}

TEST(FormatTest, DoubledBracesAreLiteral)
{
    const std::vector<std::string> arguments{"x"};

    EXPECT_EQ(Format("{{0}} {0}", arguments), "{0} x");
}

TEST(FormatTest, APlaceholderWithoutAnArgumentStays)
{
    const std::vector<std::string> arguments{"x"};

    EXPECT_EQ(Format("{0} {1}", arguments), "x {1}");
}

TEST(FormatTest, OtherBracesStay)
{
    const std::vector<std::string> arguments{"x"};

    EXPECT_EQ(Format("{a} { } {10}", arguments), "{a} { } {10}");
}
} // namespace
