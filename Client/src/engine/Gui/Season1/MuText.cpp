#include "Gui/Season1/MuText.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252BestFit.h"
#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Gui/Season1/SizedLetters.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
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
constexpr std::string_view LetterSizeName = "mu-letter-size";
// The property's id, from the registration: RmlUi hands out ids again at each Initialise.
Rml::PropertyId LetterSizeId = Rml::PropertyId::Invalid;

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

// The text the fonts draw: RmlUi gives UTF-8, and they draw Windows-1252 bytes.
std::optional<std::string> Windows1252Of(const Rml::Element& element, const Rml::String& utf8)
{
    std::optional<std::string> encoded = Core::EncodeWindows1252Xp(utf8);
    if (!encoded.has_value())
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "%s text is not UTF-8, it is not drawn", element.GetTagName().c_str());
        return std::nullopt;
    }
    // XP's fallback for a letter with neither a byte nor a best fit.
    if (std::ranges::count(*encoded, '?') > std::ranges::count(utf8, '?'))
    {
        WarnAboutAttribute(element, "text", utf8, "a letter Windows-1252 does not have is drawn as '?'");
    }
    return encoded;
}

// A place in reference units on an area side, exactly.
double AreaPixel(float reference, std::int32_t areaSide, std::int32_t referenceSide)
{
    return static_cast<double>(reference) * static_cast<double>(areaSide) / static_cast<double>(referenceSide);
}

// mu-letter-size's em in pixels on `screen`: never below one.
int PixelsPerEm(float letterSize, Core::PixelSize screen)
{
    const float scale = Render::ScreenLayout::For(screen).WindowsScale();
    return std::max(1, static_cast<int>(std::lround(letterSize * scale)));
}

std::optional<std::uint32_t> ColumnsOf(std::string_view text)
{
    std::uint32_t columns = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), columns);
    if (error != std::errc{} || end != text.data() + text.size() || columns == 0)
    {
        return std::nullopt;
    }
    return columns;
}
} // namespace

void RegisterLetterSizeProperty()
{
    // Inherited, so a document sizes the letters of a whole window, or of a part of it, with one rule.
    LetterSizeId = Rml::StyleSheetSpecification::RegisterProperty(std::string(LetterSizeName), "0", true)
                       .AddParser("number")
                       .GetId();
}

MuText::MuText(const Rml::String& tagName) : Rml::Element(tagName) {}

void MuText::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (Changed(changed, "text"))
    {
        m_text = Windows1252Of(*this, GetAttribute<Rml::String>("text", ""));
    }
    if (Changed(changed, "align"))
    {
        ReadAlign();
    }
    if (Changed(changed, "box"))
    {
        ReadBox();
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

void MuText::OnPropertyChange(const Rml::PropertyIdSet& changed)
{
    Rml::Element::OnPropertyChange(changed);
    if (changed.Contains(LetterSizeId))
    {
        const Rml::Property* property = GetProperty(LetterSizeId);
        m_letterSize = property != nullptr ? property->Get<float>() : 0.0f;
    }
}

void MuText::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr || !m_text.has_value())
    {
        return;
    }
    Season1Services& season1 = context->Season1();
    const Render::GuiBlend blend = BlendOf(*this, season1);
    if (m_letterSize > 0.0f && DrawInLetters(*context, blend))
    {
        return;
    }
    Render::Text::TextCache* cache = season1.Text(blend);
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-text: no fonts are open, no text is drawn");
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    SetBatchBlend(m_batch, blend);
    m_batch.SetColor(m_tint);
    const auto x = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Left)));
    const auto y = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Top)));
    DrawPlaced(Drawer(*cache, season1.Log()), x, y);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}

void MuText::DrawPlaced(Render::Frame::TextCacheDrawer& drawer, int x, int y)
{
    // The area the canvas lays the reference out on, which the ported windows measure against.
    const Core::PixelSize area = m_batch.Screen();
    if (m_box != 0)
    {
        const auto boxPixels = static_cast<int>(Render::PixelsFromReferenceX(m_box, area));
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(drawer, m_style.font, *m_text, boxPixels);
        drawer.DrawColumns(x, y, *m_text, m_style, -placed.textColumn, placed.width);
        return;
    }
    if (m_centered)
    {
        drawer.Draw(Render::Text::CenteredAt(x, drawer.Measure(m_style.font, *m_text), area), y, *m_text, m_style);
        return;
    }
    drawer.Draw(x, y, *m_text, m_style);
}

