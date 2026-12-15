#include "FrontEnd/SelectionDrawing.h"

#include "Assets/SceneTextures.h"
#include "Core/PixelSize.h"
#include "FrontEnd/CharacterBalloons.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionViews.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/Widget.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Client::FrontEnd
{
namespace
{
using Render::Text::FontKind;

// The strip of 0x669c70 without a slot and with the alpha of +0x148: 0x8f.
constexpr float StripAlpha = 143.0f / 255.0f;
// Text 1710 of 0x63ec00, at (W − 464, y + 40), with 0xff27d9ff.
constexpr int RightTextFromRight = 464;
constexpr int TextTop = 40;
constexpr Render::Text::TextStyle RightStyle{FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xff27d9ff}}};
// 0x63ec45..0x63ecbf: the server notice (+0x511), at (x + 7, y + 40) with the same font, white on 0, before 1710.
// 0x5542f0 does not draw an empty text.
constexpr int NoticeLeft = 7;
constexpr Render::Text::TextStyle NoticeStyle{FontKind::OtherFace12,
                                              Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
// With +0x543, texts 436 and 437 centered at (320, 330) and (320, 348) of 640 × 480 (0x623690), in black on 0x8000ffff.
constexpr int BlockedCenter = 320;
constexpr std::array<int, 2> BlockedTops{330, 348};
constexpr Render::Text::TextStyle BlockedStyle{
    FontKind::OtherFace12, Render::Text::TextColors{Render::PackedColor{0xff000000}, Render::PackedColor{0x8000ffff}}};

// The base of 0x669c70(W, H, −1, 0) and the two black boxes with alpha 0x8f.
constexpr float BaseAlpha = 128.0f / 255.0f;
constexpr float BoxAlpha = 143.0f / 255.0f;
// 0x63e0a0: with DAT_05763560, no background; the values in 0xff00b4ff and the labels (1701 + i) in white, at (ax + 76)
// and (ax + 22), every 17 from ay + 10; the Dark Lord's command, the fifth, falls at ay + 78.
constexpr Render::Text::TextStyle ValueStyle{FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xff00b4ff}}};
constexpr Render::Text::TextStyle LabelStyle{FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
constexpr int ValueLeft = 76;
constexpr int LabelLeft = 22;
constexpr int FirstAttributeTop = 10;
constexpr int AttributeStep = 17;
// The description, at (x + 10, y + 355 + 12 + 19 j), in white.
constexpr int DescriptionLeft = 10;
constexpr int DescriptionTop = 355 + 12;
constexpr int DescriptionStep = 19;
// The name EDIT: the text in white (+0x9c) with DAT_05763554, and the caret of the login fields (0x468320 was not read
// in full).
constexpr Render::Text::TextStyle NameStyle{FontKind::Normal,
                                            Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
constexpr std::string_view Caret = "_";

// 0x63ca20: the balloon's box, 118 × 54, and its rows' tops.
constexpr int BalloonWidth = BalloonImageWidth;
constexpr int BalloonHeight = BalloonImageHeight;
constexpr int NameTop = 0x07;
constexpr int GuildTop = 0x17;
constexpr int ClassTop = 0x27;
constexpr Render::PackedColor GuildColor{0xffffffffu};
constexpr Render::PackedColor ClassColor{0xff27d9ffu};
// 0x63cbbc..0x63cc50: texts 1241 to 1243 in 0xffb4c8ff, above the box (y − 46 + 16 · i): the first with the bold font
// and the others with the normal one.
constexpr int ExtraTop = -0x2e;
constexpr int ExtraStep = 0x10;
constexpr Render::PackedColor ExtraColor{0xffb4c8ffu};

Render::UiImage BlackBox(const Ui::Rect& area, float alpha)
{
    return Render::UiImage{.slot = std::nullopt,
                           .x = area.x,
                           .y = area.y,
                           .width = area.width,
                           .height = area.height,
                           .color = Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = alpha}};
}

void DrawBarTexts(const SelectionBarView& view, Render::Frame::ITextDrawer& text, Core::PixelSize screen)
{
    if (!view.serverNotice.empty())
    {
        text.Draw(Render::Text::DesignX(view.left + NoticeLeft, screen),
                  Render::Text::DesignY(view.top + TextTop, screen), Ui::GameBytesOf(view.serverNotice), NoticeStyle);
    }
    if (!view.rightText.empty())
    {
        text.Draw(Render::Text::DesignX(screen.width - RightTextFromRight, screen),
                  Render::Text::DesignY(view.top + TextTop, screen), Ui::GameBytesOf(view.rightText), RightStyle);
    }
    if (!view.blocked)
    {
        return;
    }
    for (std::size_t i = 0; i < view.blockedLines.size(); ++i)
    {
        if (view.blockedLines[i].empty())
        {
            continue;
        }
        const std::string line = Ui::GameBytesOf(view.blockedLines[i]);
        const Render::Text::TextExtent extent = text.Measure(BlockedStyle.font, line);
        text.Draw(Render::Text::CenteredAt(BlockedCenter, extent, screen), BlockedTops[i], line, BlockedStyle);
    }
}

// 0x5542f0(x, y, text, 118, 2, 0) → 0x465950 → 0x467060 in mode 2: the 118-column box from x, with the text at
// (118 − cx) / 2. The box is drawn even if the text is empty.
void DrawLine(Render::Frame::ITextDrawer& text, int x, int y, const std::string& line, FontKind font,
              Render::PackedColor color)
{
    const Render::Text::TextStyle style{font, Render::Text::TextColors{.text = color}};
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(text, font, line, BalloonWidth);
    text.DrawColumns(x, y, line, style, -placed.textColumn, placed.width);
}

std::int32_t WrappedAdd(std::int32_t a, std::int32_t b)
{
    return std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(a) + std::bit_cast<std::uint32_t>(b));
}

