#include "Ui/NoticeDrawing.h"

#include "Core/PixelSize.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"

#include <string>
#include <vector>

namespace Client::Ui
{
namespace
{
// 0x6429b0: the box (message_back, slot 0x727), the OK (message_ok_b_all, 0x724) and the cancel (loding_cancel_b_all,
// 0x725), of three frames, and the code box (delete_secret_number, 0x728).
constexpr Render::TextureSlot BoxSlot{0x727};
constexpr Render::TextureSlot OkSlot = Assets::TextureSlots::OkButton;
constexpr Render::TextureSlot CancelSlot = Assets::TextureSlots::CancelButton;
constexpr Render::TextureSlot CodeBoxSlot{0x728};
constexpr int BoxWidth = 352;
constexpr int BoxHeight = 113;
// 0x6436c0's EDIT, in the code box.
constexpr int CodeLeft = 42;
constexpr int CodeTop = 84;
// 0x6429b0's base, with slot -1: black with alpha 0x80.
constexpr float BaseAlpha = 128.0f / 255.0f;
// 0x642bf0: one line centered in the box, at y + 38 (0x467060's mode 2); two, on the left, at (+25, +32) and (+25,
// +51). With DAT_05763560 in white, no background.
constexpr int OneLineTop = 38;
constexpr int TwoLinesLeft = 25;
constexpr int FirstLineTop = 32;
constexpr int SecondLineTop = 51;
constexpr Render::Text::TextStyle NoticeStyle{Render::Text::FontKind::OtherFace12,
                                              Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};

// One row, centered in the box: 0x642f44..0x642f95, 0x467060 in mode 2, the 352 box from the box's x in 640 × 480, with
// the text at (352 − cx) / 2 in pixels.
void DrawOneRow(Render::Frame::ITextDrawer& text, const Rect& box, const std::string& row, Core::PixelSize screen)
{
    const Render::Text::CenteredInBox centered = Render::Text::CenterInBox(text, NoticeStyle.font, row, BoxWidth);
    text.DrawColumns(Render::Text::DesignX(box.x, screen), Render::Text::DesignY(box.y + OneLineTop, screen), row,
                     NoticeStyle, -centered.textColumn, centered.width);
}

// Two rows on the left; an empty one leaves its place blank.
void DrawTwoRows(Render::Frame::ITextDrawer& text, const Rect& box, const std::vector<std::string>& rows,
                 Core::PixelSize screen)
{
    const int x = Render::Text::DesignX(box.x + TwoLinesLeft, screen);
    if (!rows[0].empty())
        text.Draw(x, Render::Text::DesignY(box.y + FirstLineTop, screen), rows[0], NoticeStyle);
    if (!rows[1].empty())
        text.Draw(x, Render::Text::DesignY(box.y + SecondLineTop, screen), rows[1], NoticeStyle);
}
} // namespace

void DrawNotice(const NoticeView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                const TextureSizes& sizes, Core::PixelSize screen)
{
    const Rect box{.x = view.left, .y = view.top, .width = BoxWidth, .height = BoxHeight};
    const NoticeControls controls = NoticeControlsOf(view.kind, box);
    sprites.SetBlend(Render::BlendMode::Alpha);
    DarkenTheWholeScreen(sprites, BaseAlpha);
    sprites.Image(PixelImage(BoxSlot, box, sizes(BoxSlot)));
    // 0x642f00: the box, the rows, the code box and its field, and the buttons.
    std::vector<std::string> rows;
    for (const std::string& row : view.lines)
    {
        rows.push_back(GameBytesOf(row));
    }
    if (rows.size() == 1)
        DrawOneRow(text, box, rows[0], screen);
    else if (rows.size() == 2)
        DrawTwoRows(text, box, rows, screen);
    if (controls.codeBox)
    {
        sprites.Image(PixelImage(CodeBoxSlot, *controls.codeBox, sizes(CodeBoxSlot)));
        if (!view.code.empty())
        {
            text.Draw(Render::Text::DesignX(box.x + CodeLeft, screen), Render::Text::DesignY(box.y + CodeTop, screen),
                      view.code, NoticeStyle);
        }
    }
    if (controls.ok)
    {
        sprites.Image(ButtonImageOf(OkSlot, *controls.ok, view.ok.frame, sizes));
    }
    if (controls.cancel)
    {
        sprites.Image(ButtonImageOf(CancelSlot, *controls.cancel, view.cancel.frame, sizes));
    }
}
} // namespace Client::Ui
