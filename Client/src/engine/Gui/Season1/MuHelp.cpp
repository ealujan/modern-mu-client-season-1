#include "Gui/Season1/MuHelp.h"

#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/HelpBox.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <cmath>

namespace Client::Gui
{
MuHelp::MuHelp(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuHelp::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "text"))
    {
        m_text = Windows1252Of(*this, GetAttribute<Rml::String>("text", ""));
    }
}

void MuHelp::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr || !m_text.has_value())
    {
        return;
    }
    Season1Services& season1 = context->Season1();
    const Render::GuiBlend blend = BlendOf(*this, season1);
    Render::Text::TextCache* cache = season1.Text(blend);
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-help: no fonts are open, no help is drawn");
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    const auto x = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Left)));
    const auto y = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Top)));
    Draw(m_drawer.On(*cache, m_batch, season1.Log()), x, y);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}

void MuHelp::Draw(Render::Frame::TextCacheDrawer& drawer, int x, int y)
{
    // 0x554346..0x55437a: the text's size in the normal font, in pixels over the screen's ratios.
    const Render::Text::TextExtent extent = drawer.Measure(Render::Text::FontKind::Normal, *m_text);
    const Core::PixelSize screen = m_batch.Screen();
    Render::DrawHelpBox(m_batch, x, y, static_cast<double>(extent.width) / static_cast<double>(Render::RatioX(screen)),
                        static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(screen)));
    m_batch.SetColor(Render::Color{});
    m_batch.EnableTexture();
    // 0x55450f..0x554523: white on a transparent background.
    drawer.Draw(x, y, *m_text, Render::Text::TextStyle{.font = Render::Text::FontKind::Normal, .colors = {}});
}
} // namespace Client::Gui
