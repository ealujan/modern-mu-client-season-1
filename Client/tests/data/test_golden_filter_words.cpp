#include "Tables/FilterWords.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The real FilterName.bmd and Filter.bmd (Data\Local, 0x61ccb0): their sums match, the first holds the six words a name
// may not have and the second starts empty.
namespace
{
using Client::Tables::FilterChecksumKey;
using Client::Tables::FilterNameChecksumKey;
using Client::Tables::LoadFilterWords;
using Client::Tests::ReadFileBytes;
using GoldenFilterWords = Client::Tests::GoldenDataTest;

TEST_F(GoldenFilterWords, FilterNameHasSixWords)
{
    const auto path = DataFile("Local\\FilterName.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto words = LoadFilterWords(std::as_bytes(std::span(*file)), FilterNameChecksumKey);

    ASSERT_TRUE(words.HasValue());
    EXPECT_EQ(words.Value(), (std::vector<std::string>{"ADMIN", "admin", "GM", "gm", "Gm", "gM"}));
}

TEST_F(GoldenFilterWords, FilterIsEmpty)
{
    const auto path = DataFile("Local\\Filter.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto words = LoadFilterWords(std::as_bytes(std::span(*file)), FilterChecksumKey);

    ASSERT_TRUE(words.HasValue());
    EXPECT_TRUE(words.Value().empty());
}
} // namespace
