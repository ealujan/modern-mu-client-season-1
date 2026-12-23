#include "Chat/ChatLogDraw.h"

#include "Chat/ChatViews.h"
#include "Core/Windows1252.h"
#include "Kernel/StepTime.h"
#include "Protocol/Events/Events.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/ChatLog.h"
#include "Ui/ChatLogWindow.h"
#include "Ui/GameText.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Chat
{
namespace
{
constexpr std::int32_t TopLeftRect = 1;
constexpr std::int32_t RowHeight = 0xd;
// 0x45cbb0: the line above the bottom edge, or 0x65 below it in Crywolf, and in Crywolf the list at x = 0xba goes up
// to y = 0x12f.
constexpr std::int32_t RowsBottom = 0x10;
constexpr std::int32_t CrywolfRowsBelow = 0x65;
constexpr std::int32_t CrywolfListX = 0xba;
constexpr std::int32_t CrywolfListY = 0x12f;
// 0x45c460: 40 high every 3 lines, plus 10.
constexpr std::int32_t RowsPerSide = 3;
constexpr std::int32_t SideHeight = 0x28;
constexpr std::int32_t FrameExtra = 10;
// 0x45d420: the buttons, from (295, 417) every 18, of 16 x 16; their transparency goes up or down by 0.2 (0x6b8854).
constexpr float ButtonsX = 295.0f;
constexpr float ButtonsY = 417.0f;
constexpr float ButtonsStep = 18.0f;
constexpr std::int32_t ButtonPixels = 0x10;
constexpr float ButtonsFade = 0.2f;
// 0x6b8b10 and 0x6b86c4: the up arrow's box, as the bar's hover tests it.
constexpr std::int32_t ArrowBoxSize = 0xd;
constexpr std::int32_t BarColumn = 0x13;
constexpr std::int32_t ArrowColumn = 0x15;
constexpr std::int32_t ArrowAbove = 0x15;

// _ftol (0x69fd3c): truncates toward 0.
std::int32_t Truncate(double value)
{
    return static_cast<std::int32_t>(value);
}

float F32(double value)
{
    return static_cast<float>(value);
}

bool InRect(const ChatLogDrawView& view, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height)
{
    return Ui::MouseInRect(view.mouseX, view.mouseY, x, y, width, height, TopLeftRect);
}

// A button or an arrow as the drawing shows it: pressed with the left button down, or only under the mouse.
const char* PressKind(bool pressed, bool leftDown)
{
    if (!pressed)
        return "normal";
    return leftDown ? "apretado" : "encima";
}

// With the previous bar (this draw's is computed by 0x47a230 after the arrows).
int HoverOf(const Ui::ChatLogFrame& frame, const ChatLogDrawView& view)
{
    if (InRect(view, frame.x - ArrowColumn + frame.width, frame.y - frame.height + 8, ArrowBoxSize, ArrowBoxSize))
        return 1;
    if (InRect(view, frame.x - ArrowColumn + frame.width, frame.y - ArrowAbove, ArrowBoxSize, ArrowBoxSize))
        return 2;
    if (InRect(view, frame.x - BarColumn + frame.width, Truncate(frame.thumbY), Truncate(frame.thumbWidth),
               Truncate(frame.thumbHeight)))
        return 3;
    return 0;
}

// What the thumb shows: under the mouse, with the veil the drawing gives it.
const char* ThumbKind(int hover, bool allFit, const Ui::ChatLogState& log, const ChatLogDrawView& view)
{
    if (hover != 3)
        return "normal";
    if (allFit)
        return view.leftDown ? "apretado" : "encima";
    return log.state == 2 ? "arrastrado" : "encima";
}

// The frame's bar with the log in its window (0x45c460).
void FillTheBar(ChatLogView& out, const Ui::ChatLogState& log, Ui::ChatLogFrame& frame, Ui::ChatModes modes,
                const ChatLogDrawView& view)
{
    const std::int32_t sides = log.rows / RowsPerSide;
    frame.height = sides * SideHeight + FrameExtra;
    out.sides = sides;
    out.backgroundAlpha = F32(1.0 - static_cast<double>(log.alpha));
    const int hover = HoverOf(frame, view);
    out.upArrow = PressKind(hover == 1 && log.state != 2, view.leftDown);
    out.downArrow = PressKind(hover == 2 && log.state != 2, view.leftDown);
    Ui::PlaceTheLogBar(log, modes, frame);
    out.allFit = Ui::VisibleInTheLog(log, modes) < log.rows;
    out.thumb = ThumbKind(hover, out.allFit, log, view);
    out.gripPressed = log.state == 1;
    out.barTop = frame.barTop;
    out.barBottom = frame.barBottom;
    out.thumbY = frame.thumbY;
    out.thumbWidth = frame.thumbWidth;
    out.thumbHeight = frame.thumbHeight;
}

void FillTheFilterTitle(ChatLogView& out, const Ui::ChatLogState& log, Ui::ChatModes modes,
                        const ChatLogDrawContext& context, const ChatLogDrawView& view)
{
    const std::string joined = Ui::JoinedChatFilter(log);
    if (joined.empty())
        return;
    // sprintf("%s: %s", Text.bmd 754, the words).
    out.filterTitle =
        Core::DecodeWindows1252(std::string(Ui::TextAt(view.texts, Ui::FilterTitleText).value_or("")) + ": " + joined);
    context.textColors =
        Render::Text::TextColors{.text = Render::PackedColor{0xffc8dce6u},
                                 .background = Render::PackedColor{modes.placement != 1 ? 0x96000000u : 0u}};
    context.dcFont = Render::Text::FontKind::Normal;
}

// 0x45c460, the vtable + 0x7c. The frame and the bar only with the log in its window; the filter's title, always.
void FillTheFrame(ChatLogView& out, const Ui::ChatLogState& log, Ui::ChatLogFrame& frame, Ui::ChatModes modes,
                  const ChatLogDrawContext& context, const ChatLogDrawView& view)
{
    out.framed = modes.placement == 1;
    out.frameY = frame.y;
    out.width = frame.width;
    if (out.framed)
        FillTheBar(out, log, frame, modes, view);
    out.height = frame.height;
    FillTheFilterTitle(out, log, modes, context, view);
    const Kernel::StepTime& time = context.time != nullptr ? *context.time : Kernel::OriginalStepTime();
    if (time.DrawnFrame()) // 0x479080
        ++frame.blink;
}

// What the log's type paints, or none for the types 0x45cbb0 has no case for (7 or more, and the text of the 6, which
// keeps what it finds). `name` is the name's, whose normal chat is darker than its text.
std::optional<Render::Text::TextColors> ChatTypeColors(std::int32_t type, bool name)
{
    using Render::PackedColor;
    switch (type)
    {
    case 0:
        return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0x9632c8ffu}};
    case 1:
        return Render::Text::TextColors{.text = PackedColor{0xffff9664u}, .background = PackedColor{0x96000000u}};
    case 2:
        return Render::Text::TextColors{.text = PackedColor{0xff001effu}, .background = PackedColor{0x96000000u}};
    case 3:
        return Render::Text::TextColors{.text = PackedColor{name ? 0xffefdccdu : 0xffc8dce6u},
                                        .background = PackedColor{0x96000000u}};
    case 4:
        return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0x96ffc800u}};
    case 5:
        return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0xc896ff00u}};
    case 6:
        // The text of the 6 has no case: it keeps what it finds.
        if (name)
            return Render::Text::TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{0xc800c8c8u}};
        return std::nullopt;
    default:
        return std::nullopt;
    }
}