void DrawAttributes(const CreateView& view, const CreateWindowLayout& layout, Render::Frame::ITextDrawer& text,
                    Core::PixelSize screen)
{
    const Ui::Rect& box = layout.attributes;
    int top = FirstAttributeTop;
    for (const CreateAttribute& attribute : view.attributes)
    {
        const int y = Render::Text::DesignY(box.y + top, screen);
        text.Draw(Render::Text::DesignX(box.x + ValueLeft, screen), y, attribute.value, ValueStyle);
        if (!attribute.label.empty())
        {
            text.Draw(Render::Text::DesignX(box.x + LabelLeft, screen), y, Ui::GameBytesOf(attribute.label),
                      LabelStyle);
        }
        top += AttributeStep;
    }
}

void DrawDescription(const CreateView& view, const CreateWindowLayout& layout, Render::Frame::ITextDrawer& text,
                     Core::PixelSize screen)
{
    for (std::size_t j = 0; j < view.description.size(); ++j)
    {
        text.Draw(Render::Text::DesignX(layout.box.x + DescriptionLeft, screen),
                  Render::Text::DesignY(layout.box.y + DescriptionTop + DescriptionStep * static_cast<int>(j), screen),
                  Ui::GameBytesOf(view.description[j]), LabelStyle);
    }
}

void DrawTheName(const CreateView& view, const CreateWindowLayout& layout, Render::Frame::ITextDrawer& text)
{
    if (!view.name.empty())
    {
        text.Draw(layout.nameField.x, layout.nameField.y, Ui::GameBytesOf(view.name), NameStyle);
    }
    text.Draw(layout.nameField.x + view.nameColumns, layout.nameField.y, Caret, NameStyle);
}
} // namespace

void DrawSelectionBar(const SelectionBarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                      const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    const SelectionBarLayout layout = LayoutSelectionBarAt(view.left, view.top, view.width);
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(Ui::PixelImage(SelectionDecoSlot, layout.deco, sizes(SelectionDecoSlot)));
    sprites.Image(BlackBox(layout.strip, StripAlpha));
    // 0x620a00(1) and glColor4f(1, 1, 1, 1): the strip left the texture off and its color (Q-C75).
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    DrawBarTexts(view, text, screen);
    sprites.Image(Ui::ButtonImageOf(SelectionCreateSlot, layout.create, view.create.frame, sizes));
    sprites.Image(Ui::ButtonImageOf(SelectionMenuSlot, layout.menu, view.menu.frame, sizes));
    sprites.Image(Ui::ButtonImageOf(SelectionConnectSlot, layout.connect, view.connect.frame, sizes));
    sprites.Image(Ui::ButtonImageOf(SelectionDeleteSlot, layout.remove, view.remove.frame, sizes));
}

