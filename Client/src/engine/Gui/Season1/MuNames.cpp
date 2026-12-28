#include "Gui/Season1/MuNames.h"

#include "Core/Windows1252BestFit.h"
#include "Gui/GuiContext.h"
#include "Gui/Season1/LabelList.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Gui/Season1/SkinLetters.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/FontMetrics.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
std::size_t WeightOf(const ListedLabel& label)
{
    return Render::Text::IsBold(label.font) ? 1 : 0;
}

// A plate of `rows` pixels, `width` wide around 0, and at each side `fade` pixels that go to nothing.
Rml::Mesh PlateOf(float width, float rows, float fade, Rml::ColourbPremultiplied color)
{
    const float side = width / 2.0f;
    const std::array<std::pair<float, Rml::ColourbPremultiplied>, 4> edges{
        {{-side - fade, {0, 0, 0, 0}}, {-side, color}, {side, color}, {side + fade, {0, 0, 0, 0}}}};
    Rml::Mesh mesh;
    for (const auto& [x, edgeColor] : edges)
    {
        const auto first = static_cast<int>(mesh.vertices.size());
        mesh.vertices.push_back(Rml::Vertex{{x, 0.0f}, edgeColor, {0.0f, 0.0f}});
        mesh.vertices.push_back(Rml::Vertex{{x, rows}, edgeColor, {0.0f, 0.0f}});
        if (first == 0)
            continue;
        for (const int corner : {-2, 0, -1, -1, 0, 1})
            mesh.indices.push_back(first + corner);
    }
    return mesh;
}
} // namespace

MuNames::MuNames(const Rml::String& tagName) : Rml::Element(tagName) {}

bool MuNames::SameButThePages(const Look& one, Look other)
{
    other.versions = one.versions;
    return one == other;
}

void MuNames::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "labels"))
    {
        m_labels = LabelsOf(*this).value_or(std::vector<ListedLabel>{});
    }
    if (Changed(changed, "align"))
    {
        const Rml::String align = GetAttribute<Rml::String>("align", "left");
        m_align = align == "center" ? Align::Center : align == "start" ? Align::Start : Align::Left;
        if (m_align == Align::Left && align != "left")
        {
            WarnAboutAttribute(*this, "align", align, "left, center or start");
        }
    }
    if (Changed(changed, "letters"))
    {
        m_letters = NumberOf(*this, "letters", DefaultLetters);
    }
    if (Changed(changed, "fade"))
    {
        m_fade = NumberOf(*this, "fade", 0.0f);
    }
}

void MuNames::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    Rml::RenderManager* render = GetRenderManager();
    if (context == nullptr || render == nullptr)
    {
        return;
    }
    Season1Services& season1 = context->Season1();
    Render::Text::TextCache* cache = season1.Text(Render::GuiBlend::Premultiplied);
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-names: no fonts are open, no text is drawn");
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    Render::Frame::TextCacheDrawer& game = m_drawer.On(*cache, m_batch, season1);
    const auto rows = static_cast<float>(game.Measure(Render::Text::FontKind::Normal, "0").height);
    std::vector<KindLook> looks = Looks(canvas, std::round(rows * canvas.magnification));
    AskForTheLetters(looks, *render);
    const float left = Reference(*this, Rml::PropertyId::Left);
    const float top = Reference(*this, Rml::PropertyId::Top);
    for (const ListedLabel& label : m_labels)
    {
        const auto found = std::ranges::find(looks, label.kind, &KindLook::kind);
        const Look& look = found != looks.end() ? found->look : looks.front().look;
        if (look.faces.front() == 0)
        {
            season1.WarnOnce("mu-names: a kind has no font (font-family), its names are not drawn");
            continue;
        }
        const Drawn& drawn = DrawnOf(label, look, game, *render);
        const float x = canvas.X(std::round(left + label.left)) + MiddleOf(drawn);
        const Rml::Vector2f at(std::round(x) - static_cast<float>(context->Canvas().offsetX),
                               std::round(canvas.Y(std::round(top + label.top))) -
                                   static_cast<float>(context->Canvas().offsetY));
        drawn.plate.Render(at);
        for (const Letters& letters : drawn.letters)
        {
            letters.geometry.Render(at, letters.texture);
        }
    }
    std::erase_if(m_drawn, [](auto& entry) { return !std::exchange(entry.second.used, false); });
}

float MuNames::MiddleOf(const Drawn& drawn) const
{
    switch (m_align)
    {
    case Align::Left:
        return drawn.boxWidth / 2.0f;
    case Align::Center:
        return 0.0f;
    case Align::Start:
        return drawn.lettersWidth / 2.0f;
    }
    return 0.0f;
}

MuNames::Key MuNames::KeyOf(const ListedLabel& label)
{
    return {label.kind, label.font, label.text};
}

