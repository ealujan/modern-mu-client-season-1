#include "Kernel/TickCount.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

// Client::Kernel::TickCountMs: GetTickCount on the XP VM's 64-ticks-per-second grid.
namespace
{
using namespace std::chrono_literals;
using Client::Kernel::TickCountMs;
using Client::Kernel::TickCountStep;

TEST(TickCountTest, FollowsTheGrid)
{
    const std::vector<std::uint32_t> expected{0, 15, 31, 46, 62};
    for (std::size_t tick = 0; tick < expected.size(); ++tick)
    {
        EXPECT_EQ(TickCountMs(static_cast<std::int64_t>(tick) * TickCountStep), expected[tick]) << "tick " << tick;
    }
    // Between two ticks it reads the earlier one.
    EXPECT_EQ(TickCountMs(TickCountStep - 1ns), 0u);
}

// Below 0, which no IClock gives and only comes from calling directly, as here, the grid follows the same count,
// floor(tick × 15.625): tick -1 reads -16 and not -15 (duration_cast would truncate toward 0 and mirror it), and
// from one tick to the next there are always 15 or 16 ms, also crossing 0.
TEST(TickCountTest, FollowsTheGridBelowZero)
{
    const std::vector<std::int32_t> expected{-63, -47, -32, -16, 0, 15, 31, 46, 62};
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const std::int64_t tick = static_cast<std::int64_t>(i) - 4;
        EXPECT_EQ(TickCountMs(tick * TickCountStep), static_cast<std::uint32_t>(expected[i])) << "tick " << tick;
    }
    // Between two ticks it reads the earlier one, also below 0.
    EXPECT_EQ(TickCountMs(-1ns), static_cast<std::uint32_t>(-16));
    EXPECT_EQ(TickCountMs(-TickCountStep - 1ns), static_cast<std::uint32_t>(-32));
}
} // namespace
