#include "Quests/QuestDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Math/X87.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Quests/QuestWindow.h"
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
#include "Ui/GameDialogs.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HudPrimitives.h"
#include "Ui/ZenText.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// 0x41ca40, 0x41ba20 and 0x41c600: 06, "Las misiones". The drawing only; QuestWindowDrawing.cpp reads the game.
namespace Client::Quests
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::BlendMode;
using Render::Text::FontKind;
using Render::Text::TextColors;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
// 0x41baea: the finish button without all the items; 0x41bb5c: with the click over it.
constexpr Render::Color MissingItemsGrey{0.3f, 0.3f, 0.3f, 1.0f};
constexpr Render::Color PressedGrey{0.4f, 0.4f, 0.4f, 1.0f};
// 0x41c83e..0x41c848: tabs 1 and 2.
constexpr Render::Color DisabledTabRed{1.0f, 0.3f, 0.2f, 1.0f};

// Interface\ (0x61ae60): the window background, the line, the finish button, the zen background, the tabs and the two
// quest buttons of the character window.
constexpr std::uint16_t WindowTopSlot = 0x104;
constexpr std::uint16_t LineSlot = 0x117;
constexpr std::uint16_t FinishSlot = 0xf0;
constexpr std::uint16_t ZenSlot = 0x10f;
constexpr std::uint16_t TabSlot = 0x646;
constexpr std::uint16_t QuestButtonOpenSlot = 0x103;
constexpr std::uint16_t QuestButtonClosedSlot = 0x102;

// 0x41b680: the text and the answers.
constexpr std::int32_t TextCenter = 0x64;
// 0x41b810: the requested items' names.
constexpr float NamedItemsTop = 240.0f;
constexpr double ItemStep = 25.0;
constexpr std::int32_t ItemNameLeft = 0x1fe;
// 0x41ca7e..0x41cb44: the quest button of the character window and its help.
constexpr float QuestButtonX = 505.0f;
constexpr std::int32_t QuestButtonHelpX = 0x1f9;
constexpr std::int32_t QuestButtonTop = 0x18b;
constexpr std::int32_t HelpAbove = 0xd;
// 0x41bedc and 0x41c322: the quest name's box, and the title's.
constexpr std::uint32_t QuestNameBox = 150;
constexpr std::uint32_t TitleBox = 120;
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
constexpr std::int32_t QuestNameOffset = 0x16;
// 0x41c3a7..0x41c414: the state, centered at (x + 0x5f, y + 0x131).
constexpr std::int32_t StateCenter = 0x5f;
constexpr std::int32_t StateTop = 0x131;

struct Drawing
{
    const QuestView& view;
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

// 0x621b60(slot, x, y, w, h, u, v, du, dv, 1, 1, 0).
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

// 0x554180's mode 2: centred in the box of `designWidth` from x, with the box's background.
void DrawInBox(Drawing& drawing, int x, int y, std::string_view utf8, FontKind font, const TextColors& colors,
               std::uint32_t designWidth)
{
    const std::string bytes = BytesOf(utf8);
    const auto box = static_cast<std::int32_t>(Render::PixelsFromReferenceX(designWidth, drawing.sprites.Screen()));
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(drawing.text, font, bytes, box);
    drawing.text.DrawColumns(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors}, -placed.textColumn,
                             placed.width);
}

// The close button's help (0x554340), if the mouse is over it.
void DrawTheCloseHelpOf(Drawing& drawing)
{
    if (drawing.view.closeHelp.shown)
        Ui::WindowDrawing::DrawTheCloseHelpBox(drawing.sprites, drawing.text, drawing.x, drawing.y,
                                               BytesOf(drawing.view.closeHelp.text));
}

