#include "Gui/Season1/MuRect.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

namespace Client::Gui
{
MuRect::MuRect(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuRect::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (changed.find("color") != changed.end())
    {
        m_color = ColorOf(GetAttribute<Rml::String>("color", ""));
    }
}

void MuRect::OnRender()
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
    m_batch.SetColor(m_color);
    m_batch.ColorQuad(Reference(*this, Rml::PropertyId::Left), Reference(*this, Rml::PropertyId::Top),
                      Reference(*this, Rml::PropertyId::Width, false),
                      Reference(*this, Rml::PropertyId::Height, false));
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}
} // namespace Client::Gui
