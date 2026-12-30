#include "Gui/Season1/MuEdit.h"

#include "Core/PixelSize.h"
#include "Core/Utf8.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiUnits.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Gui/Season1/SkinEdit.h"
#include "Gui/Season1/SkinLetters.h"
#include "Render/CanvasTransform.h"
#include "Render/EditRows.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextLayout.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Box.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Unit.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>
#include <vector>

namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;

constexpr std::uint32_t ByteMask = 0xffu;
constexpr float MaxByte = 255.0f;
constexpr int BitsPerByte = 8;

// _ftol (0x69fd3c): toward 0.
int Truncate(double value)
{
    return static_cast<int>(value);
}

// rx and ry (0x5762ea8 and 0x5762eac): W / 640 and H / 480 as float. Without a screen, 1.
double RatioX(Core::PixelSize screen)
{
    return screen.width > 0 ? static_cast<double>(Render::RatioX(screen)) : 1.0;
}

double RatioY(Core::PixelSize screen)
{
    return screen.height > 0 ? static_cast<double>(Render::RatioY(screen)) : 1.0;
}

// A packed color as glColor.
Render::Color GlColorOf(Render::PackedColor color)
{
    const std::uint32_t abgr = Render::BitsOf(color);
    const auto channel = [abgr](int shift) { return static_cast<float>((abgr >> shift) & ByteMask) / MaxByte; };
    return Render::Color{.red = channel(0),
                         .green = channel(BitsPerByte),
                         .blue = channel(2 * BitsPerByte),
                         .alpha = channel(3 * BitsPerByte)};
}

// The field's box and the screen's ratios, as the draw reads them.
struct Field
{
    double ratioX = 1.0;
    double ratioY = 1.0;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    // The game's +0xac and +0xd0, and the rows of a multiline field.
    int rowHeight = 0;
    int visibleLines = 0;
    int lineCount = 0;

    [[nodiscard]] int Left() const
    {
        return Truncate(static_cast<double>(x) * ratioX);
    }
    [[nodiscard]] int Top() const
    {
        return Truncate(static_cast<double>(y) * ratioY);
    }
    // ftol(w · rx), the window the Windows EDIT paints in.
    [[nodiscard]] int Window() const
    {
        return Truncate(static_cast<double>(width) * ratioX);
    }
};

// The bytes before the character `position` of the text, which is how the document counts and not how EditRows.h does.
std::size_t BytesOf(std::string_view text, int position)
{
    return Core::Utf8OffsetOf(text, static_cast<std::size_t>(std::max(position, 0)));
}

// What the document shows of the field this draw: the columns in characters, and the selection in bytes of `text`.
struct Shown
{
    std::string_view text;
    bool masked = false;
    bool multiline = false;
    bool blackUnder = false;
    int firstColumn = 0;
    int caretRow = 0;
    int caretColumn = -1;
    std::size_t selectionStart = 0;
    std::size_t selectionEnd = 0;
    Render::PackedColor textColor{};
    Render::PackedColor backgroundColor{};
    // The font the game's DC measures an unmasked field in (and the caret's letter, masked or not).
    FontKind measureFont = FontKind::Normal;
};

std::optional<int> NumberIn(std::string_view text)
{
    int number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size())
        return std::nullopt;
    return number;
}

// The ported draw's quads in the field's pixels: the box, then the letters, by Render's EDIT arithmetic (the ported
// windows draw through it too).
class FieldPainter
{
public:
    FieldPainter(Render::Frame::TextCacheDrawer& drawer, Render::SpriteBatch& batch, const Field& field,
                 const Shown& shown)
        : m_drawer(drawer), m_batch(batch), m_field(field), m_shown(shown)
    {
    }

    void Paint() const
    {
        if (m_shown.blackUnder)
            Render::DrawEditBlackUnder(m_batch, m_field.x, m_field.y, m_field.width,
                                       static_cast<float>(m_field.rowHeight));
        if (m_shown.multiline)
            Rows();
        else
            SingleLine();
    }

private:
    [[nodiscard]] Render::EditField BitmapField() const
    {
        return Render::EditField{.multiline = m_shown.multiline ? 1 : 0,
                                 .width = static_cast<double>(m_field.width),
                                 .height = static_cast<double>(m_field.height),
                                 .visibleLines = m_field.visibleLines,
                                 .rowHeight = static_cast<double>(m_field.rowHeight)};
    }