// 0x45cbb0: the kind of a type, or the colours it finds.
const char* KindOfType(std::int32_t type, bool name)
{
    if (!ChatTypeColors(type, name))
        return InheritedKind;
    return ChatTypeKinds[static_cast<std::size_t>(type)];
}

// With the log in its window, a black background is not drawn.
void ClearBlackBackground(Ui::ChatModes modes, Render::Text::TextColors& colors)
{
    if (modes.placement == 1 && (Render::BitsOf(colors.background) & 0xffffffu) == 0)
        colors.background = Render::PackedColor{};
}

void ColorTheName(Render::Text::TextColors& colors, std::int32_t type, Ui::ChatModes modes, bool blinking)
{
    if (const std::optional<Render::Text::TextColors> painted = ChatTypeColors(type, true))
        colors = *painted;
    ClearBlackBackground(modes, colors);
    if (blinking)
        std::swap(colors.text, colors.background);
}

// The row's y: the line above the bottom edge, or 0x65 below it in Crywolf (where the list at x = 0xba goes to 0x12f).
std::int32_t RowTop(Ui::ChatLogFrame& frame, const ChatLogDrawView& view, std::int32_t row)
{
    const bool crywolf = view.crywolfStage == Protocol::Events::CrywolfReadyStage ||
                         view.crywolfStage == Protocol::Events::CrywolfStartStage;
    if (!crywolf)
        return frame.y - row * RowHeight - RowsBottom;
    if (frame.x == CrywolfListX)
        frame.y = CrywolfListY;
    return frame.y - row * RowHeight + CrywolfRowsBelow;
}

