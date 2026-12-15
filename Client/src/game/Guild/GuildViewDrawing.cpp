#include "Guild/GuildViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Guild/GuildView.h"
#include "Math/X87.h"
#include "Render/CanvasScope.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/KitColors.h"
#include "Ui/OldWindowDrawParts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Guild
{
namespace
{
using Math::F32;
using Render::BlendMode;
using Render::Text::FontKind;
using Render::Text::TextColors;
namespace Draw = Ui::WindowDrawing;

constexpr Render::Color White{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f};
// 0x65202d and 0x6520fe: the tab that is not chosen, at 0.6.
constexpr Render::Color DimTab{.red = 0.6f, .green = 0.6f, .blue = 0.6f, .alpha = 1.0f};
// 0x651f22: glColor4ub(0x92, 0x90, 0x8d, 0xff), the lines under the tabs that are not chosen.
constexpr Render::Color TabLine{
    .red = 146.0f / 255.0f, .green = 144.0f / 255.0f, .blue = 141.0f / 255.0f, .alpha = 1.0f};
constexpr TextColors TitleColors{.text = Render::PackedColor{0xffdcdcdcu}};
constexpr TextColors SecondTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                       .background = Render::PackedColor{0xff141414u}};
constexpr TextColors PageColors{.text = Render::PackedColor{0xffe6e6e6u}};
constexpr Render::PackedColor ScoreColor{0xff64ffc8u};
constexpr Render::PackedColor NoGuildColor = Ui::KitColors::Platinum;

// 0x651cd2..0x651e4f.
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
constexpr std::int32_t ScoreTop = 0x35;
constexpr std::int32_t NoGuildLeft = 0x14;
constexpr std::int32_t NoGuildTop = 0x32;
constexpr std::int32_t NoGuildStep = 0xf;
constexpr std::uint32_t TitleBoxDesignWidth = 120;

// 0x651f1c..0x652275: the tabs.
constexpr std::int32_t TabCount = 3;
constexpr std::int32_t TabLeft = 0xf;
constexpr std::int32_t TabStep = 0x36;
constexpr std::int32_t TabTop = 0x4b;
constexpr std::int32_t TabLineTop = 0x5b;
constexpr float TabLineWidth = 54.0f;
constexpr float TabLineHeight = 1.0f;
constexpr std::uint16_t TabSlot = 0x646;
constexpr float TabWidth = 52.0f;
constexpr float TabHeight = 16.0f;
constexpr float TabDu = 0.75f;
constexpr float TabDv = 0.9375f;
constexpr std::int32_t ChosenTabRise = 2;
constexpr std::int32_t TabTextBelow = 4;

// 0x64fdf0: tab 0.
constexpr float MarkBoxSide = 53.0f;
constexpr float MarkSide = 48.0f;
constexpr float InfoBoxWidth = 140.0f;
constexpr float InfoBoxHeight = 62.0f;
constexpr float NoticeBoxHeight = 95.0f;
constexpr std::int32_t InfoStep = 0xd;

// 0x46be20, 0x46cb20 and 0x46daa0: the box of palette 7 with alpha 0.4.
constexpr std::int32_t ListBoxPalette = 7;
constexpr float ListBoxAlpha = 0.4f;

// 0x46c2c0, 0x46d050 and 0x46dfa0: the rows.
constexpr std::int32_t RowLeft = 4;
constexpr float RowHeight = 13.0f;
constexpr float ChosenAlpha = 0.5f;
constexpr Render::PackedColor ChosenTextColor = Ui::KitColors::Black;
constexpr Render::PackedColor RowTextColor = Ui::KitColors::Pearl;
constexpr float StatusAlpha = 127.0f / 255.0f;
constexpr std::int32_t MemberNameLeft = 8;
constexpr std::int32_t StatusLeft = 0x2d;
constexpr std::int32_t ServerRight = 0x1e;
constexpr Render::PackedColor ServerColor{0xff00c4ffu};
constexpr float UnionMarkSide = 8.0f;
constexpr std::int32_t UnionNameLeft = 0xc;

// 0x651400: tab 2 without a union.
constexpr std::array<std::int32_t, 11> NoUnionSteps{8, 0xf, 0xf, 0xf, 0xf, 0x19, 0xf, 0xf, 0x14, 0xf, 0xf};
constexpr Render::PackedColor NoUnionColor = Ui::KitColors::White;
constexpr Render::PackedColor NoUnionBackground{0xff0000ccu};

// The guild master's window.
constexpr std::int32_t PageLeft = 0x19;
constexpr std::int32_t PageTop = 0x3c;
constexpr std::uint16_t NameFieldSlot = 0x10f;
constexpr float NameFieldWidth = 110.0f;
constexpr float NameFieldHeight = 18.0f;
constexpr float NameFieldDu = 0.859375f;
constexpr float NameFieldDv = 0.5625f;
constexpr float NameBoxWidth = 140.0f;
constexpr float NameBoxHeight = 20.0f;
constexpr std::int32_t GridSide = 8;
constexpr std::int32_t GridStep = 15;
constexpr std::int32_t PaletteRows = 2;
constexpr std::int32_t PaletteStep = 20;
constexpr double GridDrawLeft = 50.0;
constexpr double GridDrawTop = 100.0;
constexpr double PaletteDrawLeft = 15.0;
constexpr double PaletteDrawTop = 260.0;
constexpr double ChosenTop = 230.0;
constexpr double SwatchInset = 1.0;
constexpr std::int32_t GridSwatch = 13;
constexpr std::int32_t PaletteSwatch = 18;
constexpr std::int32_t ChosenSwatch = 23;
constexpr std::int32_t HelpLeft = 0x32;
constexpr std::int32_t FirstHelpTop = 0xe6;
constexpr std::int32_t SecondHelpTop = 0xf5;
constexpr std::uint16_t SwatchFrameSlot = 0x116;
constexpr double SwatchFrameOut = 1.0;
constexpr double SwatchFrameGrow = 2.0;
constexpr float SwatchDuStep = 0.03125f;
constexpr float SwatchDvStep = 0.033333335f;

// 0x6576a0 and 0x64f1c0: the positions window.
constexpr std::uint16_t BoxRowSlot = 0xfb;
constexpr std::uint16_t BoxEdgeSlot = 0xfc;
constexpr float BoxX = 214.0f;
constexpr float BoxWidth = 213.0f;
constexpr float BoxEdge = 5.0f;
constexpr float BoxRow = 40.0f;
constexpr std::int32_t BoxRowStep = 40;
constexpr std::int32_t BoxMargin = 10;
constexpr float BoxDu = 0.83203125f;
constexpr float BoxDv = 0.625f;
constexpr float BoxRestScale = 0.025f;
constexpr Render::Color BoxColor{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 0.8f};
constexpr std::int32_t PositionsBoxHeight = 0x96;
constexpr std::int32_t PositionsLeft = 0x14;
constexpr std::int32_t AssistantFrameTop = 0x13;
constexpr std::int32_t BattleMasterFrameTop = 0x27;
constexpr float PositionsFrameWidth = 170.0f;
constexpr float PositionsFrameHeight = 20.0f;
constexpr std::array<std::int32_t, 4> PositionsTextTops{0x18, 0x2e, 0x4b, 0x5d};

// 0x5a76b0..0x5a78ed: the war score.
constexpr Render::PackedColor ScoreBackground = Ui::KitColors::HalfBlack;
constexpr Render::PackedColor BlueText = Ui::KitColors::Azure;
constexpr Render::PackedColor RedText{0xff003cffu};
constexpr float MarkSize = 8.0f;
constexpr std::array<float, 2> SideMarkTops{4.0f, 19.0f};
constexpr std::array<std::int32_t, 2> SideTextTops{4, 0x13};
constexpr std::int32_t ScoreOffset = 0xd;
constexpr std::int32_t NameOffset = 0x1e;

// The texts a view holds are UTF-8; the game draws its Windows-1252 bytes, in the font and colors the drawing names.
void DrawBytes(Render::Frame::ITextDrawer& text, std::int32_t x, std::int32_t y, std::string_view utf8, FontKind font,
               const TextColors& colors)
{
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(utf8);
    if (bytes && !bytes->empty())
        text.Draw(x, y, *bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

void DrawRun(Render::Frame::ITextDrawer& text, std::int32_t x, std::int32_t y, const GuildText& run, FontKind font,
             const TextColors& colors)
{
    if (!run.boxed)
    {
        DrawBytes(text, x, y, run.text, font, colors);
        return;
    }
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(run.text);
    if (bytes)
        text.DrawColumns(x, y, *bytes, Render::Text::TextStyle{.font = font, .colors = colors}, run.column, run.width);
}

// 0x554180 with a window title's box (120 · W / 640): the text centered in it over the whole background.
void DrawInTitleBox(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, std::int32_t x, std::int32_t y,
                    std::string_view utf8, FontKind font, const TextColors& colors)
{
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(utf8);
    if (!bytes)
        return;
    const auto box = static_cast<std::int32_t>(Render::PixelsFromReferenceX(TitleBoxDesignWidth, sprites.Screen()));
    if (bytes->empty() && box == 0)
        return;
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(text, font, *bytes, box);
    text.DrawColumns(x, y, *bytes, Render::Text::TextStyle{.font = font, .colors = colors}, -placed.textColumn,
                     placed.width);
}

void DrawTheButton(const Ui::OldButtonView& button, FontKind font, Render::SpriteBatch& sprites,
                   Render::Frame::ITextDrawer& text)
{
    Ui::OldButtonView shown = button;
    // The view holds UTF-8; the game's bytes are what 0x45b2e0 draws.
    shown.label = Core::EncodeWindows1252Xp(button.label).value_or(std::string());
    Ui::OldDraw::DrawTheShownButton(sprites, text, font, shown);
}

void DrawTheCloseButton(const GuildWindowView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    Draw::DrawTheCloseQuad(sprites, view.x, view.y);
    if (!view.closeHelpShown)
        return;
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(view.closeHelp);
    if (bytes)
        Draw::DrawTheCloseHelpBox(sprites, text, view.x, view.y, *bytes);
}

TextColors RowColors(const std::string& kind)
{
    return TextColors{.text = kind.empty() ? RowTextColor : ChosenTextColor, .background = Render::PackedColor{}};
}

// 0x46c2c0, 0x46d050 and 0x46dfa0 after the rank's color: the chosen one on the white band of alpha 0.5.
void DrawTheRowBand(Render::SpriteBatch& sprites, const Ui::OldListFrame& frame, std::int32_t top,
                    const std::string& kind)
{
    if (!kind.empty())
    {
        sprites.SetColor(Render::Color{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = ChosenAlpha});
        sprites.ColorQuad(static_cast<float>(frame.left), static_cast<float>(top - 3),
                          F32(static_cast<double>(frame.width) - static_cast<double>(frame.thumbWidth) + 1.0),
                          RowHeight);
        sprites.SetColor(White);
    }
    sprites.EnableTexture();
}

// The start of 0x46be20, 0x46cb20 and 0x46daa0 and the list's own: the box, the bar, the headers, and what 0x47a810
// does before its rows.
void DrawTheListHead(const GuildListView& list, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    const Ui::OldListFrame& frame = list.frame;
    sprites.SetBlend(BlendMode::Alpha);
    Ui::OldDraw::SetThePalette(sprites, ListBoxPalette, ListBoxAlpha);
    sprites.ColorQuad(static_cast<float>(frame.left - 1), static_cast<float>(frame.top - 1),
                      static_cast<float>(frame.width + 1), static_cast<float>(frame.height + 2));
    Ui::OldDraw::WhiteWithTexture(sprites);
    Ui::OldDraw::DrawTheListFrame(sprites, frame);
    for (const GuildListHeader& header : list.headers)
        DrawBytes(text, header.left, header.top, header.text, list.headerFont, list.headerColors);
    sprites.SetColor(Render::Color{});
}

void DrawTheNoticeRow(const GuildListView& list, const GuildNoticeRowView& row, Render::SpriteBatch& sprites,
                      Render::Frame::ITextDrawer& text)
{
    sprites.SetBlend(BlendMode::Alpha);
    DrawTheRowBand(sprites, list.frame, row.top, row.kind);
    DrawBytes(text, list.frame.left + RowLeft, row.top, row.text, FontKind::Normal, RowColors(row.kind));
    sprites.SetBlend(BlendMode::Opaque);
}

struct RankLook
{
    const char* rank;
    float green;
    float blue;
};
constexpr std::array<RankLook, 3> RankLooks{
    {{"maestro", 0x64, 0x32}, {"asistente", 0x96, 0x50}, {"maestro-de-batalla", 0xc8, 0x64}}};

void DrawTheMemberRow(const GuildListView& list, const GuildMemberRowView& row, Render::SpriteBatch& sprites,
                      Render::Frame::ITextDrawer& text)
{
    const Ui::OldListFrame& frame = list.frame;
    sprites.SetBlend(BlendMode::Alpha);
    for (const RankLook& look : RankLooks)
    {
        if (row.rank != look.rank)
            continue;
        sprites.SetColor(
            Render::Color{.red = 1.0f, .green = look.green / 255.0f, .blue = look.blue / 255.0f, .alpha = StatusAlpha});
        sprites.ColorQuad(static_cast<float>(frame.left), static_cast<float>(row.top - 3),
                          F32(static_cast<double>(frame.width) - static_cast<double>(frame.thumbWidth) + 1.0),
                          RowHeight);
        sprites.SetColor(White);
    }
    DrawTheRowBand(sprites, frame, row.top, row.kind);
    const TextColors colors = RowColors(row.kind);
    const std::int32_t left = frame.left + MemberNameLeft;
    DrawBytes(text, left, row.top, row.name, FontKind::Normal, colors);
    if (!row.rank.empty())
        DrawRun(text, left + StatusLeft, row.top, row.rankText, FontKind::Normal, colors);
    if (!row.server.empty())
        DrawBytes(text, frame.left + frame.width - ServerRight, row.top, row.server, FontKind::Normal,
                  TextColors{.text = ServerColor});
    sprites.SetBlend(BlendMode::Opaque);
}

void DrawTheUnionRow(const GuildListView& list, const GuildUnionRowView& row, Render::SpriteBatch& sprites,
                     Render::Frame::ITextDrawer& text)
{
    sprites.SetBlend(BlendMode::Alpha);
    DrawTheRowBand(sprites, list.frame, row.top, row.kind);
    const std::int32_t left = list.frame.left + RowLeft;
    Draw::Quad(sprites, row.markSource.value, static_cast<float>(left), static_cast<float>(row.top), UnionMarkSide,
               UnionMarkSide, 1.0f, 1.0f);
    const TextColors colors = RowColors(row.kind);
    DrawBytes(text, left + UnionNameLeft, row.top, row.name, FontKind::Normal, colors);
    DrawBytes(text, row.numberLeft, row.top, row.number, FontKind::Normal, colors);
    sprites.SetBlend(BlendMode::Opaque);
}

void DrawTheTabs(const GuildWindowView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    sprites.SetColor(TabLine);
    for (std::int32_t index = 0; index < TabCount; ++index)
    {
        if (index == view.tab)
            continue;
        sprites.ColorQuad(static_cast<float>(view.x + TabLeft + index * TabStep),
                          static_cast<float>(view.y + TabLineTop), TabLineWidth, TabLineHeight);
    }
    sprites.SetColor(White);
    sprites.EnableTexture();
    const TextColors colors{.text = Render::PackedColor{0xffffffffu}};
    for (std::int32_t index = 0; index < TabCount; ++index)
    {
        const bool chosen = index == view.tab;
        const std::int32_t left = view.x + TabLeft + index * TabStep;
        const std::int32_t top = view.y + TabTop;
        const std::int32_t rise = chosen ? ChosenTabRise : 0;
        sprites.SetColor(chosen ? White : DimTab);
        sprites.Quad(Render::OriginalQuad{.slot = Render::TextureSlot{TabSlot},
                                          .x = static_cast<float>(left),
                                          .y = static_cast<float>(top - rise),
                                          .width = TabWidth,
                                          .height = F32(static_cast<double>(rise) + static_cast<double>(TabHeight)),
                                          .u = 0.0f,
                                          .v = 0.0f,
                                          .du = TabDu,
                                          .dv = TabDv,
                                          .scaleSize = true,
                                          .scalePosition = true,
                                          .alpha = 0.0f});
        DrawRun(text, left, top - (chosen ? 1 : 0) + TabTextBelow, view.tabs[static_cast<std::size_t>(index)].label,
                FontKind::Bold, colors);
    }
    sprites.SetColor(White);
}

void DrawTheNoticeTab(const GuildWindowView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    const std::int32_t x = view.x;
    const std::int32_t y = view.y;
    Draw::DrawTheFrame(sprites, static_cast<float>(x + 0x45), static_cast<float>(y + 0x68), MarkBoxSide, MarkBoxSide,
                       false);
    Draw::Quad(sprites, view.markSource.value, static_cast<float>(x + 0x48), static_cast<float>(y + 0x6b), MarkSide,
               MarkSide, 1.0f, 1.0f);
    Draw::DrawTheFrame(sprites, static_cast<float>(x + 0x19), static_cast<float>(y + 0xaa), InfoBoxWidth, InfoBoxHeight,
                       false);
    const std::int32_t left = x + 0x1e;
    std::int32_t top = y + 0xb2;
    for (const GuildText& line : view.info)
    {
        DrawRun(text, left, top, line, view.textFont, view.textColors);
        top += InfoStep;
    }
    top += 0x21 - InfoStep;
    DrawRun(text, left, top, view.noticeTitle, view.textFont, view.textColors);
    top += 0xa;
    DrawTheListHead(view.noticeFrame, sprites, text);
    for (const GuildNoticeRowView& row : view.notice)
        DrawTheNoticeRow(view.noticeFrame, row, sprites, text);
    top -= 0xe;
    Draw::DrawTheFrame(sprites, static_cast<float>(x + 0x19), static_cast<float>(top), InfoBoxWidth, NoticeBoxHeight,
                       false);
    DrawTheButton(view.leave, FontKind::Normal, sprites, text);
}

void DrawTheMembersTab(const GuildWindowView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (view.membersShown)
    {
        DrawTheListHead(view.membersFrame, sprites, text);
        for (const GuildMemberRowView& row : view.members)
            DrawTheMemberRow(view.membersFrame, row, sprites, text);
    }
    if (!view.masterButtonsShown)
        return;
    const FontKind font = view.membersShown ? FontKind::Normal : view.textFont;
    for (const Ui::OldButtonView& button : view.masterButtons)
        DrawTheButton(button, font, sprites, text);
}

void DrawTheUnionTab(const GuildWindowView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (view.noUnion)
    {
        std::int32_t top = view.y + 0x62;
        for (std::size_t line = 0; line < view.noUnionLines.size(); ++line)
        {
            top += NoUnionSteps[line];
            const GuildNoUnionLine& shown = view.noUnionLines[line];
            const TextColors colors =
                shown.highlighted ? TextColors{.text = NoUnionColor, .background = NoUnionBackground} : view.textColors;
            DrawBytes(text, view.x + 0xf + 0xa, top, shown.text, view.textFont, colors);
        }
        return;
    }
    DrawTheListHead(view.unionsFrame, sprites, text);
    for (const GuildUnionRowView& row : view.unions)
        DrawTheUnionRow(view.unionsFrame, row, sprites, text);
    if (!view.unionButtonsShown)
        return;
    if (view.unionKickShown)
        DrawTheButton(view.unionKick, FontKind::Normal, sprites, text);
    DrawTheButton(view.unionLeave, FontKind::Normal, sprites, text);
}
} // namespace

void DrawTheGuildWindowView(const GuildWindowView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
    Draw::DrawTheWindowBack(sprites, view.x, view.y);
    sprites.SetBlend(BlendMode::Alpha);
    DrawInTitleBox(sprites, text, view.x + TitleLeft, view.y + TitleTop, view.title, FontKind::Bold, TitleColors);
    if (view.inGuild)
        DrawInTitleBox(sprites, text, view.x + TitleLeft, view.y + ScoreTop, view.guildLine, FontKind::Bold,
                       TextColors{.text = ScoreColor});
    else
    {
        std::int32_t top = view.y + NoGuildTop;
        for (const std::string& line : view.noGuildLines)
        {
            DrawBytes(text, view.x + NoGuildLeft, top, line, FontKind::Normal, TextColors{.text = NoGuildColor});
            top += NoGuildStep;
        }
    }
    DrawTheCloseButton(view, sprites, text);
    if (!view.inGuild)
        return;
    DrawTheTabs(view, sprites, text);
    switch (view.tab)
    {
    case 0:
        DrawTheNoticeTab(view, sprites, text);
        break;
    case 1:
        DrawTheMembersTab(view, sprites, text);
        break;
    case 2:
        DrawTheUnionTab(view, sprites, text);
        break;
    default:
        break;
    }
}

namespace
{
void QuadAt(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u,
            float v, float du, float dv)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

// 0x5f1bb0(x, y, w, h, color): the 0x116 frame and the color's square, painted in the slot the fill uploaded.
void DrawTheSwatch(Render::SpriteBatch& sprites, float x, float y, std::int32_t width, std::int32_t height,
                   Render::TextureSlot source)
{
    const auto fw = static_cast<float>(width);
    const auto fh = static_cast<float>(height);
    QuadAt(sprites, SwatchFrameSlot, F32(static_cast<double>(x) - SwatchFrameOut),
           F32(static_cast<double>(y) - SwatchFrameOut), F32(static_cast<double>(fw) + SwatchFrameGrow),
           F32(static_cast<double>(fh) + SwatchFrameGrow), 0.0f, 0.0f,
           F32(static_cast<double>(fw) * static_cast<double>(SwatchDuStep)),
           F32(static_cast<double>(fh) * static_cast<double>(SwatchDvStep)));
    Draw::Quad(sprites, source.value, x, y, fw, fh, 1.0f, 1.0f);
}

// 0x653750(x, y): the grid with the new mark, the palette and the chosen color, and the two rows in the normal font.
void DrawTheMarkEditor(const SecondGuildView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    const auto fx = static_cast<double>(static_cast<float>(view.x));
    const auto fy = static_cast<double>(static_cast<float>(view.y));
    for (std::int32_t row = 0; row < GridSide; ++row)
    {
        const float top = F32(static_cast<double>(row * GridStep) + fy + GridDrawTop + SwatchInset);
        for (std::int32_t column = 0; column < GridSide; ++column)
        {
            const float left = F32(static_cast<double>(column * GridStep) + fx + GridDrawLeft + SwatchInset);
            DrawTheSwatch(sprites, left, top, GridSwatch, GridSwatch,
                          view.cellSources[static_cast<std::size_t>(row * GridSide + column)]);
        }
    }
    for (std::int32_t row = 0; row < PaletteRows; ++row)
    {
        const float top = F32(static_cast<double>(row * PaletteStep) + fy + PaletteDrawTop + SwatchInset);
        for (std::int32_t column = 0; column < GridSide; ++column)
        {
            const float left = F32(static_cast<double>(column * PaletteStep) + fx + PaletteDrawLeft + SwatchInset);
            DrawTheSwatch(sprites, left, top, PaletteSwatch, PaletteSwatch,
                          view.paletteSources[static_cast<std::size_t>(row * GridSide + column)]);
        }
    }
    DrawTheSwatch(sprites, F32(fx + PaletteDrawLeft + SwatchInset), F32(fy + ChosenTop + SwatchInset), ChosenSwatch,
                  ChosenSwatch, view.chosenSource);
    DrawBytes(text, view.x + HelpLeft, view.y + FirstHelpTop, view.firstRow, FontKind::Normal, PageColors);
    DrawBytes(text, view.x + HelpLeft, view.y + SecondHelpTop, view.secondRow, FontKind::Normal, PageColors);
}

void DrawTheBackAndNext(const SecondGuildView& view, FontKind font, Render::SpriteBatch& sprites,
                        Render::Frame::ITextDrawer& text)
{
    DrawTheButton(view.back, font, sprites, text);
    DrawTheButton(view.next, font, sprites, text);
}

void DrawTheQuestion(const SecondGuildView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (view.hasGuild)
        DrawRun(text, view.x + PageLeft, view.y + PageTop, view.guildLine, FontKind::Bold, PageColors);
    else
        DrawBytes(text, view.x + PageLeft, view.y + PageTop, view.question, FontKind::Bold, PageColors);
    DrawTheButton(view.create, FontKind::Bold, sprites, text);
    DrawTheButton(view.mark, FontKind::Bold, sprites, text);
    Draw::DrawTheCloseQuad(sprites, view.x, view.y);
    if (!view.closeHelpShown)
        return;
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(view.closeHelp);
    if (bytes)
        Draw::DrawTheCloseHelpBox(sprites, text, view.x, view.y, *bytes);
}
} // namespace

void DrawTheSecondGuildView(const SecondGuildView& view, const Ui::OldEdit& field, Render::SpriteBatch& sprites,
                            Render::Frame::ITextDrawer& text)
{
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
    Draw::DrawTheWindowBack(sprites, view.x, view.y);
    sprites.SetBlend(BlendMode::Alpha);
    DrawInTitleBox(sprites, text, view.x + TitleLeft, view.y + TitleTop, view.title, FontKind::Bold, SecondTitleColors);
    const std::int32_t x = view.x;
    const std::int32_t y = view.y;
    switch (view.page)
    {
    case 0:
        DrawTheQuestion(view, sprites, text);
        break;
    case 1:
    {
        Draw::Quad(sprites, NameFieldSlot, static_cast<float>(x + PageLeft + 0x21), static_cast<float>(y + PageTop - 4),
                   NameFieldWidth, NameFieldHeight, NameFieldDu, NameFieldDv);
        DrawBytes(text, x + PageLeft, y + PageTop, view.nameLabel, FontKind::Bold, PageColors);
        if (view.nameFieldShown)
        {
            FontKind font = view.nameField.dcFont;
            TextColors colors = PageColors;
            const Ui::OldWindowDrawContext context{
                .sprites = sprites, .text = text, .dcFont = font, .textColors = colors};
            Ui::OldDraw::DrawTheShownEdit(context, field, view.nameField, view.nameFieldFocused);
        }
        DrawTheMarkEditor(view, sprites, text);
        DrawTheBackAndNext(view, FontKind::Normal, sprites, text);
        break;
    }
    case 2:
        DrawBytes(text, x + PageLeft, y + PageTop, view.nameLabel, FontKind::Bold, PageColors);
        DrawRun(text, x + PageLeft, y + PageTop, view.guildLine, FontKind::Bold, PageColors);
        DrawTheMarkEditor(view, sprites, text);
        DrawTheBackAndNext(view, FontKind::Normal, sprites, text);
        break;
    case 3:
        Draw::DrawTheFrame(sprites, static_cast<float>(x + PageLeft), static_cast<float>(y + 0x41), NameBoxWidth,
                           NameBoxHeight, false);
        DrawRun(text, x + PageLeft, y + 0x47, view.name, FontKind::Normal, view.textColors);
        Draw::DrawTheFrame(sprites, static_cast<float>(x + 0x45), static_cast<float>(y + 0x68), MarkBoxSide,
                           MarkBoxSide, false);
        Draw::Quad(sprites, view.newMarkSource.value, static_cast<float>(x + 0x48), static_cast<float>(y + 0x6b),
                   MarkSide, MarkSide, 1.0f, 1.0f);
        DrawTheBackAndNext(view, FontKind::Normal, sprites, text);
        break;
    default:
        break;
    }
}

namespace
{
// 0x6576a0(height, y): the box from the y it chose (an integer, without float rounding).
void DrawTheDialogBox(Render::SpriteBatch& sprites, std::int32_t height, std::int32_t top)
{
    sprites.SetBlendWithoutAlphaTest();
    sprites.SetColor(BoxColor);
    auto y = static_cast<float>(top);
    Draw::Quad(sprites, BoxEdgeSlot, BoxX, y, BoxWidth, BoxEdge, BoxDu, BoxDv);
    const std::int32_t rest = height - BoxMargin;
    const std::int32_t rows = rest / BoxRowStep;
    y = F32(static_cast<double>(y) + static_cast<double>(BoxEdge));
    for (std::int32_t row = 0; row < rows; ++row)
    {
        Draw::Quad(sprites, BoxRowSlot, BoxX, y, BoxWidth, BoxRow, BoxDu, BoxDv);
        y = F32(static_cast<double>(y) + static_cast<double>(BoxRow));
    }
    if (rest > rows * BoxRowStep)
    {
        const double scaled = static_cast<double>(rest - rows * BoxRowStep) * static_cast<double>(BoxRestScale);
        const float last = F32(scaled * static_cast<double>(BoxRow));
        Draw::Quad(sprites, BoxRowSlot, BoxX, y, BoxWidth, last, BoxDu, F32(scaled * static_cast<double>(BoxDv)));
        y = F32(static_cast<double>(last) + static_cast<double>(y));
    }
    Draw::Quad(sprites, BoxEdgeSlot, BoxX, y, BoxWidth, BoxEdge, BoxDu, BoxDv);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
}
} // namespace

void DrawTheGuildPositionsView(const GuildPositionsView& view, Render::SpriteBatch& sprites,
                               Render::Frame::ITextDrawer& text)
{
    DrawTheDialogBox(sprites, PositionsBoxHeight, view.y);
    sprites.SetBlend(BlendMode::Alpha);
    const std::int32_t left = view.x + PositionsLeft;
    Draw::DrawTheFrame(sprites, static_cast<float>(left), static_cast<float>(view.y + AssistantFrameTop),
                       PositionsFrameWidth, PositionsFrameHeight, view.assistantChosen);
    DrawRun(text, left, view.y + PositionsTextTops[0], view.texts[0], view.textFont, view.textColors);
    Draw::DrawTheFrame(sprites, static_cast<float>(left), static_cast<float>(view.y + BattleMasterFrameTop),
                       PositionsFrameWidth, PositionsFrameHeight, view.battleMasterChosen);
    DrawRun(text, left, view.y + PositionsTextTops[1], view.texts[1], view.textFont, view.textColors);
    DrawRun(text, left, view.y + PositionsTextTops[2], view.texts[2], view.textFont, view.textColors);
    DrawRun(text, left, view.y + PositionsTextTops[3], view.texts[3], view.textFont, view.textColors);
    DrawTheButton(view.ok, view.textFont, sprites, text);
    DrawTheButton(view.cancel, view.textFont, sprites, text);
}

namespace
{
void DrawTheSide(float exactLeft, std::int32_t left, const GuildWarSide& side, std::size_t at,
                 Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    const TextColors colors{.text = side.kind == "equipo" ? BlueText : RedText, .background = ScoreBackground};
    Draw::Quad(sprites, side.markSource.value, exactLeft, SideMarkTops[at], MarkSize, MarkSize, 1.0f, 1.0f);
    DrawBytes(text, left + ScoreOffset, SideTextTops[at], side.score, FontKind::Bold, colors);
    DrawBytes(text, left + NameOffset, SideTextTops[at], side.name, FontKind::Bold, colors);
}
} // namespace

void DrawTheWarScoreView(const WarScoreView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    sprites.SetBlend(BlendMode::Opaque);
    if (view.shown)
    {
        sprites.SetBlend(BlendMode::Alpha);
        DrawTheSide(view.exactLeft, view.left, view.sides[0], 0, sprites, text);
        DrawTheSide(view.exactLeft, view.left, view.sides[1], 1, sprites, text);
    }
    if (!view.secondScore)
        return;
    sprites.SetBlend(BlendMode::Alpha);
    DrawTheSide(view.soccerExactLeft, view.soccerLeft, view.soccer[0], 0, sprites, text);
    DrawTheSide(view.soccerExactLeft, view.soccerLeft, view.soccer[1], 1, sprites, text);
}
} // namespace Client::Guild
