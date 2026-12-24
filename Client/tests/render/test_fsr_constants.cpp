#include "Render/FsrConstants.h"

#include "Core/PixelSize.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

// FSR 1's constants, as AMD's FsrEasuCon and FsrRcasCon give them.
namespace
{
using Client::Core::PixelSize;
using Client::Render::EasuConstants;
using Client::Render::RcasConstants;

TEST(FsrConstantsTest, EasuConstantsFor960x540To1920x1080)
{
    const std::array<std::uint32_t, 16> con =
        EasuConstants(PixelSize{.width = 960, .height = 540}, PixelSize{.width = 1920, .height = 1080});

    const std::array<float, 16> expected{0.5F,       0.5F,        -0.25F,      -0.25F,     1.0F / 960, 1.0F / 540,
                                         1.0F / 960, -1.0F / 540, -1.0F / 960, 2.0F / 540, 1.0F / 960, 2.0F / 540,
                                         0.0F,       4.0F / 540,  0.0F,        0.0F};
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        EXPECT_FLOAT_EQ(std::bit_cast<float>(con[i]), expected[i]) << i;
    }
}

TEST(FsrConstantsTest, RcasConstantsAtZeroStops)
{
    const std::array<std::uint32_t, 4> con = RcasConstants(0.0F);

    EXPECT_EQ(std::bit_cast<float>(con[0]), 1.0F);
    EXPECT_EQ(con[1], 0x3c003c00U);
    EXPECT_EQ(con[2], 0U);
    EXPECT_EQ(con[3], 0U);
}

// Two stops are a quarter of the strongest sharpening: 0.25 as a float, and as two halves.
TEST(FsrConstantsTest, RcasConstantsAtTwoStops)
{
    const std::array<std::uint32_t, 4> con = RcasConstants(2.0F);

    EXPECT_EQ(std::bit_cast<float>(con[0]), 0.25F);
    EXPECT_EQ(con[1], 0x34003400U);
}
} // namespace
