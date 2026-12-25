#include "Npc/NpcWindowViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Npc/NpcWindowViews.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/HudPrimitives.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Npc
{
namespace
{
using Render::Text::FontKind;
using Ui::WindowDrawing::Quad;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::size_t GridColumns = 8;
// 0x5f47d7 and 0x5f4804, 0x5f485c: the title and the tax at x + 0x23, y + 8 and y + 0x14.
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 8;
constexpr std::int32_t TaxTop = 0x14;
constexpr float ButtonUv = 0.75f;
constexpr std::int32_t HelpAbove = 12;
// Interface\... of 0x61ae60: buy (0x11a pressed, 0x11b released), sell (0x11c and 0x11d) and repair (0x11e and 0x11f).
constexpr std::uint16_t BuyPressedSlot = 0x11a;
constexpr std::uint16_t BuySlot = 0x11b;
constexpr std::uint16_t SellPressedSlot = 0x11c;
constexpr std::uint16_t SellSlot = 0x11d;
constexpr std::uint16_t RepairSlot = 0x11e;
constexpr std::uint16_t RepairPressedSlot = 0x11f;
// 0x5f4b33..0x5f4b3d: glColor3f(0.5; 0.7; 1) of the repair-all button.
constexpr Render::Color RepairAllColor{0.5f, 0.7f, 1.0f, 1.0f};
// 0x5f4c6a..0x5f4cad: the price background, 0x10f of 113 × 18 at (x − 60, y + 30) of the repair-all button (0x6b86cc
// and 0x6b8858), with du = 0.8828125 and dv = 0.5625.
constexpr std::uint16_t PriceBackSlot = 0x10f;
constexpr double PriceBackLeft = 60.0;
constexpr double PriceBackTop = 30.0;
constexpr float PriceBackWidth = 113.0f;
constexpr float PriceBackHeight = 18.0f;
constexpr float PriceBackDu = 0.8828125f;
constexpr float PriceBackDv = 0.5625f;
// 0x5f4cd2..0x5f4ce6 and 0x5f4d9e..0x5f4e0e: the price, with the text at x − 0x23 and the amount at x + 10, 3 lower.
constexpr std::int32_t PriceLabelLeft = 0x23;
constexpr std::int32_t PriceAmountLeft = 10;
constexpr std::int32_t PriceTextDown = 3;
constexpr std::int32_t WarehouseTitleTop = 0xc;
// 0x5f4eec..0x5f4ef7: glColor3f(1, 1, 0) of the title when locked.
constexpr Render::Color LockedTitleColor{1.0f, 1.0f, 0.0f, 1.0f};
// 0x5f4f84..0x5f4fca: the zen background, 0x10f at (x + 50, y + 352.7f) (0x6b86b0 and 0x6ba688).
constexpr double ZenBackLeft = 50.0;
constexpr float ZenBackTop = 352.7f;
// 0x5f52a7..0x5f5322: text 224 at x − 0x1e and the zen at x + 10, 3 lower.
constexpr std::int32_t ZenLabelLeft = 0x1e;
// 0x5f5327..0x5f5394: text 266 at (_ftol(x + 50), _ftol(y + 374)) (0x6b86b0 and 0x6ba684).
constexpr double FeeLeft = 50.0;
constexpr double FeeTop = 374.0;
// 0x5f546d and 0x5f56cb: the cost, 0x46 right of the text.
constexpr std::int32_t FeeAmountLeft = 0x46;
// 0x5f56d5..0x5f5741: deposit and withdraw (Money_01 0x110, Money_02 0x111 pressed) and the lock (lock_01 0x126 and
// lock_02 0x127; lock_03 0x128 and lock_04 0x129 locked), their helps 13 higher.
constexpr std::uint16_t MoneySlot = 0x110;
constexpr std::uint16_t MoneyPressedSlot = 0x111;
constexpr std::uint16_t LockSlot = 0x126;
constexpr std::uint16_t LockPressedSlot = 0x127;
constexpr std::uint16_t LockedSlot = 0x128;
constexpr std::uint16_t LockedPressedSlot = 0x129;
constexpr std::int32_t WarehouseHelpAbove = 13;

using Math::F32;
using Math::Truncate;

// fild of the corner's integer, fadd of the table's float and fstp.
float Offset(std::int32_t corner, double offset)
{
    return F32(static_cast<double>(corner) + offset);
}

// The view's UTF-8 back in the bytes the game's letters draw.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string());
}

void Draw(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, FontKind font,
          Render::Text::TextColors colors)
{
    const std::string bytes = BytesOf(text);
    if (!bytes.empty())
        context.text.Draw(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

// 0x554180 in a window's title box (Ui::WindowDrawing::DrawTitle).
void DrawTheTitle(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text)
{
    const std::string bytes = BytesOf(text);
    const std::int32_t box = Ui::WindowDrawing::BoxWidth(context, std::uint32_t{120});
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, FontKind::Bold, bytes, box);
    context.text.DrawColumns(x, y, bytes, Render::Text::TextStyle{.font = FontKind::Bold, .colors = WindowTitleColors},
                             -placed.textColumn, placed.width);
}

// 0x623690: the text centered on x.
void DrawCentered(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, FontKind font)
{
    const Render::Text::TextExtent extent = context.text.Measure(font, BytesOf(text));
    Draw(context, Render::Text::CenteredAt(x, extent, context.sprites.Screen()), y, text, font, AgreementColors);
}

// 0x5e3660 from the cells' kinds.
void DrawTheCells(Render::SpriteBatch& sprites, const std::vector<Ui::GridCell>& cells, float x, float y)
{
    for (std::size_t at = 0; at < cells.size(); ++at)
    {
        const float top = F32(static_cast<double>(static_cast<float>(at / GridColumns * 20)) + static_cast<double>(y));
        const float left = F32(static_cast<double>(static_cast<float>(at % GridColumns * 20)) + static_cast<double>(x));
        sprites.SetColor(Ui::ItemMarkColor(cells[at].mark));
        if (cells[at].filled)
            Quad(sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
        else
            Quad(sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
    }
    sprites.SetColor(White);
}

// A button's quad at its box, counted from the corner.
struct Button
{
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

Button ButtonOf(const Kernel::LayoutBox& window, const Kernel::LayoutBox& box)
{
    return {Offset(window.left, box.left), Offset(window.top, box.top), static_cast<float>(box.width),
            static_cast<float>(box.height)};
}

void DrawTheButton(Render::SpriteBatch& sprites, std::uint16_t slot, const Button& button)
{
    Quad(sprites, slot, button.left, button.top, button.width, button.height, ButtonUv, ButtonUv);
}

// 0x554340 at (_ftol(x), _ftol(y) − above).
void DrawTheHelp(Ui::GameHudContext& context, const Button& button, const Ui::HelpView& help, std::int32_t above)
{
    if (help.shown)
        Ui::DrawHelp(context.sprites, context.text, Truncate(static_cast<double>(button.left)),
                     Truncate(static_cast<double>(button.top)) - above, BytesOf(help.text));
}

void DrawTheRepairs(Ui::GameHudContext& context, const ShopView& view, const Kernel::ShopLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    const Button repair = ButtonOf(layout.window, layout.repair);
    DrawTheButton(sprites, view.repairing ? RepairPressedSlot : RepairSlot, repair);
    DrawTheHelp(context, repair, view.repairHelp, HelpAbove);
    const Button repairAll = ButtonOf(layout.window, layout.repairAll);
    sprites.SetColor(RepairAllColor);
    DrawTheButton(sprites, RepairSlot, repairAll);
    if (view.repairAllPressed)
        DrawTheButton(sprites, RepairPressedSlot, repairAll);
    DrawTheHelp(context, repairAll, view.repairAllHelp, HelpAbove);
    sprites.SetColor(White);
    const float priceLeft = F32(static_cast<double>(repairAll.left) - PriceBackLeft);
    const float priceTop = F32(static_cast<double>(repairAll.top) + PriceBackTop);
    Quad(sprites, PriceBackSlot, priceLeft, priceTop, PriceBackWidth, PriceBackHeight, PriceBackDu, PriceBackDv);
    const std::int32_t textTop = Truncate(static_cast<double>(priceTop)) + PriceTextDown;
    const std::int32_t textLeft = Truncate(static_cast<double>(priceLeft));
    Draw(context, textLeft - PriceLabelLeft, textTop, view.priceLabel, FontKind::Bold, WindowPriceColors);
    Draw(context, textLeft + PriceAmountLeft, textTop, view.price, FontKind::Bold,
         {.text = Ui::ZenColorOf(view.priceKind), .background = WindowPriceColors.background});
}

// 0x5f4f84..0x5f5394: the stored zen over its background, and the fee in red.
void DrawTheVaultTexts(Ui::GameHudContext& context, const VaultView& view, std::int32_t x, std::int32_t y)
{
    const float zenLeft = Offset(x, ZenBackLeft);
    const float zenTop = Offset(y, static_cast<double>(ZenBackTop));
    Quad(context.sprites, PriceBackSlot, zenLeft, zenTop, PriceBackWidth, PriceBackHeight, PriceBackDu, PriceBackDv);
    const std::int32_t zenTextTop = Truncate(static_cast<double>(zenTop)) + PriceTextDown;
    const std::int32_t zenTextLeft = Truncate(static_cast<double>(zenLeft));
    Draw(context, zenTextLeft - ZenLabelLeft, zenTextTop, view.zenLabel, FontKind::Bold, WindowPriceColors);
    Draw(context, zenTextLeft + PriceAmountLeft, zenTextTop, view.zen, FontKind::Bold,
         {.text = Ui::ZenColorOf(view.zenKind), .background = WindowPriceColors.background});
    const std::int32_t feeTop = Truncate(static_cast<double>(Offset(y, FeeTop)));
    const std::int32_t feeLeft = Truncate(static_cast<double>(Offset(x, FeeLeft)));
    Draw(context, feeLeft, feeTop, view.feeLabel, FontKind::Bold, VaultFeeLabelColors);
    Draw(context, feeLeft + FeeAmountLeft, feeTop, view.fee, FontKind::Bold,
         {.text = WindowPriceColors.text, .background = VaultFeeLabelColors.background});
}

// A warehouse button: its art, pressed over it with the left button down, and its help.
void DrawTheVaultButton(Ui::GameHudContext& context, const Button& button, const VaultButtonView& view,
                        std::uint16_t slot, std::uint16_t pressedSlot)
{
    DrawTheButton(context.sprites, slot, button);
    if (view.pressed)
        DrawTheButton(context.sprites, pressedSlot, button);
    DrawTheHelp(context, button, view.help, WarehouseHelpAbove);
}
} // namespace

void DrawTheShopView(Ui::GameHudContext& context, const ShopView& view, const Kernel::ShopLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    const std::int32_t x = layout.window.left;
    const std::int32_t y = layout.window.top;
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    DrawTheCells(sprites, view.cells, Offset(x, layout.grid.left), Offset(y, layout.grid.top));
    DrawTheTitle(context, x + TitleLeft, y + TitleTop, view.title);
    DrawTheTitle(context, x + TitleLeft, y + TaxTop, view.tax);
    const Button buy = ButtonOf(layout.window, layout.buy);
    DrawTheButton(sprites, view.buying ? BuySlot : BuyPressedSlot, buy);
    DrawTheHelp(context, buy, view.buyHelp, HelpAbove);
    const Button sell = ButtonOf(layout.window, layout.sell);
    DrawTheButton(sprites, view.selling ? SellSlot : SellPressedSlot, sell);
    DrawTheHelp(context, sell, view.sellHelp, HelpAbove);
    if (view.repairs)
        DrawTheRepairs(context, view, layout);
}

void DrawTheVaultView(Ui::GameHudContext& context, const VaultView& view, const Kernel::VaultLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    const std::int32_t x = layout.window.left;
    const std::int32_t y = layout.window.top;
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    DrawTheCells(sprites, view.cells, Offset(x, layout.grid.left), Offset(y, layout.grid.top));
    if (view.locked)
        sprites.SetColor(LockedTitleColor);
    DrawTheTitle(context, x + TitleLeft, y + WarehouseTitleTop, view.title);
    sprites.SetColor(White);
    DrawTheVaultTexts(context, view, x, y);
    DrawTheVaultButton(context, ButtonOf(layout.window, layout.deposit), view.deposit, MoneySlot, MoneyPressedSlot);
    DrawTheVaultButton(context, ButtonOf(layout.window, layout.withdraw), view.withdraw, MoneySlot, MoneyPressedSlot);
    const Button lock = ButtonOf(layout.window, layout.lock);
    const std::uint16_t pressedSlot = view.locked ? LockedPressedSlot : LockPressedSlot;
    DrawTheVaultButton(context, lock, view.lock, view.locked ? LockedSlot : LockSlot, pressedSlot);
    if (view.keypadOpen)
        DrawTheButton(sprites, pressedSlot, lock);
    sprites.SetColor(White);
}

void DrawTheAgreementView(Ui::GameHudContext& context, const AgreementView& view, const Kernel::AgreementLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    const std::int32_t x = layout.window.left;
    const std::int32_t y = layout.window.top;
    const std::int32_t middle = x + layout.window.width / 2;
    sprites.SetColor(White);
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.EnableTexture();
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    Quad(sprites, 0x117, static_cast<float>(x), static_cast<float>(y + 225), 190, 10, 0.7421875f, 0.625f);
    for (std::size_t line = 0; line < view.lines.size(); ++line)
        DrawCentered(context, middle, y + 50 + 20 * static_cast<std::int32_t>(line), view.lines[line], FontKind::Bold);
    const Button box = ButtonOf(layout.window, layout.checkbox);
    Quad(sprites, view.accepted ? 0x123 : 0x122, box.left, box.top, box.width, box.height, 0.75f, 0.75f);
    Draw(context, x + 44, y + 245, view.acceptance, FontKind::Bold, {.text = AgreementLabelColor(view.accepted)});
    for (const bool acceptButton : {false, true})
    {
        const Kernel::LayoutBox& place = acceptButton ? layout.accept : layout.back;
        const Button button = ButtonOf(layout.window, place);
        sprites.SetColor(acceptButton && !view.accepted ? Render::Color{0.5f, 0.5f, 0.5f, 1.0f} : White);
        Quad(sprites, 0xf0, button.left, button.top, button.width, button.height, 0.83203125f, 1.0f);
        DrawCentered(context, x + place.left + place.width / 2, y + place.top + 5,
                     acceptButton ? view.acceptLabel : view.backLabel, FontKind::Normal);
    }
    sprites.SetColor(White);
}
} // namespace Client::Npc
