#include "Hud/GamePersonalShopWindow.h"

#include "Hud/WarningPulse.h"
#include "Core/Expected.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/WorldState.h"
#include "Math/X87.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/KitColors.h"
#include "Ui/PanelRegistry.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::BlendMode;
using Render::Color;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Ui::WindowDrawing::DrawTheGridBoxes;
using Ui::WindowDrawing::DrawTheWindowBack;
using Ui::WindowDrawing::Quad;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// SelectObject on the text DC: the font the following texts measure and draw with.
void SelectFont(Ui::GameHudContext& context, Render::Text::FontKind font)
{
    context.hud.dcFont = font;
}

// Personal shops (0x5f3030): the 8 × 4 grid 0x78ab0b8 at the corner plus 15 and 110 (0x6ba184).
constexpr double ShopGridLeft = 15.0;
constexpr double ShopGridTop = 110.0;
constexpr std::size_t ShopColumns = 8;
constexpr std::size_t ShopRows = 4;
// Item_Money, the box under the shop's title.
constexpr std::uint16_t MoneyBoxSlot = 0x10f;
} // namespace

namespace
{
// ---------------------------------------------------------------------------------------------------------------
// The personal shops window (0x5f3030).

// The texts: 0x770dd44 (the title), 0x770de70 and 0x76e621c (the own shop open or closed), 0x770e0c8 (no title),
// 0x770e1f4, 0x770e320 and 0x770e44c (the buttons), 0x770e578 and 0x770e6a4..0x770edac (the lines of the own shop and
// of another's) and 0x77102c4 and 0x77103f0 (the two that pulse). The pulsing warning is the trade's (370).
constexpr std::size_t ShopTitleText = 1102;
constexpr std::size_t ShopOpenText = 1103;
constexpr std::size_t ShopClosedText = Tables::Texts::PreparingText;
constexpr std::size_t ShopNoTitleText = 1105;
constexpr std::size_t ShopApplyText = 1106;
constexpr std::size_t ShopOpenButtonText = 1107;
constexpr std::size_t ShopCloseButtonText = 1108;
constexpr std::size_t ShopSoldOutText = 1134;
constexpr std::size_t ShopZenOnlyText = 1135;
// 0x5f306e: the corner, which the draw always sets.
constexpr std::int32_t ShopWindowX = 0x104;
constexpr std::int32_t ShopWindowY = 0;
// 0x5f30c5..0x5f30cf: the title, greyish white on almost black; 0x5f32be, the shop title's.
constexpr TextColors ShopTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                     .background = Render::PackedColor{0xff141414u}};
constexpr Render::PackedColor ShopNameColor{0xff0de90du};
// 0x5f310f..0x5f318a: the own shop's strip, untextured (0x621aa0), 150 (0x43160000) wide at (x + 0x14, y + 0x30) and
// the font's step in 640 × 480 plus 2 tall: glColor4f(0.1, 0.8, 0.1, 0.6) with the shop open and (0.6, 0, 0, 0.8)
// otherwise. Its text goes 2 lower, in 0xbe000000 or in white.
constexpr std::int32_t StatusLeft = 0x14;
constexpr std::int32_t StatusTop = 0x30;
constexpr std::int32_t StatusTextTop = 0x32;
constexpr float StatusWidth = 150.0f;
constexpr std::int32_t StatusGap = 2;
constexpr Color OpenStatusColor{0.1f, 0.8f, 0.1f, 0.6f};
constexpr Color ClosedStatusColor{0.6f, 0.0f, 0.0f, 0.8f};
constexpr Render::PackedColor OpenStatusText{0xbe000000u};
constexpr Render::PackedColor ClosedStatusText = Ui::KitColors::White;
// 0x554180's boxes: 150 · W / 640 the strip and the title, 52 · W / 640 the buttons.
constexpr std::uint32_t StatusBox = 150;
constexpr std::uint32_t ButtonBox = 52;
// 0x5f3238..0x5f3278: Item_Money (0x10f), 150 × 24 at (x + 20, y + 65) (0x6b86d0 and 0x6b8944), with du = 0.8828125
// and dv = 0.5625; the shop's title at (x + 0x14, y + 0x48).
constexpr double ShopNameBoxLeft = 20.0;
constexpr double ShopNameBoxTop = 65.0;
constexpr std::int32_t ShopNameLeft = 0x14;
constexpr std::int32_t ShopNameTop = 0x48;
// 0x5f33ac..0x5f34f6: the buttons, text_button (0x659), 56 × 24 with du = 0.875 and dv = 0.75 at (x + 0x1e, y + 0x18c)
// and (x + 0x69, y + 0x18c), with their text 2 to the right and 7 down; 0xff19ccff, or grey for close with the shop
// closed (the neg and sbb of 0x5f34be..0x5f34cd).
constexpr std::uint16_t TextButtonSlot = 0x659;
constexpr float TextButtonWidth = 56.0f;
constexpr float TextButtonHeight = 24.0f;
constexpr float TextButtonDu = 0.875f;
constexpr float TextButtonDv = 0.75f;
constexpr std::int32_t OpenButtonLeft = 0x1e;
constexpr std::int32_t CloseButtonLeft = 0x69;
constexpr std::int32_t ButtonTop = 0x18c;
constexpr std::int32_t ButtonTextRight = 2;
constexpr std::int32_t ButtonTextDown = 7;
constexpr Render::PackedColor ButtonTextColor = Ui::KitColors::GoldenYellow;
constexpr Render::PackedColor DisabledButtonColor{0xffaaaaaau};
// 0x5f34fe..0x5f37df: the pulsing warning at (x + 0x1e, y + 0xe6), on 0xff141414, and the lines at x + 0x1e, in
// 0xff96dcff: five of the own shop or another's and the last two pulsing.
constexpr std::int32_t LinesLeft = 0x1e;
constexpr std::int32_t WarningTop = 0xe6;
constexpr Render::PackedColor LinesBackground = Ui::KitColors::NearBlack;
constexpr Render::PackedColor LinesColor{0xff96dcffu};

