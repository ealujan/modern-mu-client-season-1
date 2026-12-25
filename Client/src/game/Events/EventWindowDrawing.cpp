#include "Events/EventWindowDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Events/EventWindowPlaces.h"
#include "Kernel/WorldState.h"
#include "Math/X87.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/ChatInput.h"
#include "Ui/EditView.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HudPrimitives.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Events/EventWindowView.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Events
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::Text::FontKind;
namespace Npc = EventNpcPlaces;
namespace Chip = EventChipPlaces;
namespace Drawing = Ui::WindowDrawing;

// The buttons: Interface\... 0xf0, with du = 0.83203125 (0x3f550000).
constexpr std::uint16_t ButtonSlot = 0xf0;
constexpr float ButtonDu = 0.83203125f;
// 0x5f6918..0x5f695b: frame 0x10f at (x + 3, y + 10), 113 × 18 with du 0.8828125 and dv 0.5625.
constexpr std::uint16_t SerialFrameSlot = 0x10f;
constexpr float SerialFrameLeft = 3.0f;
constexpr float SerialFrameTop = 10.0f;
constexpr float SerialFrameWidth = 113.0f;
constexpr float SerialFrameHeight = 18.0f;
constexpr float SerialFrameDu = 0.8828125f;
constexpr float SerialFrameDv = 0.5625f;
// 0x5f11c2: the help goes 13 higher than the close button.
constexpr std::int32_t HelpAbove = 0xd;

constexpr Render::Text::TextColors DevilSquareColors{.text = Render::PackedColor{0xc41432ffu},
                                                     .background = Render::PackedColor{0x101000u}};
constexpr Render::Text::TextColors BloodCastleColors{.text = Render::PackedColor{0xdcffdcbeu},
                                                     .background = Render::PackedColor{0x101000u}};
constexpr Render::Text::TextColors NpcTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                                  .background = Render::PackedColor{0xff141414u}};
constexpr Render::Text::TextColors WhiteText{.text = Render::PackedColor{0xffffffffu}};
constexpr Render::Text::TextColors TitleColors{.text = Render::PackedColor{0xfff0ff96u}};
constexpr Render::Text::TextColors BodyColors{.text = Render::PackedColor{0xffd2e6ffu}};
constexpr Render::Text::TextColors SerialNoteColors{.text = Render::PackedColor{0xff67bfdfu}};
constexpr Render::Text::TextColors HoveredConfirmColors{.text = Render::PackedColor{0xff697370u}};
constexpr Render::Text::TextColors SerialResultColors{.text = Render::PackedColor{0xff67d2ffu}};
constexpr Render::Text::TextColors CountColors{.text = Render::PackedColor{0xff0096d4u}};

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Render::Color Black{0.0f, 0.0f, 0.0f, 1.0f};
constexpr Render::Color Pressed{0.4f, 0.4f, 0.4f, 1.0f};
constexpr Render::Color Dimmed{0.6f, 0.6f, 0.6f, 1.0f};
constexpr Render::Color SquareColor{0.9f, 0.8f, 0.7f, 1.0f};
constexpr Render::Color BridgeColor{0.7f, 0.7f, 0.9f, 1.0f};
constexpr Render::Color ClosedBridgeColor{0.4f, 0.4f, 0.5f, 1.0f};

std::string BytesOf(const std::string& utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

// 0x554180(x, y, text, 0, 0, 0) without what it measures.
void Text(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, const std::string& text, FontKind font,
          const Render::Text::TextColors& colors)
{
    if (!text.empty())
        context.text.Draw(x, y, BytesOf(text), Render::Text::TextStyle{.font = font, .colors = colors});
}

// 0x623690: the same, with x the text's middle.
void Centered(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, const std::string& text, FontKind font,
              const Render::Text::TextColors& colors)
{
    const Render::Text::TextExtent extent = context.text.Measure(font, BytesOf(text));
    Text(context, Render::Text::CenteredAt(x, extent, context.sprites.Screen()), y, text, font, colors);
}

// 0x554180(x, y, text, design · W / 640, 1, ·): the text centered in its box.
void Boxed(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, const std::string& text, std::uint32_t design,
           FontKind font, const Render::Text::TextColors& colors)
{
    const std::string bytes = BytesOf(text);
    const std::int32_t box = Drawing::BoxWidth(context, design);
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, font, bytes, box);
    context.text.DrawColumns(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors}, -placed.textColumn,
                             placed.width);
}

