#pragma once

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Frame/SceneText.h"
#include "Render/ITextureStore.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

// Spike (never merged): the original's text and its untextured quads inside RmlUi documents.
//
// <mu-text text="..." font="normal|bold|bigbold|other12|credits" text-color="ffffffff" background="00000000"
// mode="alpha|alpha-notest" tint="r g b a"> draws a text the way 0x554180 does: rasterized whole by the client's own
// glyph rasterizer (the one-bit FreeType of [Video] FontFile, at the height of the screen's font step), into 256 x 32
// boxes, and placed by TextPieces at the element's left and top in reference units (truncated to pixels as 0x467060
// does). <mu-rect color="r g b a" mode="alpha|opaque|additive"> is 0x621aa0's untextured rectangle at its left, top,
// width and height. Both hand the renderer the ported's own vertices (Render::SpriteBatch builds them), y up, so the
// pixels come out as the ported 2D's.
namespace Client::App::Spike
{
// The spike's own text cache, in the spike's slots (Render::FirstSpikeTextTextureSlot), with a rasterizer for the
// window's layout (as Render::Frame::SceneText follows it).
class SpikeText
{
public:
    SpikeText(Render::Frame::RasterizerFactory fonts, Render::ITextureStore& store, Core::Log& log);
    ~SpikeText();
    SpikeText(const SpikeText&) = delete;
    SpikeText& operator=(const SpikeText&) = delete;
    SpikeText(SpikeText&&) = delete;
    SpikeText& operator=(SpikeText&&) = delete;

    // Between frames: the fonts for `screen`'s layout, and an empty cache if they changed.
    void Follow(Core::PixelSize screen);

    // nullptr until the first fonts open.
    [[nodiscard]] Render::Text::TextCache* Cache();
    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const;
    [[nodiscard]] Core::Log& Log() const
    {
        return m_log;
    }

private:
    Render::Frame::RasterizerFactory m_fonts;
    Render::ITextureStore& m_store;
    Core::Log& m_log;
    std::optional<Core::PixelSize> m_screen;
    std::unique_ptr<Render::Text::IGlyphRasterizer> m_rasterizer;
    std::unique_ptr<Render::Text::TextCache> m_cache;
};

// The text the elements draw with (the spike sets it; nullptr draws nothing).
void SetSpikeText(SpikeText* text);
[[nodiscard]] SpikeText* SpikeTextNow();

// What a ported SpriteBatch built, as RmlUi geometry: one piece per draw command.
class BatchGeometry
{
public:
    // Rebuilds the pieces if the batch's vertices or commands changed since the last call, then renders them.
    void Render(Rml::Element& element, const Render::SpriteBatch& batch);

private:
    struct Piece
    {
        Rml::Geometry geometry;
        Rml::Texture texture;
    };
    std::vector<Render::SpriteVertex> m_vertices;
    std::vector<Render::DrawCommand> m_commands;
    std::vector<Piece> m_pieces;
};

class MuText final : public Rml::Element
{
public:
    explicit MuText(const Rml::String& name);

protected:
    void OnRender() override;

private:
    // A front-end text (a `canvas` attribute): through Render::Frame::TextCacheDrawer on m_batch.
    void DrawAsTheDrawer(Render::Text::TextCache& cache, Core::Log& log, int x, int y, std::string_view content,
                         const Render::Text::TextStyle& style);

    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};

class MuRect final : public Rml::Element
{
public:
    explicit MuRect(const Rml::String& name);

protected:
    void OnRender() override;

private:
    Render::SpriteBatch m_batch;
    BatchGeometry m_geometry;
};

// Registers <mu-text> and <mu-rect>: once, after Rml::Initialise and before the documents load.
void RegisterMuText();
} // namespace Client::App::Spike