// 0x5ee220(x, y, 1): the background and the 190 × 10 line at y + 225 (0x6ba640).
void DrawTheWindowBackWithTheLine(Drawing& drawing)
{
    Ui::WindowDrawing::DrawTheWindowBack(drawing.sprites, drawing.x, drawing.y);
    Quad(drawing.sprites, LineSlot, static_cast<float>(drawing.x), F32(static_cast<double>(drawing.y) + 225.0), 190.0f,
         10.0f, 0.0f, 0.0f, 0.7421875f, 0.625f);
}

// The window's title at (x + 0x23, y + 0xc) and the quest's name under it, in the DC's font then.
void DrawTheNames(Drawing& drawing, FontKind font, const TextColors& title, const TextColors& name)
{
    const QuestView& view = drawing.view;
    if (view.titleShown)
        DrawInBox(drawing, drawing.x + TitleLeft, drawing.y + TitleTop, view.title, font, title, TitleBox);
    if (view.questNameShown)
        DrawInBox(drawing, drawing.x + QuestNameOffset, drawing.y + QuestNameOffset, view.questName, font, name,
                  QuestNameBox);
}

// 0x41b680: the dialog lines centered at x + 0x64, in the DC's font, and the answers in bold.
void DrawTheQuestText(Drawing& drawing)
{
    const QuestView& view = drawing.view;
    drawing.sprites.SetBlend(BlendMode::Alpha);
    const FontKind font = view.linesBold ? FontKind::Bold : FontKind::Normal;
    std::int32_t top = view.linesTop;
    for (const std::string& line : view.lines)
    {
        DrawCentered(drawing, drawing.x + TextCenter, top, line, font, TextColors{.text = QuestColors::Body});
        top += Ui::DialogLineStep;
    }
    for (const QuestRow& answer : view.answers)
    {
        const TextColors colors{.text = answer.hovered ? QuestColors::HoveredAnswer : QuestColors::Answer};
        DrawCentered(drawing, drawing.x + TextCenter, answer.top, answer.text, FontKind::Bold, colors);
    }
    drawing.sprites.SetColor(White);
}

// The requested items' names, from y = 240 every 25, at a screen place.
void DrawTheAskedNames(Drawing& drawing)
{
    float y = NamedItemsTop;
    for (const AskedItem& item : drawing.view.askedItems)
    {
        const TextColors colors{.text = item.missing ? QuestColors::MissingItem : QuestColors::Answer};
        DrawPlain(drawing, ItemNameLeft, Truncate(static_cast<double>(y)), BytesOf(item.text), FontKind::Bold, colors);
        y = F32(static_cast<double>(y) + ItemStep);
    }
}

Render::PackedColor FinishLabelColor(FinishLabelKind kind)
{
    switch (kind)
    {
    case FinishLabelKind::LastPresent:
        return QuestColors::Answer;
    case FinishLabelKind::LastMissing:
        return QuestColors::MissingItem;
    case FinishLabelKind::Complete:
        break;
    }
    return QuestColors::Body;
}

// 0x41baa5..0x41bbf8: the line, the asked names and the finish button.
void DrawTheFinish(Drawing& drawing, std::string_view label)
{
    Render::SpriteBatch& sprites = drawing.sprites;
    const auto left = static_cast<float>(drawing.x);
    Quad(sprites, LineSlot, left, F32(static_cast<double>(drawing.y) + 325.0), 190.0f, 10.0f, 0.0f, 0.0f, 0.7421875f,
         0.625f);
    DrawTheAskedNames(drawing);
    if (drawing.view.finish == FinishKind::Missing)
        sprites.SetColor(MissingItemsGrey);
    else if (drawing.view.finish == FinishKind::Pressed)
        sprites.SetColor(PressedGrey);
    const float button = F32(static_cast<double>(left) + 35.0);
    const float buttonTop = F32(static_cast<double>(drawing.y) + 355.0);
    Quad(sprites, FinishSlot, button, buttonTop, 120.0f, 24.0f, 0.0f, 0.0f, 0.83203125f, 1.0f);
    DrawCentered(drawing, Truncate(static_cast<double>(button) + 60.0), drawing.y + 0x168, label, FontKind::Normal,
                 TextColors{.text = FinishLabelColor(drawing.view.finishLabelKind)});
    sprites.SetColor(White);
}

