#pragma once

#include "EngineApi.h"

#include <cstdint>

namespace Client::Render
{
class ScreenLayout;
} // namespace Client::Render

// WinMain's four fonts (02 § Resolución, fuentes y texto): four CreateFontA without antialiasing
// (NONANTIALIASED_QUALITY) at 0x4ba737, 0x4ba777, 0x4ba7b9 and 0x4ba813, with a height that grows one point with the
// screen width. MuRet takes the heights and the weight from here; the face comes from the config ([Video] FontFile and
// BoldFontFile), because the original asks the system for it by name.
namespace Client::Render::Text
{
enum class FontKind : std::uint8_t
{
    // DAT_05763554, weight 400 and height n − 1, with the face of Text.bmd text 0: the login's.
    Normal,
    // DAT_05763558, weight 700 and height n − 1: the notices' (0x554810).
    Bold,
    // DAT_0576355c, weight 700 and height 2 (n − 1).
    BigBold,
    // DAT_05763560, weight 400 and fixed height 12, with another face (Text.bmd text 18). MuRet uses [Video]
    // FontFile's, like the others.
    OtherFace12,
    // +0x60c of the credits (0x63f31e): weight 700, with text 0's face, and the height by the exact screen width: 14 at
    // 800, 18 at 1024, 24 at 1280 and 10 at any other (640 too).
    Credits,
};

// n, the letter step (DAT_07758568): WinMain writes it at 0x4ba6af..0x4ba6d3, 12 for a width of 640, 13 for 800, 14 for
// 1024 and 15 for 1280. For any other width it is not written and, being in .bss, stays 0: at 1600 the letters ask for
// heights -1 and -2 (Q-C59). MuRet gives the step of the largest of those four widths not above `screenWidth`, and 12
// below 800: at 1600 or a wider monitor mode, 15.
[[nodiscard]] ENGINE_API int FontStepFor(int screenWidth);

// The cell height CreateFontA asks for (positive: the cell, not the letter): n − 1 for normal and bold, 2 (n − 1) for
// big bold, 12 for the other face, and the credits' by width.
[[nodiscard]] ENGINE_API int FontHeightFor(FontKind font, int screenWidth);

// The anchored layout's step by its text width, 640 · s (ADR 0031): FontStepFor's up to 1,024 and, past it, 1,024's
// grown in proportion, lround(14 · width / 1,024), so the letters keep the size they have inside the windows at
// 1,024 × 768 (his choice, 2026-12-04 21:19Z). The fonts are TrueType: any height renders.
[[nodiscard]] ENGINE_API int AnchoredFontStep(int textWidth);

// The heights by AnchoredFontStep: n − 1, 2 (n − 1), the other face's 12 grown as the step past 1,024, and the credits'
// by the largest of 800, 1,024 and 1,280 not above the width (10 below 800), grown in proportion to 1,280's past it.
[[nodiscard]] ENGINE_API int AnchoredFontHeight(FontKind font, int textWidth);

// The step and the heights on `layout`: the anchored ones on its TextWidth (ADR 0032).
[[nodiscard]] ENGINE_API int FontStepFor(const ScreenLayout& layout);
[[nodiscard]] ENGINE_API int FontHeightFor(FontKind font, const ScreenLayout& layout);

// How many times 1,024's letters `font`'s are on `layout`: past 1,024 the anchored height over 1,024's (19 / 13 for the
// normal font at 1920 × 1080), and 1 up to 1,024, where the letters are the original's own for the width. A width
// measured on `layout` and divided by it is the width at 1,024's letters, for what the original decides by pixels.
[[nodiscard]] ENGINE_API float LetterGrowth(FontKind font, const ScreenLayout& layout);

// Whether CreateFontA asks for weight 700 (FW_BOLD) rather than 400 (FW_NORMAL).
[[nodiscard]] ENGINE_API bool IsBold(FontKind font);
} // namespace Client::Render::Text
