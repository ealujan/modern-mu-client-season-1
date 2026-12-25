#include "Npc/NpcWindowDrawing.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindowViewDrawing.h"
#include "Npc/NpcWindowViews.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/ZenText.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Npc
{
namespace
{
using Render::Text::FontKind;
using Ui::WindowDrawing::KeepTheMeasure;
using Ui::WindowDrawing::KeepTheTitleMeasure;
using Ui::WindowDrawing::SelectFont;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// The Text.bmd texts (the address − 0x76bd1dc, over 300).
constexpr std::size_t ShopTitleText = 230;
constexpr std::size_t ShopTaxText = Tables::Texts::TaxRateText;
constexpr std::size_t BuyHelpText = 231;
constexpr std::size_t SellHelpText = 232;
constexpr std::size_t RepairHelpText = Tables::Texts::RepairText;
constexpr std::size_t RepairAllHelpText = 237;
constexpr std::size_t RepairAllPriceText = 239;
// The warehouse (0x5f4e30): the title "%s (%s)" (0x6c9d48) with text 234 and 240, or 241 when locked; text 224 by the
// zen, 266 by the fee and the buttons' helps.
constexpr std::size_t WarehouseTitleText = 234;
constexpr std::size_t UnlockedText = 240;
constexpr std::size_t LockedText = 241;
constexpr std::size_t ZenText = Tables::Texts::ZenText;
constexpr std::size_t FeeText = 266;
constexpr std::size_t DepositHelpText = 235;
constexpr std::size_t WithdrawHelpText = 236;
constexpr std::size_t LockHelpText = 242;
// Window 0x2000: its instructions, the acceptance and its buttons.
constexpr std::size_t FirstInstructionText = 462;
constexpr std::size_t AcceptanceText = 447;
constexpr std::size_t AcceptText = Tables::Texts::ConfirmText;
constexpr std::size_t BackText = Tables::Texts::CancelText;
// 0x5f546d and 0x5f56cb: the level² times the float at 0x6ba680. The float is 0x3d23d70b (0.0400000028…), one more
// than C++'s 0.04f (0x3d23d70a): with C++'s, 30² would give 35 and not 36.
constexpr float FeePerSquaredLevel = std::bit_cast<float>(0x3d23d70bu);

using Math::F32;
using Math::Truncate;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

Models::LogicalAccess OwnAccess(Ui::GameHudContext& context)
{
    return Models::LogicalAccess(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
}

// 0x5f5457..0x5f55fc: the warehouse fee, _ftol(level² · 0.04f) plus 2 · level when locked; below 1 is 1, from 1000
// it drops to the hundred and from 100 to the ten (C division).
std::int32_t WarehouseFee(std::uint16_t level, bool locked)
{
    // 0x5f5464: IMUL keeps the low 32 bits; FILD reads them as signed.
    const auto squared = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(level) * level);
    std::int32_t fee = Truncate(static_cast<double>(squared) * static_cast<double>(FeePerSquaredLevel));
    fee += locked ? 2 * static_cast<std::int32_t>(level) : 0;
    if (fee < 1)
        return 1;
    if (fee >= 1000)
        return fee / 100 * 100;
    if (fee >= 100)
        return fee / 10 * 10;
    return fee;
}

// The mouse over `box`, counted from the corner the draw holds (fild of the mouse against the box in float, with the
// sums on the x87).
bool MouseOnTheButton(const Ui::GameHudContext& context, const Kernel::LayoutBox& box)
{
    const Ui::GameUiState& ui = context.world.GameUi();
    const float left = F32(static_cast<double>(ui.npcWindowX) + static_cast<double>(box.left));
    const float top = F32(static_cast<double>(ui.npcWindowY) + static_cast<double>(box.top));
    return Ui::WindowDrawing::MouseInBox(context.mouse, left, top, box.width, box.height);
}

// With the mouse over the button, SelectObject with the normal font and the help, whose box (0x554340) leaves the text
// white on a transparent background.
Core::Expected<Ui::HelpView, std::string> HelpOf(Ui::GameHudContext& context, const Kernel::LayoutBox& box,
                                                 std::size_t help, std::string_view where)
{
    if (!MouseOnTheButton(context, box))
        return Ui::HelpView{};
    SelectFont(context, FontKind::Normal);
    auto text = TextOf(context, help, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    context.hud.textColors = AfterTheHelpColors;
    return Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(text.Value())};
}

std::vector<Ui::GridCell> TheNpcCells(const Ui::GameHudContext& context)
{
    Ui::ItemMark inEffect{};
    return Ui::GridCellsOf(context.world.NpcGrids().grid, inEffect);
}

// 0x5f47b0..0x5f4865: the title and the tax (sprintf of text 1623 with 0x78aba30), in boxes of 120 · W / 640.
Core::Expected<void, std::string> FillTheShopTitle(Ui::GameHudContext& context, const Kernel::CastleTaxes& taxes,
                                                   ShopView& view)
{
    SelectFont(context, FontKind::Bold);
    context.hud.textColors = WindowTitleColors;
    auto title = TextOf(context, ShopTitleText, "0x5f4807");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    view.title = Core::DecodeWindows1252(title.Value());
    KeepTheTitleMeasure(context, title.Value());
    auto taxFormat = TextOf(context, ShopTaxText, "0x5f4823");
    if (!taxFormat.HasValue())
        return Core::Unexpected(taxFormat.Error());
    const std::string tax = Crt::Sprintf(taxFormat.Value(), taxes.shop);
    view.tax = Core::DecodeWindows1252(tax);
    KeepTheTitleMeasure(context, tax);
    return {};
}

// 0x5f4b2c..0x5f4c57: repair all; with the mouse over it and the click pending (0x7d366d4), it spends the click and is
// drawn pressed.
Core::Expected<void, std::string> FillTheRepairAll(Ui::GameHudContext& context, const Kernel::ShopLayout& layout,
                                                   ShopView& view)
{
    bool& click = context.world.Mouse().pendingClick;
    if (MouseOnTheButton(context, layout.repairAll) && click)
    {
        click = false;
        view.repairAllPressed = true;
    }
    auto help = HelpOf(context, layout.repairAll, RepairAllHelpText, "0x5f4c36");
    if (!help.HasValue())
        return Core::Unexpected(help.Error());
    view.repairAllHelp = std::move(help).Value();
    return {};
}

// 0x5f4c59..0x5f4e13: the repair-all price (0x78ababc, unsigned) with commas, in its amount's color.
Core::Expected<void, std::string> FillTheRepairAllPrice(Ui::GameHudContext& context, const NpcWindowState& npc,
                                                        ShopView& view)
{
    const auto price = static_cast<std::uint32_t>(npc.repairAllPrice);
    view.price = Ui::FormatZen(price);
    view.priceKind = Ui::ZenKindOf(price);
    context.hud.textColors = WindowPriceColors;
    SelectFont(context, FontKind::Bold);
    auto label = TextOf(context, RepairAllPriceText, "0x5f4dae");
    if (!label.HasValue())
        return Core::Unexpected(label.Error());
    view.priceLabel = Core::DecodeWindows1252(label.Value());
    KeepTheMeasure(context, label.Value(), 0);
    context.hud.textColors.text = Ui::ZenColor(price);
    KeepTheMeasure(context, view.price, 0);
    return {};
}

// A button's help into `shown`.
Core::Expected<void, std::string> FillTheHelp(Ui::GameHudContext& context, const Kernel::LayoutBox& box,
                                              std::size_t help, std::string_view where, Ui::HelpView& shown)
{
    auto filled = HelpOf(context, box, help, where);
    if (!filled.HasValue())
        return Core::Unexpected(filled.Error());
    shown = std::move(filled).Value();
    return {};
}

// 0x5f4743..0x5f4e13: the shop's cells, title and buttons; without 0x78abb09 (the shop does not repair), nothing after
// the sale.
Core::Expected<void, std::string> FillTheShop(Ui::GameHudContext& context, const NpcWindowState& npc,
                                              const Kernel::CastleTaxes& taxes, const Kernel::ShopLayout& layout,
                                              ShopView& view)
{
    const Ui::PanelState& state = context.world.Panels();
    view.cells = TheNpcCells(context);
    if (auto titled = FillTheShopTitle(context, taxes, view); !titled.HasValue())
        return titled;
    // 0x5f486a..0x5f4a37: buy and sell, with the shop mode (0x78abb27) at 0 and at 1.
    view.buying = state.repairCursor == 0;
    if (auto buy = FillTheHelp(context, layout.buy, BuyHelpText, "0x5f4930", view.buyHelp); !buy.HasValue())
        return buy;
    view.selling = state.repairCursor == 1;
    if (auto sell = FillTheHelp(context, layout.sell, SellHelpText, "0x5f4a16", view.sellHelp); !sell.HasValue())
        return sell;
    // 0x5f4a39..0x5f4a40.
    if (state.field78abb09 == 0)
        return {};
    view.repairs = true;
    view.repairing = state.repairMode != 0;
    if (auto repair = FillTheHelp(context, layout.repair, RepairHelpText, "0x5f4b09", view.repairHelp);
        !repair.HasValue())
        return repair;
    if (auto repairAll = FillTheRepairAll(context, layout, view); !repairAll.HasValue())
        return repairAll;
    return FillTheRepairAllPrice(context, npc, view);
}

// 0x5f4eba..0x5f4f6b: the title with the bold font, wsprintfA("%s (%s)") of text 234 and 240 or 241.
Core::Expected<void, std::string> FillTheWarehouseTitle(Ui::GameHudContext& context, VaultView& view)
{
    SelectFont(context, FontKind::Bold);
    context.hud.textColors = WindowTitleColors;
    auto name = TextOf(context, WarehouseTitleText, "0x5f4f22");
    if (!name.HasValue())
        return Core::Unexpected(name.Error());
    auto state = TextOf(context, view.locked ? LockedText : UnlockedText, "0x5f4f1a");
    if (!state.HasValue())
        return Core::Unexpected(state.Error());
    const std::string title = std::format("{} ({})", name.Value(), state.Value());
    view.title = Core::DecodeWindows1252(title);
    KeepTheTitleMeasure(context, title);
    return {};
}

// 0x5f4f84..0x5f5322: the stored zen (+0xed0, read with the own record open).
Core::Expected<void, std::string> FillTheStoredZen(Ui::GameHudContext& context, VaultView& view)
{
    SelectFont(context, FontKind::Bold);
    std::uint32_t zen = 0;
    {
        const auto own = OwnAccess(context);
        zen = context.world.OwnCharacter().warehouseZen;
    }
    view.zen = Ui::FormatZen(zen);
    view.zenKind = Ui::ZenKindOf(zen);
    context.hud.textColors = WindowPriceColors;
    auto label = TextOf(context, ZenText, "0x5f52bf");
    if (!label.HasValue())
        return Core::Unexpected(label.Error());
    view.zenLabel = Core::DecodeWindows1252(label.Value());
    KeepTheMeasure(context, label.Value(), 0);
    context.hud.textColors.text = Ui::ZenColor(zen);
    KeepTheMeasure(context, view.zen, 0);
    return {};
}

// 0x5f5327..0x5f56d0: text 266 and the warehouse fee (the level, read with the own record open) with commas.
Core::Expected<void, std::string> FillTheWarehouseFee(Ui::GameHudContext& context, VaultView& view)
{
    context.hud.textColors = VaultFeeLabelColors;
    SelectFont(context, FontKind::Bold);
    auto label = TextOf(context, FeeText, "0x5f538a");
    if (!label.HasValue())
        return Core::Unexpected(label.Error());
    view.feeLabel = Core::DecodeWindows1252(label.Value());
    KeepTheMeasure(context, label.Value(), 0);
    context.hud.textColors.text = WindowPriceColors.text;
    std::int32_t fee = 0;
    {
        const auto own = OwnAccess(context);
        fee = WarehouseFee(context.world.OwnCharacter().level, view.locked);
    }
    view.fee = Ui::FormatZen(static_cast<std::uint32_t>(fee));
    KeepTheMeasure(context, view.fee, 0);
    return {};
}

// 0x5f56d5..0x5f58cb: the three buttons, pressed with the left button down over them, with their helps.
Core::Expected<void, std::string> FillTheWarehouseButtons(Ui::GameHudContext& context,
                                                          const Kernel::VaultLayout& layout, VaultView& view)
{
    struct Button
    {
        const Kernel::LayoutBox& box;
        std::size_t help;
        VaultButtonView& view;
    };
    context.hud.textColors = VaultButtonColors;
    for (const Button& button :
         {Button{layout.deposit, DepositHelpText, view.deposit},
          Button{layout.withdraw, WithdrawHelpText, view.withdraw}, Button{layout.lock, LockHelpText, view.lock}})
    {
        button.view.pressed = context.leftDown && MouseOnTheButton(context, button.box);
        if (auto helped = FillTheHelp(context, button.box, button.help, "0x5f586a", button.view.help);
            !helped.HasValue())
            return helped;
    }
    // 0x5f5889..0x5f58c4: the lock, also pressed with the password keypad open (0x78abb20).
    view.keypadOpen = context.world.GameUi().field78abb20 != 0;
    return {};
}

Core::Expected<void, std::string> FillTheWarehouse(Ui::GameHudContext& context, const Kernel::VaultLayout& layout,
                                                   VaultView& view)
{
    view.cells = TheNpcCells(context);
    view.locked = context.world.WarehouseLock().locked != 0;
    if (auto titled = FillTheWarehouseTitle(context, view); !titled.HasValue())
        return titled;
    if (auto stored = FillTheStoredZen(context, view); !stored.HasValue())
        return stored;
    if (auto charged = FillTheWarehouseFee(context, view); !charged.HasValue())
        return charged;
    return FillTheWarehouseButtons(context, layout, view);
}

// A text of window 0x2000 into `shown`, with its measure.
Core::Expected<void, std::string> FillTheText(Ui::GameHudContext& context, std::size_t index, std::string_view where,
                                              std::string& shown)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    shown = Core::DecodeWindows1252(text.Value());
    KeepTheMeasure(context, text.Value(), 0);
    return {};
}

// 0x5f7180..0x5f74d9: the eight instructions, the acceptance and the two buttons of window 0x2000.
Core::Expected<void, std::string> FillTheAgreement(Ui::GameHudContext& context, AgreementView& view)
{
    Kernel::HudState& hud = context.hud;
    hud.textColors = AgreementColors;
    SelectFont(context, FontKind::Bold);
    for (std::size_t line = 0; line < view.lines.size(); ++line)
    {
        if (auto filled = FillTheText(context, FirstInstructionText + line, "0x5f72d3", view.lines[line]);
            !filled.HasValue())
            return filled;
    }
    view.accepted = context.world.Panels().field78abb08 != 0;
    hud.textColors.text = AgreementLabelColor(view.accepted);
    if (auto filled = FillTheText(context, AcceptanceText, "0x5f7379", view.acceptance); !filled.HasValue())
        return filled;
    SelectFont(context, FontKind::Normal);
    hud.textColors.text = AgreementColors.text;
    if (auto filled = FillTheText(context, BackText, "0x5f743a", view.backLabel); !filled.HasValue())
        return filled;
    return FillTheText(context, AcceptText, "0x5f743a", view.acceptLabel);
}

// The view to its port, or drawn here without one; the layout is the one the port answers.
template <typename View, typename Layout>
void Show(Ui::GameHudContext& context, const std::function<std::optional<Layout>(const View&)>& port,
          void (*draw)(Ui::GameHudContext&, const View&, const Layout&), const View& view, Layout& layout)
{
    if (!port)
    {
        draw(context, view, layout);
    }
    else if (const std::optional<Layout> placed = port(view))
    {
        layout = *placed;
    }
}

void WriteTheNpcCorner(Ui::GameUiState& ui, const Kernel::LayoutBox& window)
{
    ui.npcWindowX = window.left;
    ui.npcWindowY = window.top;
}

// What the ported window left in the batch for the next piece: white, and, after a help's box, the blend it found, set
// again (with its alpha test and the texture).
void LeaveTheBatch(Render::SpriteBatch& sprites, bool helped)
{
    sprites.SetColor(White);
    if (helped)
        sprites.SetBlend(sprites.Blend());
}
} // namespace