// 0x45cbb0, the vtable + 0x80: the line `row` (the mode of 0x5763510 + 8 is 0 in this main.exe: without the color
// codes of "%c%c%s"). It returns the same as 0x45dec0, and adds the row the original draws to `out`.
std::int32_t FillTheRow(ChatLogView& out, const Ui::ChatLogState& log, Ui::ChatLogFrame& frame, Ui::ChatModes modes,
                        const ChatLogDrawContext& context, const ChatLogDrawView& view, std::size_t at,
                        std::int32_t row)
{
    const Ui::ChatEntry& entry = log.entries[at];
    if (modes.placement == 1 && frame.x == 0)
    {
        ++row;
        if (log.rows <= row)
            return 1;
    }
    if (!modes.showChat && entry.type == 3)
        return 0;
    if (modes.placement == 1)
    {
        if (entry.type == 1 || entry.type == 2)
            return 0;
    }
    else if (modes.placement == 0 && entry.age != 0 && log.scroll == 0)
    {
        const auto age = static_cast<std::int32_t>(entry.age);
        if (log.rows - age - row - 1 < 0)
            return row - log.rows;
        row += age;
    }
    ChatLogRow drawn;
    drawn.top = RowTop(frame, view, row);
    if (!entry.name.empty())
    {
        drawn.blinking = log.selection == log.scroll + 1 + row && frame.blink % 6 < 3;
        ColorTheName(context.textColors, entry.type, modes, drawn.blinking);
        drawn.nameKind = KindOfType(entry.type, true);
        const std::string name = Ui::NameOf(entry) + ": ";
        drawn.name = Core::DecodeWindows1252(name);
        drawn.nameWidth =
            Render::Text::DesignX(context.text.Measure(context.dcFont, name).width, context.sprites.Screen());
    }
    if (const std::optional<Render::Text::TextColors> painted = ChatTypeColors(entry.type, false))
        context.textColors = *painted;
    ClearBlackBackground(modes, context.textColors);
    drawn.textKind = KindOfType(entry.type, false);
    if (drawn.textKind == InheritedKind)
    {
        drawn.inheritedText = Render::BitsOf(context.textColors.text);
        drawn.inheritedBackground = Render::BitsOf(context.textColors.background);
    }
    drawn.text = Core::DecodeWindows1252(entry.text);
    out.rows.push_back(std::move(drawn));
    return 1;
}

