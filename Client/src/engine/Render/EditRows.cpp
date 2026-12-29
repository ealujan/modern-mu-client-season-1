#include "Render/EditRows.h"

#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

namespace Client::Render
{
namespace
{
using Math::F32;
using Text::FontKind;
using Text::TextColors;

// 0x468320: the selection's background is 0xff969696 and the caret's pixels 0xffc8c8c8.
constexpr PackedColor SelectionBackground{0xff969696u};
constexpr PackedColor CaretColor{0xffc8c8c8u};

// _ftol (0x69fd3c): toward 0.
int Truncate(double value)
{
    return static_cast<int>(value);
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

// The row's text in the ink's colors by spans of columns, leaving the caret's column out for the caret to draw.
class RowPainter
{
public:
    RowPainter(Frame::ITextDrawer& drawer, const EditInk& ink, std::string_view row, const RowLayout& layout)
        : m_drawer(drawer), m_ink(ink), m_row(row), m_layout(layout)
    {
    }

    void Paint(const EditMarks& marks) const
    {
        if (marks.selectionBegin < marks.selectionEnd)
            Selection(marks.selectionBegin, marks.selectionEnd);
        else
            Span(0, m_layout.visibleColumns, TextColors{.text = m_ink.text});
        // 0x468320 changes the ink pixels' color to the background and the others' to c8.
        if (m_layout.caretVisible)
            Columns(m_layout.caretTextColumn, 1, TextColors{.text = m_ink.background, .background = CaretColor});
    }

private:
    void Columns(int firstColumn, int columns, TextColors colors) const
    {
        if (columns <= 0)
            return;
        m_drawer.DrawColumnsAtPixels(m_layout.pixelLeft + EditTextMargin + firstColumn, m_layout.pixelTop, m_row,
                                     Text::TextStyle{.font = FontKind::Normal, .colors = colors}, firstColumn, columns);
    }

    // The span, without the caret's column when it shows.
    void Span(int firstColumn, int columns, TextColors colors) const
    {
        if (!m_layout.caretVisible || m_layout.caretTextColumn < firstColumn ||
            m_layout.caretTextColumn >= firstColumn + columns)
        {
            Columns(firstColumn, columns, colors);
            return;
        }
        const int beforeCaret = m_layout.caretTextColumn - firstColumn;
        Columns(firstColumn, beforeCaret, colors);
        Columns(m_layout.caretTextColumn + 1, columns - beforeCaret - 1, colors);
    }

    // From `firstByte` to `lastByte` of the row.
    void Selection(std::size_t firstByte, std::size_t lastByte) const
    {
        const int start = m_drawer.Measure(m_ink.measureFont, m_row.substr(0, firstByte)).width;
        const int end = m_drawer.Measure(m_ink.measureFont, m_row.substr(0, lastByte)).width;
        const int selectionBegin = std::clamp(start, 0, m_layout.visibleColumns);
        const int selectionEnd = std::clamp(end, selectionBegin, m_layout.visibleColumns);
        Span(0, selectionBegin, TextColors{.text = m_ink.text});
        Span(selectionBegin, selectionEnd - selectionBegin,
             TextColors{.text = m_ink.text, .background = SelectionBackground});
        Span(selectionEnd, m_layout.visibleColumns - selectionEnd, TextColors{.text = m_ink.text});
    }

    Frame::ITextDrawer& m_drawer;
    const EditInk& m_ink;
    std::string_view m_row;
    const RowLayout& m_layout;
};

// The caret's column (GetCaretPos): after the letters before it, in the font the DC has.
void PlaceCaret(RowLayout& layout, Frame::ITextDrawer& drawer, std::string_view row, const EditMarks& marks,
                const EditInk& ink, int bitmapWidth)
{
    const int cursorWidth = drawer.Measure(ink.measureFont, row.substr(0, marks.caret)).width;
    const int caretColumn = EditTextMargin + cursorWidth + EditCaretGap;
    layout.caretTextColumn = caretColumn - EditTextMargin;
    layout.caretVisible = marks.caretOn && caretColumn < bitmapWidth;
}

EditMarks ClampedTo(EditMarks marks, std::size_t size)
{
    marks.caret = std::min(marks.caret, size);
    marks.selectionBegin = std::min(marks.selectionBegin, size);
    marks.selectionEnd = std::min(marks.selectionEnd, size);
    return marks;
}
} // namespace

EditBitmapSize BitmapOfTheEdit(const EditField& field, int textWidth, int lineCount, double rx, double ry)
{
    if (field.multiline == 0)
    {
        // The width, ftol(+0xa8 + 1.5 + cx), up to ftol(w · rx); the height, ftol(h · ry).
        int width = Truncate(EditCaretWidth + EditBoxSlack + static_cast<double>(textWidth));
        const double edge = field.width * rx;
        if (static_cast<double>(width) > edge)
            width = Truncate(edge);
        return {width, Truncate(field.height * ry)};
    }
    // With +0xc4, the whole width (ftol(w · rx), in one or two textures); with 1 and fewer rows than +0xd0, ftol(rows ·
    // +0xac) high, and otherwise ftol(h · ry).
    const int width = Truncate(field.width * rx);
    if (field.multiline == 1 && lineCount < field.visibleLines)
        return {width, Truncate(static_cast<double>(lineCount) * field.rowHeight)};
    return {width, Truncate(field.height * ry)};
}

void DrawEditBlackUnder(SpriteBatch& sprites, float x, float y, float width, float rowHeight)
{
    sprites.SetColor(Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f});
    sprites.ColorQuad(x, y, width, rowHeight);
    sprites.SetColor(Color{});
    sprites.EnableTexture();
}

void DrawEditBox(SpriteBatch& sprites, int left, int top, EditBitmapSize size, double rx, double ry, Color background)
{
    sprites.SetColor(background);
    sprites.ColorQuad(F32(static_cast<double>(left) / rx), F32(static_cast<double>(top) / ry),
                      F32(static_cast<double>(size.width) / rx), F32(static_cast<double>(size.height) / ry));
    sprites.SetColor(Color{});
    sprites.EnableTexture();
}

void DrawEditSingleLine(Frame::ITextDrawer& drawer, std::string_view text, const EditSingleLine& line)
{
    const std::size_t first = std::min(line.first, text.size());
    const std::string_view shown = text.substr(first);
    const int shownWidth = first == 0 ? line.textWidth : drawer.Measure(line.textFont, shown).width;
    const int textRight = std::min(line.area.width, line.window - EditRightMargin);
    RowLayout layout{.pixelLeft = line.area.left,
                     .pixelTop = line.area.top,
                     .visibleColumns = std::min(shownWidth, std::max(textRight - EditTextMargin, 0))};
    const EditMarks marks = ClampedTo(line.marks, shown.size());
    PlaceCaret(layout, drawer, shown, marks, line.ink, line.area.width);
    RowPainter(drawer, line.ink, shown, layout).Paint(marks);
}

void DrawEditRow(Frame::ITextDrawer& drawer, std::string_view row, const EditRow& place)
{
    const int rowWidth = drawer.Measure(place.ink.measureFont, row).width;
    RowLayout layout{.pixelLeft = place.area.left,
                     .pixelTop = place.area.top + Truncate(static_cast<double>(place.index) * place.rowHeight),
                     .visibleColumns = std::min(rowWidth, std::max(place.area.width - EditTextMargin, 0))};
    const EditMarks marks = ClampedTo(place.marks, row.size());
    PlaceCaret(layout, drawer, row, marks, place.ink, place.area.width);
    RowPainter(drawer, place.ink, row, layout).Paint(marks);
}

std::vector<std::string_view> EditRowsOf(std::string_view text)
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
} // namespace Client::Render
