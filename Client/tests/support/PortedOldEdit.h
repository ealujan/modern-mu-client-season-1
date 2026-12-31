#pragma once

#include "Core/Letters.h"
#include "Core/PixelSize.h"
#include "Math/X87.h"
#include "Render/EditRows.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/ReferenceScreen.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindowViews.h"
#include "Ui/TextField.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The EDIT as the ported drawing painted it (0x468320, its vtable + 0x14, with its bar, 0x468970), which mu-edit and
// the fill of its view are tested against. The game draws the EDIT with the documents alone.
namespace Client::Tests
{
namespace PortedEdit
{
using Math::F32;
using Math::Truncate;
using Render::RatioXOrOne;
using Render::RatioYOrOne;
using Ui::EditBarView;
using Ui::EditFieldView;
using Ui::EditView;
using Ui::OldEdit;
using Ui::OldWindowBase;
using Ui::OldWindowDrawContext;
using Ui::OldDraw::EditBitmapOf;

inline constexpr std::uint16_t ScrollbarSlot = 0x649;
inline constexpr float ArrowSide = 13.0f;
inline constexpr float ArrowDu = 0.8125f;
inline constexpr float ArrowDv = 0.40625f;
inline constexpr float UpArrowV = 0.09375f;
inline constexpr float PressedUpArrowV = 0.90625f;
inline constexpr float DownArrowV = 0.5f;
inline constexpr std::int32_t TrackEdgeIndex = 2;
inline constexpr float ThumbDu = 0.6875f;
inline constexpr float ThumbDv = 0.03125f;
inline constexpr float ThumbMiddleV = 0.03125f;
inline constexpr float ThumbBottomV = 0.0625f;

// glColor4f with one of the old windows' palette colors.
inline void SetThePalette(Render::SpriteBatch& sprites, std::int32_t index, float alpha)
{
    if (const auto color = Ui::OldWindowPalette(index, alpha))
        sprites.SetColor(*color);
}

// 0x459ec0: glColor4f(1, 1, 1, 1) and glEnable(GL_TEXTURE_2D), after the untextured quads.
inline void WhiteWithTexture(Render::SpriteBatch& sprites)
{
    sprites.SetColor(Render::Color{});
    sprites.EnableTexture();
}

// 0x621b60 with the texture's own place.
inline void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u,
                 float v, float du, float dv)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

inline Render::Color ColorOf(Render::PackedColor color)
{
    const std::uint32_t abgr = Render::BitsOf(color);
    const auto channel = [abgr](std::uint32_t shift) { return static_cast<float>((abgr >> shift) & 0xffu) / 255.0f; };
    return Render::Color{.red = channel(0), .green = channel(8), .blue = channel(16), .alpha = channel(24)};
}

inline void DrawTheShownEditBar(Render::SpriteBatch& sprites, const EditBarView& bar)
{
    Quad(sprites, ScrollbarSlot, bar.arrowX, bar.upTop, ArrowSide, ArrowSide, bar.upPressed ? ArrowDu : 0.0f,
         bar.upPressed ? PressedUpArrowV : UpArrowV, bar.upPressed ? -ArrowDu : ArrowDu,
         bar.upPressed ? -ArrowDv : ArrowDv);
    Quad(sprites, ScrollbarSlot, bar.arrowX, bar.downTop, ArrowSide, ArrowSide, bar.downPressed ? ArrowDu : 0.0f,
         DownArrowV, bar.downPressed ? -ArrowDu : ArrowDu, bar.downPressed ? -ArrowDv : ArrowDv);
    sprites.SetBlend(Render::BlendMode::Alpha);
    SetThePalette(sprites, TrackEdgeIndex, 1.0f);
    sprites.ColorQuad(bar.innerEdgeX, bar.trackTop, 1.0f, bar.trackHeight);
    sprites.ColorQuad(bar.outerEdgeX, bar.trackTop, 1.0f, bar.trackHeight);
    WhiteWithTexture(sprites);
    sprites.SetBlend(Render::BlendMode::Opaque);
    Quad(sprites, ScrollbarSlot, bar.thumbX, bar.thumbTop, bar.thumbWidth, bar.thumbHeight, 0.0f, ThumbMiddleV, ThumbDu,
         ThumbDv);
    Quad(sprites, ScrollbarSlot, bar.thumbX, bar.thumbTop, bar.thumbWidth, 1.0f, 0.0f, 0.0f, ThumbDu, ThumbDv);
    Quad(sprites, ScrollbarSlot, bar.thumbX, bar.thumbTipTop, bar.thumbWidth, 1.0f, 0.0f, ThumbBottomV, ThumbDu,
         ThumbDv);
}

// Where the EDIT is painted, in pixels, and whether its caret shows.
struct EditPaint
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    bool focused = false;
    bool caretOn = false;
};