// 0x41bc0b..0x41bcca: the zen the quest requires, like the inventory's.
void DrawTheRequiredZen(Drawing& drawing)
{
    const QuestView& view = drawing.view;
    const float zenX = F32(static_cast<double>(drawing.x) + 50.0);
    const float zenY = F32(static_cast<double>(drawing.y) + static_cast<double>(367.7f));
    Quad(drawing.sprites, ZenSlot, zenX, zenY, 113.0f, 18.0f, 0.0f, 0.0f, 0.8828125f, 0.5625f);
    const std::int32_t textY = Truncate(static_cast<double>(zenY)) + 3;
    const std::int32_t textX = Truncate(static_cast<double>(zenX));
    DrawPlain(drawing, textX - 30, textY, BytesOf(view.zenLabel), view.zenFont, QuestColors::Zen);
    DrawPlain(drawing, textX + 10, textY, BytesOf(view.zenAmount), view.zenFont,
              TextColors{.text = Ui::ZenColorOf(view.zenKind), .background = QuestColors::Zen.background});
}

// 0x41ba20.
void DrawTheDialog(Drawing& drawing)
{
    const QuestView& view = drawing.view;
    drawing.sprites.SetColor(White);
    drawing.sprites.SetBlend(BlendMode::Alpha);
    DrawTheWindowBackWithTheLine(drawing);
    if (view.finishShown)
        DrawTheFinish(drawing, view.finishLabel);
    else if (view.zenShown)
        DrawTheRequiredZen(drawing);
    Ui::WindowDrawing::DrawTheCloseQuad(drawing.sprites, drawing.x, drawing.y);
    DrawTheCloseHelpOf(drawing);
    DrawTheNames(drawing, FontKind::Normal, TextColors{.text = QuestColors::NpcName},
                 TextColors{.text = QuestColors::QuestName});
    DrawTheQuestText(drawing);
    drawing.sprites.SetColor(White);
}

// 0x41c670..0x41c7af: the line at y + 250 (0x6b8920) and the list's frame, in absolute y.
void DrawTheListFrame(Drawing& drawing)
{
    Render::SpriteBatch& sprites = drawing.sprites;
    Quad(sprites, LineSlot, static_cast<float>(drawing.x), F32(static_cast<double>(drawing.y) + 250.0), 190.0f, 10.0f,
         0.0f, 0.0f, 0.7421875f, 0.625f);
    const float frameLeft = F32(static_cast<double>(drawing.x) + 10.0);
    Quad(sprites, LineSlot, frameLeft, 260.0f, 170.0f, 5.0f, 0.0390625f, 0.3125f, 0.6640625f, 0.3125f);
    Quad(sprites, LineSlot, frameLeft, 380.0f, 170.0f, 6.0f, 0.0390625f, 0.0f, 0.6640625f, 0.375f);
    Quad(sprites, WindowTopSlot, frameLeft, 260.0f, 1.0f, 125.0f, 0.00390625f, 0.0f, 0.00390625f, 0.48828125f);
    Quad(sprites, WindowTopSlot, F32(static_cast<double>(frameLeft) + 170.0), 260.0f, 1.0f, 125.0f, 0.00390625f, 0.0f,
         0.00390625f, 0.48828125f);
}

