#pragma once

#include "GameApi.h"
#include "Ui/OldControls.h"
#include "Render/Text/FontSet.h"
#include "Ui/OldWindowDraw.h"

#include <string>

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
    int caretPlace = 0; // where the caret is, lit or not and with the focus or without it: caretColumn when it is lit
    int selectionStart = 0; // a field with the focus; start == end, none. Characters of `text`
    int selectionEnd = 0;
    bool blackUnder = false; // +0x4c & 8
    // What the game keeps of the field from the first time it measured and when it was made, which the draw reads
    // again: the game's fonts follow the screen and these do not, so a document draws the rows at the field's height
    // and not at the one the screen gives now. Whole pixels (+0xac, 0 until the first draw) and rows (+0xd0).
    int rowHeight = 0;
    int visibleLines = 0;
    // The font the DC has once the view is made: what the draw measures an unmasked field in (a masked one is measured
    // in bold, and this is then the normal one it leaves). The window's labels leave another before the next draw.
    Render::Text::FontKind dcFont = Render::Text::FontKind::Normal;
    int lineCount = 0; // a multiline field's rows in all (EM_GETLINECOUNT), of which `text` holds those in view
};

// 0x468320's reads and writes in its order: +0x80 counted, the caret's height measured the first time, a multiline
// field followed to its caret (followCaret, firstLine), a single-line one's first column in view. Then what it draws.
// The caller has checked that the EDIT is not hidden (IsWindowVisible, 0x468260).
[[nodiscard]] GAME_API EditView ViewOfTheEdit(OldEdit& edit, bool focused, const OldWindowDrawContext& context);
} // namespace Client::Ui
