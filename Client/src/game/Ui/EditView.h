#pragma once

#include "GameApi.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"

#include <cstdint>
#include <string>
#include <utility>

// An EDIT's view (interface step 6, S6): what 0x468320 draws of a field this draw, as a plain struct a season1
// document shows with `mu-edit`. The keys, the IME, the focus, the caret, the selection and the text stay the game's
// (OldEdit, TextField, OldEditInput, OldEditFocus); only the drawing moves.
namespace Client::Ui
{
// What 0x468320 draws of an EDIT this draw. Positions count characters: the field's Windows-1252 bytes, one each.
struct EditView
{
    // UTF-8: the rows in view as the game splits them (Ui/OldEditLines for a multiline field, from its first row in
    // view; the one row, whole, otherwise), '\n' between rows; one '*' per character when masked.
    std::string text;
    bool masked = false;    // measured in bold (ES_PASSWORD, TextField::Masked)
    bool multiline = false; // +0xc4
    int firstColumn = 0;    // a single-line field's first character in view
    int caretRow = 0;       // a multiline field's, from its first row in view
    int caretColumn = -1;   // -1: no caret this draw (no Windows focus, or the blink's off half: +0x80 % 24 >= 12)
    int selectionStart = 0; // a field with the focus; start == end, none. Characters of `text`
    int selectionEnd = 0;
    bool blackUnder = false; // +0x4c & 8
};

// 0x468320's reads and writes in its order: +0x80 counted, the caret's height measured the first time, a multiline
// field followed to its caret (followCaret, firstLine), a single-line one's first column in view. Then what it draws.
// The caller has checked that the EDIT is not hidden (IsWindowVisible, 0x468260).
[[nodiscard]] GAME_API EditView ViewOfTheEdit(OldEdit& edit, bool focused, const OldWindowDrawContext& context);

// The EDIT's bitmap in pixels (0x4685ee..0x468687): its width and height. A single-line field's is as wide as its text
// and the caret (up to the field), a multiline one's as wide as the field and as tall as its rows, up to the field.
// `rx` and `ry` are the screen's ratios (0x5762ea8 and 0x5762eac).
[[nodiscard]] GAME_API std::pair<std::int32_t, std::int32_t> EditBitmapOf(const OldEdit& edit, std::int32_t textWidth,
                                                                          std::int32_t lineCount, double rx, double ry);
} // namespace Client::Ui
