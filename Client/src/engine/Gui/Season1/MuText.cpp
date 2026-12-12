#include "Gui/Season1/MuText.h"

#include "Core/Log.h"
#include "Gui/GuiContext.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;

constexpr std::array<std::pair<std::string_view, FontKind>, 5> FontNames{{
    {"normal", FontKind::Normal},
    {"bold", FontKind::Bold},
    {"bigbold", FontKind::BigBold},
    {"other12", FontKind::OtherFace12},
    {"credits", FontKind::Credits},
}};
constexpr int Hexadecimal = 16;

std::optional<FontKind> FontNamed(std::string_view name)
{
    for (const auto& [named, font] : FontNames)
    {
        if (named == name)
        {
            return font;
        }
    }
    return std::nullopt;
}

std::optional<Render::PackedColor> PackedOf(std::string_view hex)
{
    std::uint32_t bits = 0;
    const auto [end, error] = std::from_chars(hex.data(), hex.data() + hex.size(), bits, Hexadecimal);
    if (error != std::errc{} || end != hex.data() + hex.size())
    {
        return std::nullopt;
    }
    return Render::PackedColor{bits};
}

bool Changed(const Rml::ElementAttributes& changed, const char* name)
{
    return changed.find(name) != changed.end();
}
} // namespace

MuText::MuText(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuText::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "text"))
    {
        m_text = GetAttribute<Rml::String>("text", "");
    }
    if (Changed(changed, "font") || Changed(changed, "text-color") || Changed(changed, "background"))
    {
        ReadStyle();
    }
    if (Changed(changed, "tint"))
    {
        m_tint = ColorOf(GetAttribute<Rml::String>("tint", ""));
    }
}

void MuText::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr)
    {
        return;
    }
    Season1Services& season1 = context->Season1();
    Render::Text::TextCache* cache = season1.Text();
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-text: no fonts are open, no text is drawn");
        return;
    }
    WarnIfNotAlpha(*this, season1);
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    m_batch.SetBlend(Render::BlendMode::Alpha);
    m_batch.SetColor(m_tint);
    const auto x = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Left)));
    const auto y = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Top)));
    Drawer(*cache, season1.Log()).Draw(x, y, m_text, m_style);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas());
}

void MuText::ReadStyle()
{
    const Rml::String font = GetAttribute<Rml::String>("font", "normal");
    const std::optional<FontKind> named = FontNamed(font);
    if (!named.has_value())
    {
        WarnAboutAttribute(*this, "font", font, "normal, bold, bigbold, other12 or credits");
    }
    m_style.font = named.value_or(FontKind::Normal);
    const Render::Text::TextColors defaults{};
    const Rml::String text = GetAttribute<Rml::String>("text-color", "");
    const Rml::String background = GetAttribute<Rml::String>("background", "");
    const std::optional<Render::PackedColor> textColor = text.empty() ? defaults.text : PackedOf(text);
    const std::optional<Render::PackedColor> backgroundColor =
        background.empty() ? defaults.background : PackedOf(background);
    if (!textColor.has_value())
    {
        WarnAboutAttribute(*this, "text-color", text, "a dword in hex, 0xAABBGGRR");
    }
    if (!backgroundColor.has_value())
    {
        WarnAboutAttribute(*this, "background", background, "a dword in hex, 0xAABBGGRR");
    }
    m_style.colors = {.text = textColor.value_or(defaults.text),
                      .background = backgroundColor.value_or(defaults.background)};
}

Render::Frame::TextCacheDrawer& MuText::Drawer(Render::Text::TextCache& cache, Core::Log& log)
{
    if (!m_drawer.has_value())
    {
        m_drawer.emplace(cache, m_batch, log);
    }
    return *m_drawer;
}
} // namespace Client::Gui
