#include "Gui/Season1/SizedLetters.h"

#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiRenderInterface.h"
#include "Gui/GuiTextures.h"
#include "Render/GuiDrawList.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"

#include <RmlUi/Core/CallbackTexture.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Span.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::size_t Channels = 4;

std::size_t PixelIndex(int column, int row, int width)
{
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(column);
}

// The text color where the letters ink a pixel, the background's elsewhere (0x465a00's rule), 256 columns at a time:
// the rasterizer's ink is TextBoxWidth columns wide, and as tall as the mask it is given. Multiplied by their alpha for
// a premultiplied text.
Data::Textures::Texture PaintLetters(const Render::Text::IGlyphRasterizer& letters, const LetteredText& shown)
{
    Data::Textures::Texture texture{.width = shown.columns,
                                    .height = shown.rows,
                                    .textureWidth = shown.columns,
                                    .textureHeight = shown.rows,
                                    .format = Data::Textures::PixelFormat::Rgba,
                                    .pixels =
                                        std::vector<std::uint8_t>(PixelIndex(0, shown.rows, shown.columns) * Channels)};
    std::vector<std::uint8_t> ink(PixelIndex(0, shown.rows, Render::Text::TextBoxWidth));
    const std::span<std::uint8_t> pixels(texture.pixels);
    for (int tile = 0; tile < shown.columns; tile += Render::Text::TextBoxWidth)
    {
        std::ranges::fill(ink, std::uint8_t{0});
        letters.DrawInk(shown.style.font, shown.text, shown.firstColumn + tile, ink);
        const int columns = std::min(Render::Text::TextBoxWidth, shown.columns - tile);
        for (int row = 0; row < shown.rows; ++row)
        {
            for (int column = 0; column < columns; ++column)
            {
                const bool inked = ink[PixelIndex(column, row, Render::Text::TextBoxWidth)] == 0xff;
                const std::size_t at = PixelIndex(tile + column, row, shown.columns) * Channels;
                Render::Text::StoreColor(inked ? shown.style.colors.text : shown.style.colors.background,
                                         pixels.subspan(at).first<Channels>());
            }
        }
    }
    if (shown.blend == Render::GuiBlend::Premultiplied)
    {
        Premultiply(texture);
    }
    return texture;
}
} // namespace

Rml::Texture SizedLetters::TextureOf(Rml::RenderManager& render, GuiRenderInterface& generated,
                                     const Render::Text::IGlyphRasterizer& letters, const LetteredText& shown)
{
    if (!Shows(shown))
    {
        m_painted = Painted{.pixelsPerEm = shown.pixelsPerEm,
                            .style = shown.style,
                            .text = std::string(shown.text),
                            .firstColumn = shown.firstColumn,
                            .columns = shown.columns,
                            .rows = shown.rows,
                            .blend = shown.blend};
        const Rml::Vector2i size(shown.columns, shown.rows);
        m_texture = render.MakeCallbackTexture(
            [pixels = PaintLetters(letters, shown).pixels, size,
             &generated](const Rml::CallbackTextureInterface& texture)
            {
                generated.SetGeneratedFilter(Data::Textures::Filter::Nearest);
                const bool made =
                    texture.GenerateTexture(Rml::Span<const Rml::byte>(pixels.data(), pixels.size()), size);
                generated.SetGeneratedFilter(Data::Textures::Filter::Linear);
                return made;
            });
    }
    return Rml::Texture(m_texture);
}

bool SizedLetters::Shows(const LetteredText& shown) const
{
    return m_texture && shown.pixelsPerEm == m_painted.pixelsPerEm && shown.style == m_painted.style &&
           shown.text == m_painted.text && shown.firstColumn == m_painted.firstColumn &&
           shown.columns == m_painted.columns && shown.rows == m_painted.rows && shown.blend == m_painted.blend;
}
} // namespace Client::Gui