// A row's button and its text, from the box the fill measured.
void Row(Ui::GameHudContext& context, const EventRowView& row, float top, float height, std::int32_t textLeft,
         const Render::Text::TextColors& colors)
{
    const float left = F32(static_cast<double>(Npc::WindowLeft) + Npc::ButtonLeft);
    Drawing::Quad(context.sprites, ButtonSlot, left, top, Npc::ButtonWidth, height, ButtonDu, 1.0f);
    context.text.DrawColumns(Truncate(left) + textLeft, Truncate(top) + Npc::RowTextTop, BytesOf(row.text.text),
                             Render::Text::TextStyle{.font = FontKind::Bold, .colors = colors}, row.text.column,
                             row.text.width);
}

// 0x5f5d52 and 0x5f649d: glColor3f(1, 1, 1), the title, the normal blend and the bottom texts.
void TitleAndStory(Ui::GameHudContext& context, const EventNpcView& view, std::int32_t storyTop)
{
    context.sprites.SetColor(White);
    Boxed(context, Npc::WindowLeft + Npc::TitleLeft, Npc::WindowTop + Npc::TitleTop, view.title, Npc::TitleBox,
          FontKind::Bold, NpcTitleColors);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    for (std::size_t line = 0; line < view.story.size(); ++line)
        Boxed(context, Npc::WindowLeft + Npc::StoryLeft,
              Npc::WindowTop + storyTop + static_cast<std::int32_t>(line) * Npc::StoryStep, view.story[line],
              Npc::StoryBox, FontKind::Normal, WhiteText);
    context.sprites.SetBlend(Render::BlendMode::Opaque);
}

// 0x5f6646..0x5f6865: window 4's button, or the others' except 3.
void DrawTheTopButton(Ui::GameHudContext& context, const EventChipView& view)
{
    const bool muto = view.type == "muto";
    const bool pressed = view.button == "apretado";
    FontKind font = view.titleFont;
    if (pressed)
    {
        font = FontKind::Normal;
        context.sprites.SetColor(Pressed);
    }
    else if (!muto)
    {
        font = view.button == "normal" ? FontKind::Bold : FontKind::Normal;
        context.sprites.SetColor(view.button == "normal" ? White : Pressed);
    }
    Drawing::Quad(context.sprites, ButtonSlot, static_cast<float>(Chip::ButtonLeft),
                  static_cast<float>(muto ? Chip::MutoButtonTop : Chip::ChipButtonTop),
                  static_cast<float>(Chip::ButtonWidth),
                  static_cast<float>(muto ? Chip::MutoButtonHeight : Chip::ChipButtonHeight), ButtonDu, 1.0f);
    Centered(context, Chip::ButtonTextLeft, muto ? Chip::MutoButtonTextTop : Chip::ChipButtonTextTop, view.buttonText,
             font, BodyColors);
}

// 893, 916, 917 and 894 above the entry.
void DrawTheSerialTexts(Ui::GameHudContext& context, const EventChipView& view, std::int32_t middle, std::int32_t row)
{
    for (std::size_t line = 0; line < view.serialTexts.size(); ++line)
        Centered(context, middle, row - Chip::SerialTextAbove[line], view.serialTexts[line],
                 line == 3 ? FontKind::Bold : view.titleFont, line == 0 ? BodyColors : SerialNoteColors);
}

