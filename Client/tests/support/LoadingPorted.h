#pragma once

#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "FrontEnd/LoadingViews.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "support/BarArt.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// The loading screens as the ported drawing drew them (front end Tasks 7 and 8, deleted with LoadingDrawing): the
// images of 0x65f200 and the bar of 0x6407e0, and the mosaic of 0x640c10, in the 800 x 600 design through
// SpriteBatch::Image on the center canvas, with the texture sizes of the art given. What the documents are held to.
namespace Client::Tests
{
inline constexpr int LoadingDesignWidth = 800;
inline constexpr int LoadingDesignHeight = 600;
inline constexpr int LoadingAdvances = 10;
// The bar's width at the end of the loading (0x6404b0).
inline constexpr std::uint32_t LoadingBarWidth = 656;

// An image of 0x65eeb0 or a tile of 0x640c10: its slot and its place and size in the 800 x 600 design.
struct PortedImage
{
    std::uint16_t slot = 0;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

// The five images in 0x65f200's order, and the bar last.
inline constexpr std::array<PortedImage, 6> PortedLoadingImages{{
    {0x71e, 0, 60, 512, 478},
    {0x71f, 512, 60, 288, 478},
    {0x720, 3, 80, 93, 48},
    {0x721, 544, 60, 256, 206},
    {0x722, 307, 225, 187, 151},
    {0x723, 72, 482, 656, 15},
}};

inline constexpr std::array<PortedImage, 4> PortedMosaicTiles{{
    {0x71e, 0, 0, 400, 512},
    {0x71f, 400, 0, 400, 512},
    {0x720, 0, 512, 400, 88},
    {0x721, 400, 512, 400, 88},
}};

[[nodiscard]] inline Render::CanvasTransform LoadingCenterOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Center);
}

// What the scenes' View gives: the design's scales on the center canvas's area, and the bar's width with the advance.
[[nodiscard]] inline FrontEnd::LoadingView LoadingViewAt(Core::PixelSize screen, int progress)
{
    const Core::PixelSize area = LoadingCenterOf(screen).area;
    return FrontEnd::LoadingView{.scaleX = Render::DesignScale(area.width, LoadingDesignWidth),
                                 .scaleY = Render::DesignScale(area.height, LoadingDesignHeight),
                                 .barWidth = static_cast<std::int32_t>(
                                     LoadingBarWidth * static_cast<std::uint32_t>(progress) / LoadingAdvances)};
}

[[nodiscard]] inline FrontEnd::WorldLoadingView WorldLoadingViewAt(Core::PixelSize screen)
{
    const Core::PixelSize area = LoadingCenterOf(screen).area;
    return FrontEnd::WorldLoadingView{.scaleX = Render::DesignScale(area.width, LoadingDesignWidth),
                                      .scaleY = Render::DesignScale(area.height, LoadingDesignHeight)};
}

// `images` through SpriteBatch::Image on the center canvas of `sprites`, with the normal blend; the last one, the
// bar, with the width 0x647370 sets when `barWidth` is given. `art` gives the texture buffers.
inline void DrawPortedImages(Render::SpriteBatch& sprites, std::span<const PortedImage> images,
                             std::optional<std::int32_t> barWidth, const BarArt& art)
{
    const Render::CanvasScope center(sprites, Render::Canvas::Center);
    const float scaleX = Render::DesignScale(sprites.Screen().width, LoadingDesignWidth);
    const float scaleY = Render::DesignScale(sprites.Screen().height, LoadingDesignHeight);
    sprites.SetBlend(Render::BlendMode::Alpha);
    for (std::size_t index = 0; index < images.size(); ++index)
    {
        const PortedImage& image = images[index];
        float textureWidth = 1.0f;
        float textureHeight = 1.0f;
        for (const Data::Textures::LoadedTexture& loaded : art.Loaded())
        {
            if (loaded.slot == image.slot)
            {
                textureWidth = static_cast<float>(loaded.texture.textureWidth);
                textureHeight = static_cast<float>(loaded.texture.textureHeight);
            }
        }
        Render::UiImage ui{.slot = Render::TextureSlot{image.slot},
                           .x = image.x,
                           .y = image.y,
                           .width = image.width,
                           .height = image.height,
                           .textureWidth = textureWidth,
                           .textureHeight = textureHeight,
                           .scaleX = scaleX,
                           .scaleY = scaleY};
        if (barWidth && index + 1 == images.size())
        {
            ui.width = *barWidth;
            ui.resizedWidth = true;
            ui.resizedHeight = true;
        }
        sprites.Image(ui);
    }
}
} // namespace Client::Tests
