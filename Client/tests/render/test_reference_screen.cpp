#include "Render/ReferenceScreen.h"

#include "Core/PixelSize.h"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>

// 0x620d50 and 0x620d80, from 640 × 480 to the screen, each axis on its own and multiplying by the inverse in float
// (06 § Primitivas 2D).
namespace
{
using namespace Client::Render;
using Client::Core::PixelSize;

constexpr PixelSize Screen640{640, 480};
constexpr PixelSize Screen800{800, 600};
constexpr PixelSize Screen1024{1024, 768};
constexpr PixelSize Screen1920{1920, 1080};

// x goes by W / 640 and y by H / 480: at 1024 × 768 both factors are 1.6, and at 1920 × 1080, 3 and 2.25, so a wide
// screen stretches what is scaled (question 10 of the CL5 plan). The 25s come out one ULP up
// (MultipliesByTheInverseOfTheSize): EXPECT_FLOAT_EQ allows up to 4.
TEST(ReferenceScreenTest, ScalesEachAxisApart)
{
    EXPECT_FLOAT_EQ(ScaleX(320, Screen1024), 512.0f);
    EXPECT_FLOAT_EQ(ScaleY(25, Screen1024), 40.0f);
    EXPECT_FLOAT_EQ(ScaleX(320, Screen1920), 960.0f);
    EXPECT_FLOAT_EQ(ScaleY(25, Screen1920), 56.25f);
    EXPECT_FLOAT_EQ(ScaleY(320, Screen1920), 720.0f);
}

// The inverses at 0x6ba070 and 0x6ba06c are not exact: 25 at 480 gives 25.000002, at 768 40.000004 and at 1080
// 56.250004. Dividing by 480 would give exactly 25, 40 and 56.25. 320 at 1024 does give 512.
TEST(ReferenceScreenTest, MultipliesByTheInverseOfTheSize)
{
    EXPECT_EQ(ScaleY(25, Screen640), 25.000001907348633f);
    EXPECT_EQ(ScaleY(25, Screen1024), 40.000003814697266f);
    EXPECT_EQ(ScaleY(25, Screen1920), 56.250003814697266f);
    EXPECT_EQ(ScaleY(320, Screen640), 320.0000305175781f);
    EXPECT_EQ(ScaleX(320, Screen1024), 512.0f);
}

// At 640 × 480 there is no shortcut: the original scales all the same, and 0 stays at 0.
TEST(ReferenceScreenTest, In640x480ItStillScales)
{
    EXPECT_NE(ScaleY(25, Screen640), 25.0f);
    EXPECT_EQ(ScaleX(0, Screen640), 0.0f);
    EXPECT_EQ(ScaleY(0, Screen1920), 0.0f);
}
TEST(ReferenceScreenTest, NamesTheScreenAndItsInverses)
{
    EXPECT_EQ(ReferenceScreen.width, 640);
    EXPECT_EQ(ReferenceScreen.height, 480);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(InverseOfReferenceWidth), 0x3acccccdu);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(InverseOfReferenceHeight), 0x3b088889u);
}

// 0x4b9441..0x4b9467: the ratios are W and H times the inexact inverses, so at 800 x 600 the y ratio is one bit above
// 1.25.
TEST(ReferenceScreenTest, TheRatioIsTheScaleOfOne)
{
    for (const PixelSize screen :
         {Screen640, Screen800, Screen1024, PixelSize{1280, 1024}, PixelSize{1600, 1200}, Screen1920})
    {
        EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioX(screen)), std::bit_cast<std::uint32_t>(ScaleX(1.0f, screen)));
        EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioY(screen)), std::bit_cast<std::uint32_t>(ScaleY(1.0f, screen)));
    }
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioX(Screen640)), 0x3f800000u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioX(Screen800)), 0x3fa00000u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioY(Screen800)), 0x3fa00001u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioX(Screen1024)), 0x3fcccccdu);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioY(Screen1024)), 0x3fccccceu);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioY(PixelSize{1280, 1024})), 0x40088889u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(RatioY(PixelSize{1600, 1200})), 0x40200001u);
}

TEST(ReferenceScreenTest, ReferenceUnitsBecomePixels)
{
    EXPECT_EQ(PixelsFromReferenceX(320, Screen1024), 512u);
    EXPECT_EQ(PixelsFromReferenceY(25, Screen1024), 40u);
    EXPECT_EQ(SignedPixelsFromReferenceX(320, Screen1024), 512);
    EXPECT_EQ(SignedPixelsFromReferenceY(47, Screen1920), 105);
}

