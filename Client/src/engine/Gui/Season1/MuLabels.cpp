#include "Gui/Season1/MuLabels.h"

#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Gui/Season1/LabelList.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// A kind's look: its child's, or the element's own.
struct KindStyle
{
    std::string kind;
    Render::Color tint{};
    Render::Text::TextColors colors;
};

// The element's own look first, for a kind with no child, and then each child's.
std::vector<KindStyle> StylesOf(Rml::Element& element, const Render::Text::TextColors& attributes)
{
    const Render::Color white = ColorOf("");
    // The element's rules win over its attributes, as <mu-text>'s do.
    const KindStyle own{.kind = {},
                        .tint = TintOf(element).value_or(white),
                        .colors = {.text = TextColorOf(element).value_or(attributes.text),
                                   .background = BackgroundOf(element).value_or(attributes.background)}};
    std::vector<KindStyle> styles{own};
    for (int at = 0; at < element.GetNumChildren(); ++at)
    {
        Rml::Element& child = *element.GetChild(at);
        styles.push_back({.kind = child.GetAttribute<Rml::String>("kind", ""),
                          .tint = TintOf(child).value_or(own.tint),
                          .colors = {.text = TextColorOf(child).value_or(own.colors.text),
                                     .background = BackgroundOf(child).value_or(own.colors.background)}});
    }
    return styles;
}
} // namespace

MuLabels::MuLabels(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuLabels::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "labels"))
    {
        ReadLabels();
    }
    if (Changed(changed, "text-color") || Changed(changed, "background"))
    {
        ReadColors();
    }
    if (Changed(changed, "cache"))
    {
        ReadCache();
    }
}

void MuLabels::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr || m_labels.empty())
    {
        return;
    }
    Season1Services& season1 = context->Season1();
    const Render::GuiBlend blend = BlendOf(*this, season1);
    // As <mu-text>'s: the labels' cache holds straight boxes.
    Render::Text::TextCache* cache =
        m_ownCache && blend != Render::GuiBlend::Premultiplied ? season1.LabelText() : season1.Text(blend);
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-labels: no fonts are open, no text is drawn");
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    Render::Frame::TextCacheDrawer& drawer = m_drawer.On(*cache, m_batch, season1);
    const float left = Reference(*this, Rml::PropertyId::Left);
    const float top = Reference(*this, Rml::PropertyId::Top);
    const std::vector<KindStyle> styles = StylesOf(*this, m_colors);
    for (const Label& label : m_labels)
    {
        const auto found = std::ranges::find(styles, label.kind, &KindStyle::kind);
        const KindStyle& style = found != styles.end() ? *found : styles.front();
        m_batch.SetColor(style.tint);
        drawer.Draw(static_cast<int>(std::lround(left + label.left)), static_cast<int>(std::lround(top + label.top)),
                    label.text, {.font = label.font, .colors = style.colors});
    }
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}

void MuLabels::ReadColors()
{
    const Render::Text::TextColors defaults{};
    const auto attribute = [this](const char* name, Render::PackedColor missing)
    {
        const Rml::String value = GetAttribute<Rml::String>(name, "");
        const std::optional<Render::PackedColor> color = value.empty() ? missing : PackedColorOf(value);
        if (!color.has_value())
        {
            WarnAboutAttribute(*this, name, value, "a dword in hex, 0xAABBGGRR");
        }
        return color.value_or(missing);
    };
    m_colors = {.text = attribute("text-color", defaults.text),
                .background = attribute("background", defaults.background)};
}

void MuLabels::ReadCache()
{
    const Rml::String cache = GetAttribute<Rml::String>("cache", "");
    m_ownCache = cache == "labels";
    if (!m_ownCache && !cache.empty())
    {
        WarnAboutAttribute(*this, "cache", cache, "labels, or none for the documents' cache");
    }
}

void MuLabels::ReadLabels()
{
    m_labels.clear();
    for (const ListedLabel& label : LabelsOf(*this).value_or(std::vector<ListedLabel>{}))
    {
        std::optional<std::string> text = Windows1252Of(*this, label.text);
        if (text.has_value())
        {
            m_labels.push_back({.kind = label.kind,
                                .font = label.font,
                                .left = label.left,
                                .top = label.top,
                                .text = std::move(*text)});
        }
    }
}
} // namespace Client::Gui