void DrawCreateBase(Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    Ui::DarkenTheWholeScreen(sprites, BaseAlpha);
}

void DrawCreateWindow(const CreateView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                      const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    const CreateWindowLayout layout = LayoutCreateWindowAt(view.left, view.top, view.attributesHeight, screen);
    // 0x620a00(1): the normal blend with the texture (the base turned it off).
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    sprites.Image(Ui::PixelImage(CreateNameBackSlot, layout.nameBack, sizes(CreateNameBackSlot)));
    sprites.Image(BlackBox(layout.attributes, BoxAlpha));
    sprites.Image(BlackBox(layout.strip, BoxAlpha));
    // The boxes turned the texture off (Q-C75): each button's image, with its slot, turns it back on.
    for (std::size_t i = 0; i < view.classes.size(); ++i)
    {
        sprites.Image(Ui::ButtonImageOf(CreateClassSlot, layout.classes[i], view.classes[i].frame, sizes));
        static_cast<void>(Ui::DrawTheButtonLabel(text, screen, layout.classes[i],
                                                 Ui::GameBytesOf(view.classes[i].label),
                                                 view.classes[i].state == Ui::ButtonState::Pressed ||
                                                     view.classes[i].state == Ui::ButtonState::CheckedPressed,
                                                 CreateClassColors.Of(view.classes[i].state)));
    }
    sprites.Image(Ui::ButtonImageOf(CreateOkSlot, layout.ok, view.ok.frame, sizes));
    sprites.Image(Ui::ButtonImageOf(CreateCancelSlot, layout.cancel, view.cancel.frame, sizes));
    DrawAttributes(view, layout, text, screen);
    DrawDescription(view, layout, text, screen);
    DrawTheName(view, layout, text);
}

void DrawBalloons(const BalloonsView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                  const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    // 0x647050 takes the UVs from the slot's buffer at that moment.
    const Assets::TextureBufferSize buffer = sizes ? sizes(BalloonSlot) : Assets::TextureBufferSize{};
    for (const BalloonView& balloon : view.balloons)
    {
        if (!balloon.shown)
        {
            continue;
        }
        // 0x63ca47: 0x647650 draws the box where the previous draw left it (at (0, 0) the first time), with its white.
        sprites.Image(Ui::PixelImage(
            BalloonSlot,
            Ui::Rect{.x = balloon.boxLeft, .y = balloon.boxTop, .width = BalloonWidth, .height = BalloonHeight},
            buffer));
        // From pixels to 640 × 480: fild, fdiv by rx or ry and _ftol (Render::Text::DesignX and DesignY).
        const int x = Render::Text::DesignX(balloon.left, screen);
        DrawLine(text, x, Render::Text::DesignY(WrappedAdd(balloon.top, NameTop), screen),
                 Ui::GameBytesOf(balloon.name), FontKind::OtherFace12, BalloonNameColorOf(balloon.nameKind));
        DrawLine(text, x, Render::Text::DesignY(WrappedAdd(balloon.top, GuildTop), screen),
                 Ui::GameBytesOf(balloon.guild), FontKind::OtherFace12, GuildColor);
        DrawLine(text, x, Render::Text::DesignY(WrappedAdd(balloon.top, ClassTop), screen),
                 Ui::GameBytesOf(balloon.classAndLevel), FontKind::OtherFace12, ClassColor);
        if (!balloon.extraLines)
        {
            continue;
        }
        for (std::size_t line = 0; line < balloon.extra.size(); ++line)
        {
            const FontKind font = line == 0 ? FontKind::Bold : FontKind::Normal;
            const int y =
                Render::Text::DesignY(WrappedAdd(balloon.top, ExtraTop + static_cast<int>(line) * ExtraStep), screen);
            DrawLine(text, x, y, Ui::GameBytesOf(balloon.extra[line]), font, ExtraColor);
        }
    }
}
} // namespace Client::FrontEnd
