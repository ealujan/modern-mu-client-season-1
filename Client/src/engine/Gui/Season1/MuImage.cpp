#include "Gui/Season1/MuImage.h"

#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiUnits.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/UiImageShape.h"
#include "Math/X87.h"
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
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::string_view PixelsShape = "pixels";
constexpr std::string_view RotatedShape = "rotated";
constexpr std::string_view OrbShape = "orb";
constexpr std::string_view UiImageName = "ui-image";
constexpr std::size_t RectValues = 4;
constexpr std::size_t CellValues = 4;
// 2^24: every whole number up to it is a float.
constexpr float LargestWhole = 16777216.0f;

using Math::F32;

// A whole number the attribute wrote, as a cell's index or columns.
std::optional<int> WholeOf(float value)
{
    if (!(std::fabs(value) <= LargestWhole) || std::floor(value) != value)
    {
        return std::nullopt;
    }
    return static_cast<int>(value);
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
    if (Changed(changed, "cell"))
    {
        ReadCell();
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
    if (m_artRefused || (m_texture && !HasSize(m_texture)))
    {
        // Art refused, or that did not load: RmlUi would draw the quad untextured, and RmlUi's log says why.
        return;
    }
    const glm::vec2 place{Reference(*this, Rml::PropertyId::Left), Reference(*this, Rml::PropertyId::Top)};
    const glm::vec2 extent{Reference(*this, Rml::PropertyId::Width, false),
                           Reference(*this, Rml::PropertyId::Height, false)};
    Build(CanvasOf(*this, *context), place, extent, blend, ShapeIn(context->Units()));
    m_geometry.Render(*this, m_vertices, m_batch.Commands(), context->Canvas(), blend, m_texture);
}

void MuImage::LoadTexture(Rml::RenderManager& render, Render::GuiBlend blend)
{
    const std::optional<Rml::Texture> art = ArtOf(*this, render, blend);
    m_artRefused = !art.has_value();
    m_texture = art.value_or(Rml::Texture{});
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

void MuImage::ReadCell()
{
    m_cell.reset();
    const Rml::String cell = GetAttribute<Rml::String>("cell", "");
    if (cell.empty())
    {
        return;
    }
    const std::vector<float> values = NumbersOf(cell);
    const std::optional<int> index = values.size() == CellValues ? WholeOf(values[0]) : std::nullopt;
    const std::optional<int> columns = values.size() == CellValues ? WholeOf(values[1]) : std::nullopt;
    if (!index.has_value() || !columns.has_value() || *columns <= 0)
    {
        WarnAboutAttribute(*this, "cell", cell, "a whole index, whole columns from 1 and a cell's width and height");
        return;
    }
    m_cell = Cell{.index = *index, .columns = *columns, .width = values[2], .height = values[3]};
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
    if (const std::optional<float> degrees = NumberAfter(text, RotatedShape); degrees.has_value())
    {
        m_shape = Shape::Rotated;
        m_degrees = *degrees;
        return;
    }
    if (const std::optional<float> missing = NumberAfter(text, OrbShape); missing.has_value())
    {
        m_shape = Shape::Orb;
        m_missing = *missing;
        return;
    }
    if (text.starts_with(UiImageName) && (text.size() == UiImageName.size() || text[UiImageName.size()] == ' '))
    {
        if (const std::optional<UiImageShape> parsed = ParseUiImageShape(text.substr(UiImageName.size()));
            parsed.has_value())
        {
            m_shape = Shape::UiImage;
            m_ui = *parsed;
            return;
        }
    }
    WarnAboutAttribute(*this, "shape", shape,
                       "pixels, rotated <degrees>, orb <missing> or ui-image with its keywords or its nine numbers");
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
    auto [x, y, w, h] = *m_rect;
    if (m_cell.has_value())
    {
        x += static_cast<float>(m_cell->index % m_cell->columns) * m_cell->width;
        y += static_cast<float>(m_cell->index / m_cell->columns) * m_cell->height;
    }
    return Uvs{.u = x / width, .v = y / height, .du = w / width, .dv = h / height};
}

Render::Color MuImage::ColorNow()
{
    if (const std::optional<Render::Color> kind = TintOf(*this); kind.has_value())
    {
        return *kind;
    }
    if (m_tint.has_value())
    {
        return *m_tint;
    }
    const Rml::ComputedValues& computed = GetComputedValues();
    Render::Color color = ColorOfBytes(computed.image_color());
    color.alpha *= computed.opacity();
    return color;
}

MuImage::Shape MuImage::ShapeIn(GuiUnits units) const
{
    return m_shape == Shape::Scaled && units == GuiUnits::AreaPixels ? Shape::UiImage : m_shape;
}

void MuImage::Build(const Render::CanvasTransform& canvas, glm::vec2 place, glm::vec2 extent, Render::GuiBlend blend,
                    Shape shape)
{
    const Uvs uvs = UvsNow();
    const Render::Color color = ColorNow();
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    m_batch.SetColor(color);
    switch (shape)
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
        extent *= GrowthOf(*this);
        m_batch.RotatedQuad({}, place.x, place.y, extent.x, extent.y, m_degrees);
        break;
    case Shape::Orb:
        m_batch.Quad(OrbQuad(place, extent, uvs));
        break;
    case Shape::UiImage:
        m_batch.Image(UiImageAt(place, extent, color));
        break;
    }
    const auto vertices = m_batch.Vertices();
    m_vertices.assign(vertices.begin(), vertices.end());
    if (shape == Shape::Rotated)
    {
        // 0x621cc0's UVs are 0 and 1: from u to u + du, as 0x621b60's.
        for (Render::SpriteVertex& vertex : m_vertices)
        {
            vertex.u = uvs.u + vertex.u * uvs.du;
            vertex.v = uvs.v + vertex.v * uvs.dv;
        }
    }
}

Render::OriginalQuad MuImage::OrbQuad(glm::vec2 place, glm::vec2 extent, Uvs uvs) const
{
    // 0x5a9840: the pixels missing, and v those pixels in texels of the buffer.
    const double pixels = static_cast<double>(m_missing) * static_cast<double>(extent.y);
    const auto bufferHeight = static_cast<double>(std::max(m_texture.GetDimensions().y, 1));
    const float v = F32(pixels / bufferHeight);
    // The height loses v, not the pixels: the original's slip.
    return Render::ScaledQuad({}, place.x, F32(static_cast<double>(place.y) + pixels), extent.x,
                              F32(static_cast<double>(extent.y) - static_cast<double>(v)), uvs.u, uvs.v + v, uvs.du,
                              uvs.dv);
}

Render::UiImage MuImage::UiImageAt(glm::vec2 place, glm::vec2 extent, Render::Color color) const
{
    // The art's buffer as RmlUi is told it, unless the nine numbers state the sides.
    const Rml::Vector2i buffer = m_texture.GetDimensions();
    Render::UiImage image{
        .slot = m_texture ? std::optional(Render::TextureSlot{}) : std::nullopt,
        .x = static_cast<int>(place.x),
        .y = static_cast<int>(place.y),
        .width = static_cast<int>(extent.x),
        .height = static_cast<int>(extent.y),
        .textureWidth = m_ui.textureWidth.value_or(m_texture ? static_cast<float>(buffer.x) : 1.0f),
        .textureHeight = m_ui.textureHeight.value_or(m_texture ? static_cast<float>(buffer.y) : 1.0f),
        .scaleX = m_ui.scaleX,
        .scaleY = m_ui.scaleY,
        .color = color,
        .resizedWidth = m_ui.resizedWidth,
        .resizedHeight = m_ui.resizedHeight,
        .frameTop = m_ui.frameTop,
        .frameLeft = m_ui.frameLeft,
        .uvHeight = m_ui.uvHeight,
    };
    if (m_ui.screen)
    {
        // A full-screen window's darkening: the whole of the canvas's area from its corner.
        const Core::PixelSize screen = m_batch.Screen();
        image.x = 0;
        image.y = 0;
        image.width = screen.width;
        image.height = screen.height;
    }
    return image;
}
} // namespace Client::Gui
