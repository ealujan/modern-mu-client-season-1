#include "PetTrainer/TrainerViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/WindowLayouts.h"
#include "PetTrainer/TrainerViews.h"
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

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::PetTrainer
{
namespace
{
using Render::BlendMode;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Ui::WindowDrawing::Quad;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// 0x44b619..0x44b72f and 0x44c85c..0x44c96e: the background of modes 1 and 2.
constexpr std::uint16_t BackSlot = 0xfb;
constexpr std::uint16_t LineSlot = 0xfc;
constexpr std::uint16_t ButtonSlot = 0xf0;
constexpr float BackLeft = 213.0f;
constexpr float BackWidth = 213.0f;
constexpr float BackTileHeight = 40.0f;
constexpr std::int32_t BackTileStep = 0x28;
constexpr std::int32_t BackTilesEnd = 0xc8;
constexpr float BackTop = 90.0f; // 0x6b8948
constexpr float LineHeight = 5.0f;
constexpr float TopLine = 90.0f;
constexpr float BottomLine = 290.0f;
constexpr float BackDu = 0.83203f; // 0x3f54ffeb
constexpr float BackDv = 0.625f;
constexpr float ButtonDv = 1.0f;
// The texts: the title and what is centered on 0x13f.
constexpr std::int32_t TitleLeft = 0xda;
constexpr std::int32_t TitleTop = 0x64;
constexpr std::uint32_t TitleBoxDesignWidth = 203;
constexpr std::int32_t CenterX = 0x13f;
constexpr std::int32_t LineTop = 0x78;
constexpr std::int32_t NameTop = 0x8c;
// A button's label 5 lower, and the recovery's price 0x1e.
constexpr std::int32_t LabelBelow = 5;
constexpr std::int32_t PriceBelow = 0x1e;
// The close buttons, and their helps 13 higher.
constexpr std::uint16_t CloseSlot = 0x118;
constexpr float CloseUv = 0.75f;
constexpr std::int32_t HelpAbove = 0xd;

// 0x44d6a5..0x44db26: the box.
constexpr std::int32_t BoxLeft = 0x104;
constexpr std::int32_t BoxTop = 0;
constexpr std::uint16_t BarSlot = 0x117;
constexpr float BarLeft = 260.0f;
constexpr float FirstBarTop = 100.0f;
constexpr float SecondBarTop = 190.0f;
constexpr float BarWidth = 190.0f;
constexpr float BarHeight = 10.0f;
constexpr float BarDu = 0.7421875f;
constexpr float BarDv = 0.625f;
constexpr std::uint16_t MixSlot = 0x124;
constexpr std::uint16_t MixDownSlot = 0x125;
constexpr float MixDu = 0.6875f;
constexpr float MixDv = 1.0f;
constexpr std::int32_t BoxTitleLeft = 0x127;
constexpr std::int32_t BoxTitleTop = 8;
constexpr std::int32_t BoxTaxTop = 0x14;
constexpr std::int32_t BoxCenterX = 0x163;
constexpr std::uint32_t BoxTitleDesignWidth = 120;
// The lines, 15 apart from the name's, and the warnings 120 more below.
constexpr std::int32_t BoxNameTop = 0x32;
constexpr std::int32_t BoxRateTop = 0x41;
constexpr std::int32_t BoxPriceTop = 0x50;
constexpr std::int32_t BoxJewelTop = 0xd7;
constexpr std::int32_t BoxJewelSecondTop = 0xe6;

// The view's UTF-8 back in the bytes the game's letters draw.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string());
}

void DrawCentered(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text, FontKind font,
                  TextColors colors)
{
    const std::string bytes = BytesOf(text);
    if (bytes.empty())
        return;
    const Render::Text::TextExtent extent = context.text.Measure(font, bytes);
    context.text.Draw(Render::Text::CenteredAt(x, extent, context.sprites.Screen()), y, bytes,
                      Render::Text::TextStyle{.font = font, .colors = colors});
}

// 0x554180 in a title's box.
void DrawATitle(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                std::uint32_t designWidth, FontKind font, TextColors colors)
{
    const std::string bytes = BytesOf(text);
    const std::int32_t box = Ui::WindowDrawing::BoxWidth(context, designWidth);
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, font, bytes, box);
    context.text.DrawColumns(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors}, -placed.textColumn,
                             placed.width);
}

void DrawAQuad(Render::SpriteBatch& sprites, std::uint16_t slot, const Kernel::LayoutBox& box, float du, float dv)
{
    Quad(sprites, slot, static_cast<float>(box.left), static_cast<float>(box.top), static_cast<float>(box.width),
         static_cast<float>(box.height), du, dv);
}

void DrawTheCloseHelp(Ui::GameHudContext& context, const Ui::HelpView& help, const Kernel::LayoutBox& box)
{
    if (help.shown)
        Ui::DrawHelp(context.sprites, context.text, box.left, box.top - HelpAbove, BytesOf(help.text));
}

// Without blending, white: five strips of 0xfb, the two lines of 0xfc and the buttons' frames.
void DrawTheSmallBack(Render::SpriteBatch& sprites, std::span<const Kernel::LayoutBox> buttons)
{
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(White);
    for (std::int32_t tile = 0; tile < BackTilesEnd; tile += BackTileStep)
        Quad(sprites, BackSlot, BackLeft, static_cast<float>(static_cast<double>(tile) + BackTop), BackWidth,
             BackTileHeight, BackDu, BackDv);
    Quad(sprites, LineSlot, BackLeft, TopLine, BackWidth, LineHeight, BackDu, BackDv);
    Quad(sprites, LineSlot, BackLeft, BottomLine, BackWidth, LineHeight, BackDu, BackDv);
    for (const Kernel::LayoutBox& button : buttons)
        DrawAQuad(sprites, ButtonSlot, button, BackDu, ButtonDv);
}

