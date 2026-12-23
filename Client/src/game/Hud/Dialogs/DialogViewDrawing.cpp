#include "Hud/Dialogs/DialogViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/ChatInput.h"
#include "Ui/DialogView.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/KitColors.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"

#include <cstdint>
#include <string>

namespace Client::Hud::Dialogs
{
namespace
{
using Render::BlendMode;
using Render::Color;

// 0x62db60's glColor3f: white, and the hovered menu button's (0.8; 0.6; 0.4).
constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color HoverColor{0.8f, 0.6f, 0.4f, 1.0f};

// 0x61ccb0's slots: Message_box (0xf0), ok and ok2 (0xf1 and 0xf2), and the no (0xf3 and 0xf4).
constexpr std::uint16_t MessageBoxSlot = 0xf0;
constexpr std::uint16_t OkSlot = 0xf1;
constexpr std::uint16_t OkHoverSlot = 0xf2;
constexpr std::uint16_t NoSlot = 0xf3;
constexpr std::uint16_t NoHoverSlot = 0xf4;

// 0x630818: the notices' frame, 0xf0 of 213 × 64 at (213, 60) with the UVs (0, 0, 0.83203125, 1); the menu's buttons
// have the same UVs, and the OK and the no (0, 0, 0.546875, 0.65625).
constexpr float BoxLeft = 213.0f;
constexpr float BoxTop = 60.0f;
constexpr float BoxWidth = 213.0f;
constexpr float GenericBoxHeight = 64.0f;
constexpr float MessageBoxDu = 0.83203125f;
constexpr float OkDu = 0.546875f;
constexpr float OkDv = 0.65625f;

void DrawTheButton(Render::SpriteBatch& sprites, const Ui::DialogButtonView& button)
{
    const bool hovered = button.state == "encima";
    if (button.art != "menu")
    {
        const std::uint16_t plain = button.art == "aceptar" ? OkSlot : NoSlot;
        const std::uint16_t lit = button.art == "aceptar" ? OkHoverSlot : NoHoverSlot;
        Ui::WindowDrawing::Quad(sprites, hovered ? lit : plain, button.x, button.y, button.width, button.height, OkDu,
                                OkDv);
        return;
    }
    const auto draw = [&]
    {
        Ui::WindowDrawing::Quad(sprites, MessageBoxSlot, button.x, button.y, button.width, button.height, MessageBoxDu,
                                1.0f);
    };
    draw();
    // A hovered menu button goes again in additive and with color.
    if (hovered)
    {
        sprites.SetColor(HoverColor);
        sprites.SetBlend(BlendMode::Additive);
        draw();
        sprites.SetColor(White);
        sprites.SetBlend(BlendMode::Opaque);
    }
}

// The number box's EDIT ([0x5763508], drawn with the normal blend) or the money box's ([0x5763504]).
void DrawTheField(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    Ui::ChatInputState& input = context.world.ChatInput();
    const bool number = view.kind == "numero";
    const Ui::OldEdit& edit = number ? input.numberField : input.dialogEdit;
    const bool focused = !number || input.focus == Ui::ChatFocus::NumberField;
    // The drawing paints the text in the EDIT's own ink and never reads the DC's colors.
    Render::Text::FontKind font = view.field.dcFont;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext drawing{
        .sprites = context.sprites, .text = context.text, .dcFont = font, .textColors = colors};
    if (number)
        context.sprites.SetBlend(BlendMode::Alpha);
    Ui::OldDraw::DrawTheShownEdit(drawing, edit, view.field, focused);
    if (number)
        context.sprites.SetBlend(BlendMode::Opaque);
}

Render::Text::FontKind FontOf(const std::string& font)
{
    if (font == "bold")
        return Render::Text::FontKind::Bold;
    return font == "bigbold" ? Render::Text::FontKind::BigBold : Render::Text::FontKind::Normal;
}

// 0x554180: an empty text is not drawn. The view holds UTF-8; the game's bytes are what is drawn.
void DrawTheRow(Ui::GameHudContext& context, const Ui::DialogRowView& row)
{
    const std::string bytes = Core::EncodeWindows1252Xp(row.text).value_or(std::string());
    if (bytes.empty())
        return;
    const Render::Text::FontKind font = FontOf(row.font);
    const int x = row.centered
                      ? Render::Text::CenteredAt(row.x, context.text.Measure(font, bytes), context.sprites.Screen())
                      : row.x;
    const Render::PackedColor color = row.kind == "rojo" ? Ui::KitColors::Red : Ui::KitColors::White;
    context.text.Draw(x, row.y, bytes,
                      Render::Text::TextStyle{.font = font, .colors = Render::Text::TextColors{.text = color}});
}
} // namespace

void DrawTheDialogView(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(White);
    if (view.open)
    {
        if (view.layer == Ui::DialogLayer::Notice)
            Ui::WindowDrawing::Quad(sprites, MessageBoxSlot, BoxLeft, BoxTop, BoxWidth, GenericBoxHeight, MessageBoxDu,
                                    1.0f);
        if (view.fieldShown)
            DrawTheField(context, view);
        for (const Ui::DialogButtonView& button : view.buttons)
            DrawTheButton(sprites, button);
    }
    // 0x63140b: the normal blend and the texts.
    sprites.SetBlend(BlendMode::Alpha);
    for (const Ui::DialogRowView& row : view.rows)
        DrawTheRow(context, row);
}
} // namespace Client::Hud::Dialogs
