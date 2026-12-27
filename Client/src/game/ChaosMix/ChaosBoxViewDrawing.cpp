#include "ChaosMix/ChaosBoxView.h"
#include "Kernel/WindowLayouts.h"
#include "ChaosMix/ChaosBoxViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/WorldState.h"
#include "Math/X87.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HudPrimitives.h"
#include "Ui/ItemMarks.h"
#include "Ui/GridCells.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::ChaosMix
{
namespace
{
using Math::F32;
using Math::Truncate;
using Ui::WindowDrawing::Quad;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::size_t GridColumns = 8;
// The lines, from the corner (0x554180).
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 8;
constexpr std::int32_t TaxTop = 0x14;
constexpr std::int32_t PlainTitleTop = 0xc;
constexpr std::int32_t LineLeft = 0x14;
constexpr std::int32_t NameTop = 0x32;
constexpr std::int32_t RateTop = 0x46;
constexpr std::int32_t PriceTop = 0x5a;
constexpr std::int32_t JewelTop = 0xd2;
constexpr std::int32_t JewelSecondTop = 0xe1;
constexpr std::array<std::int32_t, 3> WarningTops{0xf0, 0xff, 0x10e};
// The potion's line goes on the third warning's row.
constexpr std::size_t PotionRow = 2;
constexpr std::uint32_t TitleBoxDesignWidth = 120;
// 0x5ff6f0..0x5ff739: Interface\... 0x124 (and 0x125 pressed) of 44 × 32, with du = 0.6875 and dv = 1; the help 13
// higher.
constexpr std::uint16_t MixButtonSlot = 0x124;
constexpr std::uint16_t MixButtonDownSlot = 0x125;
constexpr float MixButtonDu = 0.6875f;
constexpr float MixButtonDv = 1.0f;
constexpr std::int32_t HelpAbove = 0xd;

// The view's UTF-8 back in the bytes the game's letters draw.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string());
}

// fild of the corner's integer, fadd of the box's offset and fstp.
float Offset(std::int32_t corner, std::int32_t offset)
{
    return F32(static_cast<double>(corner) + static_cast<double>(offset));
}

// 0x554180 in the window's title box.
void DrawATitle(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text)
{
    const std::string bytes = BytesOf(text);
    const std::int32_t box = Ui::WindowDrawing::BoxWidth(context, TitleBoxDesignWidth);
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, ChaosBoxFont, bytes, box);
    context.text.DrawColumns(x, y, bytes, Render::Text::TextStyle{.font = ChaosBoxFont, .colors = ChaosTitleColors},
                             -placed.textColumn, placed.width);
}

void Draw(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
          Render::Text::TextColors colors)
{
    const std::string bytes = BytesOf(text);
    if (!bytes.empty())
        context.text.Draw(x, y, bytes, Render::Text::TextStyle{.font = ChaosBoxFont, .colors = colors});
}

// 0x5e3660 from the cells' kinds.
void DrawTheCells(Render::SpriteBatch& sprites, const ChaosBoxView& view, float x, float y)
{
    for (std::size_t at = 0; at < view.cells.size(); ++at)
    {
        const Ui::GridCell& cell = view.cells[at];
        const float left = F32(static_cast<double>(static_cast<float>((at % GridColumns) * 20)) + x);
        const float top = F32(static_cast<double>(static_cast<float>((at / GridColumns) * 20)) + y);
        sprites.SetColor(Ui::ItemMarkColor(cell.mark));
        if (cell.filled)
            Quad(sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
        else
            Quad(sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
    }
}

void DrawTheMixLines(Ui::GameHudContext& context, const ChaosBoxView& view, std::int32_t x, std::int32_t y)
{
    const std::int32_t left = x + LineLeft;
    Draw(context, left, y + NameTop, view.name, view.named ? ChaosMixNameColors : ChaosNoMixNameColors);
    Draw(context, left, y + RateTop, view.rate, view.rateBonus ? ChaosMixNameColors : ChaosLineColors);
    Draw(context, left, y + WarningTops[PotionRow], view.potionLine, ChaosLineColors);
    Draw(context, left, y + PriceTop, view.price, ChaosLineColors);
    Draw(context, left, y + JewelTop, view.jewel, ChaosJewelColors);
    Draw(context, left, y + JewelSecondTop, view.jewelSecond, ChaosJewelColors);
    for (const ChaosWarning& warning : view.warnings)
        Draw(context, left, y + WarningTops.at(static_cast<std::size_t>(warning.row)), warning.text, ChaosJewelColors);
}

void DrawTheMixButton(Ui::GameHudContext& context, const ChaosBoxView& view, const Kernel::LayoutBox& box,
                      std::int32_t x, std::int32_t y)
{
    const float left = Offset(x, box.left);
    const float top = Offset(y, box.top);
    const auto width = static_cast<float>(box.width);
    const auto height = static_cast<float>(box.height);
    Quad(context.sprites, MixButtonSlot, left, top, width, height, MixButtonDu, MixButtonDv);
    if (view.mixPressed)
        Quad(context.sprites, MixButtonDownSlot, left, top, width, height, MixButtonDu, MixButtonDv);
    if (view.mixHelp.shown)
        Ui::DrawHelp(context.sprites, context.text, Truncate(static_cast<double>(left)),
                     Truncate(static_cast<double>(top)) - HelpAbove, BytesOf(view.mixHelp.text));
}
} // namespace

void DrawTheChaosBoxView(Ui::GameHudContext& context, const ChaosBoxView& view, const Kernel::ChaosBoxLayout& layout)
{
    const std::int32_t x = context.world.GameUi().npcWindowX;
    const std::int32_t y = context.world.GameUi().npcWindowY;
    Ui::WindowDrawing::DrawTheWindowBack(context.sprites, x, y);
    DrawTheCells(context.sprites, view, Offset(x, layout.grid.left), Offset(y, layout.grid.top));
    context.sprites.SetColor(White);
    const bool taxed = !view.tax.empty();
    DrawATitle(context, x + TitleLeft, y + (taxed ? TitleTop : PlainTitleTop), view.title);
    if (taxed)
        DrawATitle(context, x + TitleLeft, y + TaxTop, view.tax);
    if (view.requested)
        return;
    DrawTheMixLines(context, view, x, y);
    DrawTheMixButton(context, view, layout.mix, x, y);
}
} // namespace Client::ChaosMix