TEST(ReferenceScreenTest, BelowZeroTheSignedCountGoesTowardZeroAndTheUnsignedOneWraps)
{
    EXPECT_EQ(SignedPixelsFromReferenceX(-1, Screen1024), -1);
    EXPECT_EQ(PixelsFromReferenceX(0xffffffffu, Screen1024), 6710884u);
    EXPECT_EQ(SignedPixelsFromReferenceX(-3, Screen800), -3);
    EXPECT_EQ(PixelsFromReferenceX(0xfffffffdu, Screen800), 6710882u);
    EXPECT_EQ(SignedPixelsFromReferenceY(-36, Screen1024), -57);
    EXPECT_EQ(SignedReferenceFromPixelsX(-1, Screen1024), 0);
    EXPECT_EQ(ReferenceFromPixelsX(0xffffffffu, Screen1024), 4194303u);
    EXPECT_EQ(SignedReferenceFromPixelsX(-512, Screen1024), -320);
    EXPECT_EQ(SignedReferenceFromPixelsY(-767, Screen1024), -479);
}

TEST(ReferenceScreenTest, PixelsBecomeReferenceUnits)
{
    EXPECT_EQ(ReferenceFromPixelsX(512, Screen1024), 320u);
    EXPECT_EQ(ReferenceFromPixelsY(767, Screen1024), 479u);
    EXPECT_EQ(ReferenceFromPixelsX(65535, Screen640), 65535u);
}

TEST(ReferenceScreenTest, TheProductWrapsAt32Bits)
{
    EXPECT_EQ(ReferenceFromPixelsX(0x800000u, Screen1024), 1048576u);
}

// main.exe would divide by zero; the home gives 0.
TEST(ReferenceScreenTest, WithoutAScreenThePixelsGiveZero)
{
    for (const PixelSize screen : {PixelSize{}, PixelSize{-640, -480}})
    {
        EXPECT_EQ(ReferenceFromPixelsX(7, screen), 0u);
        EXPECT_EQ(ReferenceFromPixelsY(7, screen), 0u);
        EXPECT_EQ(SignedReferenceFromPixelsX(7, screen), 0);
        EXPECT_EQ(SignedReferenceFromPixelsY(7, screen), 0);
    }
}

// The compiler's division by 480 and 640 (0x88888889 and SHR 8, 0xcccccccd and SHR 9) is the division.
TEST(ReferenceScreenTest, TheMagicNumbersAreTheDivision)
{
    for (std::uint64_t n = 0; n <= 0xffffffffu; n += 9973)
    {
        ASSERT_EQ((n * 0x88888889u) >> 40u, n / 480);
        ASSERT_EQ((n * 0xcccccccdu) >> 41u, n / 640);
    }
}
// Below 800, 640's layout; then each of the four from its width up, and 1280's past it (1366, 1600, 1920, 2560).
TEST(ReferenceScreenTest, AWindowIsLaidOutForTheLargestDesignWidthNotAbove)
{
    EXPECT_EQ(DesignWidthFor(320), 640);
    EXPECT_EQ(DesignWidthFor(640), 640);
    EXPECT_EQ(DesignWidthFor(799), 640);
    EXPECT_EQ(DesignWidthFor(800), 800);
    EXPECT_EQ(DesignWidthFor(1023), 800);
    EXPECT_EQ(DesignWidthFor(1024), 1024);
    EXPECT_EQ(DesignWidthFor(1279), 1024);
    for (const int width : {1280, 1366, 1600, 1920, 2560})
        EXPECT_EQ(DesignWidthFor(width), 1280) << width;
}

// 1280's 130 is 260 pixels: 86 reference units at 1920 and 104 at 1600, toward zero; at its own width, the same.
TEST(ReferenceScreenTest, AtTheDesignPixelSizeAWiderScreenTakesFewerUnits)
{
    EXPECT_EQ(AtPixelSizeOf(130, 1280, Screen1920), 86);
    EXPECT_EQ(AtPixelSizeOf(130, 1280, PixelSize{1600, 1200}), 104);
    EXPECT_EQ(AtPixelSizeOf(-130, 1280, Screen1920), -86);
    EXPECT_EQ(AtPixelSizeOf(130, 1280, PixelSize{1280, 1024}), 130);
    EXPECT_EQ(AtPixelSizeOf(190, 640, Screen640), 190);
    EXPECT_EQ(AtPixelSizeOf(130, 1280, PixelSize{}), 130);
}
} // namespace