Core::Expected<void, std::string> DrawTheNpcShop(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                 const NpcWindowState& npc, const Kernel::CastleTaxes& taxes)
{
    if (!panels.IsOpen(Ui::NpcShopPanel))
        return {};
    Ui::GameUiState& ui = context.world.GameUi();
    Kernel::ShopLayout& layout = ui.npcLayouts.shop;
    WriteTheNpcCorner(ui, layout.window);
    ShopView view;
    if (auto filled = FillTheShop(context, npc, taxes, layout, view); !filled.HasValue())
        return filled;
    if (npc.ports.showShop)
    {
        if (const std::optional<Kernel::ShopLayout> placed = npc.ports.showShop(view))
            layout = *placed;
    }
    WriteTheNpcCorner(ui, layout.window);
    LeaveTheBatch(context.sprites,
                  view.buyHelp.shown || view.sellHelp.shown || view.repairHelp.shown || view.repairAllHelp.shown);
    return {};
}

Core::Expected<void, std::string> DrawTheWarehouse(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                   const NpcWindowPorts* ports)
{
    if (!panels.IsOpen(Ui::WarehousePanel))
        return {};
    Ui::GameUiState& ui = context.world.GameUi();
    Kernel::VaultLayout& layout = ui.npcLayouts.vault;
    WriteTheNpcCorner(ui, layout.window);
    VaultView view;
    if (auto filled = FillTheWarehouse(context, layout, view); !filled.HasValue())
        return filled;
    Show(context, ports != nullptr ? ports->showVault : nullptr, &DrawTheVaultView, view, layout);
    WriteTheNpcCorner(ui, layout.window);
    LeaveTheBatch(context.sprites, view.deposit.help.shown || view.withdraw.help.shown || view.lock.help.shown);
    return {};
}

Core::Expected<void, std::string> DrawThePanel2000(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                   const NpcWindowPorts* ports)
{
    if (!panels.IsOpen(Ui::Panel2000))
        return {};
    Kernel::HudState& hud = context.hud;
    Kernel::AgreementLayout& layout = context.world.GameUi().npcLayouts.agreement;
    hud.inventoryX = layout.window.left;
    hud.inventoryY = layout.window.top;
    AgreementView view;
    if (auto filled = FillTheAgreement(context, view); !filled.HasValue())
        return filled;
    Show(context, ports != nullptr ? ports->showAgreement : nullptr, &DrawTheAgreementView, view, layout);
    hud.inventoryX = layout.window.left;
    hud.inventoryY = layout.window.top;
    context.sprites.SetColor(White);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    return {};
}
} // namespace Client::Npc
