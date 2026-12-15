#include "Hud/CommandsDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/CommandsView.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/ViewText.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::BlendMode;
using Render::Color;
using Render::Text::FontKind;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color Black{0.0f, 0.0f, 0.0f, 1.0f};
// The chosen one's button (0x40a726) and the name with the click (0x40a967).
constexpr Color Gray{0.5f, 0.5f, 0.5f, 1.0f};
// 0x40ab9a: the name next to the mouse without the command ready for it.
constexpr Color NotReady{1.0f, 0.2f, 0.2f, 1.0f};
// The chosen or hovered name, without the click (0x40a978).
constexpr Color Highlight{1.0f, 0.8f, 0.2f, 1.0f};
// 0x491960(0, 1): the checkbox frame (0x4630a5).
constexpr Color CheckboxFrame{static_cast<float>(0x92) / 255.0f, static_cast<float>(0x86) / 255.0f,
                              static_cast<float>(0x79) / 255.0f, 1.0f};
// 0x40aad6..0x40ab19: Interface\CursorID_Wnd.jpg (0x65b), 128 × 32 at the mouse + 5 (0x6b87f8).
constexpr std::uint16_t NameCardSlot = 0x65b;
constexpr float NameCardWidth = 128.0f;
constexpr float NameCardHeight = 32.0f;
// 0x40ab2e..0x40abd3: the places of the two names.
constexpr std::int32_t ChosenNameTop = 0x2d;
constexpr std::int32_t NameNextToMouseX = 0x45;
constexpr std::int32_t NameNextToMouseY = 0xc;
constexpr std::int32_t NameCardOffset = 5;
// The buttons: x + 95 (0x6b87e4) − 50 (0x6b86b0) and y + 53 (0x6b87e0), every 28 (0x6b880c), painted 100 × 25.
constexpr double ButtonsRight = 95.0;
constexpr double ButtonsBack = 50.0;
constexpr double ButtonsTop = 53.0;
constexpr float ButtonStepF = 28.0f;
// 0x40a74f..0x40a774: Interface\Message_box.jpg (0xf0), 100 × 25 with du = 0.83203125.
constexpr std::uint16_t ButtonSlot = 0xf0;
constexpr float ButtonWidth = 100.0f;
constexpr float ButtonHeight = 25.0f;
constexpr float ButtonDu = 0.83203125f;
// 0x40aa0f and 0x40aa06: the name, centered at _ftol(x) + 0x32 and at _ftol(y) + 8; 0x40aa3a: the checkbox at
// _ftol(x) − 0x14.
constexpr std::int32_t NameCenter = 0x32;
constexpr std::int32_t NameTop = 8;
constexpr std::int32_t CheckboxBack = 0x14;
// 0x463090: the 9 × 9 checkbox and the mark, Interface\win_check.tga (0x64a), 5 × 5 at (x + 2, y + 2).
constexpr float CheckboxSize = 9.0f;
constexpr std::int32_t CheckboxFar = 8;
constexpr std::uint16_t CheckSlot = 0x64a;
constexpr std::int32_t CheckInset = 2;
constexpr float CheckSize = 5.0f;
constexpr float CheckUv = 0.625f;
// 0x40a6c9..0x40a6f2: the title at (x + 0x23, y + 0xc); 0x40ac60..0x40ac7b: the notice centered at (x + 0x5f, y +
// 0x44).
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
constexpr std::int32_t NoticeCenter = 0x5f;
constexpr std::int32_t NoticeTop = 0x44;

// 0x463090(x, y, checked): the checkbox frame with four untextured rectangles, without blend, and the mark with the
// normal blend. It leaves the color white, the texture on and the normal blend.
void DrawTheCheckbox(Render::SpriteBatch& sprites, std::int32_t x, std::int32_t y, bool checked)
{
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(CheckboxFrame);
    const auto left = static_cast<float>(x);
    const auto top = static_cast<float>(y);
    sprites.ColorQuad(left, top, CheckboxSize, 1.0f);
    sprites.ColorQuad(left, static_cast<float>(y + CheckboxFar), CheckboxSize, 1.0f);
    sprites.ColorQuad(left, top, 1.0f, CheckboxSize);
    sprites.ColorQuad(static_cast<float>(x + CheckboxFar), top, 1.0f, CheckboxSize);
    // 0x459ec0
    sprites.SetColor(White);
    sprites.EnableTexture();
    sprites.SetBlend(BlendMode::Alpha);
    if (checked)
        Ui::WindowDrawing::Quad(sprites, CheckSlot, static_cast<float>(x + CheckInset),
                                static_cast<float>(y + CheckInset), CheckSize, CheckSize, CheckUv, CheckUv);
}