// 0x45d420, through 0x45cba0 (the vtable + 0x84): the buttons appear and leave by 0.2 per draw; without the chat field
// open, the F2 one (turned off, darker and moved by one point), the size one and the transparency one, and the help of
// the one under the mouse.
void FillTheButtons(ChatLogView& out, const Ui::ChatLogState& log, Ui::ChatLogFrame& frame, Ui::ChatModes modes,
                    const ChatLogDrawContext& context, const ChatLogDrawView& view)
{
    if (log.buttonsShown == 1 && frame.buttonsAlpha < 1.0f)
        frame.buttonsAlpha = F32(static_cast<double>(frame.buttonsAlpha) + static_cast<double>(ButtonsFade));
    else if (log.buttonsShown == 0 && frame.buttonsAlpha > 0.0f)
        frame.buttonsAlpha = F32(static_cast<double>(frame.buttonsAlpha) - static_cast<double>(ButtonsFade));
    out.buttonsAlpha = frame.buttonsAlpha;
    if (frame.buttonsAlpha <= 0.0f || view.chatOpen)
        return;
    out.buttonsShown = true;
    context.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu},
                                                  .background = Render::PackedColor{0xff000000u}};
    const float second = F32(static_cast<double>(ButtonsStep) + static_cast<double>(ButtonsX));
    const float third =
        F32(static_cast<double>(ButtonsStep) + static_cast<double>(ButtonsStep) + static_cast<double>(ButtonsX));
    const std::int32_t buttonY = Truncate(static_cast<double>(ButtonsY));
    int hover = 0;
    if (InRect(view, Truncate(static_cast<double>(ButtonsX)), buttonY, ButtonPixels, ButtonPixels))
        hover = 1;
    else if (InRect(view, Truncate(static_cast<double>(second)), buttonY, ButtonPixels, ButtonPixels))
        hover = 2;
    else if (InRect(view, Truncate(static_cast<double>(third)), buttonY, ButtonPixels, ButtonPixels))
        hover = 3;
    for (std::size_t button = 0; button < out.buttons.size(); ++button)
        out.buttons[button] = PressKind(hover == static_cast<int>(button) + 1, view.leftDown);
    if (!modes.showChat)
        out.buttons[0] = "apagado";
    if (hover != 0)
    {
        const auto index = static_cast<std::size_t>(hover - 1);
        out.help = index;
        out.helpText = Core::DecodeWindows1252(Ui::TextAt(view.texts, Ui::ChatButtonHelpTexts[index]).value_or(""));
        // 0x554340 leaves the text white on a transparent background.
        context.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
    }
}
} // namespace

ChatLogView FillTheChatLog(const Ui::ChatLogState& log, Ui::ChatLogFrame& frame, Ui::ChatModes modes,
                           const ChatLogDrawContext& context, const ChatLogDrawView& view)
{
    ChatLogView out;
    FillTheFrame(out, log, frame, modes, context, view);
    std::size_t at = Ui::FirstShownInTheLog(log, modes);
    context.dcFont = Render::Text::FontKind::Normal;
    for (std::int32_t row = 0; row < log.rows; ++row)
    {
        if (at >= log.entries.size())
            break;
        const std::int32_t moved = FillTheRow(out, log, frame, modes, context, view, at, row);
        if (moved < 0)
            row -= moved;
        else if (moved == 0)
            --row;
        ++at;
    }
    FillTheButtons(out, log, frame, modes, context, view);
    out.x = frame.x;
    out.y = frame.y;
    return out;
}

void LeaveTheLogBatch(const ChatLogView& view, Render::SpriteBatch& sprites)
{
    sprites.SetColor(Render::Color{});
    // The frame, the title, each row and the buttons end with the blend off; with none of them, the blend stays.
    if (view.framed || !view.filterTitle.empty() || !view.rows.empty() || view.buttonsShown)
        sprites.SetBlend(Render::BlendMode::Opaque);
}

void LeaveTheInputBatch(const ChatInputView& view, Render::SpriteBatch& sprites)
{
    if (!view.boxShown)
        return;
    sprites.SetBlend(Render::BlendMode::Alpha);
    // The EDITs leave the alpha test off.
    if (view.fieldsShown)
        sprites.SetBlendWithoutAlphaTest();
    sprites.SetColor(Render::Color{});
}
} // namespace Client::Chat
