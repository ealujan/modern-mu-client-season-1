#include "Core/ErrorText.h"
#include "Core/Utf8.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
using Client::Core::ErrorText;
using Client::Core::ReadUtf8CodePoint;

bool IsValidUtf8(std::string_view text)
{
    std::size_t offset = 0;
    while (offset < text.size())
    {
        if (!ReadUtf8CodePoint(text, offset))
        {
            return false;
        }
    }
    return true;
}

TEST(ErrorTextTest, AGenericErrorHasValidUtf8Text)
{
    const std::string text = ErrorText(std::make_error_code(std::errc::no_such_file_or_directory));

    EXPECT_FALSE(text.empty());
    EXPECT_TRUE(IsValidUtf8(text));
}

TEST(ErrorTextTest, NoErrorHasValidUtf8Text)
{
    EXPECT_TRUE(IsValidUtf8(ErrorText({})));
}

#ifdef _WIN32
TEST(ErrorTextTest, ASystemErrorHasValidUtf8TextWithoutATrailingNewline)
{
    const std::string text = ErrorText({ERROR_FILE_NOT_FOUND, std::system_category()});

    EXPECT_FALSE(text.empty());
    EXPECT_TRUE(IsValidUtf8(text));
    EXPECT_NE(text.back(), '\n');
    EXPECT_NE(text.back(), '\r');
    EXPECT_NE(text.back(), ' ');
}

TEST(ErrorTextTest, AnUnknownSystemErrorStillNamesItself)
{
    const std::string text = ErrorText({0x7FFFFFF0, std::system_category()});

    EXPECT_FALSE(text.empty());
    EXPECT_TRUE(IsValidUtf8(text));
}
#endif
} // namespace
