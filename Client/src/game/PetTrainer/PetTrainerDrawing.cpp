#include "PetTrainer/PetTrainerDrawing.h"

#include "Actors/ActorName.h"
#include "ChaosMix/ChaosMix.h"
#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "PetTrainer/PetTrainer.h"
#include "PetTrainer/TrainerViewDrawing.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextStyle.h"
#include "Tables/TextIndex.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::PetTrainer
{
namespace
{
using Ui::WindowDrawing::KeepTheMeasure;
using Ui::WindowDrawing::KeepTheTitleMeasure;
using Ui::WindowDrawing::SelectFont;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
// The Text.bmd texts (0x76bd1dc + 300 · n).
constexpr std::size_t CloseHelpText = Tables::Texts::CloseText;               // 0x7706814
constexpr std::size_t HorseText = Tables::Texts::DarkHorseText;               // 0x77140e0
constexpr std::size_t MenuText = 1202;                                        // 0x7715274
constexpr std::size_t NameText = 1203;                                        // 0x77153a0
constexpr std::size_t FirstButtonText = 1204;                                 // 0x77154cc, and 1205 the second
constexpr std::size_t BoxTitleText = 1205;                                    // 0x77155f8
constexpr std::size_t MixText = 1212;                                         // 0x7715e2c
constexpr std::size_t NoMixText = 1213;                                       // 0x7715f58
constexpr std::size_t RavenText = Tables::Texts::DarkRavenText;               // 0x7716084
constexpr std::size_t TitleText = 1227;                                       // 0x7716fc0
constexpr std::size_t RecoveryText = 1228;                                    // 0x77170ec
constexpr std::size_t NoPetText = 1229;                                       // 0x7717218
constexpr std::size_t FullText = 1230;                                        // 0x7717344
constexpr std::size_t ShortText = 1231;                                       // 0x7717470
constexpr std::size_t CostText = 1232;                                        // 0x771759c
constexpr std::size_t RateText = Tables::Texts::SuccessRateText;              // 0x76e7e3c
constexpr std::size_t JewelText = Tables::Texts::ChaosJewelRequiredText;      // 0x76e8094
constexpr std::size_t JewelSecondText = Tables::Texts::ToCombineTheItemsText; // 0x76e81c0
constexpr std::size_t PriceText = Tables::Texts::ZenNeededText;               // 0x7733ea4
constexpr std::size_t TaxText = Tables::Texts::TaxRateText;                   // 0x7733fd0

// The stack buffers up to what follows: [EBP − 0x68] of 0x44b610 and 0x44d680 and [EBP − 0x84] of 0x44c850 (0x64
// bytes up to 0x44c850's local [EBP − 0x20]), [EBP − 0x64] of 0x44b190 (up to the saved EBP) and [EBP − 0x1a8] of
// 0x44d680's tax (0x100 up to the taxed price).
constexpr std::size_t LineRoom = 0x64;
constexpr std::size_t TaxRoom = 0x100;

// The title's box, the menu's and the recovery's.
constexpr std::uint32_t TitleBoxDesignWidth = 203;
// 0x44d96a: a mix's rate.
constexpr std::int32_t MixRate = 0x3c;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// What sprintf leaves in a stack buffer of `room` bytes, if it fits with its zero.
Core::Expected<std::string, std::string> Fits(std::string text, std::size_t room, std::string_view where)
{
    if (text.size() >= room)
        return Core::Unexpected(std::format("{}: el sprintf escribe {} bytes en un buffer de {:#x} y pisa la pila",
                                            where, text.size() + 1, room));
    return text;
}

bool MouseIn(const Ui::GameHudContext& context, const Kernel::LayoutBox& box)
{
    return Ui::WindowDrawing::MouseInBox(context.mouse, static_cast<float>(box.left), static_cast<float>(box.top),
                                         box.width, box.height);
}

// A text as the view holds it, and its measure in the globals, as drawing it did (limit 0: no box).
void Keep(Ui::GameHudContext& context, std::string_view bytes, std::string& into, std::int32_t limit = 0)
{
    into = Core::DecodeWindows1252(bytes);
    KeepTheMeasure(context, bytes, limit);
}

// The help of a button with the mouse over its box: 0x554340 selects the normal font, which stays in the DC, and leaves
// the text white on a transparent background.
Core::Expected<void, std::string> FillTheHelp(Ui::GameHudContext& context, const Kernel::LayoutBox& box,
                                              std::size_t index, std::string_view where, Ui::HelpView& help)
{
    if (!MouseIn(context, box))
        return {};
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    help = Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(text.Value())};
    SelectFont(context, TrainerHelpFont);
    context.hud.textColors = AfterTheTrainerHelpColors;
    return {};
}

// 0x44b731..0x44b78f: the title in bold, black on gray, measured in the box of 203 · W / 640.
Core::Expected<void, std::string> FillTheSmallTitle(Ui::GameHudContext& context, std::string_view where,
                                                    TrainerSmallView& view)
{
    auto title = TextOf(context, TitleText, where);
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    SelectFont(context, TrainerTitleFont);
    context.hud.textColors = TrainerTitleColors;
    Keep(context, title.Value(), view.title, Ui::WindowDrawing::BoxWidth(context, TitleBoxDesignWidth));
    SelectFont(context, TrainerTextFont);
    return {};
}

// 0x44b7a1..0x44b7c3 and 0x44c9df..0x44ca08: sprintf of text 1203 with the hero's name.
Core::Expected<std::string, std::string> TheNameLine(const Ui::GameHudContext& context, std::string_view where)
{
    auto format = TextOf(context, NameText, where);
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    const std::string_view name = Actors::HeroNameOf(context.world.Hero());
    return Fits(Crt::Sprintf(format.Value(), name), LineRoom, where);
}

// 0x44b610
Core::Expected<void, std::string> FillTheMenu(Ui::GameHudContext& context, const Kernel::TrainerLayout& layout,
                                              TrainerSmallView& view)
{
    if (auto title = FillTheSmallTitle(context, "0x44b783", view); !title.HasValue())
        return title;
    context.hud.textColors = TrainerMenuTextColors;
    auto name = TheNameLine(context, "0x44b7c3");
    if (!name.HasValue())
        return Core::Unexpected(name.Error());
    auto menu = TextOf(context, MenuText, "0x44b7d5");
    if (!menu.HasValue())
        return Core::Unexpected(menu.Error());
    Keep(context, menu.Value(), view.line);
    Keep(context, name.Value(), view.name);
    context.hud.textColors.text = TrainerLabelColors.text;
    for (std::size_t button = 0; button < view.buttons.size(); ++button)
    {
        const bool hovered = MouseIn(context, layout.menu[button]);
        SelectFont(context, hovered ? TrainerHoverFont : TrainerTextFont);
        auto text = TextOf(context, FirstButtonText + button, "0x44b850");
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        view.buttons[button].look = hovered ? TrainerLabel::Hovered : TrainerLabel::Normal;
        Keep(context, text.Value(), view.buttons[button].label);
    }
    return FillTheHelp(context, layout.smallCloseHelp, CloseHelpText, "0x44b8f6", view.closeHelp);
}

// The price line 0x44b190 leaves in the caller's buffer.
Core::Expected<std::string, std::string> ThePriceLine(const Ui::GameHudContext& context, const PetRecoveryQuote& quote)
{
    switch (quote.line)
    {
    case PetQuoteLine::NoPet:
    case PetQuoteLine::Full:
    {
        // 0x44b248 and 0x44b4ba: sprintf of the text, without arguments, into the caller's buffer.
        auto format = TextOf(context, quote.line == PetQuoteLine::NoPet ? NoPetText : FullText, "0x44b24e");
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        return Fits(Crt::Sprintf(format.Value()), LineRoom, "0x44b24e");
    }
    case PetQuoteLine::Short:
    case PetQuoteLine::Cost:
    {
        // 0x44b459..0x44b4ae: sprintf into 0x44b190's [EBP − 0x64] with the caller's buffer (the figure) and the copy.
        auto format = TextOf(context, quote.line == PetQuoteLine::Short ? ShortText : CostText, "0x44b46e");
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        return Fits(Crt::Sprintf(format.Value(), std::string_view(quote.number)), LineRoom, "0x44b46e");
    }
    }
    return Core::Unexpected(std::string("0x44b190: un renglón sin caso"));
}

// 0x44caf5..0x44cf1d: the zen (unsigned) against the price, with the own record open, and the price's colors.
TrainerPrice PriceLookOf(const Ui::GameHudContext& context, std::uint32_t price)
{
    const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    if (context.world.OwnCharacter().zen < price)
        return TrainerPrice::Short;
    return price == 0xffffffffu ? TrainerPrice::NoPet : TrainerPrice::Normal;
}

// 0x44ca3a..0x44cf1d: one button of the recovery, with 0x44b190's quote.
Core::Expected<void, std::string> FillTheRecoveryButton(Ui::GameHudContext& context, Items::ItemsState& items,
                                                        const Kernel::LayoutBox& box, std::size_t button,
                                                        TrainerButtonView& shown)
{
    const bool hovered = MouseIn(context, box);
    SelectFont(context, hovered ? TrainerHoverFont : TrainerTextFont);
    // 0x44ca98: 0x44b190(button + 1, buffer).
    auto quote = QuoteThePetRecovery(PetQuoteContext{.world = context.world,
                                                     .itemsState = items,
                                                     .random = context.random,
                                                     .ownRecordDepth = context.ownRecordDepth,
                                                     .items = context.items},
                                     button);
    if (!quote.HasValue())
        return Core::Unexpected(std::move(quote).Error());
    const PetRecoveryQuote& priced = quote.Value();
    const bool noPet = priced.price == 0xffffffffu;
    shown.look = noPet ? TrainerLabel::NoPet : (hovered ? TrainerLabel::Hovered : TrainerLabel::Normal);
    shown.bold = shown.look == TrainerLabel::Hovered;
    if (noPet)
        SelectFont(context, TrainerTextFont);
    context.hud.textColors.text = noPet ? TrainerNoPetColors.text : TrainerLabelColors.text;
    auto label = TextOf(context, button == 0 ? HorseText : RavenText, "0x44caed");
    if (!label.HasValue())
        return Core::Unexpected(label.Error());
    Keep(context, label.Value(), shown.label);
    auto line = ThePriceLine(context, priced);
    if (!line.HasValue())
        return Core::Unexpected(std::move(line).Error());
    shown.priceLook = PriceLookOf(context, priced.price);
    if (shown.priceLook == TrainerPrice::Short)
        context.hud.textColors = TrainerShortColors;
    Keep(context, line.Value(), shown.price);
    context.hud.textColors.background = Render::PackedColor{};
    return {};
}

// 0x44c850: recovering the horse or the raven.
Core::Expected<void, std::string> FillTheRecovery(Ui::GameHudContext& context, Items::ItemsState& items,
                                                  const Kernel::TrainerLayout& layout, TrainerSmallView& view)
{
    view.recovery = true;
    if (auto title = FillTheSmallTitle(context, "0x44c9c1", view); !title.HasValue())
        return title;
    context.hud.textColors = TrainerRecoveryTextColors;
    // 0x44ca08: the name stays in the buffer and nobody draws it (Q-C959); 0x44b190 writes over it.
    if (auto name = TheNameLine(context, "0x44ca08"); !name.HasValue())
        return Core::Unexpected(name.Error());
    auto recovery = TextOf(context, RecoveryText, "0x44ca1a");
    if (!recovery.HasValue())
        return Core::Unexpected(recovery.Error());
    Keep(context, recovery.Value(), view.line);
    context.hud.textColors.text = TrainerLabelColors.text;
    for (std::size_t button = 0; button < view.buttons.size(); ++button)
    {
        if (auto filled = FillTheRecoveryButton(context, items, layout.recovery[button], button, view.buttons[button]);
            !filled.HasValue())
            return filled;
    }
    return FillTheHelp(context, layout.smallCloseHelp, CloseHelpText, "0x44cfe8", view.closeHelp);
}

// 0x44d8e9..0x44d9fd: the mix's name.
Core::Expected<void, std::string> FillTheMixName(Ui::GameHudContext& context, std::uint8_t kind, std::string_view mix,
                                                 TrainerBoxView& view)
{
    view.named = kind != 0;
    if (!view.named)
    {
        auto format = TextOf(context, NoMixText, "0x44d9e5");
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        context.hud.textColors.text = TrainerNoMixColors.text;
        auto line = Fits(Crt::Sprintf(format.Value(), mix), LineRoom, "0x44d9e5");
        if (!line.HasValue())
            return Core::Unexpected(line.Error());
        Keep(context, line.Value(), view.name);
        return {};
    }
    context.hud.textColors.text = TrainerMixColors.text;
    // 0x44d91a..0x44d93d and 0x44d974..0x44d997: "%s %s" (0x6c6350) with the pet and 1212.
    auto pet = TextOf(context, kind == 1 ? HorseText : RavenText, "0x44d92d");
    if (!pet.HasValue())
        return Core::Unexpected(pet.Error());
    auto line = Fits(Crt::Sprintf("%s %s", pet.Value(), mix), LineRoom, "0x44d92d");
    if (!line.HasValue())
        return Core::Unexpected(line.Error());
    Keep(context, line.Value(), view.name);
    return {};
}

// 0x44da04..0x44da30: the rate, 60 with a mix.
Core::Expected<void, std::string> FillTheRateLine(Ui::GameHudContext& context, std::string_view mix, std::uint8_t kind,
                                                  TrainerBoxView& view)
{
    context.hud.textColors.text = TrainerBoxColors.text;
    auto rateFormat = TextOf(context, RateText, "0x44da19");
    if (!rateFormat.HasValue())
        return Core::Unexpected(rateFormat.Error());
    auto rate = Fits(Crt::Sprintf(rateFormat.Value(), mix, kind != 0 ? MixRate : 0), LineRoom, "0x44da19");
    if (!rate.HasValue())
        return Core::Unexpected(rate.Error());
    Keep(context, rate.Value(), view.rate);
    return {};
}

// 0x44da4d..0x44da97: the taxed price (0x5b12f0) and 0x5b1130's.
Core::Expected<void, std::string> FillThePriceLine(Ui::GameHudContext& context, std::uint8_t kind,
                                                   const Kernel::CastleTaxes& taxes, TrainerBoxView& view)
{
    const std::uint32_t price = TrainerMixPrice(kind);
    auto priceFormat = TextOf(context, PriceText, "0x44da80");
    if (!priceFormat.HasValue())
        return Core::Unexpected(priceFormat.Error());
    const std::string taxed = ChaosMix::TaxedPriceText(price, taxes.chaosBox);
    const std::string plain = ChaosMix::ThousandsText(price);
    auto line =
        Fits(Crt::Sprintf(priceFormat.Value(), std::string_view(taxed), std::string_view(plain)), LineRoom, "0x44da80");
    if (!line.HasValue())
        return Core::Unexpected(line.Error());
    Keep(context, line.Value(), view.price);
    return {};
}

// 0x44da9f..0x44daf4: the warnings, with 1212.
Core::Expected<void, std::string> FillTheJewelWarnings(Ui::GameHudContext& context, std::string_view mix,
                                                       TrainerBoxView& view)
{
    auto jewelFormat = TextOf(context, JewelText, "0x44dabf");
    auto second = TextOf(context, JewelSecondText, "0x44daf4");
    if (!jewelFormat.HasValue())
        return Core::Unexpected(jewelFormat.Error());
    if (!second.HasValue())
        return Core::Unexpected(second.Error());
    auto jewel = Fits(Crt::Sprintf(jewelFormat.Value(), mix), LineRoom, "0x44dabf");
    if (!jewel.HasValue())
        return Core::Unexpected(jewel.Error());
    Keep(context, jewel.Value(), view.jewel);
    Keep(context, second.Value(), view.jewelSecond);
    return {};
}

// 0x44d899..0x44da97: the title with the tax, the mix's name, the rate and, with a mix, the price; then the warnings.
Core::Expected<void, std::string> FillTheBoxLines(Ui::GameHudContext& context, std::uint8_t kind,
                                                  const Kernel::CastleTaxes& taxes, TrainerBoxView& view)
{
    SelectFont(context, TrainerBoxFont);
    context.hud.textColors = TrainerBoxColors;
    auto title = TextOf(context, BoxTitleText, "0x44d899");
    auto taxFormat = TextOf(context, TaxText, "0x44d8b4");
    auto mix = TextOf(context, MixText, "0x44d92d");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    if (!taxFormat.HasValue())
        return Core::Unexpected(taxFormat.Error());
    if (!mix.HasValue())
        return Core::Unexpected(mix.Error());
    view.title = Core::DecodeWindows1252(title.Value());
    KeepTheTitleMeasure(context, title.Value());
    auto tax = Fits(Crt::Sprintf(taxFormat.Value(), taxes.chaosBox), TaxRoom, "0x44d8b4");
    if (!tax.HasValue())
        return Core::Unexpected(tax.Error());
    view.tax = Core::DecodeWindows1252(tax.Value());
    KeepTheTitleMeasure(context, tax.Value());
    if (auto name = FillTheMixName(context, kind, mix.Value(), view); !name.HasValue())
        return name;
    if (auto rated = FillTheRateLine(context, mix.Value(), kind, view); !rated.HasValue())
        return rated;
    if (kind != 0)
    {
        if (auto priced = FillThePriceLine(context, kind, taxes, view); !priced.HasValue())
            return priced;
    }
    return FillTheJewelWarnings(context, mix.Value(), view);
}

// 0x44d680
Core::Expected<void, std::string> FillTheBox(Ui::GameHudContext& context, const Kernel::CastleTaxes& taxes,
                                             const Kernel::TrainerLayout& layout, TrainerBoxView& view)
{
    const std::uint8_t kind = context.world.Panels().delegated.field724584;
    // 0x44d913: with another mix there is no name, and the price reads past 0x6b8c68 and [EBP − 0x88] unwritten.
    if (kind > 2)
        return Core::Unexpected(
            std::format("0x44da59: la mezcla {} lee 0x6b8c68 fuera de la tabla y la cifra sin escribir", kind));
    Ui::ItemMark inEffect{};
    view.cells = Ui::GridCellsOf(context.world.NpcGrids().trainerBox, inEffect);
    // 0x44d76d..0x44d834: the mix button, pressed with the button down, and its help with the mouse over it.
    view.mixPressed = context.leftDown && MouseIn(context, layout.mix);
    if (auto help = FillTheHelp(context, layout.mix, MixText, "0x44d82f", view.mixHelp); !help.HasValue())
        return help;
    if (auto lines = FillTheBoxLines(context, kind, taxes, view); !lines.HasValue())
        return lines;
    return FillTheHelp(context, layout.boxClose, CloseHelpText, "0x44dba1", view.closeHelp);
}

// The menu's and the recovery's view to its port, or drawn without one.
void ShowTheSmallWindow(Ui::GameHudContext& context, const TrainerSmallView& view, const TrainerPorts& ports)
{
    Kernel::TrainerLayout& layout = context.world.GameUi().npcLayouts.trainer;
    if (!ports.showSmall)
        DrawTheTrainerSmallView(context, view, layout);
    else if (const std::optional<Kernel::TrainerLayout> placed = ports.showSmall(view))
        layout = *placed;
    // What the ported window left for the next piece: white, the Alpha blend, the alpha test and the texture.
    context.sprites.SetColor(White);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
}

void ShowTheBox(Ui::GameHudContext& context, const TrainerBoxView& view, const TrainerPorts& ports)
{
    Kernel::TrainerLayout& layout = context.world.GameUi().npcLayouts.trainer;
    if (!ports.showBox)
        DrawTheTrainerBoxView(context, view, layout);
    else if (const std::optional<Kernel::TrainerLayout> placed = ports.showBox(view))
        layout = *placed;
    // White and, after a help's box, the blend it found, set again (with its alpha test and the texture).
    context.sprites.SetColor(White);
    if (view.mixHelp.shown || view.closeHelp.shown)
        context.sprites.SetBlend(context.sprites.Blend());
}
} // namespace

Core::Expected<void, std::string> DrawTheTrainer(Ui::GameHudContext& context, Items::ItemsState& items,
                                                 const Kernel::CastleTaxes& taxes, const TrainerPorts& ports)
{
    const Kernel::TrainerLayout& layout = context.world.GameUi().npcLayouts.trainer;
    const std::int32_t mode = context.world.Panels().delegated.trainer;
    if (mode == TrainerBoxMode)
    {
        TrainerBoxView view;
        if (auto filled = FillTheBox(context, taxes, layout, view); !filled.HasValue())
            return filled;
        ShowTheBox(context, view, ports);
        return {};
    }
    if (mode != TrainerMenuMode && mode != TrainerRecoveryMode)
        return {};
    TrainerSmallView view;
    auto filled =
        mode == TrainerMenuMode ? FillTheMenu(context, layout, view) : FillTheRecovery(context, items, layout, view);
    if (!filled.HasValue())
        return filled;
    ShowTheSmallWindow(context, view, ports);
    return {};
}
} // namespace Client::PetTrainer
