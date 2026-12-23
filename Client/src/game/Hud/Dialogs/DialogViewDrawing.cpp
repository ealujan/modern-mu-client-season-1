#include "Hud/Dialogs/DialogViewDrawing.h"

#include "Hud/GameMoveWindow.h"
#include "Hud/MoveWindowView.h"
#include "Ui/DialogRows.h"
#include "ChaosMix/JewelBundleList.h"
#include "Core/Windows1252BestFit.h"
#include "Kernel/WorldState.h"
#include "Render/SpriteVertex.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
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

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Hud::Dialogs
{
namespace
{
using Render::BlendMode;
using Render::Color;

// 0x62db60's glColor3f: white, and the hovered menu button's (0.8; 0.6; 0.4).
constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color HoverColor{0.8f, 0.6f, 0.4f, 1.0f};
// The glColor3f of the boxes' and the questions' texts, by the row's kind, and 0x9a's yes without the item.
struct Tint
{
    std::string_view kind;
    Color color;
};
constexpr std::array<Tint, 9> Tints{{{"rojo", {1.0f, 0.0f, 0.0f, 1.0f}},
                                     {"amarillo", {1.0f, 1.0f, 0.0f, 1.0f}},
                                     {"respuesta-encima", {1.0f, 0.0f, 0.0f, 1.0f}},
                                     {"naranja", {1.0f, 0.7f, 0.0f, 1.0f}},
                                     {"alerta", {1.0f, 0.1f, 0.1f, 1.0f}},
                                     {"celeste", {0.9f, 0.9f, 1.0f, 1.0f}},
                                     {"titulo", {0.5f, 1.0f, 0.5f, 1.0f}},
                                     {"cabecera", {0.5f, 0.5f, 1.0f, 1.0f}},
                                     {"propio", {0.9f, 0.9f, 0.0f, 1.0f}}}};
constexpr Color NoItemColor{1.0f, 0.3f, 0.3f, 1.0f};
// 0x8c's arrows: gray at the limit (0.2), hovered (0.7) and pressed (0.5).
constexpr Color ArrowAtTheEnd{0.2f, 0.2f, 0.2f, 1.0f};
constexpr Color ArrowHovered{0.7f, 0.7f, 0.7f, 1.0f};
constexpr Color ArrowPressed{0.5f, 0.5f, 0.5f, 1.0f};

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
// 0x6310da..0x631202: the boxes' frame, 0xfc of 213 × 5, rows of 0xfb of 213 × 40 (0x9c's is one of its own height)
// and 0xfc again, with the UVs (0, 0, 0.83203125, 0.625). 0x631205..0x63127c: a box's button, of h − 1, with the UVs
// (0, 0, w / 128, h / 32).
constexpr std::uint16_t BoxRowSlot = 0xfb;
constexpr std::uint16_t BoxEdgeSlot = 0xfc;
constexpr float BoxEdgeHeight = 5.0f;
constexpr float BoxRowHeight = 40.0f;
constexpr float BoxDv = 0.625f;
constexpr float ButtonDu = 0.0078125f;
constexpr float ButtonDv = 0.03125f;
// 0xa8's button, 0x646.
constexpr std::uint16_t LuckButtonSlot = 0x646;
constexpr float LuckButtonDu = 0.765625f;
// 0x631297..0x6313fa: CursorSitDown (9) rotated 270 and 90 degrees, 25 × 16, at (253, 210) and (383, 210).
constexpr Render::TextureSlot ArrowSlot{9};
constexpr std::array<float, 2> ArrowX{253.0f, 383.0f};
constexpr std::array<float, 2> ArrowDegrees{270.0f, 90.0f};
constexpr float ArrowY = 210.0f;
constexpr float ArrowWidth = 25.0f;
constexpr float ArrowHeight = 16.0f;

// 0x448fa0's black background, red bottom row and highlight, and the tops of its title and columns.
constexpr Color MoveShade{0.0f, 0.0f, 0.0f, 0.8f};
constexpr Color MoveCloseBar{0.6f, 0.0f, 0.0f, 1.0f};
constexpr Color MoveHighlight{0.8f, 0.8f, 0.1f, 0.6f};
constexpr std::int32_t MoveTitleY = 5;
constexpr std::int32_t MoveColumnY = 0x19;

// A text of /move centred on `x`; an empty one is not drawn.
void DrawTheMoveText(Ui::GameHudContext& context, Render::Text::FontKind font, std::string_view kind, int x, int y,
                     const std::string& text)
{
    const std::string bytes = Core::EncodeWindows1252Xp(text).value_or(std::string());
    if (bytes.empty())
        return;
    const int left = Render::Text::CenteredAt(x, context.text.Measure(font, bytes), context.sprites.Screen());
    context.text.Draw(left, y, bytes,
                      Render::Text::TextStyle{.font = font, .colors = {.text = Hud::MoveColorOf(kind)}});
}

Color TintOf(std::string_view kind)
{
    const auto found = std::ranges::find(Tints, kind, &Tint::kind);
    return found == Tints.end() ? White : found->color;
}

// The boxes and the questions tint their texts' ink with glColor3f; the notices give the ink itself.
bool IsTinted(const Ui::DialogView& view)
{
    return view.layer == Ui::DialogLayer::Box || view.layer == Ui::DialogLayer::Question;
}

// The OK and the no: of the fixed size's UVs, but in the boxes and the warnings, from their own size.
void DrawTheAnswerButton(Render::SpriteBatch& sprites, const Ui::DialogView& view, const Ui::DialogButtonView& button)
{
    const bool hovered = button.state == "encima";
    const std::uint16_t plain = button.art == "aceptar" ? OkSlot : NoSlot;
    const std::uint16_t lit = button.art == "aceptar" ? OkHoverSlot : NoHoverSlot;
    float du = OkDu;
    float dv = OkDv;
    if (view.layer == Ui::DialogLayer::Box || view.kind == "advertencia")
    {
        du = button.width * ButtonDu;
        // A box draws its button one short of the height its UVs are of.
        dv = (view.layer == Ui::DialogLayer::Box ? button.height + 1.0f : button.height) * ButtonDv;
    }
    if (view.kind == "advertencia")
        sprites.SetColor(button.noItem ? NoItemColor : White);
    Ui::WindowDrawing::Quad(sprites, hovered ? lit : plain, button.x, button.y, button.width, button.height, du, dv);
    if (view.kind == "advertencia")
        sprites.SetColor(White);
}

void DrawTheMenuButton(Render::SpriteBatch& sprites, const Ui::DialogButtonView& button)
{
    const bool hovered = button.state == "encima";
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

// 0x554180: an empty text is not drawn. The view holds UTF-8; the game's bytes are what is drawn.
void DrawTheRowText(Ui::GameHudContext& context, const Ui::DialogRowView& row, const Render::Text::TextColors& colors)
{
    const std::string bytes = Core::EncodeWindows1252Xp(row.text).value_or(std::string());
    if (bytes.empty())
        return;
    const Render::Text::FontKind font = Ui::FontKindOf(row.font);
    const int x = row.centered
                      ? Render::Text::CenteredAt(row.x, context.text.Measure(font, bytes), context.sprites.Screen())
                      : row.x;
    context.text.Draw(x, row.y, bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

void DrawTheRow(Ui::GameHudContext& context, const Ui::DialogRowView& row, bool tinted)
{
    if (tinted)
    {
        context.sprites.SetColor(TintOf(row.kind));
        DrawTheRowText(context, row, {.text = row.color, .background = row.background});
        return;
    }
    DrawTheRowText(context, row, {.text = row.kind == "rojo" ? Ui::KitColors::Red : Ui::KitColors::White});
}

// 0x630e1f..0x630f50: 0xa8's button and its text, in the normal blend.
void DrawTheLuckButton(Ui::GameHudContext& context, const Ui::DialogButtonView& button)
{
    context.sprites.SetBlend(BlendMode::Alpha);
    Ui::WindowDrawing::Quad(context.sprites, LuckButtonSlot, button.x, button.y, button.width, button.height,
                            LuckButtonDu, 1.0f);
    DrawTheRow(context, button.labelRow, true);
    context.sprites.SetBlend(BlendMode::Opaque);
}

void DrawTheButton(Ui::GameHudContext& context, const Ui::DialogView& view, const Ui::DialogButtonView& button)
{
    if (button.art == "menu")
        DrawTheMenuButton(context.sprites, button);
    else if (button.art == "suerte")
        DrawTheLuckButton(context, button);
    else
        DrawTheAnswerButton(context.sprites, view, button);
}

void DrawTheFrame(Render::SpriteBatch& sprites, const Ui::DialogView& view)
{
    if (view.layer == Ui::DialogLayer::Notice)
    {
        Ui::WindowDrawing::Quad(sprites, MessageBoxSlot, BoxLeft, BoxTop, BoxWidth, GenericBoxHeight, MessageBoxDu,
                                1.0f);
        return;
    }
    if (!IsTinted(view) && view.layer != Ui::DialogLayer::Mix)
        return;
    const auto piece = [&](std::uint16_t slot, float y, float height)
    { Ui::WindowDrawing::Quad(sprites, slot, BoxLeft, y, BoxWidth, height, MessageBoxDu, BoxDv); };
    const auto top = static_cast<float>(view.frameTop);
    piece(BoxEdgeSlot, top, BoxEdgeHeight);
    float y = top + BoxEdgeHeight;
    if (view.frameHeight > 0)
    {
        const auto height = static_cast<float>(view.frameHeight);
        piece(BoxRowSlot, y, height);
        y += height;
    }
    for (int row = 0; row < view.frameRows; ++row, y += BoxRowHeight)
        piece(BoxRowSlot, y, BoxRowHeight);
    piece(BoxEdgeSlot, y, BoxEdgeHeight);
}

// The mix's glColor3f by its word (Ui::MixTintOf).
constexpr std::array<Tint, 4> MixTints{{{"apagado", {0.7f, 0.7f, 0.7f, 1.0f}},
                                        {"claro", {0.8f, 0.8f, 0.8f, 1.0f}},
                                        {"gris", {0.5f, 0.5f, 0.5f, 1.0f}},
                                        {"elegido", {1.0f, 1.0f, 0.2f, 1.0f}}}};

Color MixColorOf(std::string_view tint)
{
    const auto found = std::ranges::find(MixTints, tint, &Tint::kind);
    return found == MixTints.end() ? White : found->color;
}

void DrawTheMixRow(Ui::GameHudContext& context, const Ui::DialogRowView& row)
{
    context.sprites.SetColor(MixColorOf(row.tint));
    DrawTheRowText(context, row, {.text = row.color, .background = row.background});
}

// The chaos box mode and the jewel mix, in the original's order: the rows before each button, the button, its text; the
// bundle list where the view says; then, in white and with the normal blend (0x63140b), the title.
void DrawTheMix(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    Render::SpriteBatch& sprites = context.sprites;
    std::size_t row = 0;
    for (std::size_t index = 0; index <= view.buttons.size(); ++index)
    {
        const bool past = index == view.buttons.size();
        const std::size_t before = past ? view.rows.size() : view.buttons[index].rowsBefore;
        for (; row < before && view.rows[row].kind != "titulo-mezcla"; ++row)
            DrawTheMixRow(context, view.rows[row]);
        if (view.listShown && index == view.buttonsBeforeList)
            ChaosMix::DrawTheBundleView(context, view);
        if (past)
            break;
        const Ui::DialogButtonView& button = view.buttons[index];
        sprites.SetColor(MixColorOf(Ui::MixTintOf(button.art, button.state)));
        Ui::WindowDrawing::Quad(sprites, MessageBoxSlot, button.x, button.y, button.width, button.height, MessageBoxDu,
                                1.0f);
        if (!button.labelRow.text.empty())
            DrawTheMixRow(context, button.labelRow);
    }
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
    for (; row < view.rows.size(); ++row)
        DrawTheMixRow(context, view.rows[row]);
    sprites.SetColor(White);
}

void DrawTheArrows(Render::SpriteBatch& sprites, const Ui::DialogView& view)
{
    if (!view.arrows[0].shown)
        return;
    sprites.SetBlend(BlendMode::Alpha);
    for (std::size_t arrow = 0; arrow < view.arrows.size(); ++arrow)
    {
        const std::string& state = view.arrows[arrow].state;
        if (state == "tope")
            sprites.SetColor(ArrowAtTheEnd);
        else if (state == "encima")
            sprites.SetColor(ArrowHovered);
        else
            sprites.SetColor(state == "apretada" ? ArrowPressed : White);
        sprites.RotatedQuad(ArrowSlot, ArrowX[arrow], ArrowY, ArrowWidth, ArrowHeight, ArrowDegrees[arrow]);
    }
    sprites.SetColor(White);
}
} // namespace

void DrawTheDialogView(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(White);
    if (view.open && view.layer == Ui::DialogLayer::Mix)
    {
        DrawTheFrame(sprites, view);
        DrawTheMix(context, view);
        return;
    }
    if (view.open)
    {
        DrawTheFrame(sprites, view);
        if (view.fieldShown)
            DrawTheField(context, view);
        // 0x6304f2: 0x620980 leaves the blend off after the shop's EDIT.
        if (view.kind == "tienda")
            sprites.SetBlend(BlendMode::Opaque);
        for (const Ui::DialogButtonView& button : view.buttons)
            DrawTheButton(context, view, button);
        DrawTheArrows(sprites, view);
    }
    // 0x63140b: the normal blend and the texts. 0x9c's lines go before it, without blend (0x471dfa).
    if (view.kind != "confirmar")
        sprites.SetBlend(BlendMode::Alpha);
    const bool tinted = IsTinted(view);
    for (const Ui::DialogRowView& row : view.rows)
        DrawTheRow(context, row, tinted);
    sprites.SetBlend(BlendMode::Alpha);
    if (tinted)
        sprites.SetColor(TintOf(view.leftKind));
}

void DrawTheMoveView(Ui::GameHudContext& context, const Hud::MoveWindowView& view)
{
    if (!view.open)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    const auto barWidth = static_cast<float>(view.width - 5);
    const auto rowSize = static_cast<float>(view.rowHeight);
    // 0x448fa3 and 0x44906e..0x449121: the background, the red bottom row and the blend again (with the texture).
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(MoveShade);
    sprites.ColorQuad(1.0f, 1.0f, static_cast<float>(view.width), static_cast<float>(view.height));
    sprites.SetColor(MoveCloseBar);
    sprites.ColorQuad(3.0f, static_cast<float>(view.closeTop - 6), barWidth, rowSize);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
    using Render::Text::FontKind;
    DrawTheMoveText(context, FontKind::Bold, "titulo-mover", view.middle, MoveTitleY, view.title);
    DrawTheMoveText(context, FontKind::Normal, "columna", view.nameX, MoveColumnY, view.nameColumn);
    DrawTheMoveText(context, FontKind::Normal, "columna", view.levelX, MoveColumnY, view.levelColumn);
    DrawTheMoveText(context, FontKind::Normal, "columna", view.zenX, MoveColumnY, view.zenColumn);
    std::int32_t y = view.firstRowY;
    for (const Hud::MoveRow& row : view.rows)
    {
        if (row.highlighted)
        {
            sprites.SetColor(MoveHighlight);
            sprites.ColorQuad(3.0f, static_cast<float>(y - 1), barWidth, rowSize);
            sprites.SetColor(White);
            sprites.SetBlend(BlendMode::Alpha);
        }
        DrawTheMoveText(context, FontKind::Normal, row.nameKind, view.nameX, y, row.name);
        DrawTheMoveText(context, FontKind::Normal, row.levelKind, view.levelX, y, row.level);
        DrawTheMoveText(context, FontKind::Normal, row.zenKind, view.zenX, y, row.zen);
        y += view.rowHeight;
    }
    DrawTheMoveText(context, FontKind::Normal, "permitido", view.middle, view.closeTop - 5, view.close);
    sprites.SetBlend(BlendMode::Opaque);
}

void LeaveTheBatchAsTheMoveView(Render::SpriteBatch& sprites)
{
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
}

void LeaveTheBatchAsTheDrawing(Render::SpriteBatch& sprites, const Ui::DialogView& view)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(TintOf(view.leftKind));
}
} // namespace Client::Hud::Dialogs
