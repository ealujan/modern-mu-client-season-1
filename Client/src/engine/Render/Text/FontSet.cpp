#include "Render/Text/FontSet.h"

#include "Render/ScreenLayout.h"

#include <array>
#include <cmath>

namespace Client::Render::Text
{
int FontStepFor(int screenWidth)
{
    // WinMain's four (0x4ba6af..0x4ba6d3) as steps: each one applies from its width up.
    if (screenWidth < 800)
    {
        return 12;
    }
    if (screenWidth < 1024)
    {
        return 13;
    }
    if (screenWidth < 1280)
    {
        return 14;
    }
    return 15;
}

int FontHeightFor(FontKind font, int screenWidth)
{
    const int step = FontStepFor(screenWidth);
    switch (font)
    {
    case FontKind::Normal:
    case FontKind::Bold:
        return step - 1;
    case FontKind::BigBold:
        return 2 * (step - 1);
    case FontKind::OtherFace12:
        return 12;
    case FontKind::Credits:
        // 0x63f21c..0x63f2e7: only those three widths, compared with ==.
        switch (screenWidth)
        {
        case 800:
            return 14;
        case 1024:
            return 18;
        case 1280:
            return 24;
        default:
            return 10;
        }
    }
    return step - 1;
}

namespace
{
// 1,024's step and 1,280's credits: past them the anchored letters grow in proportion to the width.
constexpr int StepWidth = 1024;
constexpr int StepAtStepWidth = 14;
constexpr int OtherFaceHeight = 12;
constexpr int CreditsWidth = 1280;
constexpr int CreditsAtCreditsWidth = 24;

int GrownFrom(int value, int width, int fromWidth)
{
    return static_cast<int>(std::lround(static_cast<double>(value) * width / fromWidth));
}

int AnchoredCreditsHeight(int textWidth)
{
    if (textWidth > CreditsWidth)
        return GrownFrom(CreditsAtCreditsWidth, textWidth, CreditsWidth);
    // The largest of the three widths 0x63f21c compares with == that is not above the text width.
    constexpr std::array<int, 3> CreditsWidths{CreditsWidth, StepWidth, 800};
    for (const int width : CreditsWidths)
    {
        if (textWidth >= width)
            return FontHeightFor(FontKind::Credits, width);
    }
    return FontHeightFor(FontKind::Credits, textWidth);
}
} // namespace

int AnchoredFontStep(int textWidth)
{
    if (textWidth <= StepWidth)
        return FontStepFor(textWidth);
    return GrownFrom(StepAtStepWidth, textWidth, StepWidth);
}

int AnchoredFontHeight(FontKind font, int textWidth)
{
    const int step = AnchoredFontStep(textWidth);
    switch (font)
    {
    case FontKind::Normal:
    case FontKind::Bold:
        return step - 1;
    case FontKind::BigBold:
        return 2 * (step - 1);
    case FontKind::OtherFace12:
        return textWidth <= StepWidth ? OtherFaceHeight : GrownFrom(OtherFaceHeight, textWidth, StepWidth);
    case FontKind::Credits:
        return AnchoredCreditsHeight(textWidth);
    }
    return step - 1;
}

int FontStepFor(const ScreenLayout& layout)
{
    return AnchoredFontStep(layout.TextWidth());
}

int FontHeightFor(FontKind font, const ScreenLayout& layout)
{
    return AnchoredFontHeight(font, layout.TextWidth());
}

float LetterGrowth(FontKind font, const ScreenLayout& layout)
{
    const int textWidth = layout.TextWidth();
    if (textWidth <= StepWidth)
        return 1.0f;
    return static_cast<float>(AnchoredFontHeight(font, textWidth)) /
           static_cast<float>(AnchoredFontHeight(font, StepWidth));
}

bool IsBold(FontKind font)
{
    return font == FontKind::Bold || font == FontKind::BigBold || font == FontKind::Credits;
}
} // namespace Client::Render::Text
