#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Render/EditRows.h"
#include "Render/Text/FontSet.h"
#include "Ui/OldControls.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Client::Render::Text
{
class ITextMeasure;
}

// The old windows' multiline EDIT (CL9 milestone 10; 06 § HUD y ventanas, "Las cartas y el chat con un amigo"): the
// body of the letter being written (+0x958 of 0x497f50) is the only EDIT with +0xc4 at 1. The original leaves the
// rows, the scroll and the caret to the Windows EDIT window (ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL, without
// ES_AUTOHSCROLL), and reads them with EM_GETLINECOUNT, GetScrollPos and the bitmap it paints (0x468320); MuRet has no
// such window and builds them here. What belongs to Windows is *inferred* and to be checked against the VM (08,
// P-C217): the word wrapping, the text area's width (the window's minus its bar's 16) and the scroll limits.
namespace Client::Ui
{
// WM_SETFONT with the normal one ([0x5763554], 0x49812c).
inline constexpr Render::Text::FontKind EditFont = Render::Text::FontKind::Normal;

// The margin the SBCS EDIT's bitmap leaves before the text, observed on XP. With +0xc4 at 1, the area where the rows
// wrap loses it on each side (*inferred*: the right one equal to the left, P-C217).
inline constexpr std::int32_t EditTextMargin = Render::EditTextMargin;
// The right margin of the one-line EDIT's formatting rectangle, observed on XP (EM_GETMARGINS, 11-edit-win32.md).
inline constexpr std::int32_t EditRightMargin = Render::EditRightMargin;

// 0x467fe0 with +0xc4 at 1 (0x4675e0 with 1 before): +0xd0, ftol(h · ry / cy), with cy the GetTextExtentPointA height
// of "1" (0x6c7af0) in the DC; and the text area's width: the window's, ftol((w + ftol(−5 · rx)) · rx), minus its
// Windows bar.
GAME_API void MakeTheEditMultiline(OldEdit& edit, const Render::Text::ITextMeasure& measure,
                                   Render::Text::FontKind dcFont, Core::PixelSize screen);

// The EDIT's rows: just one without +0xc4; with +0xc4 at 1, cut at each "\r\n" and, where they do not fit in the text
// area's width, at the last space that fits (extra spaces stay in the row) or, without a space, at the last letter
// that fits. An empty EDIT or one ending in "\r\n" has an empty row at the end. The views are into the EDIT's text
// and are valid until it changes.
[[nodiscard]] GAME_API std::vector<std::string_view> EditLines(const OldEdit& edit,
                                                               const Render::Text::ITextMeasure& measure);

// EM_GETLINECOUNT
[[nodiscard]] std::int32_t EditLineCount(const OldEdit& edit, const Render::Text::ITextMeasure& measure);

// EM_LINESCROLL(0, lines): the first row in view, shifted, between 0 and rows − the ones that fit.
GAME_API void ScrollTheEditLines(OldEdit& edit, std::int32_t lineCount, std::int32_t lines);

// EM_SCROLL: SB_LINEUP (0) and SB_LINEDOWN (1) scroll one; SB_PAGEUP (2) and SB_PAGEDOWN (3), as many as fit.
inline constexpr std::int32_t EditLineUp = 0;
inline constexpr std::int32_t EditLineDown = 1;
inline constexpr std::int32_t EditPageUp = 2;
inline constexpr std::int32_t EditPageDown = 3;
GAME_API void ScrollTheEdit(OldEdit& edit, std::int32_t lineCount, std::int32_t code);

// How many letters of the EDIT's text are before `line`, one of its rows.
[[nodiscard]] std::size_t EditLineStart(const OldEdit& edit, std::string_view line);

// The caret's row (TextField::Cursor): the last one that starts at it or before. With the caret at a row break, the
// lower one (*inferred*, P-C217). `lines` are EditLines' for the same text.
[[nodiscard]] GAME_API std::int32_t EditCaretLine(const OldEdit& edit, std::span<const std::string_view> lines);

// ES_AUTOVSCROLL: after a text change, the caret's row in view (without `caretLine`, the last one).
GAME_API void FollowTheEditCaret(OldEdit& edit, std::int32_t lineCount, std::int32_t caretLine = -1);

// ES_AUTOHSCROLL, which 0x467fe0 gives every EDIT without +0xc4 (style 0x50000080): the first letter in view
// (TextField::FirstShown) after the text or the caret changed, as Windows XP's one-line EDIT scrolls (*inferred*,
// P-C181). The area is the window's width minus both margins, measured in the EDIT's font on what it paints (one '*'
// per letter with ES_PASSWORD). A caret at or before the first letter in view brings into view as many before it as fit
// in a quarter of the area; one past the area puts in view as many as fit from the first, so that it ends three
// quarters of them in, but never further than the last start from which the rest of the text fits.
GAME_API void FollowTheCaretAcross(OldEdit& edit, const Render::Text::ITextMeasure& measure, std::int32_t windowWidth);

// WM_CHAR with backspace or Enter (0x467b10): +0x80 at 0 (0x467b9d) and, to the Windows EDIT. Enter only arrives with
// +0xc4 at 1 (0x467c8f), and is a "\r\n" if it fits whole. A character is Ui::TypeInTheEdit (Ui/OldControls.h). With
// +0xc4 at 1, backspace erases the whole "\r\n" before the caret and Delete the one after (*inferred*, P-C217).
GAME_API void BackspaceInTheEdit(OldEdit& edit);
GAME_API void DeleteInTheEdit(OldEdit& edit);
GAME_API void BreakTheEditLine(OldEdit& edit);

// The keys the Windows EDIT uses to move the caret with +0xc4 at 1 (*inferred*, P-C217): the side arrows skip the
// whole "\r\n"; up and down go to the adjacent row, to the letter closest to the same x; Home and End, to the start
// and the end of the row; PgUp and PgDn, as many rows as fit, and scroll the view the same. With Shift, they select.
// Then the caret's row stays in view (ES_AUTOVSCROLL).
enum class EditCaretKey : std::uint8_t
{
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    PageUp,
    PageDown,
};
GAME_API void MoveTheEditCaret(OldEdit& edit, const Render::Text::ITextMeasure& measure, EditCaretKey key, bool shift);

// WM_PASTE in the Windows EDIT with +0xc4 at 1 (*inferred*, P-C217): the clipboard text up to the first NUL, with each
// line end ("\r\n", "\n" or "\r") as "\r\n", up to the limit.
GAME_API void PasteInTheEdit(OldEdit& edit, std::string_view utf8);
} // namespace Client::Ui
