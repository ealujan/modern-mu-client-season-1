#include "Kernel/ShownName.h"
#include "Hud/GamePersonalShopWindow.h"

#include "Core/Expected.h"
#include "Core/MixedText.h"
#include "Core/Windows1252.h"
#include "Hud/PersonalShopView.h"
#include "Hud/WarningPulse.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/ShopPrices.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Hud
{
namespace
{
// ---------------------------------------------------------------------------------------------------------------
// The personal shops window (0x5f3030).

using Render::Text::FontKind;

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
// The strip is the font's step in 640 × 480 plus 2 tall.
constexpr std::int32_t StatusGap = 2;
// 0x554180's boxes: 150 · W / 640 the strip and the title, 52 · W / 640 the buttons.
constexpr std::uint32_t StatusBox = 150;
constexpr std::uint32_t ButtonBox = 52;

struct ShopLine
{
    std::size_t text = 0;
    std::string_view where;
};
constexpr std::array<ShopLine, 5> OwnShopLines{
    {{1109, "0x5f35b1"}, {1111, "0x5f35d6"}, {1112, "0x5f35fc"}, {1113, "0x5f3626"}, {1115, "0x5f364b"}}};
constexpr std::array<ShopLine, 5> OtherShopLines{
    {{1110, "0x5f36e4"}, {1111, "0x5f370a"}, {1112, "0x5f3731"}, {1114, "0x5f3759"}, {1116, "0x5f377f"}}};
constexpr std::array<ShopLine, 2> PulsingShopLines{{{ShopSoldOutText, "0x5f367d"}, {ShopZenOnlyText, "0x5f36a7"}}};

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// A text of Text.bmd into the view, in UTF-8, leaving its measure as 0x554180 does (with a box of `width` · W / 640,
// or none).
Core::Expected<void, std::string> FillText(Ui::GameHudContext& context, std::size_t index, std::string_view where,
                                           std::uint32_t width, std::string& into)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    const std::int32_t box = width == 0 ? 0 : Ui::WindowDrawing::BoxWidth(context, width);
    Ui::WindowDrawing::KeepTheMeasure(context, text.Value(), box);
    into = Core::ReadMixed(text.Value());
    return {};
}

// 0x5f307e..0x5f30f9: the bold font and the title centered at 120 · W / 640.
Core::Expected<void, std::string> FillTheTitle(Ui::GameHudContext& context, PersonalShopView& view)
{
    context.hud.dcFont = FontKind::Bold;
    context.hud.textColors = ShopTitleColors;
    auto title = TextOf(context, ShopTitleText, "0x5f30f9");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    Ui::WindowDrawing::KeepTheTitleMeasure(context, title.Value());
    view.title = Core::ReadMixed(title.Value());
    return {};
}

// 0x5f310f..0x5f3233, with the own shop: the strip's height and 1103 or 560.
Core::Expected<void, std::string> FillTheStatus(Ui::GameHudContext& context, PersonalShopView& view)
{
    if (static_cast<std::uint32_t>(context.canvas.area.width) == 0)
        return Core::Unexpected(std::string("0x5f314e: el alto de la franja de la tienda sin pantalla (DIV por 0)"));
    const auto step =
        static_cast<std::uint32_t>(Render::Text::FontStepFor(Render::ScreenLayout::For(context.canvas.screen)));
    // 0x5f3148..0x5f314e: the step times 640, DIV by the width.
    view.statusHeight = static_cast<std::int32_t>(Render::ReferenceFromPixelsX(step, context.canvas.area)) + StatusGap;
    context.hud.textColors = ShopStatusColors(view.open);
    return FillText(context, view.open ? ShopOpenText : ShopClosedText, "0x5f322b", StatusBox, view.status);
}

// 0x5f3238..0x5f3351: the shop's title, in green. The text goes to a 48-byte stack buffer: 1105 and over it, with
// strcpy, 0x78aba64's if it has something or if another's shop is viewed (empty, then). MuRet keeps up to 36 bytes
// (07 Q-C962): it does not go past the 48.
Core::Expected<void, std::string> FillTheName(Ui::GameHudContext& context, const Kernel::PersonalShopState& shops,
                                              PersonalShopView& view)
{
    context.hud.textColors = ShopNameColors;
    auto placeholder = TextOf(context, ShopNoTitleText, "0x5f329f");
    if (!placeholder.HasValue())
        return Core::Unexpected(placeholder.Error());
    // The title is the server's bytes; without one, the table's text.
    std::string name(placeholder.Value());
    if (!shops.ownTitle.empty() || shops.mode == Kernel::OtherShopView)
        name = Kernel::ShownName(shops.ownTitle, context.world.Encodings().server);
    Ui::WindowDrawing::KeepTheMeasure(context, name, Ui::WindowDrawing::BoxWidth(context, StatusBox));
    view.name = std::move(name);
    return {};
}

// The price that the item's help gives (0x5b2f7f..0x5b30bd), of the shop's item under the mouse. Without the own zen,
// whose read would run the game's rand().
ShopPriceView PriceUnderTheMouse(const Ui::GameHudContext& context, const Kernel::PersonalShopState& shops)
{
    const Ui::HoveredItem& hovered = context.world.GameUi().hoveredItem;
    const auto& cells = context.world.Inventory().secondCells;
    if (context.world.GameUi().shopGridHovered == 0 || hovered.place != Ui::HoveredItem::Place::ShopCell ||
        hovered.index >= cells.size())
        return {};
    const std::optional<std::int32_t> price = Kernel::ShopPriceOf(shops, cells.at(hovered.index));
    if (!price.has_value())
        return {.shown = shops.mode == Kernel::OwnShopView, .zen = {}, .kind = {}};
    const auto zen = static_cast<std::uint32_t>(*price);
    return {.shown = true, .zen = Ui::FormatZen(zen), .kind = Ui::ZenKindOf(zen)};
}

// 0x5f33ac..0x5f34f6, with the own shop: open (1107) or apply with the shop open (1106), and close (1108), grey with
// the shop closed. Without a mouse they do not light up.
Core::Expected<void, std::string> FillTheButtons(Ui::GameHudContext& context, PersonalShopView& view)
{
    context.hud.textColors = ShopButtonColors;
    if (auto first =
            FillText(context, view.open ? ShopApplyText : ShopOpenButtonText, "0x5f3470", ButtonBox, view.openLabel);
        !first.HasValue())
        return first;
    context.hud.textColors.text = view.open ? ShopButtonColors.text : ShopDisabledColor;
    return FillText(context, ShopCloseButtonText, "0x5f34f6", ButtonBox, view.closeLabel);
}

// 0x5f34fe..0x5f37e2: the pulsing warning, the five lines of the own shop or another's (with another 0x6c931c, none)
// and the last two pulsing.
Core::Expected<void, std::string> FillTheLines(Ui::GameHudContext& context, std::int32_t mode, PersonalShopView& view)
{
    Kernel::HudState& hud = context.hud;
    view.pulseAlpha = WarningPulseAlpha(context.worldClock);
    const Render::Text::TextColors pulse{.text = WarningPulseColor(view.pulseAlpha),
                                         .background = ShopLineColors.background};
    hud.textColors = pulse;
    if (auto warning = FillText(context, TradeWarningText, "0x5f356f", 0, view.warning); !warning.HasValue())
        return warning;
    hud.textColors.text = ShopLineColors.text;
    view.linesShown = mode == Kernel::OwnShopView || mode == Kernel::OtherShopView;
    if (!view.linesShown)
        return {};
    const auto& lines = mode == Kernel::OwnShopView ? OwnShopLines : OtherShopLines;
    for (std::size_t at = 0; at < lines.size(); ++at)
    {
        if (auto line = FillText(context, lines[at].text, lines[at].where, 0, view.lines[at]); !line.HasValue())
            return line;
    }
    hud.textColors = pulse;
    for (std::size_t at = 0; at < PulsingShopLines.size(); ++at)
    {
        const ShopLine& pulsing = PulsingShopLines[at];
        if (auto line = FillText(context, pulsing.text, pulsing.where, 0, view.pulsingLines[at]); !line.HasValue())
            return line;
    }
    return {};
}

// The window's reads and the DC's writes, in the ported drawing's order.
Core::Expected<void, std::string> FillTheShop(Ui::GameHudContext& context, PersonalShopView& view)
{
    const Kernel::PersonalShopState& shops = context.world.PersonalShop();
    if (auto title = FillTheTitle(context, view); !title.HasValue())
        return title;
    view.own = shops.mode == Kernel::OwnShopView;
    view.open = view.own && shops.ownOpen != 0;
    if (view.own)
    {
        if (auto status = FillTheStatus(context, view); !status.HasValue())
            return status;
    }
    if (auto name = FillTheName(context, shops, view); !name.HasValue())
        return name;
    Ui::ItemMark inEffect = Ui::ItemMark::Normal;
    view.cells = Ui::GridCellsOf(context.world.Inventory().secondCells, inEffect);
    view.price = PriceUnderTheMouse(context, shops);
    if (view.own)
    {
        if (auto buttons = FillTheButtons(context, view); !buttons.HasValue())
            return buttons;
    }
    return FillTheLines(context, shops.mode, view);
}

void WriteTheCorner(Kernel::PersonalShopState& shops)
{
    shops.windowX = shops.layout.window.left;
    shops.windowY = shops.layout.window.top;
}
} // namespace

Core::Expected<void, std::string> DrawThePersonalShopWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                            const PersonalShopPorts* ports)
{
    if (!panels.IsOpen(Ui::PersonalShopPanel) && !panels.IsOpen(Ui::OtherShopPanel))
        return {};
    Kernel::PersonalShopState& shops = context.world.PersonalShop();
    WriteTheCorner(shops);
    PersonalShopView view;
    if (auto filled = FillTheShop(context, view); !filled.HasValue())
        return filled;
    if (ports != nullptr && ports->show)
    {
        if (const std::optional<Kernel::PersonalShopLayout> placed = ports->show(view))
            shops.layout = *placed;
    }
    WriteTheCorner(shops);
    return {};
}
} // namespace Client::Hud
