#include "ChaosMix/ChaosBoxDrawing.h"

#include "ChaosMix/ChaosBoxView.h"
#include "Kernel/WindowLayouts.h"
#include "Core/MixedText.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"
#include "Core/Expected.h"
#include "Core/Letters.h"
#include "I18n/Catalog.h"
#include "Render/Text/TextStyle.h"
#include "ChaosMix/ChaosMix.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/NpcGrids.h"
#include "ChaosMix/ChaosMixState.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/PanelRegistry.h"
#include "Crt/SprintfFormat.h"
#include "Ui/GameUiState.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::ChaosMix
{
namespace
{
using Ui::WindowDrawing::KeepTheMeasure;
using Ui::WindowDrawing::KeepTheTitleMeasure;
using Ui::WindowDrawing::SelectFont;

// The Text.bmd texts (0x76bd1dc + 300 · n).
constexpr std::size_t PlainTitleText = 583;                                   // 0x76e7d10, mode 2 onward
constexpr std::size_t RegularTitleText = 735;                                 // 0x76f2f30, mode 0
constexpr std::size_t WeaponTitleText = 736;                                  // 0x76f305c, mode 1
constexpr std::size_t TaxText = Tables::Texts::TaxRateText;                   // 0x7733fd0
constexpr std::size_t RateText = Tables::Texts::SuccessRateText;              // 0x76e7e3c
constexpr std::size_t MixingText = Tables::Texts::CombiningText;              // 0x76e8670
constexpr std::size_t PriceText = Tables::Texts::ZenNeededText;               // 0x7733ea4
constexpr std::size_t PotionPriceText = 1636;                                 // 0x7734f0c, the 0xf and the 0x10
constexpr std::size_t JewelText = Tables::Texts::ChaosJewelRequiredText;      // 0x76e8094
constexpr std::size_t JewelSecondText = Tables::Texts::ToCombineTheItemsText; // 0x76e81c0
constexpr std::size_t WarningText = 588;                                      // 0x76e82ec, in mode 1
constexpr std::size_t WarningSecondText = 589;                                // 0x76e8418
constexpr std::size_t WarningThirdText = 590;                                 // 0x76e8544, also the potions' line
constexpr std::size_t UpgradeText = 606;   // 0x76e9804, 607 and 608: the 3, the 4, the 0x16 and the 0x17
constexpr std::size_t FailText = 610;      // 0x76e9cb4 and 611: the 5 and the 6
constexpr std::size_t CapeNameText = 1172; // 0x7712f4c, the 0x18
constexpr std::size_t CreativeText = 664;  // 0x76edbfc, the 0x16 and the 0x17 with the type − 10
constexpr std::size_t CreateText = Tables::Texts::CreateText; // 0x772488c
constexpr std::size_t CapeKindText = 1863;                    // 0x7745910 with cape 3 and 0x7745a3c (1864) with cape 4
constexpr std::size_t FirstNameText = 601;                    // 0x76bd1dc + 300 · (type + 0x259) up to 4
constexpr std::size_t LaterNameText = 607;                    // and + 0x25f from 5

// [EBP − 0xac]: the lines' buffer. Up to 0x5b1130's price text ([EBP − 0x28]), used in the price line, there are 0x84
// bytes; after the price, up to the saved stack, 0xac (*inferred* from the frame).
constexpr std::size_t RoomBeforeThePrice = 0x84;
constexpr std::size_t RoomOfTheFrame = 0xac;

// The first wings' mix (0xb) shows the second's name and color (0x5ff0d4..0x5ff0db).
constexpr std::int32_t FirstWingsKind = 0xb;
constexpr std::int32_t SecondWingsKind = 7;
constexpr std::int32_t CapeKind = 0x18;
constexpr std::int32_t CapeOfTheFenrirKind = 0x1c;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// What sprintf leaves in [EBP − 0xac], if it fits in `room` bytes with its zero.
Core::Expected<std::string, std::string> Fits(const Tables::TextTable* texts, std::string text, std::size_t room,
                                              std::string_view where)
{
    if (Ui::PassesTheBuffer(texts, Core::LettersIn(text), room))
        return Core::Unexpected(std::format("{}: el sprintf escribe {} bytes en [EBP − 0xac] y pisa la pila ({} de "
                                            "lugar)",
                                            where, Core::LettersIn(text) + 1, room));
    return text;
}

// Where the window keeps each text: in UTF-8 in the view, and its measure in the globals, as drawing it did.
void Keep(Ui::GameHudContext& context, std::string_view bytes, std::string& into)
{
    into = Core::ReadMixed(bytes);
    KeepTheMeasure(context, bytes, 0);
}

void KeepATitle(Ui::GameHudContext& context, std::string_view bytes, std::string& into)
{
    into = Core::ReadMixed(bytes);
    KeepTheTitleMeasure(context, bytes);
}

// 0x5fec8d..0x5fed95: the mode's title (0x7d3a114) in the box of 120 · W / 640; modes 0 and 1 with the tax below
// (sprintf of text 1623 with 0x78aba34).
Core::Expected<void, std::string> FillTheTitle(Ui::GameHudContext& context, const ChaosMixState& mix,
                                               const Kernel::CastleTaxes& taxes, ChaosBoxView& view)
{
    SelectFont(context, ChaosBoxFont);
    context.hud.textColors = ChaosTitleColors;
    if (mix.chaosMixMode != 0 && mix.chaosMixMode != 1)
    {
        auto title = TextOf(context, PlainTitleText, "0x5fece2");
        if (!title.HasValue())
            return Core::Unexpected(title.Error());
        KeepATitle(context, title.Value(), view.title);
        return {};
    }
    auto title = TextOf(context, mix.chaosMixMode == 0 ? RegularTitleText : WeaponTitleText, "0x5fed39");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    KeepATitle(context, title.Value(), view.title);
    view.taxed = true;
    auto format = TextOf(context, TaxText, "0x5fed54");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    auto tax = Fits(context.texts, Crt::Sprintf(format.Value(), taxes.chaosBox), RoomOfTheFrame, "0x5fed54");
    if (!tax.HasValue())
        return Core::Unexpected(tax.Error());
    KeepATitle(context, tax.Value(), view.tax);
    return {};
}

std::optional<std::size_t> PairTextOf(std::int32_t shown)
{
    switch (shown)
    {
    case 0xf:
        return 1413;
    case 0x10:
        return 1414;
    case 0x11:
        return 1415;
    case 0x19:
        return 1921;
    case 0x1a:
        return 1922;
    case 0x1b:
        return 1923;
    default:
        return std::nullopt;
    }
}

// 0x5ff229..0x5ff280: "%s %s %s" (0x6c648c) with 1923, the cape's and 1412. With another cape the buffer stays as it
// was; 0x5fd4f0 does not give the 0x1c without cape 3 or 4.
Core::Expected<std::string, std::string> TheFenrirCapeName(const Ui::GameHudContext& context, const ChaosMixState& mix)
{
    if (mix.mixCapeKind != 3 && mix.mixCapeKind != 4)
        return Core::Unexpected(
            std::format("0x5ff258: el 0x1c con la capa {} deja el buffer de antes", mix.mixCapeKind));
    auto first = TextOf(context, 1923, "0x5ff2ab");
    auto cape = TextOf(context, CapeKindText + (mix.mixCapeKind == 3 ? 0u : 1u), "0x5ff2ab");
    auto create = TextOf(context, CreateText, "0x5ff2ab");
    if (!first.HasValue())
        return Core::Unexpected(first.Error());
    if (!cape.HasValue())
        return Core::Unexpected(cape.Error());
    if (!create.HasValue())
        return Core::Unexpected(create.Error());
    return Crt::Sprintf("%s %s %s", first.Value(), cape.Value(), create.Value());
}

// 0x5ff0c5..0x5ff2ed: the mix's name, from the type (0x7d2dc98) or from EDI (the type, 0 if negative, 7 with the 0xb).
Core::Expected<std::string, std::string> TheMixName(const Ui::GameHudContext& context, const ChaosMixState& mix,
                                                    std::int32_t shown)
{
    const auto text = [&context](std::size_t index) { return TextOf(context, index, "0x5ff2ab"); };
    if (mix.mixKind == CapeKind)
    {
        auto name = text(CapeNameText);
        if (!name.HasValue())
            return Core::Unexpected(name.Error());
        return Crt::Sprintf(name.Value());
    }
    if (shown == 0x16 || shown == 0x17)
    {
        auto name = text(CreativeText);
        if (!name.HasValue())
            return Core::Unexpected(name.Error());
        return Crt::Sprintf(name.Value(), shown - 10);
    }
    // 0x5ff134..0x5ff21f: "%s %s" (0x6c6350) with the name and text 1412.
    if (const auto pair = PairTextOf(shown))
    {
        auto first = text(*pair);
        auto create = text(CreateText);
        if (!first.HasValue())
            return Core::Unexpected(first.Error());
        if (!create.HasValue())
            return Core::Unexpected(create.Error());
        return Crt::Sprintf("%s %s", first.Value(), create.Value());
    }
    if (shown == CapeOfTheFenrirKind)
        return TheFenrirCapeName(context, mix);
    // 0x5ff282..0x5ff2ab: sprintf of the type's text, without arguments.
    const auto index = static_cast<std::size_t>(shown <= 4 ? static_cast<std::int32_t>(FirstNameText) + shown
                                                           : static_cast<std::int32_t>(LaterNameText) + shown);
    auto name = text(index);
    if (!name.HasValue())
        return Core::Unexpected(name.Error());
    return Crt::Sprintf(name.Value());
}

// 0x5ff2f2..0x5ff3e4: the chance, sprintf of text 584 with 591 and ESI. With 0x7d2dc9d and type 2 or 8, in light blue
// with "%s + %d%%" (0x6c9dc0) over the same buffer, and then the lines' color.
Core::Expected<void, std::string> FillTheRate(Ui::GameHudContext& context, const ChaosMixState& mix, std::int32_t shown,
                                              std::int32_t rate, ChaosBoxView& view)
{
    auto format = TextOf(context, RateText, "0x5ff336");
    auto mixing = TextOf(context, MixingText, "0x5ff336");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    if (!mixing.HasValue())
        return Core::Unexpected(mixing.Error());
    view.rateBonus = mix.field7d2dc9d > 0 && (shown == 2 || shown == 8);
    context.hud.textColors = view.rateBonus ? ChaosMixNameColors : ChaosLineColors;
    auto line = Fits(context.texts, Crt::Sprintf(format.Value(), mixing.Value(), rate), RoomBeforeThePrice, "0x5ff336");
    if (!line.HasValue())
        return Core::Unexpected(line.Error());
    if (view.rateBonus)
    {
        // 0x5ff35a: sprintf(buffer, "%s + %d%%", buffer, n), which copies the buffer over itself.
        line = Fits(context.texts, Crt::Sprintf("%s + %d%%", line.Value(), std::int32_t{mix.field7d2dc9d}),
                    RoomBeforeThePrice, "0x5ff35a");
        if (!line.HasValue())
            return Core::Unexpected(line.Error());
    }
    Keep(context, line.Value(), view.rate);
    context.hud.textColors = ChaosLineColors;
    return {};
}

// 0x5ff3e7..0x5ff497: the price with tax (0x5b12f0) and that of 0x5b1130; the 0xf and the 0x10 with text 1636 and line
// 590 below, the others with 1622.
Core::Expected<void, std::string> FillThePrice(Ui::GameHudContext& context, const ChaosMixState& mix,
                                               const Kernel::CastleTaxes& taxes, std::string_view priceText,
                                               ChaosBoxView& view)
{
    const std::string taxed = TaxedPriceText(mix.mixPrice, taxes.chaosBox);
    const bool potion = mix.mixKind == 0xf || mix.mixKind == 0x10;
    const std::size_t text = potion ? PotionPriceText : PriceText;
    auto format = TextOf(context, text, potion ? "0x5ff444" : "0x5ff423");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    // The real file's two have no conversion, and in a translation "50% de" would take the price.
    std::string written = I18n::TakesArguments(Tables::RecordOr(*context.texts, text))
                              ? Crt::Sprintf(format.Value(), std::string_view(taxed), priceText)
                              : Crt::Sprintf(format.Value());
    auto line = Fits(context.texts, std::move(written), RoomBeforeThePrice, "0x5ff423");
    if (!line.HasValue())
        return Core::Unexpected(line.Error());
    if (potion)
    {
        auto below = TextOf(context, WarningThirdText, "0x5ff46a");
        if (!below.HasValue())
            return Core::Unexpected(below.Error());
        Keep(context, below.Value(), view.potionLine);
    }
    Keep(context, line.Value(), view.price);
    return {};
}

// The consecutive texts from `first`, one for each of the rows from `row`.
Core::Expected<void, std::string> FillTheRows(Ui::GameHudContext& context, std::size_t first, std::size_t row,
                                              std::size_t count, ChaosBoxView& view)
{
    for (std::size_t i = 0; i < count; ++i)
    {
        auto text = TextOf(context, first + i, "0x5ff555");
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        ChaosWarning& warning = view.warnings.emplace_back();
        warning.row = static_cast<std::int32_t>(row + i);
        Keep(context, text.Value(), warning.text);
    }
    return {};
}

// 0x5ff656: the other types' warnings, only in mode 1.
Core::Expected<void, std::string> FillTheWeaponWarnings(Ui::GameHudContext& context, std::string_view mixing,
                                                        ChaosBoxView& view)
{
    auto warning = TextOf(context, WarningText, "0x5ff674");
    if (!warning.HasValue())
        return Core::Unexpected(warning.Error());
    auto first = Fits(context.texts, Crt::Sprintf(warning.Value(), mixing), RoomOfTheFrame, "0x5ff674");
    if (!first.HasValue())
        return Core::Unexpected(first.Error());
    ChaosWarning& shown = view.warnings.emplace_back();
    Keep(context, first.Value(), shown.text);
    return FillTheRows(context, WarningSecondText, 1, 2, view);
}

// 0x5ff49a..0x5ff6ed: the chaos jewel and the type's warnings (the table at 0x5ff8c0 with the type − 3).
Core::Expected<void, std::string> FillTheWarnings(Ui::GameHudContext& context, const ChaosMixState& mix,
                                                  ChaosBoxView& view)
{
    context.hud.textColors = ChaosJewelColors;
    auto jewel = TextOf(context, JewelText, "0x5ff4bf");
    auto mixing = TextOf(context, MixingText, "0x5ff4bf");
    auto second = TextOf(context, JewelSecondText, "0x5ff50c");
    if (!jewel.HasValue())
        return Core::Unexpected(jewel.Error());
    if (!mixing.HasValue())
        return Core::Unexpected(mixing.Error());
    if (!second.HasValue())
        return Core::Unexpected(second.Error());
    auto line = Fits(context.texts, Crt::Sprintf(jewel.Value(), mixing.Value()), RoomOfTheFrame, "0x5ff4bf");
    if (!line.HasValue())
        return Core::Unexpected(line.Error());
    Keep(context, line.Value(), view.jewel);
    Keep(context, second.Value(), view.jewelSecond);
    switch (mix.mixKind)
    {
    case 3:
    case 4:
    case 0x16:
    case 0x17:
        return FillTheRows(context, UpgradeText, 0, 3, view);
    case 5:
    case 6:
        return FillTheRows(context, FailText, 0, 2, view);
    default:
        break;
    }
    if (mix.chaosMixMode != 1)
        return {};
    return FillTheWeaponWarnings(context, mixing.Value(), view);
}

// 0x5ff6f0..0x5ff816: the mix button, pressed with the left button down, and its help (text 591) with the mouse over
// it (x87: left ≤ mouse < left + width, top ≤ mouse < top + height).
Core::Expected<void, std::string> FillTheMixButton(Ui::GameHudContext& context, const Kernel::LayoutBox& box,
                                                   ChaosBoxView& view)
{
    const Ui::GameUiState& ui = context.world.GameUi();
    const auto left = static_cast<float>(ui.npcWindowX + box.left);
    const auto top = static_cast<float>(ui.npcWindowY + box.top);
    if (!Ui::WindowDrawing::MouseInBox(context.mouse, left, top, box.width, box.height))
        return {};
    view.mixPressed = context.leftDown;
    auto help = TextOf(context, MixingText, "0x5ff811");
    if (!help.HasValue())
        return Core::Unexpected(help.Error());
    view.mixHelp = Ui::HelpView{.shown = true, .text = Core::ReadMixed(help.Value())};
    // 0x554340 selects the normal font, which stays in the DC, and leaves the text white on a transparent background.
    SelectFont(context, ChaosHelpFont);
    context.hud.textColors = AfterTheChaosHelpColors;
    return {};
}

// 0x5fed98..0x5ff6ed: the price at 0 and, with the mix not asked for (below 2), its name, chance, price and warnings.
Core::Expected<void, std::string> FillTheMix(Ui::GameHudContext& context, ChaosMixState& mix,
                                             const Kernel::CastleTaxes& taxes, const Kernel::LayoutBox& button,
                                             ChaosBoxView& view)
{
    mix.mixPrice = 0;
    view.requested = context.world.NpcGrids().chaosMixState >= 2;
    if (view.requested)
        return {};
    auto quote = MixQuoteOf(mix);
    if (!quote.HasValue())
        return Core::Unexpected(std::move(quote).Error());
    mix.mixPrice = quote.Value().price;
    // 0x5ff0c5..0x5ff107: EDI and the name's color.
    std::int32_t shown = mix.mixKind < 0 ? 0 : mix.mixKind;
    view.named = shown != 0;
    if (mix.mixKind == FirstWingsKind)
        shown = SecondWingsKind;
    context.hud.textColors = view.named ? ChaosMixNameColors : ChaosNoMixNameColors;
    auto name = TheMixName(context, mix, shown);
    if (!name.HasValue())
        return Core::Unexpected(std::move(name).Error());
    auto fitted = Fits(context.texts, std::move(name).Value(), RoomBeforeThePrice, "0x5ff2ab");
    if (!fitted.HasValue())
        return Core::Unexpected(std::move(fitted).Error());
    Keep(context, fitted.Value(), view.name);
    if (auto rate = FillTheRate(context, mix, shown, quote.Value().rate, view); !rate.HasValue())
        return rate;
    if (auto price = FillThePrice(context, mix, taxes, quote.Value().priceText, view); !price.HasValue())
        return price;
    if (auto warnings = FillTheWarnings(context, mix, view); !warnings.HasValue())
        return warnings;
    return FillTheMixButton(context, button, view);
}

void WriteTheNpcCorner(Ui::GameUiState& ui, const Kernel::LayoutBox& window)
{
    ui.npcWindowX = window.left;
    ui.npcWindowY = window.top;
}
} // namespace

Core::Expected<void, std::string> DrawTheChaosBox(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                  ChaosMixState& mix, const Kernel::CastleTaxes& taxes)
{
    if (!panels.IsOpen(Ui::ChaosBoxPanel))
        return {};
    Ui::GameUiState& ui = context.world.GameUi();
    Kernel::ChaosBoxLayout& layout = ui.npcLayouts.chaosBox;
    WriteTheNpcCorner(ui, layout.window);
    ChaosBoxView view;
    Ui::ItemMark inEffect{};
    view.cells = Ui::GridCellsOf(context.world.NpcGrids().chaosBox, inEffect);
    if (auto title = FillTheTitle(context, mix, taxes, view); !title.HasValue())
        return title;
    if (auto filled = FillTheMix(context, mix, taxes, layout.mix, view); !filled.HasValue())
        return filled;
    if (mix.ports.show)
    {
        if (const std::optional<Kernel::ChaosBoxLayout> placed = mix.ports.show(view))
            layout = *placed;
    }
    WriteTheNpcCorner(ui, layout.window);
    return {};
}
} // namespace Client::ChaosMix
