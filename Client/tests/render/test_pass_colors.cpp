#include "Models/PassColors.h"

#include "Math/RoundedMath.h"
#include "Render/SpriteVertex.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <numbers>
#include <ratio>

// The colors of the glow passes of 0x60b3d0 that go with the clock (06 § Los pases de brillo).
namespace
{
using Client::Math::RoundedSin;
using Client::Models::ExcellentColorAt;
using Client::Models::SetAlphaAt;
using Client::Models::SetPulseAt;
using Client::Models::SetPulseIsOff;
using Client::Render::Color;

void ExpectColor(const Color& color, float red, float green, float blue)
{
    EXPECT_FLOAT_EQ(color.red, red);
    EXPECT_FLOAT_EQ(color.green, green);
    EXPECT_FLOAT_EQ(color.blue, blue);
}

// 0x60b3d0, the 0x42 of the excellent item: k = (sin(0.002 · T) + 1) · 0.5, and (k, 0.3k, 1 − k).
TEST(PassColorsTest, TheExcellentColorPulses)
{
    ExpectColor(ExcellentColorAt(std::chrono::milliseconds{0}), 0.5f, 0.15f, 0.5f);
    const auto top = std::chrono::duration<double, std::milli>(std::numbers::pi / 0.004);
    const Color brightest = ExcellentColorAt(std::chrono::duration_cast<std::chrono::nanoseconds>(top));
    EXPECT_NEAR(brightest.red, 1.0f, 1e-5f);
    EXPECT_NEAR(brightest.green, 0.3f, 1e-5f);
    EXPECT_NEAR(brightest.blue, 0.0f, 1e-5f);
}

// 0x60b3d0 calls the set pass with alpha sin(0.001 · T) · 0.5 + 0.4.
TEST(PassColorsTest, TheSetAlphaPulses)
{
    EXPECT_FLOAT_EQ(SetAlphaAt(std::chrono::milliseconds{0}), 0.4f);
    EXPECT_FLOAT_EQ(SetAlphaAt(std::chrono::milliseconds{250}), RoundedSin(0.25f) * 0.5f + 0.4f);
}

// 0x60cc19..0x60cc1c: the alpha is the pulse stored in a float, but the set's rand() is decided by the unrounded x87
// pulse (FCOMP against 0.01f). At 4036258298 ns the pulse exceeds 0.01f by 2.7e−10 and its float is already 0.01f;
// two nanoseconds later it is below.
TEST(PassColorsTest, TheSetPulseIsComparedBeforeItBecomesAFloat)
{
    const auto at = [](std::int64_t nanoseconds)
    { return std::chrono::duration<double, std::milli>(std::chrono::nanoseconds{nanoseconds}).count(); };
    const double above = SetPulseAt(at(4036258298));
    EXPECT_GT(above, static_cast<double>(0.01f));
    EXPECT_LE(static_cast<float>(above), 0.01f);
    EXPECT_FALSE(SetPulseIsOff(above));
    EXPECT_TRUE(SetPulseIsOff(SetPulseAt(at(4036258300))));
    EXPECT_EQ(SetAlphaAt(std::chrono::nanoseconds{4036258298}), static_cast<float>(above));
}

} // namespace
