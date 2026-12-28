#include "Ui/OldWindowDraw.h"

#include "Core/PixelSize.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLogWindow.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindows.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Ui
{
namespace
{
// 0x459f00
constexpr std::int32_t TopLeftRect = 1;
// 0x491960: the 19 (r, g, b) colors of glColor4ub; the 3 and the 7 are black with their alpha, and the 3 takes it
// from alpha · 179 (0x6b9f94) instead of alpha · 255 (0x6b9f98).
struct PaletteEntry
{
    std::uint8_t red;
    std::uint8_t green;
    std::uint8_t blue;
};
constexpr std::array<PaletteEntry, 19> Palette{{
    {146, 134, 121}, // 0, the outer edge of the border
    {37, 37, 37},    // 1, the middle of the border
    {106, 97, 88},   // 2, the inner edge and the line under the title
    {0, 0, 0},       // 3, the shadow
    {173, 167, 150}, // 4, the four corners
    {53, 49, 48},    // 5
    {26, 22, 21},    // 6
    {0, 0, 0},       // 7
    {153, 156, 166}, // 8, the bar's top left tip
    {136, 138, 147}, // 9, the bar's left
    {83, 85, 93},    // 10, the bottom left tip (and the top ones, without the focus)
    {102, 104, 112}, // 11, the top right tip
    {0, 0, 8},       // 12, the bar's right
    {0, 0, 0},       // 13, the bottom right tip
    {185, 185, 185}, // 14
    {194, 194, 194}, // 15
    {194, 194, 194}, // 16
    {209, 188, 134}, // 17
    {205, 209, 133}, // 18
}};
constexpr std::int32_t ShadowIndex = 3;
constexpr float FullAlpha = 255.0f;
constexpr float ShadowAlpha = 179.0f;
} // namespace

namespace OldDraw
{
OldWindowDrawView WithCurrentFocus(const OldWindowManager& manager, const OldWindowDrawView& view)
{
    OldWindowDrawView current = view;
    if (view.globals != nullptr)
    {
        current.focusedList = view.globals->focusedList;
        current.focusedEdit = view.globals->keyboardFocus == Ui::ChatFocus::OldWindow ? manager.focusedEdit : 0;
    }
    return current;
}

// _ftol (0x69fd3c): toward 0.
std::int32_t Truncate(double value)
{
    return static_cast<std::int32_t>(value);
}

// rx and ry (0x5762ea8 and 0x5762eac): W / 640 and H / 480 as float. Without a screen, 1.
double RatioX(Core::PixelSize screen)
{
    return screen.width > 0 ? static_cast<double>(Render::RatioX(screen)) : 1.0;
}

double RatioY(Core::PixelSize screen)
{
    return screen.height > 0 ? static_cast<double>(Render::RatioY(screen)) : 1.0;
}

float ToFloat(std::int32_t value)
{
    return static_cast<float>(value);
}

// 0x459ec0: glColor4f(1, 1, 1, 1) and glEnable(GL_TEXTURE_2D), after the untextured quads.
void WhiteWithTexture(Render::SpriteBatch& sprites)
{
    sprites.SetColor(Render::Color{});
    sprites.EnableTexture();
}

bool MouseIn(const OldWindowDrawView& view, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height)
{
    return Ui::MouseInRect(view.mouseX, view.mouseY, x, y, width, height, TopLeftRect);
}
} // namespace OldDraw

std::optional<Render::Color> OldWindowPalette(std::int32_t index, float alpha)
{
    if (index < 0 || index >= static_cast<std::int32_t>(Palette.size()))
        return std::nullopt;
    // ftol(alpha · 255) and ftol(alpha · 179), of which glColor4ub takes the low byte.
    const auto byteOf = [](double value)
    { return static_cast<float>(static_cast<std::uint32_t>(OldDraw::Truncate(value)) & 0xffu) / 255.0f; };
    const PaletteEntry& entry = Palette[static_cast<std::size_t>(index)];
    const double scale = index == ShadowIndex ? static_cast<double>(ShadowAlpha) : static_cast<double>(FullAlpha);
    return Render::Color{.red = static_cast<float>(entry.red) / 255.0f,
                         .green = static_cast<float>(entry.green) / 255.0f,
                         .blue = static_cast<float>(entry.blue) / 255.0f,
                         .alpha = byteOf(static_cast<double>(alpha) * scale)};
}

} // namespace Client::Ui
