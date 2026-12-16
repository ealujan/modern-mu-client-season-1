#include "Gui/Season1/MuText.h"

#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiUnits.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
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
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;

constexpr std::string_view LetterSizeName = "mu-letter-size";
// The property's id, from the registration: RmlUi hands out ids again at each Initialise.
Rml::PropertyId LetterSizeId = Rml::PropertyId::Invalid;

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
    if (Changed(changed, "place"))
    {
        ReadPlace();
    }
    if (Changed(changed, "columns"))
    {
        ReadColumns();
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
    m_batch.SetColor(TintOf(*this).value_or(m_tint));
    auto x = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Left)));
    auto y = static_cast<int>(std::lround(Reference(*this, Rml::PropertyId::Top)));
    // The area the canvas lays the reference out on, which the ported windows measure against.
    const Core::PixelSize area = m_batch.Screen();
    int boxPixels = static_cast<int>(Render::PixelsFromReferenceX(m_box, area));
    if (m_labelled && !m_columns.has_value())
    {
        DrawLabelled(m_drawer.On(*cache, m_batch, season1.Log()), *context, x, y);
        m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
        return;
    }
    if (InAreaPixels(*context))
    {
        x = Render::Text::DesignX(x, area);
        y = Render::Text::DesignY(y, area);
        boxPixels = static_cast<int>(m_box);
    }
    DrawPlaced(m_drawer.On(*cache, m_batch, season1.Log()), x, y, boxPixels);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}

void MuText::DrawLabelled(Render::Frame::TextCacheDrawer& drawer, const GuiContext& context, int left, int top)
{
    // 0x5542f0 in mode 2 as a button's label and the credits' lines draw: the text centered in `box` area pixels that
    // start at the left, in one piece, and the design's DesignX of the result.
    const Core::PixelSize area = m_batch.Screen();
    const bool inPixels = InAreaPixels(context);
    const int pixelLeft = inPixels ? left : static_cast<int>(Render::ScaleX(static_cast<float>(left), area));
    const int boxPixels = m_boxIsArea ? area.width : static_cast<int>(m_box);
    const Render::Text::TextExtent extent = drawer.Measure(m_style.font, *m_text);
    const int x = Render::Text::DesignX(pixelLeft + (boxPixels - extent.width) / 2, area);
    drawer.Draw(x, inPixels ? Render::Text::DesignY(top, area) : top, *m_text, m_style);
}

void MuText::DrawPlaced(Render::Frame::TextCacheDrawer& drawer, int x, int y, int boxPixels)
{
    const Core::PixelSize area = m_batch.Screen();
    if (m_columns.has_value())
    {
        drawer.DrawColumns(x, y, *m_text, m_style, m_columns->first, m_columns->width);
        return;
    }
    if (m_box != 0)
    {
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
    const Render::CanvasTransform canvas = CanvasOf(*this, context);
    const Render::CanvasTransform drawn = canvas.AtDrawnSize();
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
    // The letters keep their pixels: an area pixel is `magnification` of them, a reference unit its share of the area.
    const bool inPixels = InAreaPixels(context);
    const auto magnification = static_cast<double>(canvas.magnification);
    const float left = Reference(*this, Rml::PropertyId::Left);
    const float top = Reference(*this, Rml::PropertyId::Top);
    const double x = inPixels ? static_cast<double>(left) * magnification
                              : AreaPixel(left, drawn.area.width, Render::ReferenceWidth);
    const double y = inPixels ? static_cast<double>(top) * magnification
                              : AreaPixel(top, drawn.area.height, Render::ReferenceHeight);
    const int boxPixels = inPixels ? static_cast<int>(std::lround(static_cast<double>(m_box) * magnification))
                                   : static_cast<int>(Render::PixelsFromReferenceX(m_box, drawn.area));
    const LetteredColumns placed = ColumnsAt(*letters, x, boxPixels);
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
    m_batch.SetColor(TintOf(*this).value_or(m_tint));
    m_batch.Quad(Render::OriginalQuad{.x = static_cast<float>(std::lround(placed.left)),
                                      .y = static_cast<float>(std::lround(y)),
                                      .width = static_cast<float>(shown.columns),
                                      .height = static_cast<float>(shown.rows)});
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context.Canvas(), blend, texture);
    return true;
}

MuText::LetteredColumns MuText::ColumnsAt(const Render::Text::IGlyphRasterizer& letters, double x, int boxPixels) const
{
    if (m_columns.has_value())
        return {.firstColumn = m_columns->first, .columns = m_columns->width, .left = x};
    if (m_box != 0)
    {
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
    const std::optional<Render::PackedColor> textColor = text.empty() ? defaults.text : PackedColorOf(text);
    const std::optional<Render::PackedColor> backgroundColor =
        background.empty() ? defaults.background : PackedColorOf(background);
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
    m_labelled = align == "label";
    if (!m_centered && !m_labelled && align != "left")
    {
        WarnAboutAttribute(*this, "align", align, "left, center or label");
    }
}

bool MuText::InAreaPixels(const GuiContext& context) const
{
    return context.Units() == GuiUnits::AreaPixels && !m_design;
}

void MuText::ReadPlace()
{
    const Rml::String place = GetAttribute<Rml::String>("place", "");
    m_design = place == "design";
    if (!place.empty() && !m_design)
    {
        WarnAboutAttribute(*this, "place", place, "design, or none for the window's units");
    }
}

void MuText::ReadColumns()
{
    m_columns.reset();
    const Rml::String columns = GetAttribute<Rml::String>("columns", "");
    if (columns.empty())
        return;
    const std::vector<float> numbers = NumbersOf(columns);
    constexpr std::size_t Pair = 2;
    const auto whole = [](float number) { return number == std::trunc(number); };
    if (numbers.size() != Pair || numbers[1] < 0.0f || !whole(numbers[0]) || !whole(numbers[1]))
    {
        WarnAboutAttribute(*this, "columns", columns, "the first column and the width, in whole pixel columns");
        return;
    }
    m_columns = Columns{.first = static_cast<int>(numbers[0]), .width = static_cast<int>(numbers[1])};
}

void MuText::ReadBox()
{
    const Rml::String box = GetAttribute<Rml::String>("box", "");
    m_boxIsArea = box == "area";
    if (m_boxIsArea)
    {
        m_box = 0;
        return;
    }
    const std::optional<std::uint32_t> columns = box.empty() ? std::nullopt : ColumnsOf(box);
    if (!box.empty() && !columns.has_value())
    {
        WarnAboutAttribute(*this, "box", box, "a whole number of reference columns, from 1");
    }
    m_box = columns.value_or(0);
}
} // namespace Client::Gui
