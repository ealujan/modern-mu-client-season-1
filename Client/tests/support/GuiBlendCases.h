#pragma once

#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

// The GUI draw list's blends that are the ported 2D's (all but Premultiplied), each with the SpriteBatch state that
// draws it, and a texture that tells them apart, for the backends' tests.
namespace Client::Tests
{
struct GuiBlendCase
{
    std::string_view name;
    Render::GuiBlend gui = Render::GuiBlend::Alpha;
    Render::BlendMode sprite = Render::BlendMode::Alpha;
    bool alphaTest = true;
};

inline constexpr std::array<GuiBlendCase, 4> SpriteBlendCases{{
    {.name = "Alpha", .gui = Render::GuiBlend::Alpha, .sprite = Render::BlendMode::Alpha, .alphaTest = true},
    {.name = "AlphaNoTest",
     .gui = Render::GuiBlend::AlphaNoTest,
     .sprite = Render::BlendMode::Alpha,
     .alphaTest = false},
    {.name = "Opaque", .gui = Render::GuiBlend::Opaque, .sprite = Render::BlendMode::Opaque, .alphaTest = false},
    {.name = "Additive", .gui = Render::GuiBlend::Additive, .sprite = Render::BlendMode::Additive, .alphaTest = false},
}};

// The SpriteBatch call that leaves the case's blend and alpha test.
inline void SetSpriteBlend(Render::SpriteBatch& batch, const GuiBlendCase& blend)
{
    if (blend.sprite == Render::BlendMode::Alpha && !blend.alphaTest)
    {
        batch.SetBlendWithoutAlphaTest();
        return;
    }
    batch.SetBlend(blend.sprite);
}

inline constexpr int AlphaColumnsSide = 4;

// 4 × 4 texels in straight colors, sampled Nearest: each row its own color, so a quad turned over differs, and each
// column its own alpha, 0, 0.2, 0.3 and 1 (0, 51, 77 and 255): below the alpha test's 0.25 and above it.
inline Data::Textures::LoadedTexture AlphaColumns(Render::TextureSlot slot)
{
    constexpr std::array<std::array<std::uint8_t, 3>, AlphaColumnsSide> RowColors{
        {{200, 120, 40}, {40, 200, 120}, {120, 40, 200}, {220, 220, 220}}};
    constexpr std::array<std::uint8_t, AlphaColumnsSide> ColumnAlphas{0, 51, 77, 255};
    std::vector<std::uint8_t> pixels;
    for (const std::array<std::uint8_t, 3>& color : RowColors)
    {
        for (const std::uint8_t alpha : ColumnAlphas)
        {
            pixels.insert(pixels.end(), {color[0], color[1], color[2], alpha});
        }
    }
    return Data::Textures::LoadedTexture{slot.value,
                                         {},
                                         Data::Textures::Texture{.width = AlphaColumnsSide,
                                                                 .height = AlphaColumnsSide,
                                                                 .textureWidth = AlphaColumnsSide,
                                                                 .textureHeight = AlphaColumnsSide,
                                                                 .format = Data::Textures::PixelFormat::Rgba,
                                                                 .pixels = std::move(pixels)}};
}
} // namespace Client::Tests
