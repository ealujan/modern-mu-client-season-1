#include "Gui/Season1/MuNumber.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/DigitQuads.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Types.h>

#include <glm/ext/vector_float2.hpp>

#include <charconv>
#include <cstddef>
#include <format>
#include <optional>
#include <string_view>
#include <system_error>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::size_t SizeValues = 2;

std::optional<int> WholeNumberOf(std::string_view text)
{
    int number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size())
    {
        return std::nullopt;
    }
    return number;
}
} // namespace

MuNumber::MuNumber(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuNumber::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "src") || Changed(changed, "mode"))
    {
        m_textureDirty = true;
    }
    if (Changed(changed, "src"))
    {
        m_hasSrc = !GetAttribute<Rml::String>("src", "").empty();
    }
    if (Changed(changed, "value"))
    {
        ReadValue();
    }
    if (Changed(changed, "size"))
    {
        ReadSize();
    }
    if (Changed(changed, "tint"))
    {
        m_tint = ColorOf(GetAttribute<Rml::String>("tint", ""));
    }
}

void MuNumber::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    Rml::RenderManager* render = GetRenderManager();
    if (context == nullptr || render == nullptr || !m_value.has_value())
    {
        return;
    }
    if (!m_size.has_value())
    {
        context->Season1().WarnOnce(std::format("{} has no size=\"<w> <h>\", it is not drawn", GetTagName()));
        return;
    }
    if (!m_hasSrc)
    {
        context->Season1().WarnOnce(std::format("{} has no src=\"Data/...\", it is not drawn", GetTagName()));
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
    if (m_artRefused || (m_texture && !HasSize(m_texture)))
    {
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    m_batch.SetColor(m_tint);
    Render::DrawDigits(m_batch, Render::TextureSlot{}, Reference(*this, Rml::PropertyId::Left),
                       Reference(*this, Rml::PropertyId::Top), *m_value, m_size->x, m_size->y);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend, m_texture);
}

void MuNumber::ReadValue()
{
    const Rml::String value = GetAttribute<Rml::String>("value", "");
    m_value = WholeNumberOf(value);
    if (!m_value.has_value())
    {
        WarnAboutAttribute(*this, "value", value, "a whole number");
    }
}

void MuNumber::ReadSize()
{
    const Rml::String size = GetAttribute<Rml::String>("size", "");
    const std::vector<float> values = NumbersOf(size);
    m_size.reset();
    if (values.size() != SizeValues)
    {
        WarnAboutAttribute(*this, "size", size, "two numbers, a digit's w h");
        return;
    }
    m_size = glm::vec2{values[0], values[1]};
}
} // namespace Client::Gui
