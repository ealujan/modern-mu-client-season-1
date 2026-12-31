#include "Ui/OldEditLines.h"

#include "Core/Letters.h"
#include "Core/PixelSize.h"
#include "Math/X87.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/OldControls.h"

#include <algorithm>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Ui
{
namespace
{
using Math::Truncate;
using Render::RatioXOrOne;
using Render::RatioYOrOne;

// 0x6c7af0: what 0x467fe0 measures for +0xd0.
constexpr std::string_view LineSample = "1";
// 0x6b95b4: what 0x467fe0 takes off the window's width (ftol(−5 · rx)).
constexpr double WindowSlack = -5.0;
// SM_CXVSCROLL: the WS_VSCROLL bar's width, which eats into the text area (*inferred*: Windows XP's with the classic
// theme).
constexpr std::int32_t WindowsBarWidth = 16;
constexpr std::string_view LineBreak = "\r\n";
constexpr char Space = ' ';

bool Fits(const Render::Text::ITextMeasure& measure, std::string_view text, std::int32_t width)
{
    return measure.Measure(EditFont, text).width <= width;
}

std::string_view WithoutTheFirst(std::string_view text, std::size_t letters)
{
    return text.substr(Core::FirstLetters(text, letters).size());
}

// How many leading letters of `text` fit in `width`, by bisection: the width grows with the letters.
std::size_t FittingPrefix(const Render::Text::ITextMeasure& measure, std::string_view text, std::int32_t width)
{
    std::size_t low = 0;
    std::size_t high = Core::LettersIn(text);
    while (low < high)
    {
        const std::size_t middle = low + (high - low + 1) / 2;
        if (Fits(measure, Core::FirstLetters(text, middle), width))
            low = middle;
        else
            high = middle - 1;
    }
    return low;
}

// How many trailing letters of `text` fit in `width`.
std::size_t FittingSuffix(const Render::Text::ITextMeasure& measure, std::string_view text, std::int32_t width)
{
    const std::size_t letters = Core::LettersIn(text);
    std::size_t low = 0;
    std::size_t high = letters;
    while (low < high)
    {
        const std::size_t middle = low + (high - low + 1) / 2;
        if (Fits(measure, WithoutTheFirst(text, letters - middle), width))
            low = middle;
        else
            high = middle - 1;
    }
    return low;
}

// A paragraph (without "\r\n") into rows as wide as the text area.
void WrapTheParagraph(std::string_view paragraph, const Render::Text::ITextMeasure& measure, std::int32_t width,
                      std::vector<std::string_view>& lines)
{
    std::string_view rest = paragraph;
    while (true)
    {
        if (rest.empty() || Fits(measure, rest, width))
        {
            lines.push_back(rest);
            return;
        }
        const std::size_t fit = Core::FirstLetters(rest, FittingPrefix(measure, rest, width)).size();
        std::size_t cut = 0;
        if (rest[fit] == Space)
        {
            // The spaces that do not fit stay in the row.
            cut = rest.find_first_not_of(Space, fit);
            if (cut == std::string_view::npos)
            {
                lines.push_back(rest);
                return;
            }
        }
        else
        {
            const std::size_t space = fit == 0 ? std::string_view::npos : rest.rfind(Space, fit - 1);
            cut = space != std::string_view::npos ? space + 1 : std::max(fit, Core::LetterEnd(rest, 0));
        }
        lines.push_back(rest.substr(0, cut));
        rest.remove_prefix(cut);
    }
}

std::int32_t MostFirstLine(const OldEdit& edit, std::int32_t lineCount)
{
    return std::max(lineCount - edit.visibleLines, 0);
}
} // namespace

void MakeTheEditMultiline(OldEdit& edit, const Render::Text::ITextMeasure& measure, Render::Text::FontKind dcFont,
                          Core::PixelSize screen)
{
    const double rx = RatioXOrOne(screen);
    const double ry = RatioYOrOne(screen);
    edit.multiline = 1;
    // FILD h, FMUL ry, FIDIV cy: with cy at 0 it would be the original's division by 0; the measure always gives a
    // height.
    const std::int32_t height = measure.Measure(dcFont, LineSample).height;
    edit.visibleLines = height != 0 ? Truncate(static_cast<double>(edit.base.height) * ry / height) : 0;
    const std::int32_t slack = Truncate(WindowSlack * rx);
    edit.textWidth = Truncate(static_cast<double>(edit.base.width + slack) * rx) - WindowsBarWidth - 2 * EditTextMargin;
}

std::vector<std::string_view> EditLines(const OldEdit& edit, const Render::Text::ITextMeasure& measure)
{
    const std::string_view text = edit.text.Value();
    std::vector<std::string_view> lines;
    if (edit.multiline != 1)
    {
        lines.push_back(text);
        return lines;
    }
    std::size_t from = 0;
    while (true)
    {
        const std::size_t end = text.find(LineBreak, from);
        const std::string_view paragraph =
            text.substr(from, end == std::string_view::npos ? std::string_view::npos : end - from);
        WrapTheParagraph(paragraph, measure, edit.textWidth, lines);
        if (end == std::string_view::npos)
            return lines;
        from = end + LineBreak.size();
    }
}

std::int32_t EditLineCount(const OldEdit& edit, const Render::Text::ITextMeasure& measure)
{
    return static_cast<std::int32_t>(EditLines(edit, measure).size());
}

void ScrollTheEditLines(OldEdit& edit, std::int32_t lineCount, std::int32_t lines)
{
    if (edit.multiline != 1)
        return;
    edit.firstLine = std::clamp(edit.firstLine + lines, 0, MostFirstLine(edit, lineCount));
}

void ScrollTheEdit(OldEdit& edit, std::int32_t lineCount, std::int32_t code)
{
    switch (code)
    {
    case EditLineUp:
        ScrollTheEditLines(edit, lineCount, -1);
        return;
    case EditLineDown:
        ScrollTheEditLines(edit, lineCount, 1);
        return;
    case EditPageUp:
        ScrollTheEditLines(edit, lineCount, -std::max(edit.visibleLines, 1));
        return;
    case EditPageDown:
        ScrollTheEditLines(edit, lineCount, std::max(edit.visibleLines, 1));
        return;
    default:
        return;
    }
}

std::size_t EditLineStart(const OldEdit& edit, std::string_view line)
{
    const std::string_view text = edit.text.Value();
    return Core::LettersIn(text.substr(0, static_cast<std::size_t>(line.data() - text.data())));
}

std::int32_t EditCaretLine(const OldEdit& edit, std::span<const std::string_view> lines)
{
    const std::string_view text = edit.text.Value();
    const std::string_view beforeTheCursor = edit.text.LettersBetween(0, edit.text.Cursor());
    std::int32_t caretLine = 0;
    for (std::size_t at = 0; at < lines.size(); ++at)
    {
        if (static_cast<std::size_t>(lines[at].data() - text.data()) > beforeTheCursor.size())
            break;
        caretLine = static_cast<std::int32_t>(at);
    }
    return caretLine;
}

void FollowTheEditCaret(OldEdit& edit, std::int32_t lineCount, std::int32_t caretLine)
{
    if (!edit.followCaret)
        return;
    edit.followCaret = false;
    if (edit.multiline != 1)
        return;
    if (caretLine < 0)
        caretLine = lineCount - 1;
    if (caretLine < edit.firstLine)
        edit.firstLine = caretLine;
    else if (caretLine >= edit.firstLine + edit.visibleLines)
        edit.firstLine = caretLine - edit.visibleLines + 1;
    edit.firstLine = std::clamp(edit.firstLine, 0, MostFirstLine(edit, lineCount));
}

void FollowTheCaretAcross(OldEdit& edit, const Render::Text::ITextMeasure& measure, std::int32_t windowWidth)
{
    if (edit.multiline != 0)
        return;
    constexpr std::int32_t Quarters = 4;
    constexpr std::size_t ShownQuarters = 3;
    const std::string painted = edit.text.Shown();
    const std::string_view text = painted;
    const std::size_t caret = edit.text.Cursor();
    const std::size_t first = edit.text.FirstShown();
    const std::int32_t area = windowWidth - EditTextMargin - EditRightMargin;
    if (caret <= first)
    {
        edit.text.ShowFrom(caret - FittingSuffix(measure, Core::FirstLetters(text, caret), area / Quarters));
        return;
    }
    const std::string_view shown = WithoutTheFirst(text, first);
    const std::size_t fit = FittingPrefix(measure, Core::FirstLetters(shown, caret - first), area);
    if (fit == caret - first)
        return;
    const std::size_t lastStart = Core::LettersIn(text) - FittingSuffix(measure, shown, area);
    edit.text.ShowFrom(std::min(caret - ShownQuarters * fit / Quarters, lastStart));
}

void BackspaceInTheEdit(OldEdit& edit)
{
    edit.draws = 0;
    edit.followCaret = true;
    // The Windows EDIT erases the whole "\r\n" before the caret.
    const std::size_t cursor = edit.text.Cursor();
    if (edit.multiline == 1 && !edit.text.HasSelection() && cursor >= LineBreak.size() &&
        edit.text.LettersBetween(cursor - LineBreak.size(), cursor) == LineBreak)
        edit.text.Backspace();
    edit.text.Backspace();
}

void DeleteInTheEdit(OldEdit& edit)
{
    edit.followCaret = true;
    const std::size_t cursor = edit.text.Cursor();
    if (edit.multiline == 1 && !edit.text.HasSelection() &&
        edit.text.LettersBetween(cursor, cursor + LineBreak.size()) == LineBreak)
        edit.text.Delete();
    edit.text.Delete();
}

namespace
{
// The letter of `line` closest to `x`.
std::size_t TheClosestLetter(const Render::Text::ITextMeasure& measure, std::string_view line, std::int32_t x)
{
    std::size_t best = 0;
    std::int32_t bestDistance = x;
    const std::size_t letters = Core::LettersIn(line);
    for (std::size_t at = 1; at <= letters; ++at)
    {
        const std::int32_t distance = std::abs(measure.Measure(EditFont, Core::FirstLetters(line, at)).width - x);
        if (distance < bestDistance)
        {
            best = at;
            bestDistance = distance;
        }
    }
    return best;
}
} // namespace

void MoveTheEditCaret(OldEdit& edit, const Render::Text::ITextMeasure& measure, EditCaretKey key, bool shift)
{
    // Between the '\r' and the '\n' of a line end.
    const auto insideABreak = [&edit]
    {
        const std::size_t at = edit.text.Cursor();
        return at > 0 && edit.text.LettersBetween(at - 1, at + 1) == LineBreak;
    };
    edit.followCaret = true;
    if (key == EditCaretKey::Left)
    {
        edit.text.MoveLeft(shift);
        if (insideABreak())
            edit.text.MoveLeft(shift);
        return;
    }
    if (key == EditCaretKey::Right)
    {
        edit.text.MoveRight(shift);
        if (insideABreak())
            edit.text.MoveRight(shift);
        return;
    }
    const std::vector<std::string_view> lines = EditLines(edit, measure);
    const auto lineCount = static_cast<std::int32_t>(lines.size());
    const std::int32_t caretLine = EditCaretLine(edit, lines);
    const auto startOf = [&](std::int32_t line) { return EditLineStart(edit, lines[static_cast<std::size_t>(line)]); };
    const std::string_view current = lines[static_cast<std::size_t>(caretLine)];
    if (key == EditCaretKey::Home)
    {
        edit.text.SetCursor(startOf(caretLine), shift);
        return;
    }
    if (key == EditCaretKey::End)
    {
        edit.text.SetCursor(startOf(caretLine) + Core::LettersIn(current), shift);
        return;
    }
    std::int32_t step = 1;
    if (key == EditCaretKey::PageUp || key == EditCaretKey::PageDown)
        step = std::max(edit.visibleLines, 1);
    if (key == EditCaretKey::Up || key == EditCaretKey::PageUp)
        step = -step;
    const std::int32_t target = std::clamp(caretLine + step, 0, lineCount - 1);
    if (key == EditCaretKey::PageUp || key == EditCaretKey::PageDown)
        ScrollTheEditLines(edit, lineCount, step);
    if (target == caretLine)
        return;
    // The target row's letter closest to the caret's x.
    const std::size_t column = edit.text.Cursor() - startOf(caretLine);
    const std::int32_t x = measure.Measure(EditFont, Core::FirstLetters(current, column)).width;
    edit.text.SetCursor(startOf(target) + TheClosestLetter(measure, lines[static_cast<std::size_t>(target)], x), shift);
}

void PasteInTheEdit(OldEdit& edit, std::string_view utf8)
{
    edit.draws = 0;
    edit.followCaret = true;
    if (edit.multiline != 1)
    {
        edit.text.PasteUTF8(utf8);
        return;
    }
    std::string lines;
    for (std::size_t at = 0; at < utf8.size(); ++at)
    {
        if (utf8[at] == '\0')
            break;
        if (utf8[at] == '\r' || utf8[at] == '\n')
        {
            lines.append(LineBreak);
            if (utf8[at] == '\r' && at + 1 < utf8.size() && utf8[at + 1] == '\n')
                ++at;
            continue;
        }
        lines.push_back(utf8[at]);
    }
    edit.text.Type(lines);
    // A limit that cuts the "\r\n" in half does not leave the '\r' alone.
    const std::size_t cursor = edit.text.Cursor();
    if (cursor > 0 && edit.text.LettersBetween(cursor - 1, cursor) == "\r" &&
        edit.text.LettersBetween(cursor, cursor + 1) != "\n")
        edit.text.Backspace();
}

void BreakTheEditLine(OldEdit& edit)
{
    edit.draws = 0;
    if (edit.multiline != 1)
        return;
    edit.text.Insert(LineBreak);
    edit.followCaret = true;
}
} // namespace Client::Ui
