#include "Render/ButtonQuads.h"

#include "Core/PixelSize.h"
#include "Render/ReferenceScreen.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"

#include <optional>

namespace Client::Render
{
namespace
{
// +0xd8: what 0x63c490 adds to the label's y in 640 × 480 (0x3f000000 and 0x3fc00000).
constexpr double LabelOffset = 0.5;
constexpr double PressedLabelOffset = 1.5;
} // namespace

UiImage ButtonImage(std::optional<TextureSlot> slot, int x, int y, int width, int height, int frame, float textureWidth,
                    float textureHeight)
{
    UiImage image{.slot = slot,
                  .x = x,
                  .y = y,
                  .width = width,
                  .height = height,
                  .textureWidth = textureWidth,
                  .textureHeight = textureHeight};
    image.frameTop = frame * height;
    return image;
}

int ButtonLabelTop(int y, int height, int textHeight, bool pressed, Core::PixelSize screen)
{
    // fild of h − cy, fmul by 0.5, fiadd of the y, fdiv by ry and fadd of +0xd8, on the 53-bit x87; _ftol truncates.
    const double middle = static_cast<double>(height - textHeight) * 0.5 + static_cast<double>(y);
    const double ratioY = RatioY(screen);
    return static_cast<int>(middle / ratioY + (pressed ? PressedLabelOffset : LabelOffset));
}
} // namespace Client::Render
