#include "Scenes/LoadingDrawing.h"

#include "Assets/SceneTextures.h"
#include "FrontEnd/LoadingViews.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"

#include <array>
#include <cstdint>

namespace Client::Scenes
{
namespace
{
// An image of 0x65eeb0 or a tile of 0x640c10: the slot, 0x647050's size and 0x6472e0's position, in 800 × 600.
struct DesignImage
{
    std::uint16_t slot = 0;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

// In the order 0x65f200 draws them (the 0xa8-byte objects from +0x8dd4).
constexpr std::array<DesignImage, 5> Images = {{
    {.slot = 0x71e, .x = 0, .y = 60, .width = 512, .height = 478},
    {.slot = 0x71f, .x = 512, .y = 60, .width = 288, .height = 478},
    {.slot = 0x720, .x = 3, .y = 80, .width = 93, .height = 48},
    {.slot = 0x721, .x = 544, .y = 60, .width = 256, .height = 206},
    {.slot = 0x722, .x = 307, .y = 225, .width = 187, .height = 151},
}};

// The bar (0x6402d0 and 0x6404b0), which 0x6407e0 draws after the five. Its width is the view's (LoadingScene holds the
// 656 that 0x640580 scales).
constexpr DesignImage Bar{.slot = 0x723, .x = 72, .y = 482, .height = 15};

// 0x640c10's mosaic: LSBg01 top left (400 × 512), 02 top right, 03 bottom left (400 × 88, at y = 512) and 04 bottom
// right.
constexpr std::array<DesignImage, 4> Tiles = {{
    {.slot = 0x71e, .x = 0, .y = 0, .width = 400, .height = 512},
    {.slot = 0x71f, .x = 400, .y = 0, .width = 400, .height = 512},
    {.slot = 0x720, .x = 0, .y = 512, .width = 400, .height = 88},
    {.slot = 0x721, .x = 400, .y = 512, .width = 400, .height = 88},
}};

Render::UiImage ImageOf(const DesignImage& image, const Assets::SceneTextures& textures, float scaleX, float scaleY)
{
    const Assets::TextureBufferSize buffer = textures.BufferSize(Render::TextureSlot{image.slot});
    return Render::UiImage{.slot = Render::TextureSlot{image.slot},
                           .x = image.x,
                           .y = image.y,
                           .width = image.width,
                           .height = image.height,
                           .textureWidth = static_cast<float>(buffer.width),
                           .textureHeight = static_cast<float>(buffer.height),
                           .scaleX = scaleX,
                           .scaleY = scaleY};
}
} // namespace

void DrawLoading(const FrontEnd::LoadingView& view, const Assets::SceneTextures& textures, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    for (const DesignImage& image : Images)
        sprites.Image(ImageOf(image, textures, view.scaleX, view.scaleY));
    // 0x647370(width, 0, 1) sets the bar's width: the right u reaches the width, without half a texel. The bottom v
    // already reached 15 / th: 0x6402d0 builds it 4 wide and calls 0x647370(0, 15, 2).
    Render::UiImage bar = ImageOf(Bar, textures, view.scaleX, view.scaleY);
    bar.width = view.barWidth;
    bar.resizedWidth = true;
    bar.resizedHeight = true;
    sprites.Image(bar);
}

void DrawWorldLoading(const FrontEnd::WorldLoadingView& view, const Assets::SceneTextures& textures,
                      Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    for (const DesignImage& tile : Tiles)
        sprites.Image(ImageOf(tile, textures, view.scaleX, view.scaleY));
}
} // namespace Client::Scenes