std::vector<MuNames::KindLook> MuNames::Looks(const Render::CanvasTransform& canvas, float rows)
{
    const float em = std::max(1.0f, std::round(rows * m_letters));
    Rml::FontEngineInterface& fonts = *Rml::GetFontEngineInterface();
    const auto lookOf = [this, &fonts, &canvas, rows, em](Rml::Element& element)
    {
        const Rml::ComputedValues& style = element.GetComputedValues();
        const auto faceOf = [&fonts, &style, em, family = SkinFamilyOf(element)](Rml::Style::FontWeight weight)
        { return fonts.GetFontFaceHandle(family, style.font_style(), weight, static_cast<int>(em)); };
        return Look{.faces = {faceOf(style.font_weight()), faceOf(Rml::Style::FontWeight::Bold)},
                    .versions = {},
                    .color = style.color(),
                    .plate = style.background_color(),
                    .opacity = style.opacity(),
                    .rows = rows,
                    .fade = m_fade * em,
                    .canvas = canvas};
    };
    std::vector<KindLook> looks{{.kind = {}, .look = lookOf(*this)}};
    for (int at = 0; at < GetNumChildren(); ++at)
    {
        Rml::Element& child = *GetChild(at);
        looks.push_back({.kind = child.GetAttribute<Rml::String>("kind", ""), .look = lookOf(child)});
    }
    return looks;
}

void MuNames::AskForTheLetters(std::vector<KindLook>& looks, Rml::RenderManager& render) const
{
    Rml::FontEngineInterface& fonts = *Rml::GetFontEngineInterface();
    std::set<Rml::FontFaceHandle> asked;
    for (const ListedLabel& label : m_labels)
    {
        const auto found = std::ranges::find(looks, label.kind, &KindLook::kind);
        const Look& look = found != looks.end() ? found->look : looks.front().look;
        if (const auto drawn = m_drawn.find(KeyOf(label));
            drawn != m_drawn.end() && SameButThePages(drawn->second.look, look))
        {
            continue;
        }
        if (const Rml::FontFaceHandle face = look.faces[WeightOf(label)]; face != 0)
        {
            static_cast<void>(fonts.GetStringWidth(face, label.text, SkinShaping()));
            asked.insert(face);
        }
    }
    // RmlUi makes the pages with the new letters when it is asked for a text.
    for (const Rml::FontFaceHandle face : asked)
    {
        Rml::TexturedMeshList none;
        fonts.GenerateString(render, face, {}, "", {}, {}, 1.0f, SkinShaping(), none);
    }
    for (KindLook& kind : looks)
    {
        std::ranges::transform(kind.look.faces, kind.look.versions.begin(),
                               [&fonts](Rml::FontFaceHandle face) { return face != 0 ? fonts.GetVersion(face) : 0; });
    }
}

MuNames::Drawn& MuNames::DrawnOf(const ListedLabel& label, const Look& look, Render::Frame::TextCacheDrawer& game,
                                 Rml::RenderManager& render)
{
    Drawn& drawn = m_drawn[KeyOf(label)];
    drawn.used = true;
    if (drawn.look == look)
    {
        return drawn;
    }
    drawn.look = look;
    // Only to measure it: the skin's letters may have some that the game's do not.
    const std::optional<std::string> gameText = Core::EncodeWindows1252Xp(label.text);
    const Render::Text::TextExtent box = game.Measure(label.font, gameText.value_or(std::string()));
    drawn.boxWidth = static_cast<float>(box.width) * look.canvas.magnification;
    Rml::FontEngineInterface& fonts = *Rml::GetFontEngineInterface();
    const Rml::FontFaceHandle face = look.faces[WeightOf(label)];
    const Rml::FontMetrics& metrics = fonts.GetFontMetrics(face);
    const int width = fonts.GetStringWidth(face, label.text, SkinShaping());
    drawn.lettersWidth = static_cast<float>(width);
    const Rml::Vector2f origin(-std::floor(static_cast<float>(width) / 2.0f),
                               std::round((look.rows - metrics.ascent - metrics.descent) / 2.0f + metrics.ascent));
    Rml::TexturedMeshList meshes;
    fonts.GenerateString(render, face, {}, label.text, origin, look.color.ToPremultiplied(look.opacity), look.opacity,
                         SkinShaping(), meshes);
    drawn.letters.clear();
    for (Rml::TexturedMesh& mesh : meshes)
    {
        drawn.letters.push_back({.geometry = render.MakeGeometry(std::move(mesh.mesh)), .texture = mesh.texture});
    }
    drawn.plate = width > 0 ? render.MakeGeometry(PlateOf(static_cast<float>(width), look.rows, look.fade,
                                                          look.plate.ToPremultiplied(look.opacity)))
                            : Rml::Geometry{};
    return drawn;
}
} // namespace Client::Gui
