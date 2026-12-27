#include "CastleSiege/SiegeViewDrawing.h"

#include "CastleSiege/SiegeView.h"
#include "Core/Windows1252BestFit.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"
#include "Render/Text/TextLayout.h"
#include "Render/TextureSlot.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HelpView.h"
#include "Ui/HudPrimitives.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::CastleSiege
{
namespace
{
using Render::Text::FontKind;

constexpr Render::Color White{};
constexpr Render::Color Gray{0.5f, 0.5f, 0.5f, 1.0f};
constexpr Render::Color Orange{1.0f, 0.6f, 0.3f, 1.0f};
constexpr Render::Color ButtonHighlight{1.0f, 0.8f, 0.6f, 1.0f};
constexpr Render::PackedColor WhiteText{0xffffffffu};
constexpr Render::PackedColor LightGray{0xffdcdcdc};
constexpr Render::PackedColor BlueBack{0xff0000a0u};
// The box of a window's title (0x554180): 120 units.
constexpr std::uint32_t TitleBox = 120;

void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u = 0.0f,
          float v = 0.0f, float du = 1.0f, float dv = 1.0f)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

// A view's text in the bytes the fake letters and the fonts take.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string{});
}

// 0x623690: centered on x.
void Centered(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
              const Render::Text::TextStyle& style)
{
    const std::string bytes = BytesOf(text);
    const Render::Text::TextExtent extent = context.text.Measure(style.font, bytes);
    if (!bytes.empty())
        context.text.Draw(Render::Text::CenteredAt(x, extent, context.sprites.Screen()), y, bytes, style);
}

// 0x554180 with the title's box, at (485, 12).
void Title(Ui::GameHudContext& context, std::string_view text)
{
    const std::string bytes = BytesOf(text);
    const Render::Text::TextStyle style{.font = FontKind::Bold, .colors = {.text = LightGray}};
    const Render::Text::CenteredInBox placed =
        Render::Text::CenterInBox(context.text, style.font, bytes, Ui::WindowDrawing::BoxWidth(context, TitleBox));
    context.text.DrawColumns(485, 12, bytes, style, -placed.textColumn, placed.width);
}

void CloseButton(Ui::GameHudContext& context, const Ui::HelpView& help)
{
    Quad(context.sprites, 0x118, 470.0f, 395.0f, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f);
    if (help.shown)
        Ui::DrawHelp(context.sprites, context.text, 470, 382, BytesOf(help.text));
}

void Separators(Ui::GameHudContext& context)
{
    Quad(context.sprites, 0x117, 450.0f, 110.0f, 190.0f, 10.0f, 0.0f, 0.0f, 0.7421875f, 0.625f);
    Quad(context.sprites, 0x117, 450.0f, 290.0f, 190.0f, 10.0f, 0.0f, 0.0f, 0.7421875f, 0.625f);
}

// 0x44e930.
void Choice(Ui::GameHudContext& context, const std::string& kind, float x, float y, float width, float height)
{
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetColor(ButtonHighlight);
    sprites.ColorQuad(x - 1.0f, y - 1.0f, width + 2.0f, height + 2.0f);
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (kind == "normal")
        sprites.SetColor(White);
    Quad(sprites, kind == "elegida" ? 0x116 : 0x115, x, y, width, height);
}

// The small choices with their labels, and the big one last.
void Choices(Ui::GameHudContext& context, const SiegeWeaponView& view, const Render::Text::TextStyle& style)
{
    if (view.choices.empty())
        return;
    const bool catapult = view.mode == 1;
    const std::int32_t stride = catapult ? 58 : 95;
    const std::size_t last = view.choices.size() - 1;
    for (std::size_t index = 0; index < last; ++index)
    {
        const std::int32_t shift = static_cast<std::int32_t>(index) * stride;
        Choice(context, view.choices[index].kind, static_cast<float>(470 + shift), 140.0f, catapult ? 32.0f : 54.0f,
               catapult ? 32.0f : 42.0f);
        Centered(context, (catapult ? 485 : 496) + shift, catapult ? 152 : 156, view.choices[index].label, style);
    }
    Choice(context, view.choices[last].kind, 500.0f, 200.0f, 90.0f, 64.0f);
    Centered(context, 545, 226, view.choices[last].label, style);
}

void ActionBack(Ui::GameHudContext& context)
{
    Quad(context.sprites, 0xf0, 470.0f, 325.0f, 150.0f, 48.0f, 0.0f, 0.0f, 0.83203125f, 1.0f);
}
} // namespace

// 0x44ea60.
void DrawTheWeaponView(Ui::GameHudContext& context, const SiegeWeaponView& view)
{
    if (view.mode == 0)
        return;
    context.sprites.SetColor(White);
    Ui::WindowDrawing::DrawTheWindowBack(context.sprites, 450, 0);
    Separators(context);
    const Render::Text::TextStyle style{.font = view.font,
                                        .colors = {.text = view.textColor, .background = view.background}};
    if (view.mode == 1 || view.mode == 2)
        Title(context, view.title);
    Choices(context, view, style);
    context.sprites.SetColor(White);
    for (std::size_t line = 0; line < view.notes.size(); ++line)
        Centered(context, 545, 60 + static_cast<std::int32_t>(line) * 15, view.notes[line], style);
    context.sprites.SetColor(view.actionOn ? White : Gray);
    ActionBack(context);
    Centered(context, 545, 340, view.action,
             {.font = FontKind::BigBold,
              .colors = {.text = view.actionOn ? WhiteText : view.textColor, .background = view.background}});
    context.sprites.SetColor(White);
    CloseButton(context, view.closeHelp);
}

