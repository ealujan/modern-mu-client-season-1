#include "Gui/Season1/MuImage.h"

#include "Gui/GuiContext.h"
#include "Gui/GuiTextures.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::string_view PixelsShape = "pixels";
constexpr std::string_view RotatedShape = "rotated ";
constexpr std::string_view UiImageShape = "ui-image ";
constexpr std::size_t RectValues = 4;
constexpr float MaxByte = 255.0f;

bool Changed(const Rml::ElementAttributes& changed, const char* name)
{
    return changed.find(name) != changed.end();
}

// Loads it if it has not tried yet: a load that failed has no size.
bool HasSize(const Rml::Texture& texture)
{
    const Rml::Vector2i size = texture.GetDimensions();
    return size.x > 0 && size.y > 0;
}
} // namespace

MuImage::MuImage(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuImage::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "src") || Changed(changed, "mode"))
    {
        m_textureDirty = true;
    }
    if (Changed(changed, "rect") || Changed(changed, "uv"))
    {
        ReadUvs();
    }
    if (Changed(changed, "shape"))
    {
        ReadShape();
    }
    if (Changed(changed, "tint"))
    {
        ReadTint();
    }
}

void MuImage::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    Rml::RenderManager* render = GetRenderManager();
    if (context == nullptr || render == nullptr)
    {
        return;
    }
    const Render::GuiBlend blend = BlendOf(*this, context->Season1());
    if (m_textureDirty)
    {
        LoadTexture(*render, blend);
    }
    if (m_texture && !HasSize(m_texture))
    {
        // Art that did not load: RmlUi would draw the quad untextured, and RmlUi's log says why.
        return;
    }
    const glm::vec2 place{Reference(*this, Rml::PropertyId::Left), Reference(*this, Rml::PropertyId::Top)};
    const glm::vec2 extent{Reference(*this, Rml::PropertyId::Width, false),
                           Reference(*this, Rml::PropertyId::Height, false)};
    Build(CanvasOf(*this, *context), place, extent, blend);
    m_geometry.Render(*this, m_vertices, m_batch.Commands(), context->Canvas(), blend, m_texture);
}

void MuImage::LoadTexture(Rml::RenderManager& render, Render::GuiBlend blend)
{
    const Rml::String source = GetAttribute<Rml::String>("src", "");
    const Rml::ElementDocument* document = GetOwnerDocument();
    const Rml::String path = blend == Render::GuiBlend::Premultiplied ? source : StraightSource(source);
    m_texture =
        source.empty() ? Rml::Texture() : render.LoadTexture(path, document != nullptr ? document->GetSourceURL() : "");
    m_textureDirty = false;
}

void MuImage::ReadUvs()
{
    m_rect.reset();
    m_uv.reset();
    const Rml::String uv = GetAttribute<Rml::String>("uv", "");
    if (const std::vector<float> values = NumbersOf(uv); values.size() == RectValues)
    {
        m_uv = Uvs{.u = values[0], .v = values[1], .du = values[2], .dv = values[3]};
    }
    else if (!uv.empty())
    {
        WarnAboutAttribute(*this, "uv", uv, "four numbers, u v du dv");
    }
    const Rml::String rect = GetAttribute<Rml::String>("rect", "");
    if (const std::vector<float> values = NumbersOf(rect); values.size() == RectValues)
    {
        m_rect = std::array<float, RectValues>{values[0], values[1], values[2], values[3]};
    }
    else if (!rect.empty())
    {
        WarnAboutAttribute(*this, "rect", rect, "four numbers, x y w h");
    }
}

void MuImage::ReadShape()
{
    const Rml::String shape = GetAttribute<Rml::String>("shape", "");
    const std::string_view text(shape);
    m_shape = Shape::Scaled;
    if (text.empty())
    {
        return;
    }
    if (text == PixelsShape)
    {
        m_shape = Shape::Pixels;
        return;
    }
    if (text.starts_with(RotatedShape))
    {
        if (const std::vector<float> degrees = NumbersOf(text.substr(RotatedShape.size())); degrees.size() == 1)
        {
            m_shape = Shape::Rotated;
            m_degrees = degrees.front();
            return;
        }
    }
    else if (text.starts_with(UiImageShape))
    {
        if (const std::vector<float> values = NumbersOf(text.substr(UiImageShape.size()));
            values.size() == UiImageValues)
        {
            m_shape = Shape::UiImage;
            std::ranges::copy(values, m_uiImage.begin());
            return;
        }
    }
    WarnAboutAttribute(*this, "shape", shape, "pixels, rotated <degrees> or ui-image and its nine numbers");
}