struct ShopLine
{
    std::size_t text = 0;
    std::int32_t top = 0;
    std::string_view where;
};
constexpr std::array<ShopLine, 5> OwnShopLines{{{1109, 0xf5, "0x5f35b1"},
                                                {1111, 0x104, "0x5f35d6"},
                                                {1112, 0x113, "0x5f35fc"},
                                                {1113, 0x122, "0x5f3626"},
                                                {1115, 0x131, "0x5f364b"}}};
constexpr std::array<ShopLine, 5> OtherShopLines{{{1110, 0xf5, "0x5f36e4"},
                                                  {1111, 0x104, "0x5f370a"},
                                                  {1112, 0x113, "0x5f3731"},
                                                  {1114, 0x122, "0x5f3759"},
                                                  {1116, 0x131, "0x5f377f"}}};
constexpr std::array<ShopLine, 2> PulsingShopLines{
    {{ShopSoldOutText, 0x14a, "0x5f367d"}, {ShopZenOnlyText, 0x159, "0x5f36a7"}}};

// 0x554180(x, y, text, 0, 0, 0) with text `index`.
Core::Expected<void, std::string> DrawShopText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                               std::size_t index, std::string_view where)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    Ui::WindowDrawing::DrawText(context, x, y, text.Value());
    return {};
}

// 0x554180(x, y, text, k · W / 640, 1, ·) with text `index`.
Core::Expected<void, std::string> DrawShopBoxText(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                  std::size_t index, std::uint32_t box, std::string_view where)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    Ui::WindowDrawing::DrawInBox(context, x, y, text.Value(), box);
    return {};
}

