#include "Gui/Season1/MuEdit.h"

#include "Core/PixelSize.h"
#include "Gui/GuiContext.h"
#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Gui/Season1/Season1Attributes.h"
#include "Gui/Season1/Season1Services.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <charconv>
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
using Math::F32;
using Render::Text::FontKind;
using Render::Text::TextColors;

// 0x468320: the caret 1.5 wide without IME (+0xa8, 0x3fc00000) and the bitmap box 1.5 wider than the text and the
// caret (0x6b8b94); the caret's height, that of "Q" (0x6c7af4).
constexpr double CaretWidth = 1.5;
constexpr double BoxSlack = 1.5;
constexpr std::string_view CaretSample = "Q";
// What the Windows EDIT leaves before the text and after it (observed on XP, 11-edit-win32.md), and the caret's column
// after its letters (GetCaretPos).
constexpr int TextMargin = 3;
constexpr int RightMargin = 2;
constexpr int CaretGap = 1;
constexpr Render::PackedColor SelectionBackground{0xff969696u};
constexpr Render::PackedColor CaretColor{0xffc8c8c8u};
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

// Where a row's letters go and what shows: its pixel place, the columns that fit, and the caret's column in them.
struct RowLayout
{
    int pixelLeft = 0;
    int pixelTop = 0;
    int visibleColumns = 0;
    int caretTextColumn = 0;
    bool caretVisible = false;
};

// OldDraw::DrawTheOldEdit's letters: the row's text in `colors` by spans of columns, leaving the caret's column out
// for the caret to draw.
class RowPainter
{
public:
    RowPainter(Render::Frame::TextCacheDrawer& drawer, Render::PackedColor text, Render::PackedColor background)
        : m_drawer(drawer), m_text(text), m_background(background)
    {
    }

    // The row, with its selection from `selectionBegin` to `selectionEnd` (bytes of `row`; none if equal), and the
    // caret.
    void Row(std::string_view row, const RowLayout& layout, std::size_t selectionBegin, std::size_t selectionEnd) const
    {
        if (selectionBegin < selectionEnd)
            Selection(row, layout, selectionBegin, selectionEnd);
        else
            Span(row, layout, 0, layout.visibleColumns, TextColors{.text = m_text});
        if (layout.caretVisible)
            Columns(row, layout, layout.caretTextColumn, 1, TextColors{.text = m_background, .background = CaretColor});
    }

private:
    void Columns(std::string_view row, const RowLayout& layout, int firstColumn, int columns, TextColors colors) const
    {
        if (columns <= 0)
            return;
        m_drawer.DrawColumnsAtPixels(layout.pixelLeft + TextMargin + firstColumn, layout.pixelTop, row,
                                     Render::Text::TextStyle{.font = FontKind::Normal, .colors = colors}, firstColumn,
                                     columns);
    }

    // The span, without the caret's column when it shows.
    void Span(std::string_view row, const RowLayout& layout, int firstColumn, int columns, TextColors colors) const
    {
        if (!layout.caretVisible || layout.caretTextColumn < firstColumn ||
            layout.caretTextColumn >= firstColumn + columns)
        {
            Columns(row, layout, firstColumn, columns, colors);
            return;
        }
        const int beforeCaret = layout.caretTextColumn - firstColumn;
        Columns(row, layout, firstColumn, beforeCaret, colors);
        Columns(row, layout, layout.caretTextColumn + 1, columns - beforeCaret - 1, colors);
    }

    void Selection(std::string_view row, const RowLayout& layout, std::size_t firstByte, std::size_t lastByte) const
    {
        const int start = m_drawer.Measure(FontKind::Normal, row.substr(0, firstByte)).width;
        const int end = m_drawer.Measure(FontKind::Normal, row.substr(0, lastByte)).width;
        const int selectionBegin = std::clamp(start, 0, layout.visibleColumns);
        const int selectionEnd = std::clamp(end, selectionBegin, layout.visibleColumns);
        Span(row, layout, 0, selectionBegin, TextColors{.text = m_text});
        Span(row, layout, selectionBegin, selectionEnd - selectionBegin,
             TextColors{.text = m_text, .background = SelectionBackground});
        Span(row, layout, selectionEnd, layout.visibleColumns - selectionEnd, TextColors{.text = m_text});
    }

    Render::Frame::TextCacheDrawer& m_drawer;
    Render::PackedColor m_text;
    Render::PackedColor m_background;
};