// 0x5f696d..0x5f69e3: the EDIT, its text, scroll and selection its own; the view gives the font, the caret and the
// black under it.
void DrawTheSerialField(Ui::GameHudContext& context, const Ui::EditView& field)
{
    // The drawing paints the text in the EDIT's own ink and reads nothing of the DC's.
    FontKind font = field.dcFont;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext drawing{.sprites = context.sprites,
                                           .text = context.text,
                                           .dcFont = font,
                                           .textColors = colors,
                                           .arrowHeld = context.arrowHeld};
    Ui::OldDraw::DrawTheShownEdit(drawing, context.world.ChatInput().dialogEdit, field, true);
}

// 0x5f6a43..0x5f6b47: the confirm button, 40 lower, and its text.
void DrawTheConfirmButton(Ui::GameHudContext& context, const EventChipView& view, float left, float top)
{
    if (view.confirm == "apretado")
        context.sprites.SetColor(Pressed);
    Drawing::Quad(context.sprites, ButtonSlot, left, top, static_cast<float>(Chip::ButtonWidth),
                  static_cast<float>(Chip::ChipButtonHeight), ButtonDu, 1.0f);
    Centered(context, Truncate(F32(static_cast<double>(left) + Chip::ConfirmTextLeft)),
             Truncate(F32(static_cast<double>(top) + Chip::ConfirmTextTop)), view.confirmText, FontKind::Normal,
             view.confirm == "encima" ? HoveredConfirmColors : TitleColors);
}

// 0x5f6872..0x5f6b47: the serial number entry, with x = 450 + 35 and y = the corner + 250.
void DrawTheSerialEntry(Ui::GameHudContext& context, const EventChipView& view)
{
    const float left = F32(static_cast<double>(Chip::SerialLeft) + static_cast<double>(Chip::SerialShift));
    const float top = F32(static_cast<double>(view.y) + static_cast<double>(Chip::SerialTop));
    const std::int32_t middle = Truncate(F32(static_cast<double>(left) + static_cast<double>(Chip::SerialTextShift)));
    DrawTheSerialTexts(context, view, middle, Truncate(top));
    Drawing::Quad(context.sprites, SerialFrameSlot, F32(static_cast<double>(left) + SerialFrameLeft),
                  F32(static_cast<double>(top) + SerialFrameTop), SerialFrameWidth, SerialFrameHeight, SerialFrameDu,
                  SerialFrameDv);
    if (view.field)
        DrawTheSerialField(context, *view.field);
    DrawTheConfirmButton(context, view, left, F32(static_cast<double>(top) + static_cast<double>(Chip::ConfirmBelow)));
}

// 0x5f65df: the title, in a box when the NPC table has 236.
void DrawTheChipTitle(Ui::GameHudContext& context, const EventChipView& view)
{
    const std::int32_t x = Chip::WindowLeft + Chip::TitleLeft;
    const std::int32_t y = Chip::WindowTop + Chip::TitleTop;
    if (view.titled)
        Boxed(context, x, y, view.title, Npc::TitleBox, view.titleFont, TitleColors);
}

// 0x5f6b4c..0x5f6c66: the close button and its help.
void DrawTheClose(Ui::GameHudContext& context, const EventChipView& view)
{
    static_cast<void>(Drawing::DrawTheCloseButton(context, view.x, view.y));
    if (!view.closeHelp.shown)
        return;
    const float left = F32(static_cast<double>(view.x) + static_cast<double>(Chip::CloseLeft));
    const float top = F32(static_cast<double>(view.y) + static_cast<double>(Chip::CloseTop));
    Ui::DrawHelp(context.sprites, context.text, Truncate(static_cast<double>(left)),
                 Truncate(static_cast<double>(top)) - HelpAbove, BytesOf(view.closeHelp.text));
}

