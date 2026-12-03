#pragma once

#include "Scenes/FrameScript.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// A scene's stage table against the research's rows (Scenes/FrameScript.h): each row's name and address, in order.
namespace Client::Tests
{
struct ExpectedStage
{
    std::string_view name;
    std::uint32_t address;
};

template <class Frame>
void ExpectTheRows(std::span<const Scenes::FrameStage<Frame>> stages, std::span<const ExpectedStage> rows)
{
    ASSERT_EQ(stages.size(), rows.size());
    for (std::size_t row = 0; row < rows.size(); ++row)
    {
        SCOPED_TRACE(rows[row].name);
        EXPECT_EQ(stages[row].name, rows[row].name);
        EXPECT_EQ(stages[row].address, rows[row].address);
        EXPECT_NE(stages[row].run, nullptr);
    }
}

// The original's calls go forward inside one function: 0, what only MuRet does, is skipped.
template <class Frame> void ExpectGrowingAddresses(std::span<const Scenes::FrameStage<Frame>> stages)
{
    std::uint32_t previous = 0;
    for (const Scenes::FrameStage<Frame>& stage : stages)
    {
        if (stage.address == 0)
            continue;
        SCOPED_TRACE(stage.name);
        EXPECT_GT(stage.address, previous);
        previous = stage.address;
    }
}
} // namespace Client::Tests
