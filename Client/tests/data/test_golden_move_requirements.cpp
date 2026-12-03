#include "Tables/MoveRequirements.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The real movereq.bmd (Data\Local, 0x448440 from 0x61ccb0): the 28 destinations, the first, the tower's with +4's name
// unlike +0x24's, the last, and the 640 spare bytes.
namespace
{
using Client::Tables::LoadMoveRequirements;
using Client::Tables::MoveRecordSize;
using Client::Tables::MoveRequirement;
using Client::Tests::ReadFileBytes;
using GoldenMoveRequirements = Client::Tests::GoldenDataTest;

std::string_view SearchNameOf(const MoveRequirement& move)
{
    const std::string_view name(move.searchName.data(), move.searchName.size());
    return name.substr(0, name.find('\0'));
}

TEST_F(GoldenMoveRequirements, TheRealFileHas28Destinations)
{
    const auto path = DataFile("Local\\movereq.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto loaded = LoadMoveRequirements(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    const std::vector<MoveRequirement>& moves = loaded.Value();
    ASSERT_EQ(moves.size(), 28U);
    EXPECT_EQ(file->size() - 4 - moves.size() * MoveRecordSize, 640U);
    for (std::size_t i = 0; i < moves.size(); ++i)
        EXPECT_EQ(moves[i].index, static_cast<std::int32_t>(i + 1));
    EXPECT_EQ(moves[0].name, "Arena");
    EXPECT_EQ(moves[0].level, 50);
    EXPECT_EQ(moves[0].zen, 2000U);
    EXPECT_EQ(moves[0].gate, 200);
    // Number 14: what the window draws and says (+4) is not what 0x4497c0 looks for (+0x24).
    EXPECT_EQ(moves[13].name, "Losttower");
    EXPECT_EQ(SearchNameOf(moves[13]), "LostTower");
    EXPECT_EQ(moves[13].level, 90);
    EXPECT_EQ(moves[27].name, "Crywolf Fortress2");
    EXPECT_EQ(moves[27].level, 300);
    EXPECT_EQ(moves[27].zen, 10000U);
    EXPECT_EQ(moves[27].gate, 111);
    // The levels rise in steps; the longest name has 17 letters.
    EXPECT_TRUE(std::ranges::is_sorted(moves, {}, &MoveRequirement::level));
    const std::size_t longest =
        std::ranges::max(moves, {}, [](const MoveRequirement& move) { return move.name.size(); }).name.size();
    EXPECT_EQ(longest, 17U);
}
} // namespace
