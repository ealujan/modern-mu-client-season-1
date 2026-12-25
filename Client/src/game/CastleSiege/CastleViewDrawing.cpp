#include "Render/SpriteVertex.h"
#include "Ui/OldControlViews.h"
#include "Ui/HelpView.h"
#include "CastleSiege/CastleViewDrawing.h"

#include "CastleSiege/CastleWindowView.h"
#include "Core/Windows1252BestFit.h"
#include "Ui/ItemMarks.h"
#include "Ui/Widget.h"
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
constexpr Render::Text::TextColors PinkText{.text = Render::PackedColor{0xff947bbbu}};
constexpr Render::Text::TextColors BlackText{.text = Render::PackedColor{0xff000000u}};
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
    else if (line.kind == "rosa")
        colors = PinkText;
    else if (line.kind == "negro")
        colors = BlackText;
    Boxed(context, line.left, line.top, line.text, bold ? FontKind::Bold : FontKind::Normal, colors);
}

void Button(Ui::GameHudContext& context, const CastleButtonView& button)
{
    if (button.shown)
        Ui::OldDraw::DrawTheShownButton(context.sprites, context.text, button.font, button.look);
}

// 0x5ee220 and the title over it.
void Back(Ui::GameHudContext& context, const Ui::BoxedText& title, std::int32_t x = Left)
{
    context.sprites.SetColor({1, 1, 1, 1});
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    Ui::WindowDrawing::DrawTheWindowBack(context.sprites, x, 0);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    Boxed(context, x, 15, title, FontKind::Bold, WhiteText);
}

