#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"

#include <array>
#include <cstdint>

// main.exe lays out its 2D on a 640 × 480 screen, the reference screen, and stretches each axis to the window: a
// non-4:3 window stretches, as in the original (06 § Primitivas 2D). Coordinates on it are reference units.
namespace Client::Render
{
inline constexpr int ReferenceWidth = 640;
inline constexpr int ReferenceHeight = 480;
inline constexpr Core::PixelSize ReferenceScreen{ReferenceWidth, ReferenceHeight};

// 0x6ba070 and 0x6ba06c: the float inverses main.exe multiplies by. Neither is exact.
inline constexpr float InverseOfReferenceWidth = 1.0f / ReferenceWidth;
inline constexpr float InverseOfReferenceHeight = 1.0f / ReferenceHeight;

// 0x620d50 and 0x620d80, used by 0x621b60's quad when its flags ask and always by 0x622000 and 0x621aa0: FILD of W or
// H, FMUL by the coordinate and by the inverse on the x87 at 53 bits; the caller stores a float. So 25 scaled at 480
// gives 25.000002, not 25.
[[nodiscard]] ENGINE_API float ScaleX(float x, Core::PixelSize screen);
[[nodiscard]] ENGINE_API float ScaleY(float y, Core::PixelSize screen);

// 0x4b9441..0x4b9458 and 0x4b945e..0x4b9467: the floats kept at 0x5762ea8 and 0x5762eac.
[[nodiscard]] ENGINE_API float RatioX(Core::PixelSize screen);
[[nodiscard]] ENGINE_API float RatioY(Core::PixelSize screen);
// The same as doubles, and 1 without a screen.
[[nodiscard]] ENGINE_API double RatioXOrOne(Core::PixelSize screen);
[[nodiscard]] ENGINE_API double RatioYOrOne(Core::PixelSize screen);

// 0x620486..0x6204a8: the product wraps at 32 bits and the division is unsigned.
[[nodiscard]] constexpr std::uint32_t PixelsFromReferenceX(std::uint32_t x, Core::PixelSize screen)
{
    return static_cast<std::uint32_t>(screen.width) * x / static_cast<std::uint32_t>(ReferenceWidth);
}
[[nodiscard]] constexpr std::uint32_t PixelsFromReferenceY(std::uint32_t y, Core::PixelSize screen)
{
    return static_cast<std::uint32_t>(screen.height) * y / static_cast<std::uint32_t>(ReferenceHeight);
}

// 0x5562dc..0x55631c: the same wrapped product, divided with its sign, toward zero.
[[nodiscard]] constexpr std::int32_t SignedPixelsFromReferenceX(std::int32_t x, Core::PixelSize screen)
{
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(screen.width) * static_cast<std::uint32_t>(x)) /
           ReferenceWidth;
}
[[nodiscard]] constexpr std::int32_t SignedPixelsFromReferenceY(std::int32_t y, Core::PixelSize screen)
{
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(screen.height) * static_cast<std::uint32_t>(y)) /
           ReferenceHeight;
}

// 0x4b3597..0x4b359f and 0x4b35ba: DIV by the size. Without a positive size they give 0, where main.exe would
// divide by zero.
[[nodiscard]] constexpr std::uint32_t ReferenceFromPixelsX(std::uint32_t pixels, Core::PixelSize screen)
{
    if (screen.width <= 0)
        return 0;
    return pixels * static_cast<std::uint32_t>(ReferenceWidth) / static_cast<std::uint32_t>(screen.width);
}
[[nodiscard]] constexpr std::uint32_t ReferenceFromPixelsY(std::uint32_t pixels, Core::PixelSize screen)
{
    if (screen.height <= 0)
        return 0;
    return pixels * static_cast<std::uint32_t>(ReferenceHeight) / static_cast<std::uint32_t>(screen.height);
}

// 0x620610..0x620626: CDQ and IDIV by the size.
[[nodiscard]] constexpr std::int32_t SignedReferenceFromPixelsX(std::int32_t pixels, Core::PixelSize screen)
{
    if (screen.width <= 0)
        return 0;
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(pixels) * static_cast<std::uint32_t>(ReferenceWidth)) /
           screen.width;
}
[[nodiscard]] constexpr std::int32_t SignedReferenceFromPixelsY(std::int32_t pixels, Core::PixelSize screen)
{
    if (screen.height <= 0)
        return 0;
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(pixels) * static_cast<std::uint32_t>(ReferenceHeight)) /
           screen.height;
}
// The four widths the original lays its fixed text windows out for (the letter step 0x4ba6af, the /move window
// 0x448fbd, the item help 0x5b0807); at any other width it leaves them at 0 (Q-C59, Q-C615, Q-C1842). MuRet lays
// such a window out for the largest of the four not above the width, 640 below it, at that width's pixel size.
inline constexpr std::array<int, 4> DesignWidths{640, 800, 1024, 1280};

[[nodiscard]] constexpr int DesignWidthFor(int screenWidth)
{
    int design = DesignWidths.front();
    for (const int width : DesignWidths)
    {
        if (width <= screenWidth)
            design = width;
    }
    return design;
}

// x, in reference units laid out for `designWidth`, with the same pixels on `screen`: x · design / W, toward zero.
[[nodiscard]] constexpr std::int32_t AtPixelSizeOf(std::int32_t x, int designWidth, Core::PixelSize screen)
{
    if (screen.width <= 0 || screen.width == designWidth)
        return x;
    return static_cast<std::int32_t>(static_cast<std::int64_t>(x) * designWidth / screen.width);
}
} // namespace Client::Render
