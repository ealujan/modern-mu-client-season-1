#pragma once

#include "Gui/GuiRenderInterface.h"
#include "Render/GuiDrawList.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Core/CallbackTexture.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>

#include <string>
#include <string_view>

// mu-text's text in a skin's letters (mu-letter-size): rasterized whole at their size into one texture of its own, as
// wide and tall as the text, which RmlUi generates in a GUI image slot. Nothing is stretched or cut: the quad that
// shows it is as many pixels as the texture.
namespace Client::Gui
{
// What the texture shows: `columns` columns of the text from its column `firstColumn` (a negative one leaves that many
// background columns first, as CenterInBox's), `rows` rows tall, in the style's colors, at `pixelsPerEm`, the colors
// multiplied by their alpha for Premultiplied and as they are for the ported 2D's blends.
struct LetteredText
{
    int pixelsPerEm = 0;
    Render::Text::TextStyle style;
    std::string_view text;
    int firstColumn = 0;
    int columns = 0;
    int rows = 0;
    Render::GuiBlend blend = Render::GuiBlend::Premultiplied;
};

class SizedLetters
{
public:
    SizedLetters() = default;
    ~SizedLetters() = default;
    SizedLetters(const SizedLetters&) = delete;
    SizedLetters& operator=(const SizedLetters&) = delete;
    SizedLetters(SizedLetters&&) = delete;
    SizedLetters& operator=(SizedLetters&&) = delete;

    // The texture of `shown`, painted with `letters` only when it differs from the last one asked for. `generated` is
    // the interface RmlUi generates it through, which samples it Nearest: the letters are 1-bit pixels.
    [[nodiscard]] Rml::Texture TextureOf(Rml::RenderManager& render, GuiRenderInterface& generated,
                                         const Render::Text::IGlyphRasterizer& letters, const LetteredText& shown);

private:
    // LetteredText with its own text.
    struct Painted
    {
        int pixelsPerEm = 0;
        Render::Text::TextStyle style;
        std::string text;
        int firstColumn = 0;
        int columns = 0;
        int rows = 0;
        Render::GuiBlend blend = Render::GuiBlend::Premultiplied;
    };

    [[nodiscard]] bool Shows(const LetteredText& shown) const;

    Painted m_painted;
    Rml::CallbackTexture m_texture;
};
} // namespace Client::Gui