    [[nodiscard]] Render::EditInk Ink() const
    {
        return Render::EditInk{
            .text = m_shown.textColor, .background = m_shown.backgroundColor, .measureFont = m_shown.measureFont};
    }

    void Box(Render::EditBitmapSize bitmap) const
    {
        Render::DrawEditBox(m_batch, m_field.Left(), m_field.Top(), bitmap, m_field.ratioX, m_field.ratioY,
                            GlColorOf(m_shown.backgroundColor));
    }

    // ES_AUTOHSCROLL: the text whole, from `firstColumn` on. With ES_PASSWORD, the text is measured in bold and the
    // caret in the normal font.
    void SingleLine() const
    {
        const FontKind measured = m_shown.masked ? FontKind::Bold : m_shown.measureFont;
        const int textWidth = m_drawer.Measure(measured, m_shown.text).width;
        const Render::EditBitmapSize bitmap =
            Render::BitmapOfTheEdit(BitmapField(), textWidth, 0, m_field.ratioX, m_field.ratioY);
        Box(bitmap);
        const std::size_t first = BytesOf(m_shown.text, m_shown.firstColumn);
        const Render::EditMarks marks{.caretOn = m_shown.caretColumn >= 0,
                                      .caret = Render::EditRelative(BytesOf(m_shown.text, m_shown.caretColumn), first),
                                      .selectionBegin = Render::EditRelative(m_shown.selectionStart, first),
                                      .selectionEnd = Render::EditRelative(m_shown.selectionEnd, first)};
        Render::DrawEditSingleLine(m_drawer, m_shown.text,
                                   Render::EditSingleLine{.area = {m_field.Left(), m_field.Top(), bitmap.width},
                                                          .window = m_field.Window(),
                                                          .textWidth = textWidth,
                                                          .textFont = measured,
                                                          .first = first,
                                                          .marks = marks,
                                                          .ink = Ink()});
    }

    // The rows in view, each as tall as the "Q" the game measured, with the caret in its row. With fewer rows than
    // fit (+0xd0), the bitmap is as tall as they are.
    void Rows() const
    {
        const std::vector<std::string_view> rows = Render::EditRowsOf(m_shown.text);
        const Render::EditBitmapSize bitmap =
            Render::BitmapOfTheEdit(BitmapField(), 0, m_field.lineCount, m_field.ratioX, m_field.ratioY);
        Box(bitmap);
        std::size_t rowStart = 0;
        for (std::size_t at = 0; at < rows.size(); ++at)
        {
            Row(rows[at], at, rowStart, bitmap.width);
            rowStart += rows[at].size() + 1;
        }
    }

    void Row(std::string_view row, std::size_t at, std::size_t rowStart, int width) const
    {
        const bool caretRow = static_cast<int>(at) == m_shown.caretRow && m_shown.caretColumn >= 0;
        const Render::EditMarks marks{.caretOn = caretRow,
                                      .caret = BytesOf(row, m_shown.caretColumn),
                                      .selectionBegin = Render::EditRelative(m_shown.selectionStart, rowStart),
                                      .selectionEnd = Render::EditRelative(m_shown.selectionEnd, rowStart)};
        Render::DrawEditRow(m_drawer, row,
                            Render::EditRow{.area = {m_field.Left(), m_field.Top(), width},
                                            .index = static_cast<int>(at),
                                            .rowHeight = static_cast<double>(m_field.rowHeight),
                                            .marks = marks,
                                            .ink = Ink()});
    }

    Render::Frame::TextCacheDrawer& m_drawer;
    Render::SpriteBatch& m_batch;
    const Field& m_field;
    const Shown& m_shown;
};
} // namespace

MuEdit::MuEdit(const Rml::String& tagName) : Rml::Element(tagName) {}

