#include "Ui/EditView.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/TextField.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Ui
{
namespace
{
using OldDraw::RatioX;
using OldDraw::RatioY;
using OldDraw::ToFloat;
using OldDraw::Truncate;

// 0x468320: the caret 1.5 wide without IME (+0xa8, 0x3fc00000) and the bitmap box 1.5 wider than the text and the
// caret (0x6b8b94); the caret's height, that of "Q" (0x6c7af4); on with the remainder mod 24 below 12.
constexpr double CaretWidth = 1.5;
constexpr double BoxSlack = 1.5;
constexpr std::string_view CaretSample = "Q";
constexpr std::int32_t BlinkPeriod = 0x18;
constexpr std::int32_t BlinkOn = 0xc;
// The EDIT's +0x4c & 8 (the subclass's filter, which with 8 does not filter): the black before (glColor3f(0, 0, 0)).
constexpr std::int32_t EditBlackFlag = 0x8;

// 0x468550..0x4685ec: the text's cx in the DC with whatever font it has; with ES_PASSWORD (+0xb0,
// TextField::Masked), that of as many '*' as bytes in bold (SelectObject with 0x5763558), and the DC is left with
// the normal one (0x5763554). The EDIT paints with its font (WinMain's normal one) and one '*' per byte
// (*inferred*: the ES_PASSWORD character of an EDIT without the comctl32 6 manifest), and its caret ends up at the
// end of that.
std::int32_t MeasureTheEditText(const OldWindowDrawContext& context, const OldEdit& edit, const std::string& text)
{
    if (!edit.text.Masked())
        return context.text.Measure(context.dcFont, text).width;
    const std::int32_t width = context.text.Measure(Render::Text::FontKind::Bold, text).width;
    context.dcFont = Render::Text::FontKind::Normal;
    return width;
}

// The rows the bitmap shows from the first in view: the whole ones that fit its height, each as tall as "Q"
// (*inferred*, P-C217).
std::vector<std::string_view> RowsInView(const OldEdit& edit, const std::vector<std::string_view>& lines,
                                         std::int32_t height)
{
    std::vector<std::string_view> rows;
    const auto lineHeight = static_cast<double>(edit.caretHeight);
    const auto lineCount = static_cast<std::int32_t>(lines.size());
    for (std::int32_t at = edit.firstLine, row = 0; at < lineCount; ++at, ++row)
    {
        if (static_cast<double>(row + 1) * lineHeight > static_cast<double>(height))
            break;
        rows.push_back(lines[static_cast<std::size_t>(at)]);
    }
    return rows;
}

std::size_t StartOf(const OldEdit& edit, std::string_view row)
{
    return static_cast<std::size_t>(row.data() - edit.text.Value().data());
}

// Where the field's byte `offset` stands in the rows joined by '\n': in a row from its start up to one past its end
// (the break, for a row that has another after it), so that each row's own clamp finds what it found in the field.
int JoinedOffsetOf(const OldEdit& edit, const std::vector<std::string_view>& rows, std::size_t offset)
{
    std::size_t mapped = 0;
    std::size_t joined = 0;
    for (std::size_t at = 0; at < rows.size(); ++at)
    {
        const std::size_t start = StartOf(edit, rows[at]);
        if (offset < start)
            break;
        const std::size_t reach = rows[at].size() + (at + 1 < rows.size() ? 1 : 0);
        mapped = joined + std::min(offset - start, reach);
        joined += rows[at].size() + 1;
    }
    return static_cast<int>(mapped);
}

std::string JoinedRows(const std::vector<std::string_view>& rows)
{
    std::string joined;
    for (std::size_t at = 0; at < rows.size(); ++at)
    {
        if (at != 0)
            joined += '\n';
        joined += rows[at];
    }
    return joined;
}

void ViewOfTheRows(EditView& view, const OldEdit& edit, const std::vector<std::string_view>& lines,
                   std::int32_t caretLine, std::int32_t height, bool caretOn)
{
    const std::vector<std::string_view> rows = RowsInView(edit, lines, height);
    view.text = Core::DecodeWindows1252(JoinedRows(rows));
    view.caretRow = caretLine - edit.firstLine;
    const bool caretInView = view.caretRow >= 0 && static_cast<std::size_t>(view.caretRow) < rows.size();
    if (caretOn && caretInView)
    {
        const std::string_view row = rows[static_cast<std::size_t>(view.caretRow)];
        const std::size_t start = StartOf(edit, row);
        const std::size_t cursor = edit.text.Cursor();
        view.caretColumn = static_cast<int>(std::min(cursor > start ? cursor - start : std::size_t{0}, row.size()));
    }
    view.selectionStart = JoinedOffsetOf(edit, rows, edit.text.SelectionBegin());
    view.selectionEnd = JoinedOffsetOf(edit, rows, edit.text.SelectionEnd());
}

void ViewOfTheSingleLine(EditView& view, const OldEdit& edit, const std::string& shown, bool caretOn)
{
    view.text = Core::DecodeWindows1252(shown);
    view.firstColumn = static_cast<int>(edit.text.FirstShown());
    if (caretOn)
        view.caretColumn = static_cast<int>(edit.text.Cursor());
    view.selectionStart = static_cast<int>(edit.text.SelectionBegin());
    view.selectionEnd = static_cast<int>(edit.text.SelectionEnd());
}
} // namespace

std::pair<std::int32_t, std::int32_t> EditBitmapOf(const OldEdit& edit, std::int32_t textWidth, std::int32_t lineCount,
                                                   double rx, double ry)
{
    const OldWindowBase& base = edit.base;
    if (edit.multiline == 0)
    {
        // 0x4685ee..0x468622: the bitmap's width, ftol(+0xa8 + 1.5 + cx), up to ftol(w · rx); the height, ftol(h · ry).
        std::int32_t width = Truncate(CaretWidth + BoxSlack + static_cast<double>(textWidth));
        const double edge = static_cast<double>(base.width) * rx;
        if (static_cast<double>(width) > edge)
            width = Truncate(edge);
        return {width, Truncate(static_cast<double>(base.height) * ry)};
    }
    // 0x468638..0x468687: with +0xc4, the whole width (ftol(w · rx), in one or two textures); with 1 and fewer rows
    // than +0xd0, ftol(rows · +0xac) high, and otherwise ftol(h · ry).
    const std::int32_t width = Truncate(static_cast<double>(base.width) * rx);
    if (edit.multiline == 1 && lineCount < edit.visibleLines)
        return {width, Truncate(static_cast<double>(lineCount) * static_cast<double>(edit.caretHeight))};
    return {width, Truncate(static_cast<double>(base.height) * ry)};
}

EditView ViewOfTheEdit(OldEdit& edit, bool focused, const OldWindowDrawContext& context)
{
    const Core::PixelSize screen = context.sprites.Screen();
    const double rx = RatioX(screen);
    const double ry = RatioY(screen);
    // 0x468444: GetTextExtentPointA of "Q" in the DC, in pixels, the first time.
    if (edit.caretHeight == 0.0f)
        edit.caretHeight = ToFloat(context.text.Measure(context.dcFont, CaretSample).height);
    // 0x4684bc..0x4684e4: GetFocus() is the EDIT and +0x80 % 0x18 < 0xc.
    const bool caretOn = focused && edit.draws % BlinkPeriod < BlinkOn;
    // 0x46854d: GetWindowTextA (vtable + 0x50, 0x467ec0) sends WM_GETTEXT to the EDIT, which goes through its subclass
    // (0x467b10): with an arrow down (0x467b35..0x467b69), +0x80 at 0. The INC at the end leaves it at 1: with an arrow
    // held, the caret stays on (Q-C1304).
    if (context.arrowHeld)
        edit.draws = 0;
    const std::string text = edit.text.Shown();
    const std::int32_t textWidth = MeasureTheEditText(context, edit, text);
    // The rows (one without +0xc4), the first in view and the caret's (CL9 milestone 10).
    const std::vector<std::string_view> lines = EditLines(edit, context.text);
    const auto lineCount = static_cast<std::int32_t>(lines.size());
    const std::int32_t caretLine = EditCaretLine(edit, lines);
    FollowTheEditCaret(edit, lineCount, caretLine);
    EditView view;
    view.masked = edit.text.Masked();
    view.multiline = edit.multiline != 0;
    view.blackUnder = (edit.filter & EditBlackFlag) != 0;
    if (edit.multiline == 0)
    {
        // ES_AUTOHSCROLL: what the Windows EDIT paints starts at its first byte in view and ends at its right margin
        // (*inferred*, P-C181).
        FollowTheCaretAcross(edit, context.text, Truncate(static_cast<double>(edit.base.width) * rx));
        ViewOfTheSingleLine(view, edit, text, caretOn);
    }
    else
    {
        const std::int32_t height = EditBitmapOf(edit, textWidth, lineCount, rx, ry).second;
        ViewOfTheRows(view, edit, lines, caretLine, height, caretOn);
    }
    if (!focused || view.selectionStart >= view.selectionEnd)
        view.selectionStart = view.selectionEnd = 0;
    ++edit.draws;
    return view;
}
} // namespace Client::Ui
