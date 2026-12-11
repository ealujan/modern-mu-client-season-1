#include "Render/Text/FontSet.h"

#include "Platform/Resolution.h"
#include "Render/ScreenLayout.h"

#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

// The four fonts of WinMain (0x4ba6af..0x4ba813) and the letter step by screen width (question 10 of the CL5 plan,
// Q-C59).
namespace
{
using Client::Render::ScreenLayout;
using Client::Render::Text::AnchoredFontHeight;
using Client::Render::Text::AnchoredFontStep;
using Client::Render::Text::FontHeightFor;
using Client::Render::Text::FontKind;
using Client::Render::Text::FontStepFor;
using Client::Render::Text::IsBold;
using Client::Render::Text::LetterGrowth;
using Client::Tests::ScopedInterfaceScale;

// The four widths of WinMain's table, and the step for the rest: the step of the largest of the four that does not
// exceed the width, and 12 below 800. With 1600 the original leaves the step at 0 and the letters at -1 and -2
// (Q-C59); MuRet gives 15.
TEST(FontSetTest, TheStepFollowsTheWidth)
{
    EXPECT_EQ(FontStepFor(640), 12);
    EXPECT_EQ(FontStepFor(800), 13);
    EXPECT_EQ(FontStepFor(1024), 14);
    EXPECT_EQ(FontStepFor(1280), 15);

    EXPECT_EQ(FontStepFor(320), 12);
    EXPECT_EQ(FontStepFor(799), 12);
    EXPECT_EQ(FontStepFor(1000), 13);
    EXPECT_EQ(FontStepFor(1023), 13);
    EXPECT_EQ(FontStepFor(1279), 14);
    EXPECT_EQ(FontStepFor(1600), 15);
    EXPECT_EQ(FontStepFor(1920), 15);
}

// The valid resolutions (Platform::IsValidResolution) are the original's five or a monitor mode, of any width: the
// five with their step, and some of today's monitor modes.
TEST(FontSetTest, EveryValidResolutionHasAStep)
{
    constexpr std::array<int, 5> OriginalSteps = {12, 13, 14, 15, 15};
    for (std::size_t i = 0; i < Client::Platform::OriginalResolutions.size(); ++i)
    {
        EXPECT_EQ(FontStepFor(Client::Platform::OriginalResolutions[i].width), OriginalSteps[i]) << i;
    }

    EXPECT_EQ(FontStepFor(1152), 14);
    EXPECT_EQ(FontStepFor(1366), 15);
    EXPECT_EQ(FontStepFor(2560), 15);
    EXPECT_EQ(FontStepFor(3840), 15);
}

// CreateFontA with n − 1 for the normal and the bold, 2 (n − 1) for the big bold and a fixed 12 for the other face
// (0x4ba737, 0x4ba777, 0x4ba7b9 and 0x4ba813).
TEST(FontSetTest, EachFontHasItsHeight)
{
    EXPECT_EQ(FontHeightFor(FontKind::Normal, 640), 11);
    EXPECT_EQ(FontHeightFor(FontKind::Bold, 640), 11);
    EXPECT_EQ(FontHeightFor(FontKind::BigBold, 640), 22);
    EXPECT_EQ(FontHeightFor(FontKind::OtherFace12, 640), 12);

    EXPECT_EQ(FontHeightFor(FontKind::Normal, 1280), 14);
    EXPECT_EQ(FontHeightFor(FontKind::Bold, 1024), 13);
    EXPECT_EQ(FontHeightFor(FontKind::BigBold, 1280), 28);
    EXPECT_EQ(FontHeightFor(FontKind::OtherFace12, 1920), 12);
}

// The credits font (0x63f21c..0x63f2e7): 14, 18 and 24 at exactly 800, 1024 and 1280, and 10 at any other width,
// 640 and 1600 included.
TEST(FontSetTest, TheCreditsFontGoesByTheExactWidth)
{
    EXPECT_EQ(FontHeightFor(FontKind::Credits, 800), 14);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, 1024), 18);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, 1280), 24);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, 640), 10);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, 801), 10);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, 1600), 10);
}

// Weight 700 for the bold, the big bold and the credits font; 400 for the other two.
TEST(FontSetTest, OnlyTheBoldOnesAreBold)
{
    EXPECT_FALSE(IsBold(FontKind::Normal));
    EXPECT_TRUE(IsBold(FontKind::Bold));
    EXPECT_TRUE(IsBold(FontKind::BigBold));
    EXPECT_FALSE(IsBold(FontKind::OtherFace12));
    EXPECT_TRUE(IsBold(FontKind::Credits));
}
// ADR 0031: the anchored letters keep the original's steps up to 1,024 and grow in proportion to 1,024's past it.
TEST(FontSetTest, AnchoredStepUpTo1024IsTheOriginals)
{
    EXPECT_EQ(AnchoredFontStep(640), 12);
    EXPECT_EQ(AnchoredFontStep(800), 13);
    EXPECT_EQ(AnchoredFontStep(1024), 14);
}