int MuEdit::NumberAttribute(const char* name, int fallback) const
{
    const Rml::String text = GetAttribute<Rml::String>(name, "");
    if (text.empty())
        return fallback;
    const std::optional<int> number = NumberIn(text);
    if (!number.has_value())
    {
        WarnAboutAttribute(*this, name, text, "a whole number");
        return fallback;
    }
    return *number;
}

bool MuEdit::FlagAttribute(const char* name) const
{
    // A bound bool reads as 1 or true; the attribute without a value, present, is on.
    const Rml::Variant* value = GetAttribute(name);
    if (value == nullptr)
        return false;
    const Rml::String text = GetAttribute<Rml::String>(name, "");
    return text.empty() || (text != "0" && text != "false");
}

void MuEdit::ReadColors()
{
    const Rml::String text = GetAttribute<Rml::String>("text-color", "");
    const Rml::String background = GetAttribute<Rml::String>("background", "");
    const std::optional<Render::PackedColor> textColor = text.empty() ? std::nullopt : PackedColorOf(text);
    const std::optional<Render::PackedColor> backgroundColor =
        background.empty() ? std::nullopt : PackedColorOf(background);
    if (!text.empty() && !textColor.has_value())
        WarnAboutAttribute(*this, "text-color", text, "a dword in hex, 0xAABBGGRR");
    if (!background.empty() && !backgroundColor.has_value())
        WarnAboutAttribute(*this, "background", background, "a dword in hex, 0xAABBGGRR");
    m_textColor = textColor.value_or(Render::PackedColor{0xffffffffu});
    m_backgroundColor = backgroundColor.value_or(Render::PackedColor{0xff000000u});
}

void MuEdit::ReadAttributes(const Rml::ElementAttributes& changed)
{
    if (Changed(changed, "text"))
        m_text = GetAttribute<Rml::String>("text", "");
    if (Changed(changed, "masked"))
        m_masked = FlagAttribute("masked");
    if (Changed(changed, "multiline"))
        m_multiline = FlagAttribute("multiline");
    if (Changed(changed, "black-under"))
        m_blackUnder = FlagAttribute("black-under");
    if (Changed(changed, "first-column"))
        m_firstColumn = NumberAttribute("first-column", 0);
    if (Changed(changed, "caret-row"))
        m_caretRow = NumberAttribute("caret-row", 0);
    if (Changed(changed, "caret-column"))
        m_caretColumn = NumberAttribute("caret-column", -1);
    if (Changed(changed, "caret-place"))
        m_caretPlace = NumberAttribute("caret-place", -1);
    if (Changed(changed, "selection-start"))
        m_selectionStart = NumberAttribute("selection-start", 0);
    if (Changed(changed, "selection-end"))
        m_selectionEnd = NumberAttribute("selection-end", 0);
    if (Changed(changed, "row-height"))
        m_rowHeight = NumberAttribute("row-height", 0);
    if (Changed(changed, "visible-lines"))
        m_visibleLines = NumberAttribute("visible-lines", 0);
    if (Changed(changed, "line-count"))
        m_lineCount = NumberAttribute("line-count", 0);
    if (Changed(changed, "text-color") || Changed(changed, "background"))
        ReadColors();
    if (Changed(changed, "measure-font"))
        ReadMeasureFont();
    if (Changed(changed, "letters"))
        m_letters = ShareOf(*this, "letters", 0.0f);
}

void MuEdit::ReadMeasureFont()
{
    const Rml::String font = GetAttribute<Rml::String>("measure-font", "normal");
    const std::optional<FontKind> named = FontNamed(font);
    if (!named.has_value())
        WarnAboutAttribute(*this, "measure-font", font, "normal, bold, bigbold, other12 or credits");
    m_measureFont = named.value_or(FontKind::Normal);
}

void MuEdit::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    ReadAttributes(changed);
}

void MuEdit::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr)
        return;
    Season1Services& season1 = context->Season1();
    const Render::GuiBlend blend = BlendOf(*this, season1);
    Render::Text::TextCache* cache = season1.Text(blend);
    if (cache == nullptr)
    {
        season1.WarnOnce("mu-edit: no fonts are open, no text is drawn");
        return;
    }
    const Render::CanvasTransform canvas = CanvasOf(*this, *context);
    m_batch.Begin(canvas.screen);
    m_batch.SetCanvas(canvas);
    if (m_letters > 0.0f)
    {
        DrawInLetters(season1, m_drawer.On(*cache, m_batch, season1), canvas.magnification);
        return;
    }
    SetBatchBlend(m_batch, blend);
    Paint(m_drawer.On(*cache, m_batch, season1), context->Units() == GuiUnits::AreaPixels);
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}