// 0x40a4ad and 0x40a705: fild of the corner, fadd of 95 and fsub of 50.
float ButtonsLeftOf(std::int32_t x)
{
    return static_cast<float>(static_cast<double>(x) + ButtonsRight - ButtonsBack);
}

// 0x40a6f9..0x40a78c: the eleven buttons, the y added in float also for 0.
void DrawTheButtons(const CommandsView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites)
{
    const float buttonsLeft = ButtonsLeftOf(x);
    auto top = static_cast<float>(static_cast<double>(y) + ButtonsTop);
    for (std::size_t command = 0; command < Kernel::CommandButtonCount; ++command)
    {
        if (command != 0)
        {
            sprites.SetColor(view.buttons[command].chosen ? Gray : White);
            Ui::WindowDrawing::Quad(sprites, ButtonSlot, buttonsLeft, top, ButtonWidth, ButtonHeight, ButtonDu, 1.0f);
        }
        top = static_cast<float>(static_cast<double>(top) + static_cast<double>(ButtonStepF));
    }
}

// 0x40a89f..0x40aa56: the names, with the font and color of the chosen or hovered one, and the checkbox.
void DrawTheNames(const CommandsView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                  Render::Frame::ITextDrawer& text)
{
    const float buttonsLeft = ButtonsLeftOf(x);
    auto top = static_cast<float>(static_cast<double>(y) + ButtonsTop);
    for (std::size_t command = 0; command < Kernel::CommandButtonCount; ++command)
    {
        if (command != 0)
        {
            const CommandsName& name = view.names[command];
            const bool plain = name.kind == "normal";
            if (plain)
                sprites.SetColor(White);
            else
                sprites.SetColor(name.pressed ? Gray : Highlight);
            const std::int32_t left = Truncate(static_cast<double>(buttonsLeft));
            const std::int32_t row = Truncate(static_cast<double>(top));
            Ui::ViewText::DrawCentered(text, sprites.Screen(), left + NameCenter, row + NameTop, name.text,
                                       plain ? FontKind::Normal : FontKind::Bold, CommandsText::Names);
            DrawTheCheckbox(sprites, left - CheckboxBack, row + NameTop, name.checked);
        }
        top = static_cast<float>(static_cast<double>(top) + static_cast<double>(ButtonStepF));
    }
}

// 0x40aa80..0x40abd8: the card at the mouse and the chosen player's name in the title box and next to the mouse.
void DrawTheCard(const CommandsView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                 Render::Frame::ITextDrawer& text)
{
    const CommandsCard& card = view.card;
    Ui::WindowDrawing::Quad(sprites, NameCardSlot, card.left, card.top, NameCardWidth, NameCardHeight, 1.0f, 1.0f);
    sprites.SetBlend(BlendMode::Alpha);
    Ui::ViewText::DrawInTitleBox(text, sprites.Screen(), x + TitleLeft, y + ChosenNameTop, view.chosenName,
                                 FontKind::BigBold, CommandsText::ChosenName);
    sprites.SetColor(card.kind == "listo" ? White : NotReady);
    const auto mouseX = static_cast<std::int32_t>(card.left) - NameCardOffset;
    const auto mouseY = static_cast<std::int32_t>(card.top) - NameCardOffset;
    Ui::ViewText::DrawCentered(text, sprites.Screen(), mouseX + NameNextToMouseX, mouseY + NameNextToMouseY, card.name,
                               FontKind::BigBold, CommandsText::NextToTheMouse);
}
} // namespace

void DrawTheCommandsView(const CommandsView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                         Render::Frame::ITextDrawer& text)
{
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
    Ui::ViewText::DrawInTitleBox(text, sprites.Screen(), x + TitleLeft, y + TitleTop, view.title, FontKind::Bold,
                                 CommandsText::Title);
    DrawTheButtons(view, x, y, sprites);
    Ui::WindowDrawing::DrawTheCloseQuad(sprites, x, y);
    if (view.closeHelp.shown)
    {
        if (const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(view.closeHelp.text))
            Ui::WindowDrawing::DrawTheCloseHelpBox(sprites, text, x, y, *bytes);
    }
    DrawTheNames(view, x, y, sprites, text);
    sprites.SetColor(White);
    if (view.card.shown)
        DrawTheCard(view, x, y, sprites, text);
    sprites.SetColor(Black);
    if (view.noticeShown)
        Ui::ViewText::DrawCentered(text, sprites.Screen(), x + NoticeCenter, y + NoticeTop, view.notice, FontKind::Bold,
                                   Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}});
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
}
} // namespace Client::Hud
