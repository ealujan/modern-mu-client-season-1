#include "Gui/Season1/MuButton.h"

#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/ButtonQuads.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Gui
{
namespace
{
constexpr std::array<std::string_view, 8> StateNames{"normal",      "presionado",         "encima",
                                                     "marcado",     "marcado-presionado", "marcado-encima",
                                                     "desactivado", "marcado-desactivado"};
constexpr std::size_t PressedState = 1;
constexpr std::size_t CheckedPressedState = 4;
constexpr Render::Text::FontKind LabelFont = Render::Text::FontKind::OtherFace12;

int WholeOf(float pixels)
{
    return static_cast<int>(std::lround(pixels));
}
} // namespace

MuButton::MuButton(const Rml::String& tagName) : Rml::Element(tagName)
{
    m_colors.fill(Render::PackedColor{0xffffffffU});
}

void MuButton::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "src") || Changed(changed, "mode"))
    {
        m_textureDirty = true;
    }
    if (Changed(changed, "state"))
    {
        ReadState();
    }
    if (Changed(changed, "colors"))
    {
        ReadColors();
    }
    if (Changed(changed, "label"))
    {
        m_label = Windows1252Of(*this, GetAttribute<Rml::String>("label", ""));
    }
    if (Changed(changed, "tint"))
    {
        m_tint = ColorOf(GetAttribute<Rml::String>("tint", ""));
    }
}

void MuButton::ReadState()
{
    const Rml::String state = GetAttribute<Rml::String>("state", "normal");
    const auto found = std::ranges::find(StateNames, std::string_view(state));
    if (found == StateNames.end())
    {
        WarnAboutAttribute(*this, "state", state,
                           "normal, presionado, encima, marcado, marcado-presionado, marcado-encima, desactivado or "
                           "marcado-desactivado");
        m_state = 0;
        return;
    }
    m_state = static_cast<std::size_t>(found - StateNames.begin());
}

void MuButton::ReadColors()
{
    m_colors.fill(Render::PackedColor{0xffffffffU});
    const Rml::String colors = GetAttribute<Rml::String>("colors", "");
    std::string_view rest(colors);
    std::size_t read = 0;
    while (!rest.empty())
    {
        const std::size_t first = rest.find_first_not_of(' ');
        if (first == std::string_view::npos)
        {
            break;
        }
        rest.remove_prefix(first);
        const std::string_view word = rest.substr(0, std::min(rest.find(' '), rest.size()));
        rest.remove_prefix(word.size());
        const std::optional<Render::PackedColor> color = PackedColorOf(word);
        if (!color.has_value() || read == m_colors.size())
        {
            WarnAboutAttribute(*this, "colors", colors, "eight dwords in hex, 0xAABBGGRR");
            m_colors.fill(Render::PackedColor{0xffffffffU});
            return;
        }
        m_colors[read++] = *color;
    }
    if (read != 0 && read != m_colors.size())
    {
        WarnAboutAttribute(*this, "colors", colors, "eight dwords in hex, 0xAABBGGRR");
        m_colors.fill(Render::PackedColor{0xffffffffU});
    }
}

bool MuButton::IsPressed() const
{
    return m_state == PressedState || m_state == CheckedPressedState;
}

void MuButton::OnRender()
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
        const std::optional<Rml::Texture> art = ArtOf(*this, *render, blend);
        m_artRefused = !art.has_value();
        m_texture = art.value_or(Rml::Texture{});
        m_textureDirty = false;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    const Box box{.x = WholeOf(Reference(*this, Rml::PropertyId::Left)),
                  .y = WholeOf(Reference(*this, Rml::PropertyId::Top)),
                  .width = WholeOf(Reference(*this, Rml::PropertyId::Width, false)),
                  .height = WholeOf(Reference(*this, Rml::PropertyId::Height, false))};
    // Art refused, or that did not load: RmlUi would draw the quad untextured, and RmlUi's log says why.
    if (!m_artRefused && !(m_texture && !HasSize(m_texture)))
    {
        DrawImage(*context, canvas, box, blend);
    }
    DrawLabel(*context, canvas, box, blend);
}

void MuButton::DrawImage(const GuiContext& context, const Render::CanvasTransform& canvas, const Box& box,
                         Render::GuiBlend blend)
{
    const Rml::Vector2i size = m_texture.GetDimensions();
    m_imageBatch.Begin(canvas.screen);
    m_imageBatch.SetCanvas(canvas);
    SetBatchBlend(m_imageBatch, blend);
    m_imageBatch.SetColor(TintOf(*this).value_or(m_tint));
    m_imageBatch.Image(Render::ButtonImage(m_texture ? std::optional(Render::TextureSlot{}) : std::nullopt, box.x,
                                           box.y, box.width, box.height, GetAttribute<int>("frame", 0),
                                           static_cast<float>(size.x), static_cast<float>(size.y)));
    m_imageGeometry.Render(*this, m_imageBatch.Vertices(), m_imageBatch.Commands(), context.Canvas(), blend, m_texture);
}

void MuButton::DrawLabel(const GuiContext& context, const Render::CanvasTransform& canvas, const Box& box,
                         Render::GuiBlend blend)
{
    Season1Services& season1 = context.Season1();
    if (!m_label.has_value() || m_label->empty())
    {
        return;
    }
    Render::Text::TextCache* cache = season1.Text(blend);
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-button: no fonts are open, no label is drawn");
        return;
    }
    m_labelBatch.Begin(canvas.screen);
    m_labelBatch.SetCanvas(canvas);
    SetBatchBlend(m_labelBatch, blend);
    m_labelBatch.SetColor(TintOf(*this).value_or(m_tint));
    // 0x63c710: the area the canvas lays its pixels out on is the screen the label is placed by.
    const Core::PixelSize area = m_labelBatch.Screen();
    Render::Frame::TextCacheDrawer& drawer = m_drawer.On(*cache, m_labelBatch, season1.Log());
    const Render::Text::TextExtent extent = drawer.Measure(LabelFont, *m_label);
    // 0x63c7bf..0x63c7c9: the box as wide as the button, the text centred in it, cut on both sides if it is wider.
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(box.width, extent.width);
    const int top = Render::ButtonLabelTop(box.y, box.height, extent.height, IsPressed(), area);
    drawer.DrawColumns(Render::Text::DesignX(box.x, area), top, *m_label,
                       Render::Text::TextStyle{LabelFont, Render::Text::TextColors{.text = m_colors[m_state]}},
                       -placed.textColumn, placed.width);
    m_labelGeometry.Render(*this, m_labelBatch.Vertices(), m_labelBatch.Commands(), context.Canvas(), blend);
}
} // namespace Client::Gui