bool MuText::DrawInLetters(const GuiContext& context, Render::GuiBlend blend)
{
    Season1Services& season1 = context.Season1();
    // The letters keep their pixels on a grown canvas, as the game's do (TextCacheDrawer).
    const Render::CanvasTransform drawn = CanvasOf(*this, context).AtDrawnSize();
    const int pixelsPerEm = PixelsPerEm(m_letterSize, drawn.screen);
    const Render::Text::IGlyphRasterizer* letters = season1.Letters(pixelsPerEm);
    Rml::RenderManager* render = GetRenderManager();
    if (letters == nullptr)
    {
        return false;
    }
    if (render == nullptr)
    {
        // Nothing can be drawn without a render manager, in these letters or the game's.
        return true;
    }
    const double x = AreaPixel(Reference(*this, Rml::PropertyId::Left), drawn.area.width, Render::ReferenceWidth);
    const double y = AreaPixel(Reference(*this, Rml::PropertyId::Top), drawn.area.height, Render::ReferenceHeight);
    const LetteredColumns placed = ColumnsAt(*letters, x, drawn.area);
    if (placed.columns <= 0)
    {
        return true;
    }
    const LetteredText shown{.pixelsPerEm = pixelsPerEm,
                             .style = m_style,
                             .text = *m_text,
                             .firstColumn = placed.firstColumn,
                             .columns = placed.columns,
                             .rows = letters->Measure(m_style.font, *m_text).height,
                             .blend = blend};
    const Rml::Texture texture = m_letters.TextureOf(*render, season1.Render(), *letters, shown);
    m_batch.Begin(drawn.screen);
    m_batch.SetCanvas(drawn);
    SetBatchBlend(m_batch, blend);
    m_batch.SetColor(m_tint);
    m_batch.Quad(Render::OriginalQuad{.x = static_cast<float>(std::lround(placed.left)),
                                      .y = static_cast<float>(std::lround(y)),
                                      .width = static_cast<float>(shown.columns),
                                      .height = static_cast<float>(shown.rows)});
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context.Canvas(), blend, texture);
    return true;
}

MuText::LetteredColumns MuText::ColumnsAt(const Render::Text::IGlyphRasterizer& letters, double x,
                                          Core::PixelSize area) const
{
    if (m_box != 0)
    {
        const auto boxPixels = static_cast<int>(Render::PixelsFromReferenceX(m_box, area));
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(letters, m_style.font, *m_text, boxPixels);
        return {.firstColumn = -placed.textColumn, .columns = placed.width, .left = x};
    }
    const int width = letters.Measure(m_style.font, *m_text).width;
    return {.firstColumn = 0, .columns = width, .left = m_centered ? x - width / 2.0 : x};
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

void MuText::ReadAlign()
{
    const Rml::String align = GetAttribute<Rml::String>("align", "left");
    m_centered = align == "center";
    if (!m_centered && align != "left")
    {
        WarnAboutAttribute(*this, "align", align, "left or center");
    }
}

void MuText::ReadBox()
{
    const Rml::String box = GetAttribute<Rml::String>("box", "");
    const std::optional<std::uint32_t> columns = box.empty() ? std::nullopt : ColumnsOf(box);
    if (!box.empty() && !columns.has_value())
    {
        WarnAboutAttribute(*this, "box", box, "a whole number of reference columns, from 1");
    }
    m_box = columns.value_or(0);
}

Render::Frame::TextCacheDrawer& MuText::Drawer(Render::Text::TextCache& cache, Core::Log& log)
{
    if (!m_drawer.has_value() || m_drawerCache != &cache)
    {
        m_drawer.emplace(cache, m_batch, log);
        m_drawerCache = &cache;
    }
    return *m_drawer;
}
} // namespace Client::Gui