// 0x44ff00.
void DrawTheGateView(Ui::GameHudContext& context, const SiegeGateView& view)
{
    if (!view.shown)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(White);
    Ui::WindowDrawing::DrawTheWindowBack(sprites, 450, 0);
    Title(context, view.title);
    Separators(context);
    Render::Text::TextStyle note{.font = FontKind::Bold, .colors = {.text = LightGray}};
    Centered(context, 545, 50, view.notes[0], note);
    Centered(context, 545, 67, view.notes[1], note);
    note.colors.background = BlueBack;
    Centered(context, 545, 84, view.notes[2], note);
    Quad(sprites, view.opened ? 0x666 : 0x665, 467.0f, 120.0f, 155.0f, 168.0f, 0.0f, 0.0f, 155.0f / 256.0f,
         168.0f / 256.0f);
    ActionBack(context);
    if (view.lit)
    {
        sprites.SetColor({0.8f, 0.6f, 0.4f, 1.0f});
        sprites.SetBlend(Render::BlendMode::Additive);
        ActionBack(context);
        sprites.SetColor(White);
        sprites.SetBlend(Render::BlendMode::Opaque);
        sprites.SetBlend(Render::BlendMode::Alpha);
    }
    Centered(context, 545, 335, view.action,
             {.font = FontKind::BigBold, .colors = {.text = view.lit ? WhiteText : LightGray}});
    sprites.SetColor(White);
    CloseButton(context, view.closeHelp);
}

void DrawTheSkillView(Ui::GameHudContext& context, const SiegeSkillView& view)
{
    if (!view.shown)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    const float lit = view.enough ? 1.0f : 0.0f;
    const Render::Color color{1.0f, lit, lit, 1.0f};
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(color);
    Quad(sprites, 0x65f, 0.0f, 0.0f, 128.0f, 32.0f);
    Quad(sprites, 299, 25.0f, 4.0f, 18.0f, 24.0f, view.iconU, view.iconV, 0.0703125f, 0.08984375f);
    Ui::DrawNumber(sprites, 65.0f, 10.0f, view.points, 9.0f, 10.0f);
    Ui::DrawNumber(sprites, 85.0f, 10.0f, view.cost, 9.0f, 10.0f);
    // No arrows if the pressed one is neither of the two.
    if (view.up.empty())
        return;
    sprites.SetColor(view.up == "apretada" ? Gray : color);
    Quad(sprites, 0x649, 43.0f, 4.0f, 13.0f, 11.0f, 0.0f, 0.125f, 0.8125f, 0.34375f);
    sprites.SetColor(view.down == "apretada" ? Gray : color);
    Quad(sprites, 0x649, 43.0f, 17.0f, 13.0f, 12.0f, 0.0f, 0.5f, 0.8125f, 0.375f);
    if (view.down == "apretada")
        sprites.SetColor(color);
}

void DrawTheSkillHelpView(Ui::GameHudContext& context, const SiegeSkillView& view)
{
    if (view.help.shown)
        Ui::DrawHelp(context.sprites, context.text, 3, 77, BytesOf(view.help.text));
}

void DrawTheClockView(Ui::GameHudContext& context, const SiegeClockView& view)
{
    if (!view.shown)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(White);
    Quad(sprites, 0x6a3, static_cast<float>(view.x - 5), static_cast<float>(view.y + 5), 154.0f, 30.0f, 0.0f, 0.0f,
         154.0f / 256.0f, 0.71875f);
    if (view.dot)
    {
        sprites.SetColor(Orange);
        Quad(sprites, 0x669, static_cast<float>(view.x + 71), static_cast<float>(view.y + 16), 3.0f, 9.0f, 0.0f, 0.0f,
             0.75f, 0.5625f);
    }
    sprites.SetColor({0.0f, 0.0f, 0.0f, 1.0f});
    Ui::DrawNumber(sprites, static_cast<float>(view.x + 63), static_cast<float>(view.y + 15), view.hours, 14.0f, 14.0f);
    Ui::DrawNumber(sprites, static_cast<float>(view.x + 90), static_cast<float>(view.y + 15), view.minutes, 14.0f,
                   14.0f);
    sprites.SetColor(Orange);
    Ui::DrawNumber(sprites, static_cast<float>(view.x + 62), static_cast<float>(view.y + 14), view.hours, 14.0f, 14.0f);
    Ui::DrawNumber(sprites, static_cast<float>(view.x + 89), static_cast<float>(view.y + 14), view.minutes, 14.0f,
                   14.0f);
}

void DrawTheHoldersView(Ui::GameHudContext& context, const SwitchHoldersView& view)
{
    for (std::size_t line = 0; line < view.lines.size(); ++line)
    {
        if (view.lines[line].shown)
            Ui::DrawHelp(context.sprites, context.text, 0, SwitchLinesTop + (static_cast<int>(line) * SwitchLineStep),
                         BytesOf(view.lines[line].text));
    }
}
} // namespace Client::CastleSiege