void MuEdit::DrawInLetters(Season1Services& season1, Render::Frame::TextCacheDrawer& game, float magnification)
{
    Rml::RenderManager* render = GetRenderManager();
    if (render == nullptr)
        return;
    const bool keepsItsRows = m_multiline && m_rowHeight > 0;
    const int rows = keepsItsRows ? m_rowHeight : game.Measure(FontKind::Normal, "0").height;
    const float rowHeight = std::round(static_cast<float>(rows) * magnification);
    const Rml::ComputedValues& style = GetComputedValues();
    const Rml::Property* caret = GetProperty(Rml::PropertyId::CaretColor);
    const bool caretHasItsColor = caret != nullptr && caret->unit == Rml::Unit::COLOUR;
    const Rml::Vector2f corner = GetAbsoluteOffset(Rml::BoxArea::Content);
    const bool drawn =
        m_field.Render(*render, {std::round(corner.x), std::round(corner.y)},
                       SkinEdit::Shown{.text = m_text,
                                       .multiline = m_multiline,
                                       .firstColumn = m_firstColumn,
                                       .caretPlace = m_caretPlace,
                                       .caretRow = m_caretRow,
                                       .caretColumn = m_caretColumn,
                                       .selectionStart = m_selectionStart,
                                       .selectionEnd = m_selectionEnd,
                                       .width = static_cast<int>(std::lround(GetBox().GetSize().x)),
                                       .rowHeight = rowHeight,
                                       .family = SkinFamilyOf(*this),
                                       .style = style.font_style(),
                                       .weight = style.font_weight(),
                                       .em = std::max(1, static_cast<int>(std::lround(rowHeight * m_letters))),
                                       .color = style.color(),
                                       .caretColor = caretHasItsColor ? caret->Get<Rml::Colourb>() : style.color(),
                                       .opacity = style.opacity()});
    if (!drawn)
        season1.WarnOnce("mu-edit: letters without a font (font-family), the field is not drawn");
}

void MuEdit::Paint(Render::Frame::TextCacheDrawer& drawer, bool inAreaPixels)
{
    // The area the canvas lays the reference out on, which the ported windows measure against.
    const Core::PixelSize area = m_batch.Screen();
    float x = Reference(*this, Rml::PropertyId::Left);
    float y = Reference(*this, Rml::PropertyId::Top);
    if (inAreaPixels)
    {
        // The new UI's windows give the field's corner in area pixels and the game takes it to the 640 x 480 design
        // (PlaceTheEdit); the size stays the EDIT's own, in the design.
        x = static_cast<float>(Render::Text::DesignX(static_cast<int>(std::lround(x)), area));
        y = static_cast<float>(Render::Text::DesignY(static_cast<int>(std::lround(y)), area));
    }
    const Field field{.ratioX = RatioX(area),
                      .ratioY = RatioY(area),
                      .x = x,
                      .y = y,
                      .width = Reference(*this, Rml::PropertyId::Width, false),
                      .height = Reference(*this, Rml::PropertyId::Height, false),
                      .rowHeight = m_rowHeight,
                      .visibleLines = m_visibleLines,
                      .lineCount = m_lineCount};
    const Shown shown{.text = m_text,
                      .masked = m_masked,
                      .multiline = m_multiline,
                      .blackUnder = m_blackUnder,
                      .firstColumn = m_firstColumn,
                      .caretRow = m_caretRow,
                      .caretColumn = m_caretColumn,
                      .selectionStart = BytesOf(m_text, m_selectionStart),
                      .selectionEnd = BytesOf(m_text, m_selectionEnd),
                      .textColor = m_textColor,
                      .backgroundColor = m_backgroundColor,
                      .measureFont = m_measureFont};
    FieldPainter(drawer, m_batch, field, shown).Paint();
}
} // namespace Client::Gui
