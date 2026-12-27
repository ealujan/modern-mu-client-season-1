#include "Gui/Season1/MuGlyphs.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float4.hpp>

#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace Client::Gui
{
namespace
{
// left, top, width, height, cell, miss, red, green, blue and alpha.
constexpr std::size_t GlyphValues = 10;
constexpr std::size_t RectValues = 4;
} // namespace

MuGlyphs::MuGlyphs(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuGlyphs::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "src"))
    {
        m_hasSrc = !GetAttribute<Rml::String>("src", "").empty();
    }
    if (Changed(changed, "src") || Changed(changed, "mode"))
    {
        m_textureDirty = true;
    }
    if (Changed(changed, "glyphs"))
    {
        ReadGlyphs();
    }
    if (Changed(changed, "rect"))
    {
        m_rect = ReadRect("rect");
    }
    if (Changed(changed, "miss-rect"))
    {
        m_missRect = ReadRect("miss-rect");
    }
}

void MuGlyphs::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    Rml::RenderManager* render = GetRenderManager();
    if (context == nullptr || render == nullptr || m_glyphs.empty())
    {
        return;
    }
    // All three, whatever the list holds: a miss without its rectangle would read as the digit 0, "no damage".
    if (const char* missing = MissingAttribute())
    {
        context->Season1().WarnOnce(std::format("mu-glyphs has no {}, it is not drawn", missing));
        return;
    }
    const Render::GuiBlend blend = BlendOf(*this, context->Season1());
    if (m_textureDirty)
    {
        const std::optional<Rml::Texture> art = ArtOf(*this, *render, blend);
        m_artRefused = !art.has_value();
        m_texture = art.value_or(Rml::Texture{});
        m_textureDirty = false;
    }
    // The rectangles are in the art's texels: without art there is nothing to draw.
    if (m_artRefused || !HasSize(m_texture))
    {
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    const Rml::Vector2i size = m_texture.GetDimensions();
    const auto wide = static_cast<float>(size.x);
    const auto high = static_cast<float>(size.y);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    for (const Glyph& glyph : m_glyphs)
    {
        const glm::vec4 rect = glyph.miss ? *m_missRect : *m_rect;
        const float x = glyph.miss ? rect.x : rect.x + glyph.cell * rect.z;
        m_batch.SetColor(glyph.tint);
        m_batch.Quad(Render::OriginalQuad{.x = glyph.left,
                                          .y = glyph.top,
                                          .width = glyph.width,
                                          .height = glyph.height,
                                          .u = x / wide,
                                          .v = rect.y / high,
                                          .du = rect.z / wide,
                                          .dv = rect.w / high});
    }
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend, m_texture);
}

const char* MuGlyphs::MissingAttribute() const
{
    if (!m_rect.has_value())
    {
        return "rect=\"<x> <y> <w> <h>\"";
    }
    if (!m_missRect.has_value())
    {
        return "miss-rect=\"<x> <y> <w> <h>\"";
    }
    return m_hasSrc ? nullptr : "src=\"Data/...\"";
}

void MuGlyphs::ReadGlyphs()
{
    m_glyphs.clear();
    const Rml::String text = GetAttribute<Rml::String>("glyphs", "");
    const std::vector<float> values = NumbersOf(text);
    if (values.size() % GlyphValues != 0)
    {
        WarnAboutAttribute(*this, "glyphs", text, "ten numbers a glyph, left top width height cell miss r g b a");
        return;
    }
    m_glyphs.reserve(values.size() / GlyphValues);
    for (std::size_t at = 0; at < values.size(); at += GlyphValues)
    {
        const std::span<const float, GlyphValues> one(values.data() + at, GlyphValues);
        m_glyphs.push_back({.left = one[0],
                            .top = one[1],
                            .width = one[2],
                            .height = one[3],
                            .cell = one[4],
                            .miss = one[5] != 0.0f,
                            .tint = {one[6], one[7], one[8], one[9]}});
    }
}

std::optional<glm::vec4> MuGlyphs::ReadRect(const char* name) const
{
    const Rml::String rect = GetAttribute<Rml::String>(name, "");
    const std::vector<float> values = NumbersOf(rect);
    if (values.size() != RectValues)
    {
        WarnAboutAttribute(*this, name, rect, "four numbers, x y w h");
        return std::nullopt;
    }
    return glm::vec4{values[0], values[1], values[2], values[3]};
}
} // namespace Client::Gui
