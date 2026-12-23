#include "Pets/PetDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Pets/GamePetWindow.h"
#include "Pets/PetView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/OriginalQuad.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HudPrimitives.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// 0x424160, 0x424e40, 0x416670, 0x4149b0 and 0x418460: 06, "La ventana de la mascota". The drawing only;
// GamePetWindow.cpp reads the game.
namespace Client::Pets
{
namespace
{
using Render::BlendMode;
using Render::Color;
using Render::Text::FontKind;
using Render::Text::TextColors;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
// The glColor3f of 0x424ad9 (unselected tab) and of 0x424c24 (frame lines).
constexpr Color OtherTabColor{0.6f, 0.6f, 0.6f, 1.0f};
constexpr Color FrameLineColor{0.9f, 0.9f, 0.6f, 1.0f};
// 0x414ac8 and 0x414aec (0x3f61e1e2 and 0x3d70f0f1).
constexpr Color DurabilityBackColor{0.2f, 0.0f, 0.0f, 1.0f};
constexpr Color DurabilityColor{0.88235295f, 0.05882353f, 0.0f, 1.0f};

// Slots from 0x61ccb0: pet1.jpg and pet2.jpg (0x61d4b0 and 0x61d4cc), win_button.tga (0x61d17a), Level_box.jpg
// (0x61cf8f); from 0x61ae60: Trading_line.jpg and command.jpg.
constexpr std::uint16_t PetButtonSlot = 0x65d;
constexpr std::uint16_t PetButtonOpenSlot = 0x65e;
constexpr std::uint16_t TabSlot = 0x646;
constexpr std::uint16_t LineSlot = 0x117;
constexpr std::uint16_t StatsBackSlot = 0xf5;
constexpr std::uint16_t CommandsSlot = 0x12c;

// 0x723910 (the horse tab is 0x424e40, the raven tab 0x416670).
constexpr std::uint8_t TabCount = 2;

// 0x4249c4..0x424a74: the pet button, fixed at (535, 395), 24 × 24 (0x4405c000 and 0x43c58000), and its help at
// (0x217, 0x17e).
constexpr float PetButtonX = 535.0f;
constexpr float PetButtonY = 395.0f;
constexpr float PetButtonSize = 24.0f;
constexpr float PetButtonUv = 0.75f;
constexpr std::int32_t PetButtonHelpX = 0x217;
constexpr std::int32_t PetButtonHelpY = 0x17e;

// 0x424ac9..0x424ba6: the tabs, every 45 from 15 (0x6b87bc); dv = 1.
constexpr std::int32_t TabStep = 45;
constexpr double TabLeft = 15.0;
constexpr float TabWidth = 49.0f;
constexpr float OtherTabTop = 67.0f;
constexpr float OtherTabHeight = 16.0f;
constexpr float ChosenTabTop = 63.0f;
constexpr float ChosenTabHeight = 20.0f;
constexpr float TabDu = 0.765625f;
// 0x424bb9..0x424c1c
constexpr float LineWidth = 190.0f;
constexpr float LineHeight = 10.0f;
constexpr float TopLineY = 80.0f;
constexpr float BottomLineY = 380.0f;
constexpr float LineDu = 0.7421875f;
constexpr float LineDv = 0.625f;
// 0x424c35..0x424ca8: the 1-point frame, 12 (0x6b8864) inside the 190 window (0x6b8a08).
constexpr double FrameInset = 12.0;
constexpr double WindowWidth = 190.0;
constexpr float FrameTop = 90.0f;
constexpr float FrameBottom = 380.0f;
constexpr float FrameWidth = 166.0f;
constexpr float FrameLeftHeight = 290.0f;
constexpr float FrameRightHeight = 291.0f;
// 0x424de1..0x424e26
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
constexpr std::int32_t HorseTabNameLeft = 0x28;
constexpr std::int32_t RavenTabNameLeft = 0x55;
constexpr std::int32_t TabNameTop = 0x46;

// 0x424e8c..0x424ec7 and 0x4166a0..0x416702: the Level_box back at x + 19 − 6 (0x6b8870 and 0x6b87f4); the horse has
// one at y = 96, the raven two, at 96 and 236 (0x8c more).
constexpr double StatsBackLeft = 19.0;
constexpr double StatsBackShift = 6.0;
constexpr double StatsBackTop = 96.0;
constexpr std::int32_t StatsBackStep = 0x8c;
constexpr std::int32_t StatsBackEnd = 0x118;
constexpr float StatsBackWidth = 75.0f;
constexpr float StatsBackHeight = 21.0f;
constexpr float StatsBackDu = 0.5859375f;
constexpr float StatsBackDv = 0.65625f;
// 0x424eff..0x424f1e: the horse's name; 0x416767..0x416772: the raven's, at the title (x + 0x23, 0x14).
constexpr std::int32_t HorseNameLeft = 0x55;
constexpr std::int32_t PetNameTop = 0x14;
// 0x424f61..0x424fb2 and 0x4241d6..0x424215: the missing-pet text in black, and on top of it.
constexpr std::int32_t MissingShadowLeft = 0x5f;
constexpr std::int32_t MissingShadowTop = 0xdc;
constexpr std::int32_t MissingLeft = 0x5e;
constexpr std::int32_t MissingTop = 0xdb;

// 0x4149b0: the level at y + 100 (0x6b86b4) and the lines from x + 24. The durability bar fill is 6 high at
// (x + 0x19, + 1).
constexpr std::int32_t LevelTop = 100;
constexpr std::int32_t LevelLeft = 0xe;
constexpr std::int32_t LineLeft = 0x18;
constexpr float DurabilityBackWidth = 145.0f;
constexpr float DurabilityBackHeight = 8.0f;
constexpr float DurabilityHeight = 6.0f;
// 0x4155c8..0x4157af: the orders, the four command.jpg icons at x + 24 (0x6b8800), u = 0.125 · k, and their text at
// (_ftol(x) + 30, _ftol(y) + 10).
constexpr std::int32_t CommandsTitleTop = 0xf0;
constexpr double CommandsLeft = 24.0;
constexpr std::array<double, 4> CommandTops{260.0, 288.0, 316.0, 344.0};
constexpr float CommandWidth = 22.0f;
constexpr float CommandHeight = 26.0f;
constexpr float CommandDu = 0.125f;
constexpr float CommandDv = 0.13671875f;
constexpr std::int32_t CommandTextLeft = 30;
constexpr std::int32_t CommandTextTop = 10;

constexpr std::int32_t RavenNameTop = 4;
constexpr float RavenGaugeTop = 16.0f;
constexpr float RavenGaugeWidth = 50.0f;
constexpr float RavenGaugeHeight = 2.0f;
// 0x4187f6..0x418895: the order's command.jpg icon at y = 5; its help at (_ftol(x), 25).
constexpr float OrderIconTop = 5.0f;
constexpr float OrderIconWidth = 16.0f;
constexpr float OrderIconHeight = 20.0f;
constexpr float OrderIconDu = 0.078125f;
constexpr float OrderIconDv = 0.10546875f;
constexpr std::int32_t OrderHelpTop = 25;

// 0x6c8e5c and 0x6c8e64.
constexpr TextColors NameColors{.text = PetColors::Name};
constexpr TextColors MissingShadowColors{.text = PetColors::MissingShadow};
constexpr TextColors MissingColors{.text = PetColors::Missing};
constexpr TextColors LevelColors{.text = PetColors::Level};
constexpr TextColors LineColors{.text = PetColors::Line, .background = PetColors::LineBackground};
constexpr TextColors LackingColors{.text = PetColors::Lacking, .background = PetColors::LineBackground};
constexpr TextColors CommandsTitleColors{.text = PetColors::CommandsTitle,
                                         .background = PetColors::CommandsTitleBackground};
constexpr TextColors RavenHudColors{.text = PetColors::RavenHud, .background = PetColors::RavenHudBackground};

using Math::F32;
using Math::Truncate;

struct Drawing
{
    const PetView& view;
    Render::SpriteBatch& sprites;
    Render::Frame::ITextDrawer& text;
    // The window's corner: always beside the character, the only case the window draws in.
    std::int32_t left = Kernel::PetLayout{}.window.left;
};

// The width of a box of the window in pixels: W · k / 640.
int BoxWidth(const Drawing& drawing, std::uint32_t designWidth)
{
    return static_cast<int>(Render::PixelsFromReferenceX(designWidth, drawing.sprites.Screen()));
}

// The view's UTF-8 as the game's Windows-1252 bytes; a text that is not UTF-8, which no fill makes, is empty.
std::string BytesOf(std::string_view utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

// 0x621b60(slot, x, y, w, h, u, v, du, dv, 1, 1, 0)
void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u,
          float v, float du, float dv)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

// 0x554180(x, y, text, 0, 0, 0): an empty text is not drawn.
void DrawPlain(Drawing& drawing, int x, int y, std::string_view bytes, FontKind font, const TextColors& colors)
{
    if (!bytes.empty())
        drawing.text.Draw(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

// 0x623690: centred on x.
void DrawCentered(Drawing& drawing, int x, int y, std::string_view utf8, FontKind font, const TextColors& colors)
{
    const std::string bytes = BytesOf(utf8);
    const int at = Render::Text::CenteredAt(x, drawing.text.Measure(font, bytes), drawing.sprites.Screen());
    DrawPlain(drawing, at, y, bytes, font, colors);
}

// 0x554180's mode 2: centred in the box of `width` pixels from x, with the box's background.
void DrawInBox(Drawing& drawing, int x, int y, std::string_view utf8, const TextColors& colors, std::uint32_t width)
{
    const std::string bytes = BytesOf(utf8);
    const Render::Text::CenteredInBox placed =
        Render::Text::CenterInBox(drawing.text, FontKind::Bold, bytes, BoxWidth(drawing, width));
    drawing.text.DrawColumns(x, y, bytes, Render::Text::TextStyle{.font = FontKind::Bold, .colors = colors},
                             -placed.textColumn, placed.width);
}

// A line of the column: mode 1 with the line box, which shows the end of a text wider than it.
void DrawLine(Drawing& drawing, const PetLine& line)
{
    const std::string bytes = BytesOf(line.text);
    const Render::Text::TextStyle style{.font = FontKind::Bold, .colors = line.lacking ? LackingColors : LineColors};
    const int width = BoxWidth(drawing, PetBoxes::Line);
    const int x = drawing.left + LineLeft;
    if (width <= 0)
    {
        DrawPlain(drawing, x, line.top, bytes, style.font, style.colors);
        return;
    }
    // GetTextExtentPoint32A's cx in 0x467060: an empty text measures "0" (0x4670ba..0x4670d0).
    const int measured =
        drawing.text.Measure(style.font, bytes.empty() ? std::string_view("0") : std::string_view(bytes)).width;
    drawing.text.DrawColumns(x, line.top, bytes, style, width < measured ? measured - width : 0, width);
}

void DrawHelp(Drawing& drawing, int x, int y, const std::string& help)
{
    Ui::DrawHelp(drawing.sprites, drawing.text, x, y, BytesOf(help));
}

// 0x424ac9..0x424b34 and 0x424b3d..0x424ba6: the unselected tab first, then the selected one.
void DrawTheTabs(Drawing& drawing)
{
    const std::int32_t left = drawing.left;
    const auto tabX = [left](std::uint8_t tab) { return F32(static_cast<double>(tab * TabStep + left) + TabLeft); };
    for (std::uint8_t tab = 0; tab < TabCount; ++tab)
    {
        if (drawing.view.tab == tab)
            continue;
        drawing.sprites.SetColor(OtherTabColor);
        Quad(drawing.sprites, TabSlot, tabX(tab), OtherTabTop, TabWidth, OtherTabHeight, 0.0f, 0.0f, TabDu, 1.0f);
    }
    for (std::uint8_t tab = 0; tab < TabCount; ++tab)
    {
        if (drawing.view.tab != tab)
            continue;
        drawing.sprites.SetColor(White);
        Quad(drawing.sprites, TabSlot, tabX(tab), ChosenTabTop, TabWidth, ChosenTabHeight, 0.0f, 0.0f, TabDu, 1.0f);
    }
}

void DrawTheFrameLines(Drawing& drawing)
{
    Render::SpriteBatch& sprites = drawing.sprites;
    const auto x = static_cast<float>(drawing.left);
    Quad(sprites, LineSlot, x, TopLineY, LineWidth, LineHeight, 0.0f, 0.0f, LineDu, LineDv);
    Quad(sprites, LineSlot, x, BottomLineY, LineWidth, LineHeight, 0.0f, 0.0f, LineDu, LineDv);
    sprites.SetColor(FrameLineColor);
    const float frameLeft = F32(static_cast<double>(x) + FrameInset);
    sprites.ColorQuad(frameLeft, FrameTop, FrameWidth, 1.0f);
    sprites.ColorQuad(frameLeft, FrameBottom, FrameWidth, 1.0f);
    sprites.ColorQuad(frameLeft, FrameTop, 1.0f, FrameLeftHeight);
    sprites.ColorQuad(F32(static_cast<double>(x) + WindowWidth - FrameInset), FrameTop, 1.0f, FrameRightHeight);
}

// 0x4249a0: the button and its help; with the window open, the back, the tabs, the frame, the close button and the
// titles.
void DrawTheButton(Drawing& drawing)
{
    const PetView& view = drawing.view;
    Quad(drawing.sprites, view.windowOpen ? PetButtonOpenSlot : PetButtonSlot, PetButtonX, PetButtonY, PetButtonSize,
         PetButtonSize, 0.0f, 0.0f, PetButtonUv, PetButtonUv);
    if (view.buttonHelp.shown)
        DrawHelp(drawing, PetButtonHelpX, PetButtonHelpY, view.buttonHelp.text);
}

void DrawTheFrame(Drawing& drawing)
{
    const PetView& view = drawing.view;
    Render::SpriteBatch& sprites = drawing.sprites;
    const std::int32_t left = drawing.left;
    Ui::WindowDrawing::DrawTheWindowBack(sprites, left, 0);
    DrawTheTabs(drawing);
    sprites.SetColor(White);
    DrawTheFrameLines(drawing);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
    // 0x424cc8..0x424d8a: the close button at (x + 25, 395) and its help.
    Ui::WindowDrawing::DrawTheCloseQuad(sprites, left, 0);
    if (view.closeHelp.shown)
        Ui::WindowDrawing::DrawTheCloseHelpBox(sprites, drawing.text, left, 0, BytesOf(view.closeHelp.text));
    sprites.SetColor(White);
    DrawInBox(drawing, left + TitleLeft, TitleTop, view.title, NameColors, PetBoxes::Title);
    DrawCentered(drawing, left + HorseTabNameLeft, TabNameTop, view.horseName, FontKind::Bold, NameColors);
    DrawCentered(drawing, left + RavenTabNameLeft, TabNameTop, view.title, FontKind::Bold, NameColors);
}

// 0x424f4d..0x424fb7 and 0x4241c3..0x424215: the big bold font, black and on top of it.
void DrawTheMissingPet(Drawing& drawing)
{
    DrawCentered(drawing, drawing.left + MissingShadowLeft, MissingShadowTop, drawing.view.missing, FontKind::BigBold,
                 MissingShadowColors);
    DrawCentered(drawing, drawing.left + MissingLeft, MissingTop, drawing.view.missing, FontKind::BigBold,
                 MissingColors);
}

void DrawTheStatsBack(Drawing& drawing, std::int32_t end)
{
    const float backX = F32(static_cast<double>(drawing.left) + StatsBackLeft - StatsBackShift);
    for (std::int32_t back = 0; back < end; back += StatsBackStep)
        Quad(drawing.sprites, StatsBackSlot, backX, F32(static_cast<double>(back) + StatsBackTop), StatsBackWidth,
             StatsBackHeight, 0.0f, 0.0f, StatsBackDu, StatsBackDv);
    drawing.sprites.SetBlend(BlendMode::Alpha);
    drawing.sprites.SetColor(White);
}

// 0x414ac8..0x414b3e
void DrawTheDurability(Drawing& drawing)
{
    Render::SpriteBatch& sprites = drawing.sprites;
    const std::int32_t left = drawing.left + LineLeft;
    const float top = drawing.view.durabilityTop;
    sprites.SetColor(DurabilityBackColor);
    sprites.ColorQuad(static_cast<float>(left), top, DurabilityBackWidth, DurabilityBackHeight);
    sprites.SetColor(DurabilityColor);
    sprites.ColorQuad(static_cast<float>(left + 1), F32(static_cast<double>(top) + 1.0), drawing.view.durabilityWidth,
                      DurabilityHeight);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
}

// 0x4149b0: the level, the life with its bar and the rest of the column.
void DrawTheStats(Drawing& drawing)
{
    const PetView& view = drawing.view;
    DrawInBox(drawing, drawing.left + LevelLeft, LevelTop, view.level, LevelColors, PetBoxes::Level);
    for (std::size_t line = 0; line < view.lines.size(); ++line)
    {
        DrawLine(drawing, view.lines[line]);
        // The bar lies under the first line, the life.
        if (line == 0)
            DrawTheDurability(drawing);
    }
}

// 0x4155c8..0x415858
void DrawTheCommands(Drawing& drawing)
{
    const PetView& view = drawing.view;
    DrawInBox(drawing, drawing.left + LevelLeft, CommandsTitleTop, view.commandsTitle, CommandsTitleColors,
              PetBoxes::Level);
    const float commandX = F32(static_cast<double>(drawing.left) + CommandsLeft);
    for (std::size_t command = 0; command < CommandTops.size(); ++command)
    {
        const auto commandY = static_cast<float>(CommandTops[command]);
        Quad(drawing.sprites, CommandsSlot, commandX, commandY, CommandWidth, CommandHeight,
             CommandDu * static_cast<float>(command), 0.0f, CommandDu, CommandDv);
        DrawPlain(drawing, Truncate(static_cast<double>(commandX)) + CommandTextLeft,
                  Truncate(static_cast<double>(commandY)) + CommandTextTop, BytesOf(view.commands[command]),
                  FontKind::Bold, LineColors);
    }
    if (view.commandHelp >= 0)
    {
        const auto command = static_cast<std::size_t>(view.commandHelp);
        DrawHelp(drawing, Truncate(static_cast<double>(commandX)), Truncate(CommandTops[command]),
                 view.commandHelpText);
    }
}

void DrawTheTab(Drawing& drawing)
{
    const PetView& view = drawing.view;
    switch (view.content)
    {
    case PetContent::None:
        return;
    case PetContent::NoHorse:
    case PetContent::NoRaven:
        DrawTheMissingPet(drawing);
        return;
    case PetContent::Horse:
        DrawTheStatsBack(drawing, StatsBackStep);
        DrawCentered(drawing, drawing.left + HorseNameLeft, PetNameTop, view.name, FontKind::Bold, NameColors);
        break;
    case PetContent::Raven:
        DrawTheStatsBack(drawing, StatsBackEnd);
        DrawInBox(drawing, drawing.left + TitleLeft, PetNameTop, view.name, NameColors, PetBoxes::Title);
        break;
    }
    DrawTheStats(drawing);
    if (view.commandsShown)
        DrawTheCommands(drawing);
}
} // namespace

void DrawThePetWindowFrom(const PetView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.characterOpen)
        return;
    Drawing drawing{.view = view, .sprites = sprites, .text = text};
    DrawTheButton(drawing);
    if (!view.windowOpen)
        return;
    DrawTheFrame(drawing);
    DrawTheTab(drawing);
}

void DrawTheRavenLabelFrom(const PetView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.ravenShown)
        return;
    Drawing drawing{.view = view, .sprites = sprites, .text = text};
    sprites.SetBlend(BlendMode::Alpha);
    // 0x41877a..0x4187b1: 0x5542f0(_ftol(x) + 50, 4, text, 0, 4, 0), which ends at x and draws no empty text.
    const std::string name = BytesOf(view.ravenName);
    if (!name.empty())
    {
        const std::int32_t at =
            Render::Text::EndingAt(view.ravenNameEnd, text.Measure(FontKind::Bold, name), sprites.Screen());
        DrawPlain(drawing, at, RavenNameTop, name, FontKind::Bold, RavenHudColors);
    }
    Ui::DrawGauge(sprites, view.ravenLeft, RavenGaugeTop, RavenGaugeWidth, RavenGaugeHeight,
                  static_cast<float>(view.gaugeFill), false, true);
    sprites.SetColor(White);
    Quad(sprites, CommandsSlot, view.orderLeft, OrderIconTop, OrderIconWidth, OrderIconHeight, view.orderU, view.orderV,
         OrderIconDu, OrderIconDv);
    if (view.orderHelp.shown)
        DrawHelp(drawing, Truncate(static_cast<double>(view.orderLeft)), OrderHelpTop, view.orderHelp.text);
}
} // namespace Client::Pets