// The EDIT's colors and the font its DC measures in now (the letters are drawn in the normal one).
inline Render::EditInk InkOf(const OldWindowDrawContext& context, const OldEdit& edit)
{
    return Render::EditInk{.text = edit.textColor, .background = edit.backgroundColor, .measureFont = context.dcFont};
}

// The caret and the selection from `first` of a row: no selection without the focus.
inline Render::EditMarks MarksOf(const OldEdit& edit, bool caretOn, bool focused, std::size_t first)
{
    return Render::EditMarks{.caretOn = caretOn,
                             .caret = Render::EditRelative(edit.text.Cursor(), first),
                             .selectionBegin = focused ? Render::EditRelative(edit.text.SelectionBegin(), first) : 0,
                             .selectionEnd = focused ? Render::EditRelative(edit.text.SelectionEnd(), first) : 0};
}

inline void DrawTheSingleLine(const OldWindowDrawContext& context, Render::Frame::ITextDrawer& drawer,
                              const OldEdit& edit, const std::string& text, std::int32_t textWidth,
                              const EditPaint& paint)
{
    // What the Windows EDIT paints starts at its first byte in view (ViewOfTheEdit followed the caret) and ends at its
    // right margin (*inferred*, P-C181); the bitmap's width is still the whole text's. With ES_PASSWORD, the text is
    // measured in bold and the caret in the normal font the DC has now.
    const std::size_t first = edit.text.FirstShown();
    const Render::EditSingleLine line{.area = {paint.left, paint.top, paint.width},
                                      .window =
                                          Truncate(static_cast<double>(edit.base.width) * RatioXOrOne(context.screen)),
                                      .textWidth = textWidth,
                                      .textFont = edit.text.Masked() ? Render::Text::FontKind::Bold : context.dcFont,
                                      .first = first,
                                      .marks = MarksOf(edit, paint.caretOn, paint.focused, first),
                                      .ink = InkOf(context, edit)};
    Render::DrawEditSingleLine(drawer, text, line);
}

// What the multiline Windows EDIT paints, in the bytes that EditRows.h counts: the whole rows that fit in the height
// from the first in view, each as tall as "Q" (*inferred*, P-C217), with the single-line one's margin and caret (the
// caret's column in the caret's row).
inline void DrawTheLines(const OldWindowDrawContext& context, Render::Frame::ITextDrawer& drawer, const OldEdit& edit,
                         const std::vector<std::string_view>& lines, std::int32_t caretLine, const EditPaint& paint)
{
    const std::string_view value = edit.text.Value();
    const std::string bytes = edit.text.Encoded();
    const double lineHeight = static_cast<double>(edit.caretHeight);
    const auto lineCount = static_cast<std::int32_t>(lines.size());
    for (std::int32_t at = edit.firstLine, row = 0; at < lineCount; ++at, ++row)
    {
        if (static_cast<double>(row + 1) * lineHeight > static_cast<double>(paint.height))
            break;
        const std::string_view line = lines[static_cast<std::size_t>(at)];
        const std::size_t lineStart =
            Core::LettersIn(value.substr(0, static_cast<std::size_t>(line.data() - value.data())));
        Render::DrawEditRow(
            drawer, std::string_view(bytes).substr(lineStart, Core::LettersIn(line)),
            Render::EditRow{.area = {paint.left, paint.top, paint.width},
                            .index = row,
                            .rowHeight = lineHeight,
                            .marks = MarksOf(edit, paint.caretOn && at == caretLine, paint.focused, lineStart),
                            .ink = InkOf(context, edit)});
    }
}

