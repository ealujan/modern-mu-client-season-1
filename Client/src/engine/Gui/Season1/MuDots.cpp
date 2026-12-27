#include "Gui/Season1/MuDots.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <cstddef>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::size_t PointValues = 4;
constexpr std::size_t ColorValues = 4;
} // namespace

MuDots::MuDots(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuDots::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "points"))
    {
        m_points = NumbersOf(GetAttribute<Rml::String>("points", ""));
    }
    if (Changed(changed, "size"))
    {
        const std::vector<float> size = NumbersOf(GetAttribute<Rml::String>("size", ""));
        m_width = size.size() == 2 ? size[0] : 0.0f;
        m_height = size.size() == 2 ? size[1] : 0.0f;
    }
    if (Changed(changed, "colors"))
    {
        const std::vector<float> numbers = NumbersOf(GetAttribute<Rml::String>("colors", ""));
        m_colors.clear();
        for (std::size_t at = 0; at + ColorValues <= numbers.size(); at += ColorValues)
        {
            m_colors.push_back({numbers[at], numbers[at + 1], numbers[at + 2], numbers[at + 3]});
        }
    }
}

void MuDots::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr)
    {
        return;
    }
    const Render::GuiBlend blend = BlendOf(*this, context->Season1());
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    const float left = Reference(*this, Rml::PropertyId::Left);
    const float top = Reference(*this, Rml::PropertyId::Top);
    for (std::size_t at = 0; at + PointValues <= m_points.size(); at += PointValues)
    {
        const float index = m_points[at + 2];
        if (!(index >= 0.0f && index < static_cast<float>(m_colors.size())))
        {
            continue;
        }
        Render::Color color = m_colors[static_cast<std::size_t>(index)];
        color.alpha *= m_points[at + 3];
        m_batch.SetColor(color);
        m_batch.ColorQuad(left + m_points[at], top + m_points[at + 1], m_width, m_height);
    }
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}
} // namespace Client::Gui