TextColors ColorsOf(TrainerPrice look)
{
    switch (look)
    {
    case TrainerPrice::NoPet:
        return TrainerNoPetColors;
    case TrainerPrice::Short:
        return TrainerShortColors;
    case TrainerPrice::Normal:
        break;
    }
    return TrainerLabelColors;
}

void DrawAButton(Ui::GameHudContext& context, const TrainerButtonView& button, const Kernel::LayoutBox& box)
{
    const std::int32_t center = box.left + box.width / 2;
    const TextColors colors = button.look == TrainerLabel::NoPet ? TrainerNoPetColors : TrainerLabelColors;
    DrawCentered(context, center, box.top + LabelBelow, button.label,
                 button.look == TrainerLabel::Hovered ? TrainerHoverFont : TrainerTextFont, colors);
    DrawCentered(context, center, box.top + PriceBelow, button.price, button.bold ? TrainerHoverFont : TrainerTextFont,
                 ColorsOf(button.priceLook));
}

void DrawTheBoxLines(Ui::GameHudContext& context, const TrainerBoxView& view)
{
    DrawCentered(context, BoxCenterX, BoxNameTop, view.name, TrainerBoxFont,
                 view.named ? TrainerMixColors : TrainerNoMixColors);
    DrawCentered(context, BoxCenterX, BoxRateTop, view.rate, TrainerBoxFont, TrainerBoxColors);
    DrawCentered(context, BoxCenterX, BoxPriceTop, view.price, TrainerBoxFont, TrainerBoxColors);
    // Without a mix there is no price, and the warnings are where they are with it.
    DrawCentered(context, BoxCenterX, BoxJewelTop, view.jewel, TrainerBoxFont, TrainerBoxColors);
    DrawCentered(context, BoxCenterX, BoxJewelSecondTop, view.jewelSecond, TrainerBoxFont, TrainerBoxColors);
}

void DrawTheMixButton(Ui::GameHudContext& context, const TrainerBoxView& view, const Kernel::LayoutBox& box)
{
    DrawAQuad(context.sprites, MixSlot, box, MixDu, MixDv);
    if (view.mixPressed)
        DrawAQuad(context.sprites, MixDownSlot, box, MixDu, MixDv);
    DrawTheCloseHelp(context, view.mixHelp, box);
}
} // namespace

void DrawTheTrainerSmallView(Ui::GameHudContext& context, const TrainerSmallView& view,
                             const Kernel::TrainerLayout& layout)
{
    const std::array<Kernel::LayoutBox, 2> buttons =
        view.recovery ? layout.recovery : std::array{layout.menu[0], layout.menu[1]};
    DrawTheSmallBack(context.sprites, buttons);
    DrawATitle(context, TitleLeft, TitleTop, view.title, TitleBoxDesignWidth, TrainerTitleFont, TrainerTitleColors);
    context.sprites.SetBlend(BlendMode::Alpha);
    const TextColors colors = view.recovery ? TrainerRecoveryTextColors : TrainerMenuTextColors;
    DrawCentered(context, CenterX, LineTop, view.line, TrainerTextFont, colors);
    DrawCentered(context, CenterX, NameTop, view.name, TrainerTextFont, colors);
    for (std::size_t at = 0; at < buttons.size(); ++at)
        DrawAButton(context, view.buttons[at], buttons[at]);
    DrawAQuad(context.sprites, CloseSlot, layout.smallCloseHelp, CloseUv, CloseUv);
    DrawTheCloseHelp(context, view.closeHelp, layout.smallCloseHelp);
}

void DrawTheTrainerBoxView(Ui::GameHudContext& context, const TrainerBoxView& view, const Kernel::TrainerLayout& layout)
{
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetColor(White);
    Ui::WindowDrawing::DrawTheWindowBack(sprites, BoxLeft, BoxTop);
    Ui::DrawTheCellsOfAView(sprites, view.cells, static_cast<float>(layout.grid.left),
                            static_cast<float>(layout.grid.top));
    sprites.SetColor(White);
    Quad(sprites, BarSlot, BarLeft, FirstBarTop, BarWidth, BarHeight, BarDu, BarDv);
    Quad(sprites, BarSlot, BarLeft, SecondBarTop, BarWidth, BarHeight, BarDu, BarDv);
    DrawTheMixButton(context, view, layout.mix);
    sprites.SetColor(White);
    DrawATitle(context, BoxTitleLeft, BoxTitleTop, view.title, BoxTitleDesignWidth, TrainerBoxFont, TrainerBoxColors);
    DrawATitle(context, BoxTitleLeft, BoxTaxTop, view.tax, BoxTitleDesignWidth, TrainerBoxFont, TrainerBoxColors);
    DrawTheBoxLines(context, view);
    DrawAQuad(sprites, CloseSlot, layout.boxClose, CloseUv, CloseUv);
    DrawTheCloseHelp(context, view.closeHelp, layout.boxClose);
}
} // namespace Client::PetTrainer