// 0x5f6c6c..0x5f6eb0: the type's four texts and the 9D result, blinking.
void DrawTheTypeTexts(Ui::GameHudContext& context, const EventChipView& view)
{
    const bool low = view.type == "serie" || view.type == "muto";
    const std::int32_t middle = Truncate(F32(static_cast<double>(view.x) + static_cast<double>(Chip::TypeTextLeft)));
    const std::int32_t first = Truncate(
        F32(static_cast<double>(view.y) + static_cast<double>(low ? Chip::LowTypeTextTop : Chip::TypeTextTop)));
    for (std::size_t line = 0; line < view.texts.size() && line < Chip::TypeTextCount; ++line)
        Centered(context, middle, first + static_cast<std::int32_t>(line) * Chip::TypeTextStep, view.texts[line],
                 FontKind::Normal, BodyColors);
    if (view.result.empty())
        return;
    context.sprites.SetColor(Black);
    Centered(context, middle + 1, first + Chip::SerialResultBelow + 1, view.result, FontKind::Bold, BodyColors);
    context.sprites.SetColor(view.resultKind == "claro" ? White : Dimmed);
    Centered(context, middle, first + Chip::SerialResultBelow, view.result, FontKind::Bold, SerialResultColors);
    context.sprites.SetColor(White);
}

// 0x5f6ec8..0x5f7047: the labels of 1 and 2 and the counts.
void DrawTheCounts(Ui::GameHudContext& context, const EventChipView& view)
{
    const bool labelled = view.type == "rena" || view.type == "piedra";
    for (std::size_t count = 0; count < view.counts.size(); ++count)
    {
        if (labelled && view.texts.size() > Chip::TypeTextCount + count)
            Text(context, Chip::LabelLeft, Chip::LabelTops[count], view.texts[Chip::TypeTextCount + count],
                 FontKind::Bold, BodyColors);
        const float top = view.type == "fondo" ? Chip::FifthCountTops[count] : Chip::CountTops[count];
        Text(context, Chip::CountLeft, Truncate(top), view.counts[count], FontKind::BigBold, CountColors);
    }
}
} // namespace

void DrawTheDevilSquare(Ui::GameHudContext& context, const EventNpcView& view)
{
    Drawing::DrawTheWindowBack(context.sprites, Npc::WindowLeft, Npc::WindowTop);
    float top = F32(static_cast<double>(Npc::WindowTop) + Npc::SquareTop);
    for (const EventRowView& row : view.rows)
    {
        context.sprites.SetColor(row.kind == "encima" ? White : SquareColor);
        Row(context, row, top, Npc::SquareHeight, Npc::SquareTextLeft, DevilSquareColors);
        top = F32(static_cast<double>(top) + Npc::SquareStep);
    }
    TitleAndStory(context, view, Npc::SquareStoryTop);
}

void DrawTheBloodCastle(Ui::GameHudContext& context, const EventNpcView& view)
{
    Drawing::DrawTheWindowBack(context.sprites, Npc::WindowLeft, Npc::WindowTop);
    float top = F32(static_cast<double>(Npc::WindowTop) + Npc::BridgeTop);
    for (const EventRowView& row : view.rows)
    {
        context.sprites.SetColor(row.kind == "cerrada"  ? ClosedBridgeColor
                                 : row.kind == "encima" ? White
                                                        : BridgeColor);
        Row(context, row, top, Npc::BridgeHeight, Npc::BridgeTextLeft, BloodCastleColors);
        top = F32(static_cast<double>(top) + Npc::BridgeStep);
    }
    TitleAndStory(context, view, Npc::BridgeStoryTop);
}

void DrawTheChips(Ui::GameHudContext& context, const EventChipView& view)
{
    context.sprites.SetColor(White);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    Drawing::DrawTheWindowBack(context.sprites, view.x, view.y);
    DrawTheChipTitle(context, view);
    if (view.type == "serie")
        DrawTheSerialEntry(context, view);
    else
        DrawTheTopButton(context, view);
    DrawTheClose(context, view);
    DrawTheTypeTexts(context, view);
    DrawTheCounts(context, view);
    context.sprites.SetColor(White);
}
} // namespace Client::Events
