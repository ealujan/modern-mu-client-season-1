#include "Hud/CharacterDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/CharacterView.h"
#include "Hud/GameCharacterHud.h"
#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameWindowDrawing.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// 0x5ee2e0 (10336 bytes) and the range of 0x5f7440 that follows it, checked against the PE c32bbd5f: 06, "La ventana
// del personaje". The drawing only; GameCharacterHud.cpp reads the game.
namespace Client::Hud
{
namespace
{
using Math::F32;
using Render::BlendMode;
using Render::Color;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Ui::WindowDrawing::Quad;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};

struct Drawing
{
    const CharacterView& view;
    std::int32_t x;
    std::int32_t y;
    Render::SpriteBatch& sprites;
    Render::Frame::ITextDrawer& text;
};

// The view's UTF-8 as the game's Windows-1252 bytes; a text that is not UTF-8, which no fill makes, is empty.
std::string BytesOf(std::string_view utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

// The width of a 0x554180 box in pixels: W · k / 640.
std::int32_t BoxWidth(const Drawing& drawing, std::uint32_t designWidth)
{
    return static_cast<std::int32_t>(Render::PixelsFromReferenceX(designWidth, drawing.sprites.Screen()));
}

// 0x554180(x, y, text, box, 1, p6) → 0x467060 in mode 2 (0x46711b..0x467132, Render::Text::CenterInBox): (box − cx) / 2
// with C division, the box of cx + 2 · that columns from x and the text shifted by that; wider than the box, the
// center shows. Empty and without a box, nothing (0x467077..0x467082).
void DrawCentered(Drawing& drawing, int x, int y, std::string_view utf8, FontKind font, const TextColors& colors,
                  std::uint32_t designWidth)
{
    const std::string text = BytesOf(utf8);
    const Render::Text::CenteredInBox placed =
        Render::Text::CenterInBox(drawing.text, font, text, BoxWidth(drawing, designWidth));
    drawing.text.DrawColumns(x, y, text, Render::Text::TextStyle{.font = font, .colors = colors}, -placed.textColumn,
                             placed.width);
}

// 0x554180(x, y, text, width, 0, 0) → 0x467060 in mode 1 (0x467102..0x467119): with the width, the box of that width
// from x; if the text is wider, it shows from column cx − width.
void DrawFromLeft(Drawing& drawing, int x, int y, std::string_view utf8, FontKind font, const TextColors& colors,
                  std::uint32_t designWidth)
{
    const std::string text = BytesOf(utf8);
    const Render::Text::TextStyle style{.font = font, .colors = colors};
    const int width = BoxWidth(drawing, designWidth);
    if (width <= 0)
    {
        drawing.text.Draw(x, y, text, style);
        return;
    }
    // GetTextExtentPoint32A's cx in 0x467060: an empty text measures "0" (0x4670ba..0x4670d0).
    const int measured =
        drawing.text.Measure(font, text.empty() ? std::string_view("0") : std::string_view(text)).width;
    drawing.text.DrawColumns(x, y, text, style, width < measured ? measured - width : 0, width);
}

// A line under a stat: white or `color` on the half black, in the normal font, 130 wide.
void DrawLine(Drawing& drawing, int top, std::string_view text, Render::PackedColor color = CharacterColors::Line)
{
    DrawFromLeft(drawing, drawing.x + 0x18, drawing.y + top, text, FontKind::Normal,
                 TextColors{.text = color, .background = CharacterColors::LineBackground}, 130);
}

void DrawStat(Drawing& drawing, int top, const CharacterStat& stat)
{
    const Render::PackedColor color =
        stat.kind == StatKind::Added ? CharacterColors::AddedStat : CharacterColors::BaseStat;
    DrawCentered(drawing, drawing.x + 0xe, drawing.y + top, stat.text, FontKind::Bold,
                 TextColors{.text = color, .background = Render::PackedColor{}}, 70);
}

// 0x5ee2e0..0x5ee7f0: the background, the name, the class and the server, and the stats' backgrounds.
void DrawTheHeader(Drawing& drawing)
{
    const CharacterView& view = drawing.view;
    Render::SpriteBatch& sprites = drawing.sprites;
    const std::int32_t x = drawing.x;
    const std::int32_t y = drawing.y;
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
    const auto left = static_cast<float>(x);
    const auto top = static_cast<float>(y);
    Quad(sprites, 0x104, left, top, 190.0f, 256.0f, 0.7421875f, 1.0f);
    Quad(sprites, 0x105, left, F32(static_cast<double>(top) + 256.0), 190.0f, 177.0f, 0.7421875f, 0.69140625f);
    sprites.SetBlend(BlendMode::Alpha);
    const TextColors name{.text = PkNameColor(view.pkLevel), .background = CharacterColors::NameBackground};
    DrawCentered(drawing, x + 0x23, y + 0xc, view.name, FontKind::Bold, name, 120);
    sprites.SetColor(Color{1.0f, 1.0f, 1.0f, view.classAlpha});
    DrawCentered(drawing, x + 0x16, y + 0x16, view.className, FontKind::Bold, name, 150);
    sprites.SetColor(Color{1.0f, 1.0f, 1.0f, view.serverAlpha});
    DrawCentered(drawing, x + 0x16, y + 0x16, view.server, FontKind::Bold, name, 150);
    sprites.SetColor(White);
    // 0x5ee786..0x5ee7f0: [0x6c9330] buttons and one more of backgrounds, every 60.
    const std::int32_t backs = (view.darkLord ? 5 : 4) + 1;
    const float backLeft = F32(static_cast<double>(left) + 19.0 - 6.0);
    const float backTop = F32(static_cast<double>(top) + 60.0 - 4.0);
    for (std::int32_t i = 0; i < backs; ++i)
        Quad(sprites, 0xf5, backLeft, F32(static_cast<double>(i * 60) + static_cast<double>(backTop)), 75.0f, 21.0f,
             0.5859375f, 0.65625f);
}

// 0x5ee7f0..0x5eee60: the level, the experience and the points line.
void DrawTheLevel(Drawing& drawing)
{
    const CharacterView& view = drawing.view;
    const std::int32_t x = drawing.x;
    const std::int32_t y = drawing.y;
    DrawCentered(drawing, x + 0xe, y + 0x3c, view.level, FontKind::Bold,
                 TextColors{.text = CharacterColors::Level, .background = Render::PackedColor{}}, 82);
    DrawFromLeft(drawing, x + 0x18, y + 0x50, view.experience, FontKind::Normal,
                 TextColors{.text = CharacterColors::Line, .background = CharacterColors::LineBackground}, 145);
    DrawFromLeft(drawing, x + 0x18, y + 0x5f, view.pointsLine, FontKind::Bold,
                 TextColors{.text = CharacterColors::PointsLine, .background = CharacterColors::LineBackground}, 130);
}

// 0x5eee60..0x5f0236: the strength and the damage, the agility, the defense and the speed.
void DrawStrengthAndAgility(Drawing& drawing)
{
    const CharacterView& view = drawing.view;
    DrawStat(drawing, 0x78, view.stats[0]);
    DrawLine(drawing, 0x8c, view.damage, view.damageHighlighted ? CharacterColors::AddedStat : CharacterColors::Line);
    DrawStat(drawing, 0xb4, view.stats[1]);
    DrawLine(drawing, 200, view.defense);
    DrawLine(drawing, 0xd7, view.speed);
}

// 0x5f070b..0x5f0884: the points to distribute and one button per stat, pressed with the button down over it.
void DrawThePointsToDistribute(Drawing& drawing)
{
    const CharacterView& view = drawing.view;
    DrawCentered(drawing, drawing.x + 0x5f, drawing.y + 0x32, view.points, FontKind::Bold,
                 TextColors{.text = CharacterColors::LevelUp, .background = CharacterColors::LevelUpBackground}, 80);
    const std::int32_t buttons = view.darkLord ? 5 : 4;
    const float left = F32(static_cast<double>(static_cast<float>(drawing.x)) + 125.0);
    for (std::int32_t i = 0; i < buttons; ++i)
    {
        const float top = F32(static_cast<double>(i * 60) + static_cast<double>(static_cast<float>(drawing.y)) + 115.0);
        Quad(drawing.sprites, view.pressed[static_cast<std::size_t>(i)] ? 0x121 : 0x120, left, top, 24.0f, 24.0f, 0.75f,
             0.75f);
    }
}

// 0x5f0236..0x5f0b29: the vitality, the life, the energy, the mana, the magic, the skill damage, the points to
// distribute, the letters and the Dark Lord's command.
void DrawTheVitality(Drawing& drawing)
{
    const CharacterView& view = drawing.view;
    DrawStat(drawing, 0xf0, view.stats[2]);
    DrawLine(drawing, 0x104, view.life);
    DrawStat(drawing, 300, view.stats[3]);
    DrawLine(drawing, 0x140, view.mana);
    if (!view.magic.empty())
        DrawLine(drawing, 0x14f, view.magic);
    if (!view.skillDamage.empty())
        DrawLine(drawing, view.skillDamageLower ? 0x15e : 0x14f, view.skillDamage);
    if (view.pointsShown)
        DrawThePointsToDistribute(drawing);
    DrawCentered(drawing, drawing.x + 0x5b, drawing.y + 0x41, view.letters, FontKind::Normal,
                 TextColors{.text = CharacterColors::PointsLine, .background = CharacterColors::LineBackground}, 84);
    if (view.darkLord)
        DrawStat(drawing, 0x168, view.stats[4]);
}
} // namespace

void DrawTheCharacterWindowFrom(const CharacterView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                                Render::Frame::ITextDrawer& text)
{
    Drawing drawing{.view = view, .x = x, .y = y, .sprites = sprites, .text = text};
    DrawTheHeader(drawing);
    DrawTheLevel(drawing);
    DrawStrengthAndAgility(drawing);
    DrawTheVitality(drawing);
    // 0x5f74a3..0x5f759a: the close button at (x + 25, y + 395) and its help when hovered.
    sprites.SetColor(White);
    Ui::WindowDrawing::DrawTheCloseQuad(sprites, x, y);
    if (view.closeHelp.shown)
        Ui::WindowDrawing::DrawTheCloseHelpBox(sprites, text, x, y, BytesOf(view.closeHelp.text));
}
} // namespace Client::Hud
