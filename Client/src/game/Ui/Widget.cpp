#include "Ui/Widget.h"

#include "Core/PixelSize.h"
#include "Input/InputState.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteVertex.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Assets/SceneTextures.h"

#include <algorithm>
#include <optional>

namespace Client::Ui
{
namespace
{
// A mouse coordinate to a pixel in [0, size − 1]. The comparison goes before the cast: a NaN is neither greater than
// nor equal to anything, and a float outside int's range cannot be converted to int.
int ClampToPixel(float value, int size)
{
    const int last = std::max(size - 1, 0);
    if (!(value >= 0.0f))
    {
        return 0;
    }
    if (value >= static_cast<float>(last))
    {
        return last;
    }
    return static_cast<int>(value);
}
} // namespace

bool Rect::Contains(Point point) const
{
    return point.x >= x && point.x < x + width && point.y >= y && point.y < y + height;
}

bool Rect::ContainsClosed(Point point) const
{
    return x <= point.x && point.x <= x + width && y <= point.y && point.y <= y + height;
}

Point MouseInPixels(const Input::InputState& input, Core::PixelSize screen)
{
    return Point{ClampToPixel(input.MouseX(), screen.width), ClampToPixel(input.MouseY(), screen.height)};
}

Point MouseInPixels(const Input::InputState& input, const Render::CanvasTransform& canvas)
{
    return Point{
        ClampToPixel((input.MouseX() - static_cast<float>(canvas.offsetX)) / canvas.magnification, canvas.area.width),
        ClampToPixel((input.MouseY() - static_cast<float>(canvas.offsetY)) / canvas.magnification, canvas.area.height)};
}

void DarkenTheWholeScreen(Render::SpriteBatch& sprites, float alpha)
{
    const Render::CanvasScope whole(sprites, Render::Canvas::Stretch);
    const Core::PixelSize screen = sprites.Screen();
    sprites.Image(Render::UiImage{.slot = std::nullopt,
                                  .x = 0,
                                  .y = 0,
                                  .width = screen.width,
                                  .height = screen.height,
                                  .color = Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = alpha}});
}

Render::UiImage PixelImage(Render::TextureSlot slot, Rect area, Assets::TextureBufferSize buffer)
{
    return Render::UiImage{.slot = slot,
                           .x = area.x,
                           .y = area.y,
                           .width = area.width,
                           .height = area.height,
                           .textureWidth = static_cast<float>(buffer.width),
                           .textureHeight = static_cast<float>(buffer.height)};
}
} // namespace Client::Ui