// The field's box and the screen's ratios, as the draw reads them.
struct Field
{
    double ratioX = 1.0;
    double ratioY = 1.0;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    int caretHeight = 0;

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

// The characters of a row as the draw shows from `first`: its bytes from there. A position before it is its first.
std::size_t Relative(std::size_t offset, std::size_t first)
{
    return offset > first ? offset - first : std::size_t{0};
}

std::vector<std::string_view> RowsOf(std::string_view text)
{
    std::vector<std::string_view> rows;
    std::size_t from = 0;
    while (true)
    {
        const std::size_t end = text.find('\n', from);
        if (end == std::string_view::npos)
        {
            rows.push_back(text.substr(from));
            return rows;
        }
        rows.push_back(text.substr(from, end - from));
        from = end + 1;
    }
}

std::optional<int> NumberIn(std::string_view text)
{
    int number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size())
        return std::nullopt;
    return number;
}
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
        m_text = Windows1252Of(*this, GetAttribute<Rml::String>("text", ""));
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
    if (Changed(changed, "selection-start"))
        m_selectionStart = NumberAttribute("selection-start", 0);
    if (Changed(changed, "selection-end"))
        m_selectionEnd = NumberAttribute("selection-end", 0);
    if (Changed(changed, "text-color") || Changed(changed, "background"))
        ReadColors();
}

void MuEdit::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    ReadAttributes(changed);
}

void MuEdit::OnRender()
{
    const GuiContext* context = GuiContextOf(*this);
    if (context == nullptr || !m_text.has_value())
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
    SetBatchBlend(m_batch, blend);
    Paint(m_drawer.On(*cache, m_batch, season1.Log()));
    m_geometry.Render(*this, m_batch.Vertices(), m_batch.Commands(), context->Canvas(), blend);
}
} // namespace Client::Gui

namespace Client::Gui
{
namespace
{
// What the document shows of the field this draw.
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
};

// The ported draw's quads in the field's pixels: the box, then the letters.
class FieldPainter
{
public:
    FieldPainter(Render::Frame::TextCacheDrawer& drawer, Render::SpriteBatch& batch, const Field& field,
                 const Shown& shown)
        : m_drawer(drawer), m_batch(batch), m_field(field), m_shown(shown),
          m_rows(drawer, shown.textColor, shown.backgroundColor)
    {
    }

    void Paint() const
    {
        // 0x468477: the EDIT's +0x4c & 8, the black before (glColor3f(0, 0, 0)).
        if (m_shown.blackUnder)
        {
            m_batch.SetColor(Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f});
            m_batch.ColorQuad(m_field.x, m_field.y, m_field.width, static_cast<float>(m_field.caretHeight));
            WhiteWithTexture();
        }
        if (m_shown.multiline)
            Rows();
        else
            SingleLine();
    }

private:
    void WhiteWithTexture() const
    {
        m_batch.SetColor(Render::Color{});
        m_batch.EnableTexture();
    }

    // 0x4688d8..0x468915: the box in `background`, at (ftol(x · rx), ftol(y · ry)) and the bitmap's size, in pixels.
    void Box(int width, int height) const
    {
        m_batch.SetColor(GlColorOf(m_shown.backgroundColor));
        m_batch.ColorQuad(F32(static_cast<double>(m_field.Left()) / m_field.ratioX),
                          F32(static_cast<double>(m_field.Top()) / m_field.ratioY),
                          F32(static_cast<double>(width) / m_field.ratioX),
                          F32(static_cast<double>(height) / m_field.ratioY));
        WhiteWithTexture();
    }

    [[nodiscard]] int WidthOf(std::string_view text, FontKind font) const
    {
        return m_drawer.Measure(font, text).width;
    }

    // 0x4685ee..0x468622: the bitmap's width, ftol(+0xa8 + 1.5 + cx), up to ftol(w · rx).
    [[nodiscard]] int SingleLineWidth(int textWidth) const
    {
        const int width = Truncate(CaretWidth + BoxSlack + static_cast<double>(textWidth));
        const double edge = static_cast<double>(m_field.width) * m_field.ratioX;
        return static_cast<double>(width) > edge ? Truncate(edge) : width;
    }

    // ES_AUTOHSCROLL: what the Windows EDIT paints starts at its first byte in view and ends at its right margin
    // (*inferred*, P-C181); the bitmap's width is still the whole text's. With ES_PASSWORD, the text is measured in
    // bold and the caret in the normal font.
    void SingleLine() const
    {
        const FontKind measured = m_shown.masked ? FontKind::Bold : FontKind::Normal;
        const int width = SingleLineWidth(WidthOf(m_shown.text, measured));
        Box(width, Truncate(static_cast<double>(m_field.height) * m_field.ratioY));
        const std::size_t first =
            std::min(static_cast<std::size_t>(std::max(m_shown.firstColumn, 0)), m_shown.text.size());
        const std::string_view shown = m_shown.text.substr(first);
        const int shownWidth = first == 0 ? WidthOf(m_shown.text, measured) : WidthOf(shown, measured);
        const int textRight = std::min(width, m_field.Window() - RightMargin);
        RowLayout layout{.pixelLeft = m_field.Left(),
                         .pixelTop = m_field.Top(),
                         .visibleColumns = std::min(shownWidth, std::max(textRight - TextMargin, 0))};
        PlaceCaret(layout, shown, Relative(static_cast<std::size_t>(std::max(m_shown.caretColumn, 0)), first), width,
                   m_shown.caretColumn >= 0);
        m_rows.Row(shown, layout, Relative(m_shown.selectionStart, first), Relative(m_shown.selectionEnd, first));
    }