void Close(Ui::GameHudContext& context, const Ui::HelpView& help, std::int32_t x = Left)
{
    static_cast<void>(Ui::WindowDrawing::DrawTheCloseButton(context, x, 0));
    if (help.shown)
        Ui::DrawHelp(context.sprites, context.text, x + CloseLeft, CloseTop - HelpAbove, BytesOf(help.text));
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
// ----- Senior's window.

constexpr std::int32_t Top = 65;

// The page's tab: the craft's page is the fourth with or without permission, and no page is none.
std::size_t ChosenTab(const std::string& page)
{
    if (page == "puertas")
        return 0;
    if (page == "estatuas")
        return 1;
    if (page == "impuestos")
        return 2;
    return page.empty() ? 4 : 3;
}

// 0x6694c0: the four tabs, and a line under those not chosen.
void SeniorTabs(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    const std::size_t chosen = ChosenTab(view.page);
    for (std::size_t tab = 0; tab < view.tabs.size(); ++tab)
    {
        const bool selected = chosen == tab;
        const auto left = view.x + 15 + 40 * static_cast<std::int32_t>(tab);
        const float gray = selected ? 1.0f : 0.6f;
        context.sprites.SetColor(view.tabs[tab].kind == "prohibida" ? Render::Color{1, 0, 0, 1}
                                                                    : Render::Color{gray, gray, gray, 1});
        const bool tall = tab == 3 ? view.fourthTabTall : selected;
        Ui::WindowDrawing::Quad(context.sprites, 0x646, static_cast<float>(left), selected ? 48.0f : 50.0f, 40,
                                tall ? 18.0f : 16.0f, 0.75f, 0.9375f);
        Boxed(context, left, selected ? 53 : 54, view.tabs[tab].label, FontKind::Bold, WhiteText);
    }
    context.sprites.SetColor({146.0f / 255, 144.0f / 255, 141.0f / 255, 1});
    for (std::size_t tab = 0; tab < view.tabs.size(); ++tab)
        if (chosen != tab)
            context.sprites.ColorQuad(static_cast<float>(view.x + 15 + 40 * static_cast<std::int32_t>(tab)), 65, 40, 1);
    Ui::OldDraw::WhiteWithTexture(context.sprites);
}

// 0x662010: a living record's bars.
void NpcBars(Render::SpriteBatch& sprites, const CastleNpcView& npc, float left, std::int32_t y)
{
    const bool statue = npc.statue;
    const float top = static_cast<float>(y - (statue ? 15 : 10));
    sprites.SetBlend(Render::BlendMode::Opaque);
    sprites.ColorQuad(left, top, npc.full, 3);
    sprites.ColorQuad(left, static_cast<float>(y - (statue ? 10 : 5)), 24, 3);
    if (statue)
        sprites.ColorQuad(left, static_cast<float>(y - 5), 24, 3);
    sprites.SetColor({1, 0, 0, 1});
    sprites.ColorQuad(left, top, npc.life, 3);
    if (!statue)
    {
        sprites.SetColor({0, 0, 0, 1});
        sprites.ColorQuad(left, top, 24, 1);
        sprites.ColorQuad(left, static_cast<float>(y - 7), 24, 1);
        sprites.ColorQuad(left, top, 1, 3);
        sprites.ColorQuad(left + 24, top, 1, 3);
    }
    sprites.SetColor({0, 1, 0, 1});
    sprites.ColorQuad(left, static_cast<float>(y - (statue ? 10 : 5)), npc.defense, 3);
    if (statue)
    {
        sprites.SetColor({1, 1, 0, 1});
        sprites.ColorQuad(left, static_cast<float>(y - 5), npc.recovery, 3);
    }
    Ui::OldDraw::WhiteWithTexture(sprites);
}

// The plan and its gates or statues.
void Plan(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    Ui::WindowDrawing::Quad(context.sprites, 0x660, static_cast<float>(view.x + 15), static_cast<float>(Top + 18), 160,
                            165, 0.625f, 0.64453125f);
    constexpr std::array<Ui::Point, 6> Gates{{{82, 53}, {64, 101}, {100, 101}, {48, 153}, {82, 153}, {116, 153}}};
    constexpr std::array<Ui::Point, 4> Statues{{{82, 38}, {82, 83}, {64, 128}, {100, 128}}};
    for (std::size_t i = 0; i < view.npcs.size(); ++i)
    {
        const CastleNpcView& npc = view.npcs[i];
        if (!npc.shown)
            continue;
        const Ui::Point place = view.page == "estatuas" ? Statues.at(i) : Gates.at(i);
        const auto left = static_cast<float>(view.x + place.x);
        const std::int32_t y = Top + place.y;
        context.sprites.SetColor({1, 1, 1, 1});
        if (npc.alive)
            NpcBars(context.sprites, npc, left, y);
        const std::uint16_t slot = npc.statue ? (npc.chosen ? 0x664 : 0x663) : (npc.chosen ? 0x662 : 0x661);
        Ui::WindowDrawing::Quad(context.sprites, slot, left, static_cast<float>(y), 24, 24, 0.75f, 0.75f);
    }
}

void Separator(Ui::GameHudContext& context, const CastleSeniorView& view, std::int32_t y)
{
    Ui::WindowDrawing::Quad(context.sprites, 0x117, static_cast<float>(view.x), static_cast<float>(y), 190, 10,
                            0.7421875f, 0.625f);
}

// A gate's or a statue's page: its title, the plan, the buttons and, for a living one, its numbers.
void Npcs(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    Line(context, view.lines.at(0));
    Plan(context, view);
    for (std::size_t button = 0; button < 4; ++button)
        Button(context, view.buttons[button]);
    if (view.lines.size() == 1)
        return;
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    for (std::size_t line = 1; line < view.lines.size(); ++line)
    {
        if (view.lines[line].slot == "mejora")
            Separator(context, view, Top + (view.page == "estatuas" ? 252 : 240));
        Line(context, view.lines[line]);
    }
}

// 0x668230's arrow: its art turned over for the one that goes down, and lit pressed.
void Arrow(Ui::GameHudContext& context, const std::string& look, std::int32_t x, std::int32_t y, bool increment)
{
    const bool pressed = look == "apretada";
    Ui::OldDraw::Quad(context.sprites, 0x649, static_cast<float>(x), static_cast<float>(y), 13, 13,
                      pressed ? 0.8125f : 0, increment ? (pressed ? 0.90625f : 0.09375f) : 0.5f,
                      pressed ? -0.8125f : 0.8125f, pressed ? -0.40625f : 0.40625f);
}

void Taxes(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    Line(context, view.lines.at(0));
    context.sprites.SetColor({0.5f, 0.6f, 0.5f, 0.5f});
    context.sprites.ColorQuad(static_cast<float>(view.x + 20), Top + 22, 140, 24);
    context.sprites.ColorQuad(static_cast<float>(view.x + 20), Top + 47, 140, 24);
    Ui::OldDraw::WhiteWithTexture(context.sprites);
    constexpr std::array<std::int32_t, 4> ArrowTops{Top + 22, Top + 34, Top + 47, Top + 59};
    for (std::size_t arrow = 0; arrow < ArrowTops.size(); ++arrow)
        Arrow(context, view.arrows[arrow], view.x + 157, ArrowTops[arrow], arrow % 2 == 0);
    for (std::size_t line = 1; line < view.lines.size(); ++line)
    {
        const std::string& slot = view.lines[line].slot;
        if (slot == "explicacion-1" || slot == "retiro-1")
        {
            Button(context, view.buttons[slot == "retiro-1" ? 5 : 4]);
            context.sprites.SetBlend(Render::BlendMode::Alpha); // 0x66875f/0x66893b, after each button.
        }
        if (slot == "dinero")
            Separator(context, view, Top + 216);
        Line(context, view.lines[line]);
    }
}

// The mark that CellWord wrote.
Ui::ItemMark MarkOfCellWord(const std::string& word)
{
    constexpr std::array<Ui::ItemMark, 9> Marks{
        Ui::ItemMark::Normal,   Ui::ItemMark::Grey,         Ui::ItemMark::Over,
        Ui::ItemMark::Refused,  Ui::ItemMark::Jewel,        Ui::ItemMark::Worn,
        Ui::ItemMark::VeryWorn, Ui::ItemMark::NearlyBroken, Ui::ItemMark::Broken};
    for (const Ui::ItemMark mark : Marks)
        for (const bool filled : {false, true})
            if (CellWord(filled, mark) == word)
                return mark;
    return Ui::ItemMark::Normal;
}

// The chaos box's cells (0x6191c0's art), as DrawTheGridBoxes places them.
void Grid(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    constexpr std::size_t Columns = 8;
    for (std::size_t cell = 0; cell < view.cells.size(); ++cell)
    {
        const std::string& word = view.cells[cell];
        const bool filled = word != "libre" && !word.starts_with("libre-");
        const float left = static_cast<float>(view.x + 15 + 20 * static_cast<std::int32_t>(cell % Columns));
        const float top = static_cast<float>(Top + 47 + 20 * static_cast<std::int32_t>(cell / Columns));
        context.sprites.SetColor(Ui::ItemMarkColor(MarkOfCellWord(word)));
        if (filled)
            Ui::WindowDrawing::Quad(context.sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
        else
            Ui::WindowDrawing::Quad(context.sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
    }
}

void Craft(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    for (const CastleTextView& line : view.lines)
    {
        if (line.slot == "aviso-1")
            Grid(context, view);
        Line(context, line);
    }
    Button(context, view.buttons[6]);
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

void DrawTheSenior(Ui::GameHudContext& context, const CastleSeniorView& view)
{
    Back(context, view.title, view.x);
    SeniorTabs(context, view);
    if (view.page == "puertas" || view.page == "estatuas")
        Npcs(context, view);
    else if (view.page == "impuestos")
        Taxes(context, view);
    else if (view.page == "mezcla" || view.page == "sin-permiso")
        Craft(context, view);
    Close(context, view.closeHelp, view.x);
}
} // namespace Client::CastleSiege
