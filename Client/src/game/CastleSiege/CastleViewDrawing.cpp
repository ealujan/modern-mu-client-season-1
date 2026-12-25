#include "Render/SpriteVertex.h"
#include "Ui/OldControlViews.h"
#include "Ui/HelpView.h"
#include "CastleSiege/CastleViewDrawing.h"

#include "CastleSiege/CastleWindowView.h"
#include "Core/Windows1252BestFit.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/BoxedText.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HudPrimitives.h"
#include "Ui/OldWindowDrawParts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::CastleSiege
{
namespace
{
using Render::Text::FontKind;

constexpr std::int32_t Left = 450;
// The close button's corner from the window's, and the help's height above it (0x554340).
constexpr std::int32_t CloseLeft = 25;
constexpr std::int32_t CloseTop = 395;
constexpr std::int32_t HelpAbove = 13;

constexpr Render::Text::TextColors WhiteText{.text = Render::PackedColor{0xffffffffu}};
constexpr Render::Text::TextColors EnoughMoney{.text = Render::PackedColor{0xff64ffffu}};
constexpr Render::Text::TextColors ShortMoney{.text = Render::PackedColor{0xff3264ffu}};

// The view holds UTF-8; the game's bytes are what it draws.
std::string BytesOf(const std::string& utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

void Text(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, const std::string& text, FontKind font,
          const Render::Text::TextColors& colors)
{
    if (!text.empty())
        context.text.Draw(x, y, BytesOf(text), Render::Text::TextStyle{.font = font, .colors = colors});
}

void Boxed(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, const Ui::BoxedText& text, FontKind font,
           const Render::Text::TextColors& colors)
{
    if (!text.boxed)
    {
        Text(context, x, y, text.text, font, colors);
        return;
    }
    context.text.DrawColumns(x, y, BytesOf(text.text), Render::Text::TextStyle{.font = font, .colors = colors},
                             text.column, text.width);
}

void Line(Ui::GameHudContext& context, const CastleTextView& line)
{
    const bool bold = line.kind != "normal";
    Render::Text::TextColors colors = WhiteText;
    if (line.kind == "alcanza")
        colors = EnoughMoney;
    else if (line.kind == "no-alcanza")
        colors = ShortMoney;
    Boxed(context, line.left, line.top, line.text, bold ? FontKind::Bold : FontKind::Normal, colors);
}

void Button(Ui::GameHudContext& context, const CastleButtonView& button)
{
    if (button.shown)
        Ui::OldDraw::DrawTheShownButton(context.sprites, context.text, button.font, button.look);
}

// 0x5ee220 and the title over it.
void Back(Ui::GameHudContext& context, const Ui::BoxedText& title)
{
    context.sprites.SetColor({1, 1, 1, 1});
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    Ui::WindowDrawing::DrawTheWindowBack(context.sprites, Left, 0);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    Boxed(context, Left, 15, title, FontKind::Bold, WhiteText);
}

void Close(Ui::GameHudContext& context, const Ui::HelpView& help)
{
    static_cast<void>(Ui::WindowDrawing::DrawTheCloseButton(context, Left, 0));
    if (help.shown)
        Ui::DrawHelp(context.sprites, context.text, Left + CloseLeft, CloseTop - HelpAbove, BytesOf(help.text));
    context.sprites.SetColor({1, 1, 1, 1});
}

// 0x64dd27: the three tabs, and a line under those not chosen.
void Tabs(Ui::GameHudContext& context, const CastleRegistrationView& view)
{
    for (std::size_t tab = 0; tab < view.tabs.size(); ++tab)
    {
        const bool selected = view.tabs[tab].kind == "elegida";
        const auto left = Left + 15 + static_cast<std::int32_t>(tab) * 54;
        const float gray = selected ? 1.0f : 0.6f;
        context.sprites.SetColor({gray, gray, gray, 1});
        Ui::WindowDrawing::Quad(context.sprites, 0x646, static_cast<float>(left), selected ? 88.0f : 90.0f, 54,
                                selected ? 18.0f : 16.0f, 0.75f, 0.9375f);
        Boxed(context, left, selected ? 93 : 94, view.tabs[tab].label, FontKind::Bold, WhiteText);
    }
    context.sprites.SetColor({146.0f / 255, 144.0f / 255, 141.0f / 255, 1});
    for (std::size_t tab = 0; tab < view.tabs.size(); ++tab)
        if (view.tabs[tab].kind != "elegida")
            context.sprites.ColorQuad(static_cast<float>(Left + 15 + static_cast<std::int32_t>(tab) * 54), 105, 54, 1);
    Ui::OldDraw::WhiteWithTexture(context.sprites); // 0x64dd27: 0x459ec0 after the underlines.
}

void Row(Ui::GameHudContext& context, const Ui::OldListFrame& list, const CastleGuildRowView& row)
{
    if (!row.kind.empty())
    {
        context.sprites.SetBlend(Render::BlendMode::Alpha);
        context.sprites.SetColor({1, 1, 1, row.kind == "inscripta" ? 0.2f : 0.5f});
        context.sprites.ColorQuad(static_cast<float>(list.left), static_cast<float>(row.top - 3),
                                  static_cast<float>(list.width) - list.thumbWidth + 1, 13);
        Ui::OldDraw::WhiteWithTexture(context.sprites);
    }
    const Render::Text::TextColors colors{.text = row.color};
    Text(context, list.left + 6, row.top, row.name, FontKind::Normal, colors);
    for (const CastleColumnView& column : row.columns)
        Text(context, column.left, row.top, column.text, FontKind::Normal, colors);
}

// 0x46fe00 and 0x470d50, then their rows.
void List(Ui::GameHudContext& context, const CastleRegistrationView& view)
{
    const Ui::OldListFrame& list = *view.list;
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    Ui::OldDraw::SetThePalette(context.sprites, 7, 0.4f);
    context.sprites.ColorQuad(static_cast<float>(list.left - 1), static_cast<float>(list.top - 1),
                              static_cast<float>(list.width + 1), static_cast<float>(list.height + 2));
    Ui::OldDraw::WhiteWithTexture(context.sprites);
    Ui::OldDraw::DrawTheListFrame(context.sprites, list);
    for (const CastleTextView& line : view.lines)
        Line(context, line);
    context.sprites.SetColor(Render::Color{});
    for (const CastleGuildRowView& row : view.rows)
        Row(context, list, row);
}

void Admin(Ui::GameHudContext& context, const CastleHuntView& view)
{
    // The first five: the title line, its three notes and the box's label.
    std::size_t line = 0;
    for (; line < view.lines.size() && view.lines[line].slot != "casilla"; ++line)
        Line(context, view.lines[line]);
    Ui::OldDraw::DrawTheCheckbox(context.sprites, 485, 115, view.allowed);
    Line(context, view.lines.at(line++));
    Text(context, 485, 133, view.fee, FontKind::Normal, WhiteText);
    context.sprites.SetColor({0, 0, 0, 0.3f});
    context.sprites.ColorQuad(470, 185, 90, 30);
    context.sprites.SetBlend(Render::BlendMode::Alpha); // 0x64a2bb, after the untextured background.
    context.sprites.SetColor({1, 1, 1, 1});
    Line(context, view.lines.at(line++));
    Text(context, view.editedLeft, 195, view.edited, FontKind::Normal, WhiteText);
    Text(context, view.unitLeft, 195, view.unit, FontKind::Normal, WhiteText);
    Button(context, view.buttons[1]);
    Button(context, view.buttons[2]);
    context.sprites.SetBlend(Render::BlendMode::Alpha); // 0x64a3b4, after the minus button.
    Ui::OldDraw::Quad(context.sprites, 9, 570, 185, 16, 12, 0, 0.99f, 1, -0.96875f);
    Ui::OldDraw::Quad(context.sprites, 9, 570, 206, 16, 12, 0, 0, 1, 1);
    Button(context, view.buttons[0]);
    context.sprites.SetBlend(Render::BlendMode::Alpha); // 0x64a43a, after applying the price.
    for (; line < view.lines.size(); ++line)
        Line(context, view.lines[line]);
    Button(context, view.buttons[3]);
}
} // namespace

void DrawTheRegistration(Ui::GameHudContext& context, const CastleRegistrationView& view)
{
    Back(context, view.title);
    Boxed(context, Left, 56, view.master, FontKind::Bold, WhiteText);
    Boxed(context, Left, 71, view.guild, FontKind::Bold, WhiteText);
    Tabs(context, view);
    if (view.list)
        List(context, view);
    else
        for (const CastleTextView& line : view.lines)
            Line(context, line);
    Button(context, view.button);
    Close(context, view.closeHelp);
}

void DrawTheHunt(Ui::GameHudContext& context, const CastleHuntView& view)
{
    if (view.mode.empty())
        return;
    Back(context, view.title);
    if (view.mode == "administrador")
        Admin(context, view);
    else
    {
        for (const CastleTextView& line : view.lines)
            Line(context, line);
        Button(context, view.buttons[3]);
    }
    Close(context, view.closeHelp);
}
} // namespace Client::CastleSiege
