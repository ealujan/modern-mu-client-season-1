#pragma once

#include "EngineApi.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"

#include <cstddef>
#include <string_view>
#include <vector>

// The EDIT's drawing, 0x468320's arithmetic on a field's rows (11-edit-win32.md): the bitmap's size, the box, the rows'
// letters with their selection and caret. The ported EDIT (tests/support/PortedOldEdit.h) and season1's mu-edit draw
// through it, so there is one copy until the last EDIT moves to a document.
namespace Client::Render
{
// What the Windows EDIT leaves before the text and after it (observed on XP): the margin before, the one-line EDIT's
// right margin, and the caret's column after the letters before it (GetCaretPos).
inline constexpr int EditTextMargin = 3;
inline constexpr int EditRightMargin = 2;
inline constexpr int EditCaretGap = 1;
// 0x468320: the caret 1.5 wide without IME (+0xa8) and the bitmap box 1.5 wider than the text and the caret.
inline constexpr double EditCaretWidth = 1.5;
inline constexpr double EditBoxSlack = 1.5;

// What the bitmap's size reads of the field: +0xc4, its size in the reference, +0xd0 (the rows that fit, fixed when the
// field was made) and +0xac (the height of "Q", measured the first time it was drawn).
struct EditField
{
    int multiline = 0;
    double width = 0.0;
    double height = 0.0;
    int visibleLines = 0;
    double rowHeight = 0.0;
};

struct EditBitmapSize
{
    int width = 0;
    int height = 0;
};

// 0x4685ee..0x468687: a single-line field's bitmap is as wide as its text and the caret (up to the field) and as tall
// as the field; a multiline one's as wide as the field and, with +0xc4 at 1 and fewer rows than +0xd0, ftol(rows ·
// +0xac) high, and otherwise as tall as the field. `rx` and `ry` are the screen's ratios (0x5762ea8 and 0x5762eac).
[[nodiscard]] ENGINE_API EditBitmapSize BitmapOfTheEdit(const EditField& field, int textWidth, int lineCount, double rx,
                                                        double ry);

// 0x468477: the EDIT's +0x4c & 8, a black quad as tall as "Q" at the field, then white with the texture.
ENGINE_API void DrawEditBlackUnder(SpriteBatch& sprites, float x, float y, float width, float rowHeight);

// 0x4688d8..0x468915: the box in `background` at (ftol(x · rx), ftol(y · ry)) and the bitmap's size, in pixels, then
// white with the texture.
ENGINE_API void DrawEditBox(SpriteBatch& sprites, int left, int top, EditBitmapSize size, double rx, double ry,
                            Color background);

// Where the field's bitmap stands on the screen, in pixels, and how wide it is.
struct EditArea
{
    int left = 0;
    int top = 0;
    int width = 0;
};

// The colors of the letters and the caret's, and the font the DC measures in (the letters are drawn in the normal one).
struct EditInk
{
    PackedColor text{};
    PackedColor background{};
    Text::FontKind measureFont = Text::FontKind::Normal;
};

// The caret and the selection in bytes of the row drawn (a position past the row's end is its end). `selectionBegin`
// and `selectionEnd` equal draw no selection.
struct EditMarks
{
    bool caretOn = false;
    std::size_t caret = 0;
    std::size_t selectionBegin = 0;
    std::size_t selectionEnd = 0;
};

// ES_AUTOHSCROLL: what the Windows EDIT paints starts at the byte `first` in view and ends at its right margin
// (*inferred*, P-C181); `textWidth` is the whole text's, the bitmap's, and `textFont` the font it was measured in (bold
// with ES_PASSWORD). `window` is ftol(w · rx). `marks` count from `first`.
struct EditSingleLine
{
    EditArea area;
    int window = 0;
    int textWidth = 0;
    Text::FontKind textFont = Text::FontKind::Normal;
    std::size_t first = 0;
    EditMarks marks;
    EditInk ink;
};
ENGINE_API void DrawEditSingleLine(Frame::ITextDrawer& drawer, std::string_view text, const EditSingleLine& line);

// A multiline field's row `index`, as tall as "Q" (*inferred*, P-C217): the single-line one's margin and caret (the
// caret's column in the caret's row, so `marks.caretOn` says whether this is it).
struct EditRow
{
    EditArea area;
    int index = 0;
    double rowHeight = 0.0;
    EditMarks marks;
    EditInk ink;
};
ENGINE_API void DrawEditRow(Frame::ITextDrawer& drawer, std::string_view row, const EditRow& place);

// The rows of a multiline field's text, which '\n' keeps apart.
[[nodiscard]] ENGINE_API std::vector<std::string_view> EditRowsOf(std::string_view text);

// The bytes of an offset from `first`: 0 before it.
[[nodiscard]] constexpr std::size_t EditRelative(std::size_t offset, std::size_t first) noexcept
{
    return offset > first ? offset - first : std::size_t{0};
}
} // namespace Client::Render