    // The caret's column (GetCaretPos): after the letters before it, in the normal font.
    void PlaceCaret(RowLayout& layout, std::string_view row, std::size_t caretByte, int width, bool caretOn) const
    {
        const int cursorWidth = WidthOf(row.substr(0, caretByte), FontKind::Normal);
        const int caretColumn = TextMargin + cursorWidth + CaretGap;
        layout.caretTextColumn = caretColumn - TextMargin;
        layout.caretVisible = caretOn && caretColumn < width;
    }

    // What the multiline Windows EDIT paints: the rows, each as tall as "Q" (*inferred*, P-C217), with the single-line
    // one's margin and caret (the caret's column in the caret's row). With fewer rows than fit, the bitmap is as tall
    // as they are (0x468638..0x468687).
    void Rows() const
    {
        const std::vector<std::string_view> rows = RowsOf(m_shown.text);
        const auto lineHeight = static_cast<double>(m_field.caretHeight);
        const double fit =
            lineHeight != 0.0
                ? static_cast<double>(Truncate(static_cast<double>(m_field.height) * m_field.ratioY / lineHeight))
                : 0.0;
        const int width = Truncate(static_cast<double>(m_field.width) * m_field.ratioX);
        const int height = static_cast<double>(rows.size()) < fit
                               ? Truncate(static_cast<double>(rows.size()) * lineHeight)
                               : Truncate(static_cast<double>(m_field.height) * m_field.ratioY);
        Box(width, height);
        std::size_t rowStart = 0;
        for (std::size_t at = 0; at < rows.size(); ++at)
        {
            Row(rows[at], at, rowStart, width);
            rowStart += rows[at].size() + 1;
        }
    }

    void Row(std::string_view row, std::size_t at, std::size_t rowStart, int width) const
    {
        const int top = m_field.Top() + Truncate(static_cast<double>(at) * static_cast<double>(m_field.caretHeight));
        RowLayout layout{.pixelLeft = m_field.Left(),
                         .pixelTop = top,
                         .visibleColumns = std::min(WidthOf(row, FontKind::Normal), std::max(width - TextMargin, 0))};
        const bool caretRow = static_cast<int>(at) == m_shown.caretRow;
        PlaceCaret(layout, row, static_cast<std::size_t>(std::max(m_shown.caretColumn, 0)), width,
                   caretRow && m_shown.caretColumn >= 0);
        const auto within = [&](std::size_t offset) { return std::min(Relative(offset, rowStart), row.size()); };
        m_rows.Row(row, layout, within(m_shown.selectionStart), within(m_shown.selectionEnd));
    }

    Render::Frame::TextCacheDrawer& m_drawer;
    Render::SpriteBatch& m_batch;
    const Field& m_field;
    const Shown& m_shown;
    RowPainter m_rows;
};
} // namespace

void MuEdit::Paint(Render::Frame::TextCacheDrawer& drawer)
{
    // The area the canvas lays the reference out on, which the ported windows measure against.
    const Core::PixelSize area = m_batch.Screen();
    const Field field{.ratioX = RatioX(area),
                      .ratioY = RatioY(area),
                      .x = Reference(*this, Rml::PropertyId::Left),
                      .y = Reference(*this, Rml::PropertyId::Top),
                      .width = Reference(*this, Rml::PropertyId::Width, false),
                      .height = Reference(*this, Rml::PropertyId::Height, false),
                      // 0x468444: GetTextExtentPointA of "Q", in pixels.
                      .caretHeight = drawer.Measure(FontKind::Normal, CaretSample).height};
    const Shown shown{.text = *m_text,
                      .masked = m_masked,
                      .multiline = m_multiline,
                      .blackUnder = m_blackUnder,
                      .firstColumn = m_firstColumn,
                      .caretRow = m_caretRow,
                      .caretColumn = m_caretColumn,
                      .selectionStart = static_cast<std::size_t>(std::max(m_selectionStart, 0)),
                      .selectionEnd = static_cast<std::size_t>(std::max(m_selectionEnd, 0)),
                      .textColor = m_textColor,
                      .backgroundColor = m_backgroundColor};
    FieldPainter(drawer, m_batch, field, shown).Paint();
}
} // namespace Client::Gui