// 0x41c7b4..0x41c8d1: the three tabs, 49 wide every 51 from x + 20.
void DrawTheTabs(Drawing& drawing)
{
    const float tabsLeft = F32(static_cast<double>(drawing.x) + 20.0);
    for (std::int32_t tab = 0; tab < 3; ++tab)
    {
        const bool chosen = tab == static_cast<std::int32_t>(drawing.view.tab);
        const float height = chosen ? 16.0f : 14.0f;
        const float top = F32(static_cast<double>(drawing.y) + (chosen ? 235.0 : 237.0));
        drawing.sprites.SetColor(tab == 0 ? White : DisabledTabRed);
        Quad(drawing.sprites, TabSlot, F32(static_cast<double>(tab) * 51.0 + static_cast<double>(tabsLeft)), top, 49.0f,
             height, 0.0f, 0.0f, 0.765625f, 1.0f);
        DrawCentered(drawing, Truncate(static_cast<double>(tab * 0x33) + static_cast<double>(tabsLeft) + 24.0),
                     Truncate(static_cast<double>(top) + 5.0), drawing.view.tabNames[static_cast<std::size_t>(tab)],
                     FontKind::Normal, TextColors{.text = chosen ? QuestColors::Answer : QuestColors::ListTab});
    }
}

// 0x41c4a0: the header, two lines and the count.
void DrawTheThirdTab(Drawing& drawing)
{
    const QuestView& view = drawing.view;
    if (view.thirdTabLines.size() != 3)
        return;
    DrawCentered(drawing, drawing.x + StateCenter, drawing.y + 0x50, view.thirdTabLines[0], FontKind::Bold,
                 TextColors{.text = QuestColors::Answer});
    const TextColors body{.text = QuestColors::Body};
    DrawCentered(drawing, drawing.x + 0x55, drawing.y + 0x64, view.thirdTabLines[1], FontKind::Bold, body);
    DrawCentered(drawing, drawing.x + 0x69, drawing.y + 0x78, view.thirdTabLines[2], FontKind::Bold, body);
    DrawCentered(drawing, drawing.x + StateCenter, drawing.y + StateTop, view.thirdTabCount, FontKind::BigBold, body);
}

// 0x41c600.
void DrawTheList(Drawing& drawing)
{
    const QuestView& view = drawing.view;
    drawing.sprites.SetColor(White);
    drawing.sprites.SetBlend(BlendMode::Alpha);
    DrawTheWindowBackWithTheLine(drawing);
    DrawTheListFrame(drawing);
    DrawTheTabs(drawing);
    Ui::WindowDrawing::DrawTheCloseQuad(drawing.sprites, drawing.x, drawing.y);
    DrawTheCloseHelpOf(drawing);
    DrawTheNames(drawing, FontKind::Bold, QuestColors::TabTitle,
                 TextColors{.text = QuestColors::QuestName, .background = QuestColors::TabTitle.background});
    if (view.tab == 0)
    {
        DrawTheQuestText(drawing);
        DrawCentered(drawing, drawing.x + StateCenter, drawing.y + StateTop, view.state, FontKind::BigBold,
                     TextColors{.text = QuestColors::Answer});
    }
    else if (view.tab == 2)
        DrawTheThirdTab(drawing);
    drawing.sprites.SetColor(White);
}

// 0x41ca7e..0x41cb44: the quest button of the character window, with whatever color and blend there are.
void DrawTheButton(Drawing& drawing)
{
    const std::int32_t top = drawing.y + QuestButtonTop;
    Quad(drawing.sprites, drawing.view.buttonOpen ? QuestButtonOpenSlot : QuestButtonClosedSlot, QuestButtonX,
         static_cast<float>(top), 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f);
    if (drawing.view.buttonHelp.shown)
        Ui::DrawHelp(drawing.sprites, drawing.text, QuestButtonHelpX, top - HelpAbove,
                     BytesOf(drawing.view.buttonHelp.text));
}
} // namespace

void DrawTheQuestWindowFrom(const QuestView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                            Render::Frame::ITextDrawer& text)
{
    Drawing drawing{.view = view, .x = x, .y = y, .sprites = sprites, .text = text};
    if (view.window == QuestDialogWindow)
        DrawTheDialog(drawing);
    else if (view.window == QuestListWindow)
        DrawTheList(drawing);
    if (view.buttonShown)
        DrawTheButton(drawing);
}
} // namespace Client::Quests
