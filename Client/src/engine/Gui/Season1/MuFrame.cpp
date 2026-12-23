#include "Gui/Season1/MuFrame.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TooltipFrame.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <cmath>

namespace Client::Gui
{
namespace
{
// An attribute's color, or `otherwise` without one.
Render::Color ColorOr(const Rml::Element& element, const char* name, Render::Color otherwise)
{
    const Rml::String text = element.GetAttribute<Rml::String>(name, "");
    return text.empty() ? otherwise : ColorOf(text);
}
} // namespace

MuFrame::MuFrame(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuFrame::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "edge"))
    {
        m_edge = ColorOr(*this, "edge", {.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f});
    }
    if (Changed(changed, "fill"))
    {
        m_fill = ColorOr(*this, "fill", {.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 0.8f});
    }
}

void MuFrame::OnRender()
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
    const auto left = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Left)));
    const auto top = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Top)));
    Render::DrawTooltipFrame(m_batch, left, top, Reference(*this, Rml::PropertyId::Width, false),
                             Reference(*this, Rml::PropertyId::Height, false), m_edge, m_fill);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}
} // namespace Client::Gui