// What DrawTheOldEdit draws after ViewOfTheEdit, up to the bar: the black under it, the bitmap box, the text, the
// selection and the caret, from `shown` (the view of this draw) and the EDIT. The DC's font is the view's (EditView::
// dcFont), whatever a later view left in the context.
inline void DrawTheShownEdit(Render::SpriteBatch& sprites, const OldWindowDrawContext& context,
                             Render::Frame::ITextDrawer& drawer, const OldEdit& edit, const EditView& shown,
                             bool focused)
{
    const Core::PixelSize screen = sprites.Screen();
    const double rx = RatioXOrOne(screen);
    const double ry = RatioYOrOne(screen);
    // The font the DC had when the view was made: a later view (the next EDIT's) may have left another.
    Render::Text::FontKind dcFont = shown.dcFont;
    const OldWindowDrawContext drawing{.screen = sprites.Screen(),
                                       .measure = context.measure,
                                       .dcFont = dcFont,
                                       .textColors = context.textColors,
                                       .arrowHeld = context.arrowHeld};
    const OldWindowBase& base = edit.base;
    // 0x468477: the EDIT's +0x4c, the subclass's filter (OldEdit::filter).
    if (shown.blackUnder)
        Render::DrawEditBlackUnder(sprites, F32(base.x), F32(base.y), F32(base.width), edit.caretHeight);
    // The measures are the view's again (pure reads of the font; the view does not hand them over).
    const std::string text = edit.text.Masked() ? edit.text.Shown() : edit.text.Encoded();
    const std::int32_t textWidth = edit.text.Masked()
                                       ? drawing.measure.Measure(Render::Text::FontKind::Bold, text).width
                                       : drawing.measure.Measure(drawing.dcFont, text).width;
    const std::vector<std::string_view> lines = EditLines(edit, drawing.measure);
    const auto lineCount = static_cast<std::int32_t>(lines.size());
    const std::int32_t caretLine = EditCaretLine(edit, lines);
    const Render::EditBitmapSize bitmap = EditBitmapOf(edit, textWidth, lineCount, rx, ry);
    // 0x4688d8..0x468915: 0x554000 at (ftol(x · rx), ftol(y · ry)), in pixels.
    const EditPaint paint{.left = Truncate(static_cast<double>(base.x) * rx),
                          .top = Truncate(static_cast<double>(base.y) * ry),
                          .width = bitmap.width,
                          .height = bitmap.height,
                          .focused = focused,
                          .caretOn = shown.caretColumn >= 0};
    Render::DrawEditBox(sprites, paint.left, paint.top, bitmap, rx, ry, ColorOf(edit.backgroundColor));
    if (edit.multiline == 0)
        DrawTheSingleLine(drawing, drawer, edit, text, textWidth, paint);
    else
        DrawTheLines(drawing, drawer, edit, lines, caretLine, paint);
}

// An EDIT as 0x468320 drew it, with its bar after it (0x468970): nothing if it was hidden.
inline void DrawTheEditFieldView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                 const EditFieldView& field)
{
    if (!field.shown)
        return;
    // The font the DC had when the view was made: a later view may have left another in the game's. The drawing paints
    // the text in the EDIT's own ink (InkOf) and never reads the DC's colors, so those stay empty.
    Render::Text::FontKind font = field.edit.dcFont;
    Render::Text::TextColors colors{};
    const OldWindowDrawContext context{
        .screen = sprites.Screen(), .measure = text, .dcFont = font, .textColors = colors};
    DrawTheShownEdit(sprites, context, text, *field.field, field.edit, field.focused);
    if (field.bar)
        DrawTheShownEditBar(sprites, *field.bar);
}

inline void DrawTheOldEdit(Render::SpriteBatch& sprites, const Ui::OldWindowDrawContext& context,
                           Render::Frame::ITextDrawer& text, Ui::OldEdit& edit, bool focused,
                           const Ui::OldWindowDrawView& view = {})
{
    DrawTheEditFieldView(sprites, text, FillTheEditField(edit, focused, context, view));
}
} // namespace PortedEdit

using PortedEdit::DrawTheOldEdit;
using PortedEdit::DrawTheShownEdit;
} // namespace Client::Tests
