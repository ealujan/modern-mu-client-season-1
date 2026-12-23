#include "Gui/Season1/MuRect.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <optional>
#include <string_view>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::string_view FractionWidthShape = "fraction-width";
constexpr std::string_view FromBottomShape = "from-bottom";

using Math::F32;
} // namespace

MuRect::MuRect(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuRect::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "color"))
    {
        m_color = ColorOf(GetAttribute<Rml::String>("color", ""));
    }
    if (Changed(changed, "alpha"))
    {
        const std::vector<float> numbers = NumbersOf(GetAttribute<Rml::String>("alpha", ""));
        m_alpha = numbers.empty() ? 1.0f : numbers.front();
    }
    if (Changed(changed, "shape"))
    {
        ReadShape();
    }
}

void MuRect::ReadShape()
{
    const Rml::String shape = GetAttribute<Rml::String>("shape", "");
    m_shape = Shape::Whole;
    if (shape.empty())
    {
        return;
    }
    if (const std::optional<float> fraction = NumberAfter(shape, FractionWidthShape); fraction.has_value())
    {
        m_shape = Shape::FractionWidth;
        m_shapeValue = *fraction;
        return;
    }
    if (const std::optional<float> fill = NumberAfter(shape, FromBottomShape); fill.has_value())
    {
        m_shape = Shape::FromBottom;
        m_shapeValue = *fill;
        return;
    }
    WarnAboutAttribute(*this, "shape", shape, "fraction-width <fraction> or from-bottom <fill>");
}

MuRect::Box MuRect::Shaped(Box box) const
{
    switch (m_shape)
    {
    case Shape::Whole:
        break;
    case Shape::FractionWidth:
        // 0x5abcd0: the experience's fraction of its 198 units.
        box.width = F32(static_cast<double>(m_shapeValue) * static_cast<double>(box.width));
        break;
    case Shape::FromBottom:
        // 0x5531d0: y + h − fill, from the icon's float place and size.
        box.top =
            F32(static_cast<double>(box.top) + static_cast<double>(box.height) - static_cast<double>(m_shapeValue));
        box.height = m_shapeValue;
        break;
    }
    return box;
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
    Render::Color color = TintOf(*this).value_or(m_color);
    color.alpha *= m_alpha;
    m_batch.SetColor(color);
    const Box box = Shaped(Box{.left = Reference(*this, Rml::PropertyId::Left),
                               .top = Reference(*this, Rml::PropertyId::Top),
                               .width = Reference(*this, Rml::PropertyId::Width, false),
                               .height = Reference(*this, Rml::PropertyId::Height, false)});
    m_batch.ColorQuad(box.left, box.top, box.width, box.height);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}
} // namespace Client::Gui
