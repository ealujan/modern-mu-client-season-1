#include "Tables/SlideTable.h"

#include "Core/TextCodec.h"
#include "Tables/DialogTable.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The real Slide.bmd (Data\Local, 0x61ed18): the timer every 60 seconds, speed 2.5 and three ranges with texts. It
// checks the shape, not the texts.
namespace
{
using Client::Tables::LoadSlideTable;
using Client::Tests::ReadFileBytes;
using GoldenSlideTable = Client::Tests::GoldenDataTest;

TEST_F(GoldenSlideTable, HasThreeGroupsWithTexts)
{
    const auto path = DataFile("Local\\Slide.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto table = LoadSlideTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(table.HasValue());
    EXPECT_EQ(table.Value().periodSeconds, 60);
    EXPECT_EQ(table.Value().speed, 2.5f);
    const std::vector<std::pair<int, int>> groups{{15, 28}, {30, 20}, {50, 19}, {0, -1}, {0, -1}};
    for (std::size_t group = 0; group < groups.size(); ++group)
    {
        const auto& read = table.Value().groups[group];
        EXPECT_EQ(read.maxLevel, groups[group].first) << group;
        EXPECT_EQ(read.count, groups[group].second) << group;
        EXPECT_EQ(read.texts.size(), static_cast<std::size_t>(std::max(groups[group].second, 0))) << group;
        for (const std::string& text : read.texts)
        {
            EXPECT_FALSE(text.empty()) << group;
            EXPECT_TRUE(Client::Core::Encode(Client::Core::TextEncoding::Utf8, text, text.size()).HasValue())
                << "no es UTF-8: " << group;
        }
    }
}

TEST_F(GoldenSlideTable, TheDialogsAccentsAreUtf8)
{
    const auto path = DataFile("Local\\Dialog.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto table = Client::Tables::LoadDialogTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(table.HasValue());
    EXPECT_NE(Client::Tables::DialogTextOf(table.Value()[5]).find("n\xc3\xa3o"), std::string::npos);
}
} // namespace