// 0x5f310f..0x5f3233, with the own shop: the strip and, in the normal blend and on a background at 0, 1103 or 560
// centered in 150 · W / 640. Ends with no blend.
Core::Expected<void, std::string> DrawTheShopStatus(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                    bool open)
{
    Render::SpriteBatch& sprites = context.sprites;
    const auto screenWidth = static_cast<std::uint32_t>(sprites.Screen().width);
    if (screenWidth == 0)
        return Core::Unexpected(std::string("0x5f314e: el alto de la franja de la tienda sin pantalla (DIV por 0)"));
    sprites.SetColor(open ? OpenStatusColor : ClosedStatusColor);
    const auto step =
        static_cast<std::uint32_t>(Render::Text::FontStepFor(Render::ScreenLayout::For(sprites.PixelScreen())));
    // 0x5f3148..0x5f314e: the step times 640, DIV by the width.
    const auto height = static_cast<std::int32_t>(Render::ReferenceFromPixelsX(step, sprites.Screen())) + StatusGap;
    sprites.ColorQuad(static_cast<float>(x + StatusLeft), static_cast<float>(y + StatusTop), StatusWidth,
                      static_cast<float>(height));
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
    context.hud.textColors = TextColors{.text = open ? OpenStatusText : ClosedStatusText};
    if (auto status = DrawShopBoxText(context, x + StatusLeft, y + StatusTextTop, open ? ShopOpenText : ShopClosedText,
                                      StatusBox, "0x5f322b");
        !status.HasValue())
        return status;
    sprites.SetBlend(BlendMode::Opaque);
    return {};
}

// 0x5f3238..0x5f3351: Item_Money and, in the normal blend, on a background at 0 and in green, the title centered in
// 150 · W / 640. The text goes to a 48-byte stack buffer: 1105 and over it, with strcpy, 0x78aba64's if it has
// something or if another's shop is viewed (empty, then). MuRet keeps up to 36 bytes (07 Q-C962): it does not go past
// the 48. Ends with no blend.
Core::Expected<void, std::string> DrawTheShopName(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                  const Kernel::PersonalShopState& shops)
{
    Render::SpriteBatch& sprites = context.sprites;
    Quad(sprites, MoneyBoxSlot, F32(static_cast<double>(x) + ShopNameBoxLeft),
         F32(static_cast<double>(y) + ShopNameBoxTop), 150.0f, 24.0f, 0.8828125f, 0.5625f);
    sprites.SetBlend(BlendMode::Alpha);
    context.hud.textColors = TextColors{.text = ShopNameColor};
    auto placeholder = TextOf(context, ShopNoTitleText, "0x5f329f");
    if (!placeholder.HasValue())
        return Core::Unexpected(placeholder.Error());
    std::string_view name = placeholder.Value();
    if (!shops.ownTitle.empty() || shops.mode == Kernel::OtherShopView)
        name = shops.ownTitle;
    Ui::WindowDrawing::DrawInBox(context, x + ShopNameLeft, y + ShopNameTop, name, StatusBox);
    sprites.SetBlend(BlendMode::Opaque);
    return {};
}

// 0x5f33ac..0x5f34f6, with the own shop: the two buttons, on a background at 0: open (1107) or apply with the shop
// open (1106), and close (1108), grey with the shop closed. Without a mouse they do not light up.
Core::Expected<void, std::string> DrawTheShopButtons(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                     bool open)
{
    Render::SpriteBatch& sprites = context.sprites;
    context.hud.textColors = TextColors{.text = ButtonTextColor};
    const auto top = static_cast<float>(y + ButtonTop);
    Quad(sprites, TextButtonSlot, static_cast<float>(x + OpenButtonLeft), top, TextButtonWidth, TextButtonHeight,
         TextButtonDu, TextButtonDv);
    const std::int32_t textTop = y + ButtonTop + ButtonTextDown;
    if (auto first = DrawShopBoxText(context, x + OpenButtonLeft + ButtonTextRight, textTop,
                                     open ? ShopApplyText : ShopOpenButtonText, ButtonBox, "0x5f3470");
        !first.HasValue())
        return first;
    Quad(sprites, TextButtonSlot, static_cast<float>(x + CloseButtonLeft), top, TextButtonWidth, TextButtonHeight,
         TextButtonDu, TextButtonDv);
    context.hud.textColors.text = open ? ButtonTextColor : DisabledButtonColor;
    return DrawShopBoxText(context, x + CloseButtonLeft + ButtonTextRight, textTop, ShopCloseButtonText, ButtonBox,
                           "0x5f34f6");
}

