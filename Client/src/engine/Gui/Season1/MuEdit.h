#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Gui/Season1/Season1Services.h"
#include "Gui/Season1/SkinEdit.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <optional>
#include <string>

// season1's <mu-edit text="..." masked multiline first-column="0" caret-row="0" caret-column="-1" selection-start="0"
// selection-end="0" black-under row-height="0" visible-lines="0" line-count="0" text-color="ffffffff"
// background="ff000000" mode="..." canvas="...">: an EDIT as 0x468320 draws it, from the
// game's field state (Ui::EditView). Its box is the EDIT's: its left and top, and its width and height, in reference
// units. The game keeps the keys, the focus, the caret and the selection; the element only draws.
//
// - `text` is UTF-8, as RmlUi reads documents, and the fonts draw the game's Windows-1252 bytes, encoded as XP does
//   (Core::EncodeWindows1252Xp): positions count those bytes, so an accented letter is one column. A multiline field's
//   rows are the lines of `text`, '\n' between them, from its first row in view; a masked one holds one '*' for each
//   character. `masked` measures the bitmap in bold, as ES_PASSWORD's.
// - A single-line field draws from `first-column` on. `caret-column` is -1 for no caret this draw; the caret's row is
//   `caret-row` (a multiline field's, from its first row in view). The selection is `selection-start` to
//   `selection-end` in characters of `text`, none when they are equal. `black-under` draws the black 0x468477 draws
//   first.
// - `row-height` (+0xac, the height of "Q" the game measured when it first drew the field), `visible-lines` (+0xd0, the
//   rows that fit when it was made) and `line-count` (all of a multiline field's rows, not only those in view) are the
//   game's own: its fonts follow the screen and they do not, so a field drawn before a resize keeps its rows' height,
//   and the element does not measure them again.
// - `measure-font` (normal, bold, bigbold, other12 or credits; normal by default) is the font the game's DC measures an
//   unmasked field and the caret's letter in: whatever the window's labels left it (EditView::dcFont). A masked field's
//   text is measured in bold.
// - In a window of GuiUnits::AreaPixels (the new UI's), the field's left and top are area pixels, which the element
//   takes to the 640 x 480 design as the game does (Render::Text::DesignX and DesignY on the canvas's area); its width
//   and height stay the EDIT's own, in the design.
// - `text-color` and `background` are 0xAABBGGRR dwords in hex, the EDIT's +0x9c and +0xa0: the box and the caret's
//   letter are `background`, the letters `text-color`. The document fixes them (each owner fixes its own).
// The pixel arithmetic is the original's, on the canvas's area as mu-text's, and it measures with the services' fonts.
// The multiline field's bar is not part of it.
//
// In a skin's letters, `letters="<share>"` as <mu-names> has it: RmlUi's font engine measures and draws the text, the
// selection and the caret in the element's `font-family`, `font-style` and `font-weight`, with an em of that share of
// a row of the game's letters (a multiline field's `row-height`), so that they grow with the game's. The colors are the
// RCSS's `color` and `caret-color`, the letters' without one; the selection is a band of the caret's, a third as
// opaque. The box is the element's own, as any other's. SkinEdit.h says what a text or a row wider than the box does.
// It reads `text`, `multiline`, `first-column`, `caret-row`, `caret-column`, `caret-place`, `selection-start`,
// `selection-end` and `row-height`; `text` is '*'s already in a masked field. `caret-place`, only of this mode, is the
// caret's column of a single-line field also while `caret-column` is -1 (Ui::EditView::caretPlace): the text runs so
// that this place is in the box. Without it the text starts at `first-column`, and the caret may be out. A family
// without a font draws nothing and warns once.
namespace Client::Gui
{
class MuEdit final : public Rml::Element
{
public:
    explicit MuEdit(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    void ReadAttributes(const Rml::ElementAttributes& changed);
    [[nodiscard]] int NumberAttribute(const char* name, int fallback) const;
    [[nodiscard]] bool FlagAttribute(const char* name) const;
    void ReadColors();
    void ReadMeasureFont();
    void Paint(Render::Frame::TextCacheDrawer& drawer, bool inAreaPixels);
    // In the skin's letters; `game` measures the game's.
    void DrawInLetters(Season1Services& season1, Render::Frame::TextCacheDrawer& game, float magnification);

    // In Windows-1252; none if the attribute is not UTF-8.
    std::optional<std::string> m_text{std::string()};
    bool m_masked = false;
    bool m_multiline = false;
    bool m_blackUnder = false;
    int m_firstColumn = 0;
    int m_caretRow = 0;
    int m_caretColumn = -1;
    int m_caretPlace = -1;
    int m_selectionStart = 0;
    int m_selectionEnd = 0;
    int m_rowHeight = 0;
    int m_visibleLines = 0;
    int m_lineCount = 0;
    Render::PackedColor m_textColor{0xffffffffu};
    Render::PackedColor m_backgroundColor{0xff000000u};
    Render::Text::FontKind m_measureFont = Render::Text::FontKind::Normal;
    // The em in shares of a row of the game's letters; 0 for the game's letters.
    float m_letters = 0.0f;
    SkinEdit m_field;
    Render::SpriteBatch m_batch;
    ElementTextDrawer m_drawer;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
