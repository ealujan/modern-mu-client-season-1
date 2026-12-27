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
#include "Render/Text/TextBox.h"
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
    if (Changed(changed, "cache"))
    {
        ReadCache();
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
    if (Changed(changed, "left-box"))
    {
        ReadLeftBox();
    }
    if (Changed(changed, "clip-left"))
    {
        ReadClipLeft();
    }
    if (Changed(changed, "boxed"))
    {
        ReadBoxed();
    }
    if (Changed(changed, "prefix-columns") || Changed(changed, "prefix-color") || Changed(changed, "clamp-y"))
    {
        ReadPrefix();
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
    if (ChangesTextColors(changed))
    {
        ReadStyle();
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
    if (m_letterSize > 0.0f && !InGameBoxesOnly() && DrawInLetters(*context, blend))
    {
        return;
    }
    // The labels' cache holds straight boxes: a premultiplied mu-text keeps the documents' one.
    Render::Text::TextCache* cache =
        m_ownCache && blend != Render::GuiBlend::Premultiplied ? season1.LabelText() : season1.Text(blend);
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
    Render::Frame::TextCacheDrawer& drawer = m_drawer.On(*cache, m_batch, season1);
    if (m_boxed.has_value())
    {
        DrawBoxedLine(drawer, x, y, InAreaPixels(*context));
    }
    else if (m_labelled && !m_columns.has_value() && !m_clipLeft.has_value() && m_leftBox == 0)
    {
        DrawLabelled(drawer, *context, x, y);
    }
    else
    {
        // The area the canvas lays the reference out on, which the ported windows measure against.
        const Core::PixelSize area = m_batch.Screen();
        const bool inPixels = InAreaPixels(*context);
        if (inPixels)
        {
            x = Render::Text::DesignX(x, area);
            y = Render::Text::DesignY(y, area);
        }
        DrawPlaced(drawer, x, y, inPixels);
    }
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

int MuText::BoxPixels(std::uint32_t columns, bool inPixels) const
{
    return inPixels ? static_cast<int>(columns)
                    : static_cast<int>(Render::PixelsFromReferenceX(columns, m_batch.Screen()));
}

void MuText::DrawBoxedLine(Render::Frame::TextCacheDrawer& drawer, int x, int y, bool inPixels)
{
    // 0x553e50 and 0x554000 take screen pixels, with no design conversion: a reference window's left and top are scaled
    // to them as DrawLabelled scales its left.
    if (!inPixels)
    {
        const Core::PixelSize area = m_batch.Screen();
        x = static_cast<int>(Render::ScaleX(static_cast<float>(x), area));
        y = static_cast<int>(Render::ScaleY(static_cast<float>(y), area));
    }
    const Render::Text::BoxShape shape{
        .width = m_boxed->width, .rows = m_boxed->rows, .prefixColumns = m_prefixColumns, .prefixColor = m_prefixColor};
    drawer.DrawBoxed(x, y, *m_text, m_style, shape, m_clampY);
}

void MuText::DrawFromTheLeft(Render::Frame::TextCacheDrawer& drawer, int x, int y, int boxPixels)
{
    // The cx of GetTextExtentPoint32A in 0x467060: an empty text measures "0" (0x4670ba..0x4670d0).
    const int measured = drawer.Measure(m_style.font, m_text->empty() ? std::string_view("0") : *m_text).width;
    drawer.DrawColumns(x, y, *m_text, m_style, boxPixels < measured ? measured - boxPixels : 0, boxPixels);
}

void MuText::DrawPlaced(Render::Frame::TextCacheDrawer& drawer, int x, int y, bool inPixels)
{
    const Core::PixelSize area = m_batch.Screen();
    if (m_clipLeft.has_value())
    {
        // 0x467060's mode 6 from the element's left: the text shifts −x columns and shows cx + x of them.
        const int columns = drawer.Measure(m_style.font, *m_text).width + *m_clipLeft;
        if (columns > 0 && !m_text->empty())
        {
            drawer.DrawColumns(x, y, *m_text, m_style, -*m_clipLeft, columns);
        }
        return;
    }
    if (m_columns.has_value())
    {
        drawer.DrawColumns(x, y, *m_text, m_style, m_columns->first, m_columns->width);
        return;
    }
    if (m_box != 0)
    {
        const Render::Text::CenteredInBox placed =
            Render::Text::CenterInBox(drawer, m_style.font, *m_text, BoxPixels(m_box, inPixels));
        drawer.DrawColumns(x, y, *m_text, m_style, -placed.textColumn, placed.width);
        return;
    }
    if (m_leftBox != 0)
    {
        DrawFromTheLeft(drawer, x, y, BoxPixels(m_leftBox, inPixels));
        return;
    }
    if (m_ended)
    {
        drawer.Draw(Render::Text::EndingAt(x, drawer.Measure(m_style.font, *m_text), area), y, *m_text, m_style);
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
    const auto boxIn = [&](std::uint32_t columns)
    {
        return inPixels ? static_cast<int>(std::lround(static_cast<double>(columns) * magnification))
                        : static_cast<int>(Render::PixelsFromReferenceX(columns, drawn.area));
    };
    const LetteredColumns placed = ColumnsAt(*letters, x, boxIn(m_box), boxIn(m_leftBox));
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

MuText::LetteredColumns MuText::ColumnsAt(const Render::Text::IGlyphRasterizer& letters, double x, int boxPixels,
                                          int leftBoxPixels) const
{
    if (m_columns.has_value())
        return {.firstColumn = m_columns->first, .columns = m_columns->width, .left = x};
    if (m_box != 0)
    {
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(letters, m_style.font, *m_text, boxPixels);
        return {.firstColumn = -placed.textColumn, .columns = placed.width, .left = x};
    }
    if (m_leftBox != 0)
    {
        const int measured = letters.Measure(m_style.font, m_text->empty() ? std::string_view("0") : *m_text).width;
        return {.firstColumn = leftBoxPixels < measured ? measured - leftBoxPixels : 0,
                .columns = leftBoxPixels,
                .left = x};
    }
    const int width = letters.Measure(m_style.font, *m_text).width;
    if (m_ended)
        return {.firstColumn = 0, .columns = width, .left = x - width};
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
    // A kind's rule wins over the attributes, as mu-tint does.
    m_style.colors = {.text = TextColorOf(*this).value_or(textColor.value_or(defaults.text)),
                      .background = BackgroundOf(*this).value_or(backgroundColor.value_or(defaults.background))};
}

void MuText::ReadCache()
{
    const Rml::String cache = GetAttribute<Rml::String>("cache", "");
    m_ownCache = cache == "labels";
    if (!m_ownCache && !cache.empty())
    {
        WarnAboutAttribute(*this, "cache", cache, "labels, or none for the documents' cache");
    }
}

void MuText::ReadAlign()
{
    const Rml::String align = GetAttribute<Rml::String>("align", "left");
    m_centered = align == "center";
    m_labelled = align == "label";
    m_ended = align == "end";
    if (!m_centered && !m_labelled && !m_ended && align != "left" && !align.empty())
    {
        WarnAboutAttribute(*this, "align", align, "left, center, label or end");
    }
}

bool MuText::InGameBoxesOnly() const
{
    return m_boxed.has_value() || m_clipLeft.has_value();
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

void MuText::ReadLeftBox()
{
    const Rml::String box = GetAttribute<Rml::String>("left-box", "");
    const std::optional<std::uint32_t> columns = box.empty() ? std::nullopt : ColumnsOf(box);
    if (!box.empty() && !columns.has_value())
    {
        WarnAboutAttribute(*this, "left-box", box, "a whole number of reference columns, from 1");
    }
    m_leftBox = columns.value_or(0);
}

void MuText::ReadClipLeft()
{
    m_clipLeft.reset();
    const Rml::String clip = GetAttribute<Rml::String>("clip-left", "");
    if (clip.empty())
        return;
    const std::vector<float> numbers = NumbersOf(clip);
    if (numbers.size() != 1 || numbers[0] != std::trunc(numbers[0]))
    {
        WarnAboutAttribute(*this, "clip-left", clip, "the game's x, a whole number");
        return;
    }
    // From 0 up the original's x leaves the text as it is: the mode is not set.
    if (numbers[0] < 0.0f)
    {
        m_clipLeft = static_cast<int>(numbers[0]);
    }
}

void MuText::ReadBoxed()
{
    m_boxed.reset();
    const Rml::String boxed = GetAttribute<Rml::String>("boxed", "");
    if (boxed.empty())
        return;
    const std::vector<float> numbers = NumbersOf(boxed);
    constexpr std::size_t Pair = 2;
    const auto whole = [](float number) { return number >= 1.0f && number == std::trunc(number); };
    if (numbers.size() != Pair || !whole(numbers[0]) || !whole(numbers[1]))
    {
        WarnAboutAttribute(*this, "boxed", boxed, "the width and the rows, in whole numbers from 1");
        return;
    }
    m_boxed = Render::Text::BoxShape{.width = static_cast<int>(numbers[0]), .rows = static_cast<int>(numbers[1])};
}

void MuText::ReadPrefix()
{
    const Rml::String columns = GetAttribute<Rml::String>("prefix-columns", "");
    const Rml::String color = GetAttribute<Rml::String>("prefix-color", "");
    const Rml::String clamp = GetAttribute<Rml::String>("clamp-y", "");
    const std::vector<float> numbers = NumbersOf(columns);
    m_prefixColumns = numbers.size() == 1 && numbers[0] >= 0.0f && numbers[0] == std::trunc(numbers[0])
                          ? static_cast<int>(numbers[0])
                          : 0;
    if (!columns.empty() && numbers.size() != 1)
    {
        WarnAboutAttribute(*this, "prefix-columns", columns, "a whole number of columns");
    }
    const std::optional<Render::PackedColor> packed = color.empty() ? std::nullopt : PackedColorOf(color);
    if (!color.empty() && !packed.has_value())
    {
        WarnAboutAttribute(*this, "prefix-color", color, "a dword in hex, 0xAABBGGRR");
    }
    m_prefixColor = packed.value_or(Render::PackedColor{});
    if (!clamp.empty() && clamp != "0" && clamp != "1")
    {
        WarnAboutAttribute(*this, "clamp-y", clamp, "0 or 1");
    }
    m_clampY = clamp == "1";
}
} // namespace Client::Gui
