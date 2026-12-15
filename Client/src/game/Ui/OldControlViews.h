#pragma once

#include "GameApi.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/OldWindowDraw.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The old controls as views (interface step 6, family 4): what the ported draws of the old list's bar (0x461890), the
// chosen row (0x461cd0) and the button (0x45b2e0) work out of the control and the mouse, as plain structs a window
// fills and a document or the temporary drawing shows. The writes the draws did (the bar's re-placing, the arrows'
// flips) happen once, in the fill; the drawing from a view writes nothing.
namespace Client::Ui
{
// A list's frame and bar as 0x461890 leaves them: PlaceTheListBar runs in its fill (the write the draw does). The
// rectangle hangs from the base's bottom edge (rectMode 2), which is where the draw puts the bar.
struct OldListFrame
{
    std::int32_t left = 0;
    std::int32_t top = 0; // base.y - base.height
    std::int32_t width = 0;
    std::int32_t height = 0;
    float trackTop = 0.0f; // +0x70 and +0x74
    float trackBottom = 0.0f;
    float thumbWidth = 0.0f;
    float thumbTop = 0.0f;          // the whole track with fewer than the rows
    float thumbHeight = 0.0f;       // the same
    float placedThumbHeight = 0.0f; // +0x7c as PlaceTheListBar left it: the bottom tip is drawn from it
    bool upPressed = false;         // flipped arrows: the click on them at draw time
    bool downPressed = false;
    std::int32_t firstShown = 0;
};
[[nodiscard]] GAME_API OldListFrame FrameOfTheList(OldList& list, std::size_t size, const OldWindowDrawView& view);

// A text as 0x5542f0 puts it out: where, and the font and colors the DC and 0x6c8e5c held at that moment.
struct OldText
{
    std::string text; // UTF-8; empty, nothing is drawn
    std::int32_t left = 0;
    std::int32_t top = 0;
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    Render::Text::TextColors colors{};
};

// 0x461cd0's band: "elegida" (alpha 0.3) or "elegida-con-teclas" (0.7, the list has the arrow keys); empty, none.
[[nodiscard]] GAME_API std::string RowKindOf(const OldList& list, std::int32_t row, std::int32_t focusedList);

// 0x461cd0's band: kind "elegida" (alpha 0.3), "elegida-con-teclas" (0.7) or empty, none; where it goes. The fill also
// does what the draw did to 0x6c8e5c: the row's text color (black on the chosen one) and no background.
struct OldRowBand
{
    std::string kind;
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
};
[[nodiscard]] GAME_API OldRowBand FillTheRowBand(const OldWindowDrawContext& context, const OldList& list,
                                                 std::size_t size, std::int32_t row, std::int32_t focusedList);

// 0x45b2e0: the button, its label centred as ((side - text) + 0.5) * 0.5, measured by the game, and what it looks like
// with the mouse and the click.
struct OldButtonView
{
    bool shown = false;
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    // UTF-8, whoever fills the view: the fill decodes the game's Windows-1252 bytes and the drawing
    // (`DrawTheShownButton`) encodes them back.
    std::string label;
    std::int32_t labelLeft = 0;
    std::int32_t labelTop = 0;
    // "normal", "encima" (the mouse over it), "apretado" (the click started over it) or "deshabilitado".
    std::string kind;
    // The mouse is over it: the gray it is painted in (a pressed button with the mouse outside is painted as idle).
    bool mouseOver = false;
};
[[nodiscard]] GAME_API OldButtonView ViewOfTheButton(const OldButton& button, const OldWindowDrawContext& context,
                                                     const OldWindowDrawView& view);

// What DrawTheButton does to the game before it draws: ViewOfTheButton and, with a label, 0x6c8e5c's colors to the
// button's. The window that fills the views of its buttons calls this one.
[[nodiscard]] GAME_API OldButtonView FillTheButton(const OldButton& button, const OldWindowDrawContext& context,
                                                   const OldWindowDrawView& view);

// 0x468970's bar of a multiline EDIT as it leaves it (the writes of +0xd4..+0xe4 are the fill's): the arrows (13
// square at x + w - 15, y - 4 and y + h - 9, flipped with the click on them), the track's two edges and the thumb.
// Whole floats as the draw computed them on the x87.
struct EditBarView
{
    float arrowX = 0.0f;
    float upTop = 0.0f;
    float downTop = 0.0f;
    bool upPressed = false;
    bool downPressed = false;
    float trackTop = 0.0f; // +0xd8
    float trackHeight = 0.0f;
    float innerEdgeX = 0.0f;
    float outerEdgeX = 0.0f;
    float thumbX = 0.0f;
    float thumbWidth = 0.0f;
    float thumbTop = 0.0f; // +0xe0
    float thumbHeight = 0.0f;
    // The thumb's bottom tip: thumbTop + thumbHeight - 1.
    float thumbTipTop = 0.0f;
};
[[nodiscard]] GAME_API EditBarView FillTheEditBar(OldEdit& edit, std::int32_t lineCount, const OldWindowDrawView& view);
// An EDIT of a window: 0x468320's view and, for a multiline one, the bar that 0x468970 draws after it. `field` is the
// EDIT itself, which the temporary drawing reads its colors, text and caret from; a document shows `edit` and `bar`.
struct EditFieldView
{
    bool shown = false;   // not hidden (IsWindowVisible, 0x468260)
    bool focused = false; // it has the Windows focus
    EditView edit;
    std::optional<EditBarView> bar;
    const OldEdit* field = nullptr;
};

// The rows of a list from the first in view, as 0x47a810 steps them (every row of these lists returns 1): the DC in the
// normal font first. `make(row, at)` fills one row.
template <typename Row, typename Make>
std::vector<Row> FillTheRows(const OldWindowDrawContext& context, const OldList& list, std::size_t size,
                             const Make& make)
{
    std::vector<Row> rows;
    std::size_t at = FirstShownInTheList(list);
    context.dcFont = Render::Text::FontKind::Normal;
    for (std::int32_t row = 0; row < list.rows && at < size; ++row, ++at)
        rows.push_back(make(row, at));
    return rows;
}
} // namespace Client::Ui