void MuImage::ReadTint()
{
    const Rml::String tint = GetAttribute<Rml::String>("tint", "");
    m_tint = tint.empty() ? std::nullopt : std::optional(ColorOf(tint));
}

MuImage::Uvs MuImage::UvsNow() const
{
    if (m_uv.has_value())
    {
        return *m_uv;
    }
    if (!m_rect.has_value())
    {
        return {};
    }
    const Rml::Vector2i size = m_texture.GetDimensions();
    const auto width = static_cast<float>(std::max(size.x, 1));
    const auto height = static_cast<float>(std::max(size.y, 1));
    const auto& [x, y, w, h] = *m_rect;
    return Uvs{.u = x / width, .v = y / height, .du = w / width, .dv = h / height};
}

Render::Color MuImage::ColorNow()
{
    if (m_tint.has_value())
    {
        return *m_tint;
    }
    const Rml::ComputedValues& computed = GetComputedValues();
    const Rml::Colourb color = computed.image_color();
    return Render::Color{.red = color.red / MaxByte,
                         .green = color.green / MaxByte,
                         .blue = color.blue / MaxByte,
                         .alpha = color.alpha / MaxByte * computed.opacity()};
}

void MuImage::Build(const Render::CanvasTransform& canvas, glm::vec2 place, glm::vec2 extent, Render::GuiBlend blend)
{
    const Uvs uvs = UvsNow();
    const Render::Color color = ColorNow();
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    m_batch.SetColor(color);
    switch (m_shape)
    {
    case Shape::Scaled:
        m_batch.Quad(Render::ScaledQuad({}, place.x, place.y, extent.x, extent.y, uvs.u, uvs.v, uvs.du, uvs.dv));
        break;
    case Shape::Pixels:
        m_batch.Quad(Render::OriginalQuad{.x = place.x,
                                          .y = place.y,
                                          .width = extent.x,
                                          .height = extent.y,
                                          .u = uvs.u,
                                          .v = uvs.v,
                                          .du = uvs.du,
                                          .dv = uvs.dv});
        break;
    case Shape::Rotated:
        m_batch.RotatedQuad({}, place.x, place.y, extent.x, extent.y, m_degrees);
        break;
    case Shape::UiImage:
        m_batch.Image(UiImageAt(place, extent, color));
        break;
    }
    const auto vertices = m_batch.Vertices();
    m_vertices.assign(vertices.begin(), vertices.end());
    if (m_shape == Shape::Rotated)
    {
        // 0x621cc0's UVs are 0 and 1: from u to u + du, as 0x621b60's.
        for (Render::SpriteVertex& vertex : m_vertices)
        {
            vertex.u = uvs.u + vertex.u * uvs.du;
            vertex.v = uvs.v + vertex.v * uvs.dv;
        }
    }
}

Render::UiImage MuImage::UiImageAt(glm::vec2 place, glm::vec2 extent, Render::Color color) const
{
    const auto& [scaleX, scaleY, textureWidth, textureHeight, resizedWidth, resizedHeight, frameTop, frameLeft,
                 uvHeight] = m_uiImage;
    Render::UiImage image{
        .slot = m_texture ? std::optional(Render::TextureSlot{}) : std::nullopt,
        .x = static_cast<int>(place.x),
        .y = static_cast<int>(place.y),
        .width = static_cast<int>(extent.x),
        .height = static_cast<int>(extent.y),
        .textureWidth = textureWidth,
        .textureHeight = textureHeight,
        .scaleX = scaleX,
        .scaleY = scaleY,
        .color = color,
        .resizedWidth = resizedWidth != 0.0f,
        .resizedHeight = resizedHeight != 0.0f,
        .frameLeft = static_cast<int>(frameLeft),
    };
    // -1 for none.
    if (frameTop >= 0.0f)
    {
        image.frameTop = static_cast<int>(frameTop);
    }
    if (uvHeight >= 0.0f)
    {
        image.uvHeight = static_cast<int>(uvHeight);
    }
    return image;
}
} // namespace Client::Gui