// 0x5f34fe..0x5f37e2: the pulsing warning, the five lines of the own shop or another's (with another 0x6c931c, none)
// and the last two pulsing. Ends with no blend.
Core::Expected<void, std::string> DrawTheShopLines(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                   std::int32_t mode)
{
    Kernel::HudState& hud = context.hud;
    const Render::PackedColor pulse = WarningPulseColor(context.worldClock);
    hud.textColors = TextColors{.text = pulse, .background = LinesBackground};
    if (auto warning = DrawShopText(context, x + LinesLeft, y + WarningTop, TradeWarningText, "0x5f356f");
        !warning.HasValue())
        return warning;
    hud.textColors.text = LinesColor;
    if (mode == Kernel::OwnShopView || mode == Kernel::OtherShopView)
    {
        for (const ShopLine& line : mode == Kernel::OwnShopView ? OwnShopLines : OtherShopLines)
        {
            if (auto drawn = DrawShopText(context, x + LinesLeft, y + line.top, line.text, line.where);
                !drawn.HasValue())
                return drawn;
        }
        hud.textColors = TextColors{.text = pulse, .background = LinesBackground};
        for (const ShopLine& line : PulsingShopLines)
        {
            if (auto drawn = DrawShopText(context, x + LinesLeft, y + line.top, line.text, line.where);
                !drawn.HasValue())
                return drawn;
        }
    }
    context.sprites.SetBlend(BlendMode::Opaque);
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawThePersonalShopWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels)
{
    if (!panels.IsOpen(Ui::PersonalShopPanel) && !panels.IsOpen(Ui::OtherShopPanel))
        return {};
    Render::SpriteBatch& sprites = context.sprites;
    Kernel::WorldState& world = context.world;
    Kernel::PersonalShopState& shops = world.PersonalShop();
    shops.windowX = ShopWindowX;
    shops.windowY = ShopWindowY;
    const std::int32_t x = shops.windowX;
    const std::int32_t y = shops.windowY;
    // 0x5f307e..0x5f30f9: 0x5ee220(x, y, 0), in white, the bold font and the title centered at 120 · W / 640.
    DrawTheWindowBack(sprites, x, y);
    sprites.SetColor(White);
    SelectFont(context, FontKind::Bold);
    context.hud.textColors = ShopTitleColors;
    auto title = TextOf(context, ShopTitleText, "0x5f30f9");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    Ui::WindowDrawing::DrawTitle(context, x + 0x23, y + 0xc, title.Value());
    const bool own = shops.mode == Kernel::OwnShopView;
    const bool open = shops.ownOpen != 0;
    if (own)
    {
        if (auto status = DrawTheShopStatus(context, x, y, open); !status.HasValue())
            return status;
    }
    if (auto name = DrawTheShopName(context, x, y, shops); !name.HasValue())
        return name;
    // 0x5f3356..0x5f339d: the grid's cells (0x5e3660) and, in the normal blend, in white.
    DrawTheGridBoxes(sprites, F32(static_cast<double>(x) + ShopGridLeft), F32(static_cast<double>(y) + ShopGridTop),
                     world.Inventory().secondCells, ShopColumns, ShopRows);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
    if (own)
    {
        if (auto buttons = DrawTheShopButtons(context, x, y, open); !buttons.HasValue())
            return buttons;
    }
    return DrawTheShopLines(context, x, y, shops.mode);
}
} // namespace Client::Hud