TEST(FontSetTest, AnchoredStepGrowsPast1024)
{
    EXPECT_EQ(AnchoredFontStep(1100), 15);
    EXPECT_EQ(AnchoredFontStep(1280), 18);
    EXPECT_EQ(AnchoredFontStep(1440), 20);
    EXPECT_EQ(AnchoredFontStep(1920), 26);
    EXPECT_EQ(AnchoredFontStep(2560), 35);
}

TEST(FontSetTest, AnchoredHeights)
{
    EXPECT_EQ(AnchoredFontHeight(FontKind::Normal, 1440), 19);
    EXPECT_EQ(AnchoredFontHeight(FontKind::Bold, 1440), 19);
    EXPECT_EQ(AnchoredFontHeight(FontKind::BigBold, 1440), 38);
    EXPECT_EQ(AnchoredFontHeight(FontKind::OtherFace12, 1440), 17);
    EXPECT_EQ(AnchoredFontHeight(FontKind::OtherFace12, 1024), 12);
    EXPECT_EQ(AnchoredFontHeight(FontKind::Credits, 1440), 27);
}

TEST(FontSetTest, AnchoredCreditsBelow1280)
{
    EXPECT_EQ(AnchoredFontHeight(FontKind::Credits, 1280), 24);
    EXPECT_EQ(AnchoredFontHeight(FontKind::Credits, 1100), 18);
    EXPECT_EQ(AnchoredFontHeight(FontKind::Credits, 900), 14);
    EXPECT_EQ(AnchoredFontHeight(FontKind::Credits, 700), 10);
}

// ADR 0032: 1,600 × 1,200 anchors like any size, so its letters grow with the canvas: lround(14 · 1600 / 1024) = 22 and
// the credits' 24 · 1600 / 1280 = 30, not the real width's 15 and 10.
// 1,600 × 1,200 fits 2.5×: past the windows' 2.25× at 100 % (ADR 0031 decision 10), below it from 115 %.
TEST(FontSetTest, TheFormerOriginalSizesGrowTheirLettersToo)
{
    const ScopedInterfaceScale larger(115);
    const ScreenLayout layout = ScreenLayout::For({1600, 1200});
    EXPECT_EQ(FontStepFor(layout), 22);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, layout), 30);
}

TEST(FontSetTest, PastTheCeilingTheLettersStayAt1080p)
{
    const ScreenLayout layout = ScreenLayout::For({1600, 1200});
    EXPECT_EQ(FontStepFor(layout), 20);
    EXPECT_EQ(FontHeightFor(FontKind::Credits, layout), 27);
}

TEST(FontSetTest, AnchoredLayoutUsesItsTextWidth)
{
    const ScreenLayout wide = ScreenLayout::For({1920, 1080});
    EXPECT_EQ(FontStepFor(wide), 20);
    EXPECT_EQ(FontHeightFor(FontKind::Normal, wide), 19);
}

// Up to 1,024 wide the letters are the original's own for the width, smaller below it: a width measured there is
// already the original's.
TEST(FontSetTest, UpTo1024TheLettersDoNotGrow)
{
    EXPECT_FLOAT_EQ(LetterGrowth(FontKind::Normal, ScreenLayout::For({640, 480})), 1.0f);
    EXPECT_FLOAT_EQ(LetterGrowth(FontKind::Normal, ScreenLayout::For({1024, 768})), 1.0f);
    EXPECT_FLOAT_EQ(LetterGrowth(FontKind::Normal, ScreenLayout::For({1280, 720})), 1.0f);
}

// Past 1,024 they grow as their height: 19 / 13 for the normal and bold ones at 1920 × 1080, 27 / 18 for the credits.
TEST(FontSetTest, Past1024TheLettersGrowAsTheirHeight)
{
    const ScreenLayout wide = ScreenLayout::For({1920, 1080});
    EXPECT_FLOAT_EQ(LetterGrowth(FontKind::Bold, wide), 19.0f / 13.0f);
    EXPECT_FLOAT_EQ(LetterGrowth(FontKind::Credits, wide), 27.0f / 18.0f);
}
} // namespace
