#include "PetTrainer/PetTrainer.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Items/ItemsState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/PetStats.h"
#include "Tables/ItemRecord.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Models/LogicalAccess.h"
#include "ChaosMix/ChaosMix.h"
#include "Ui/GameUiContext.h"
#include "Items/HudItems.h"
#include "Items/InventoryMoves.h"
#include "Items/ItemPrice.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Items/ItemsState.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/MessageArea.h"
#include "Ui/PanelRegistry.h"
#include "Ui/WindowSends.h"
#include "Kernel/ItemState.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::PetTrainer
{
namespace
{
namespace Codes = Tables::ItemCodes;

// 0x724580 at 4: 0x44b4e0 and 0x44b510 do nothing (*static*: nobody writes it that way).
constexpr std::int32_t IdleMode = 4;

// 0x44b5e3..0x44b605: the menu's buttons.
constexpr std::size_t RecoveryButton = 0;
constexpr std::size_t BoxButton = 1;

// 0x44b2b3 and 0x44b230: the pet 0x44b190 looks at per button, in its equipment slot (+0xdac and +0xbb4 of the own
// record), which is also the 34's Position (0x44c121 and 0x44bb19).
struct Pet
{
    Tables::ItemCode type;
    std::uint8_t slot;
};
constexpr std::array<Pet, 2> Pets{{{.type = Codes::DarkHorse, .slot = 8}, {.type = Codes::DarkRaven, .slot = 1}}};

// 0x44b2a5: without the pet, −1.
constexpr std::uint32_t NoPet = 0xffffffff;
// The C3's padding rand() (0x44bd49 and 0x44c351) and serial rand() (0x40b3f0 and 0x40b0a0).
constexpr std::uint32_t C3SendRandoms = 2;

// 0x449bc7 and 0x658de3: Text.bmd text 1211 (0x7715d00), of error type, with the box occupied.
constexpr std::size_t BoxNotEmptyText = Tables::Texts::DropTheItemToLeaveText;

// 0x44ae40..0x44aea6: what 0x44ae10 counts.
constexpr std::uint16_t EmptyCell = 0xffff;
constexpr Tables::ItemCode BlessJewel = Codes::JewelOfBless;
constexpr Tables::ItemCode SoulJewel = Codes::JewelOfSoul;
constexpr Tables::ItemCode CreationJewel = Codes::JewelOfCreation;
constexpr Tables::ItemCode ChaosJewel = Codes::JewelOfChaos;
constexpr Tables::ItemCode PetSpirit = Codes::Spirit;
// 0x44ae73..0x44ae84: the spirit's level.
constexpr std::int32_t HorseSpiritLevel = 0;
constexpr std::int32_t RavenSpiritLevel = 1;
// 0x44aeb1..0x44af00: the two mixes.
constexpr std::uint8_t HorseMix = 1;
constexpr std::uint8_t RavenMix = 2;
constexpr std::int32_t HorseJewels = 5;
constexpr std::int32_t RavenJewels = 2;
// 0x6b8c68: each mix's price, from 0.
constexpr std::array<std::uint32_t, 3> MixPrices{0, 5'000'000, 1'000'000};
// 0x44d0c7..0x44d22b and 0x44d379..0x44d4df: each mix's 86 byte.
constexpr std::uint8_t HorseMixKind = 0x0d;
constexpr std::uint8_t RavenMixKind = 0x0e;

// [left, left + width) × [top, top + height), signed, like the original's JL and JGE. The boxes are on the screen.
bool Inside(const Ui::GameUiContext& context, const Kernel::LayoutBox& box)
{
    return context.mouseX >= box.left && context.mouseX < box.left + box.width && context.mouseY >= box.top &&
           context.mouseY < box.top + box.height;
}

// 0x7d36874 and 0x7d366d4 at 0.
void ConsumeTheClick(Kernel::MouseState& mouse)
{
    mouse.leftHeld = false;
    mouse.pendingClick = false;
}

// The button under the mouse with the click, walked in their order as 0x44b580 and 0x44b972 walk them.
std::optional<std::size_t> PressedButton(const Ui::GameUiContext& context, std::span<const Kernel::LayoutBox> buttons)
{
    if (!context.world.Mouse().pendingClick)
        return std::nullopt;
    for (std::size_t button = 0; button < buttons.size(); ++button)
    {
        if (Inside(context, buttons[button]))
            return button;
    }
    return std::nullopt;
}

// 0x555190(0x6e57a4, text 1211, 2).
Core::Expected<void, std::string> WarnTheBoxIsNotEmpty(const Items::InventoryServices* services, std::string_view where)
{
    if (services == nullptr || !services->systemMessage)
        return Core::Unexpected(std::format("{}: 0x555190 sin el chat", where));
    return services->systemMessage(BoxNotEmptyText, Ui::ErrorMessage);
}

// 0x44b190's first access (0x44b197..0x44b3be): the price without the doubling and 0x5b13e0's text, or −1 without the
// pet. With the durability at the maximum or more, 0.
Core::Expected<std::optional<Items::RepairPrice>, std::string> PriceThePet(const PetQuoteContext& context,
                                                                           const Pet& pet, bool& found)
{
    const Kernel::ItemState& item = context.world.OwnCharacter().equipment[pet.slot];
    const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    found = Tables::ItemCode{item.id} == pet.type;
    if (!found)
        return std::optional<Items::RepairPrice>{};
    if (context.items == nullptr)
        return Core::Unexpected(std::string("0x44b31a: el precio de la mascota sin Item.bmd ([0x7758550])"));
    const auto record = Tables::ItemRecordAt(*context.items, item.id);
    if (!record)
        return Core::Unexpected(std::format("0x44b31f: el tipo {:#x} lee fuera de Item.bmd", item.id));
    const std::int32_t level = LevelOf(item);
    const std::uint16_t maximum = Items::MaxDurability(item, *record, level);
    if (item.durability >= maximum)
        return std::optional<Items::RepairPrice>{};
    const Items::PetPriceLevels pets{.raven = context.world.PetStats()[Kernel::RavenPetStats].level,
                                     .horse = context.world.PetStats()[Kernel::DarkHorsePetStats].level};
    auto price = Items::ItemPrice(item, *context.items, Items::RepairPriceMode, pets);
    if (!price.HasValue())
        return Core::Unexpected(std::move(price).Error());
    // 0x78abb10 is already at 0 (0x44b1a3).
    return std::optional<Items::RepairPrice>{Items::RepairPriceOf(price.Value(), item.durability, maximum, 0)};
}
} // namespace

void OpenTheTrainer(Kernel::WorldState& world, std::int32_t mode)
{
    world.Panels().delegated.trainer = mode;
    world.NpcGrids().trainerBox = Kernel::EmptyTrainerBox();
}

bool TrainerBoxHasItems(const Kernel::WorldState& world)
{
    return std::ranges::any_of(world.NpcGrids().trainerBox,
                               [](const Kernel::ItemState& cell) { return cell.id != EmptyCell; });
}

Core::Expected<bool, std::string> CloseTheTrainer(Kernel::WorldState& world, const Items::InventoryServices* services,
                                                  const TrainerSender& send)
{
    if (TrainerBoxHasItems(world))
    {
        if (auto warned = WarnTheBoxIsNotEmpty(services, "0x449bd3"); !warned.HasValue())
            return Core::Unexpected(std::move(warned).Error());
        return false;
    }
    Ui::DelegatedPanels& delegated = world.Panels().delegated;
    delegated.field724584 = 0;
    delegated.trainer = 0;
    if (auto sent = Ui::SendThrough(send, Protocol::Session::WriteWindowClose(), "0x449ad1: el C1 03 31");
        !sent.HasValue())
        return Core::Unexpected(std::move(sent).Error());
    return true;
}

std::uint32_t TrainerMixPrice(std::uint8_t kind)
{
    return kind < MixPrices.size() ? MixPrices[kind] : 0u;
}

void ScanTheTrainerBox(Kernel::WorldState& world, Crt::CrtRandom& random)
{
    world.Panels().delegated.field724584 = 0;
    world.Panels().delegated.trainerZenShort = 0;
    std::int32_t bless = 0;
    std::int32_t soul = 0;
    std::int32_t creation = 0;
    std::int32_t chaos = 0;
    std::int32_t horse = 0;
    std::int32_t raven = 0;
    for (const Kernel::ItemState& cell : world.NpcGrids().trainerBox)
    {
        if (cell.id == EmptyCell || cell.occupied == 0)
            continue;
        const Tables::ItemCode type = Tables::SignedItemCode(cell.id);
        if (type == BlessJewel)
            ++bless;
        else if (type == SoulJewel)
            ++soul;
        else if (type == CreationJewel)
            ++creation;
        else if (type == ChaosJewel)
            ++chaos;
        else if (type == PetSpirit)
        {
            // 0x44ae73: SAR of the dword at +4.
            const std::int32_t level = LevelOf(cell);
            horse += level == HorseSpiritLevel ? 1 : 0;
            raven += level == RavenSpiritLevel ? 1 : 0;
        }
        // 0x44aea5: the jewel of life (0x1c10) adds in ESI, which nobody reads afterward.
    }
    std::uint8_t kind = 0;
    if (horse == 1 && bless == HorseJewels && soul == bless && creation == 1 && chaos == 1)
        kind = HorseMix;
    else if (raven == 1 && bless == RavenJewels && soul == bless && creation == 1 && chaos == 1)
        kind = RavenMix;
    else
        return;
    world.Panels().delegated.field724584 = kind;
    // 0x44af07..0x44b185: the own record opened to read the zen.
    const Models::LogicalAccess own(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    if (world.OwnCharacter().zen < MixPrices[kind])
        world.Panels().delegated.trainerZenShort = 1;
}

void ForgetThePetTooltipQuery(Kernel::WorldState& world)
{
    // 0x421d90: REP STOSD of 18 DWORDs from 0x723918. The key 0x723914 and the stats 0x723960 stay out.
    Kernel::PetTooltipQuery& query = world.PetTooltipQuery();
    query.type = 0;
    query.scalar = 0;
}

Core::Expected<PetRecoveryQuote, std::string> QuoteThePetRecovery(const PetQuoteContext& context, std::size_t button)
{
    if (button >= Pets.size())
        return Core::Unexpected(std::format("0x44b306: 0x44b190 con {} lee la mascota del buffer", button + 1));
    const Pet& pet = Pets[button];
    context.itemsState.field78abb10 = 0;
    bool found = false;
    auto repair = PriceThePet(context, pet, found);
    if (!repair.HasValue())
        return Core::Unexpected(std::move(repair).Error());
    if (!found)
        return PetRecoveryQuote{.price = NoPet, .line = PetQuoteLine::NoPet, .number = {}};
    const std::optional<Items::RepairPrice>& priced = repair.Value();
    std::uint32_t price = priced ? static_cast<std::uint32_t>(priced->gold) : 0u;
    // 0x44b366..0x44b36d: doubled, in 32 bits, with the durability at 0.
    if (context.world.OwnCharacter().equipment[pet.slot].durability == 0)
        price += price;
    if (price == 0)
        return PetRecoveryQuote{.price = 0, .line = PetQuoteLine::Full, .number = {}};
    // 0x44b3c6..0x44b482: the zen against the price, with the record opened again, and 0x40f370's close.
    const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    const std::uint32_t zen = context.world.OwnCharacter().zen;
    if (zen < price)
        return PetRecoveryQuote{
            .price = price, .line = PetQuoteLine::Short, .number = ChaosMix::ThousandsText(price - zen)};
    // 0x44b465: the caller's buffer holds what 0x5b13e0 wrote, the price without the doubling (Q-C955).
    return PetRecoveryQuote{
        .price = price, .line = PetQuoteLine::Cost, .number = priced ? priced->text : std::string{}};
}

Core::Expected<void, std::string> StepTheTrainer(const Ui::GameUiContext& context, Ui::PanelRegistry& panels,
                                                 Items::ItemsState& items)
{
    switch (context.world.Panels().delegated.trainer)
    {
    case TrainerMenuMode:
        return StepTheTrainerMenu(context, panels);
    case TrainerRecoveryMode:
        return StepThePetRecovery(context, items);
    case TrainerBoxMode:
        return StepTheTrainerBox(context, panels);
    case IdleMode:
    default:
        return {};
    }
}

Core::Expected<void, std::string> StepTheTrainerMenu(const Ui::GameUiContext& context, Ui::PanelRegistry& panels)
{
    const Kernel::TrainerLayout& layout = context.world.GameUi().npcLayouts.trainer;
    if (Inside(context, layout.small))
        context.world.GameUi().mouseOnUi = 1;
    const std::optional<std::size_t> pressed = PressedButton(context, layout.menu);
    if (!pressed)
    {
        if (!Inside(context, layout.smallClose) || !context.world.Mouse().pendingClick)
            return {};
        ConsumeTheClick(context.world.Mouse());
        auto closed = CloseTheTrainer(context.world, context.inventory, context.sendNpcWindow);
        if (!closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
        return {};
    }
    ConsumeTheClick(context.world.Mouse());
    if (*pressed == RecoveryButton)
    {
        // 0x449960.
        context.world.Panels().delegated.trainer = TrainerRecoveryMode;
        return {};
    }
    if (*pressed != BoxButton)
        return {};
    // 0x449970: mode 3 and 0x6599a0(0x4000000, 0), which with mode 3 does not close the trainer.
    context.world.Panels().delegated.trainer = TrainerBoxMode;
    auto opened = panels.Open(Ui::InventoryPanel);
    if (!opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    return {};
}

Core::Expected<void, std::string> StepThePetRecovery(const Ui::GameUiContext& context, Items::ItemsState& items)
{
    Kernel::MouseState& mouse = context.world.Mouse();
    const Kernel::TrainerLayout& layout = context.world.GameUi().npcLayouts.trainer;
    if (Inside(context, layout.small))
        context.world.GameUi().mouseOnUi = 1;
    const std::optional<std::size_t> pressed = PressedButton(context, layout.recovery);
    if (!pressed)
    {
        if (!Inside(context, layout.smallClose) || !mouse.pendingClick)
            return {};
        ConsumeTheClick(mouse);
        auto closed = CloseTheTrainer(context.world, context.inventory, context.sendNpcWindow);
        if (!closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
        return {};
    }
    ConsumeTheClick(mouse);
    const Pet& pet = Pets[*pressed];
    auto quoted =
        QuoteThePetRecovery(PetQuoteContext{.world = context.world,
                                            .itemsState = items,
                                            .random = context.random,
                                            .ownRecordDepth = context.world.OwnRecordDepth(),
                                            .items = context.inventory != nullptr ? context.inventory->items : nullptr},
                            *pressed);
    if (!quoted.HasValue())
        return Core::Unexpected(std::move(quoted).Error());
    const std::uint32_t price = quoted.Value().price;
    // 0x44ba0e..0x44ba84 and 0x44c638..: the own record open until the end of the step.
    const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    if (context.world.OwnCharacter().zen < price || price == NoPet)
        return {};
    // 0x44ba9d..0x44c627: C1 05 34 <slot> <the price's low byte> in C3 (Q-C948).
    context.random.Discard(C3SendRandoms);
    if (auto sent = Ui::SendThrough(context.sendNpcWindow,
                                    Protocol::Npc::WriteRepair(pet.slot, static_cast<std::uint8_t>(price & 0xffu)),
                                    "0x44c3c4: el C1 05 34 del entrenador");
        !sent.HasValue())
        return sent;
    // 0x44c62e: 0x4499b0, without checking whether it closed. 0x44c633: 0x421d90.
    auto closed = CloseTheTrainer(context.world, context.inventory, context.sendNpcWindow);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    ForgetThePetTooltipQuery(context.world);
    return {};
}

Core::Expected<void, std::string> StepTheTrainerBox(const Ui::GameUiContext& context, Ui::PanelRegistry& panels)
{
    Kernel::MouseState& mouse = context.world.Mouse();
    const Kernel::TrainerLayout& layout = context.world.GameUi().npcLayouts.trainer;
    if (Inside(context, layout.box))
        context.world.GameUi().mouseOnUi = 1;
    if (Inside(context, layout.mix) && mouse.pendingClick)
    {
        ConsumeTheClick(mouse);
        const std::uint8_t kind = context.world.Panels().delegated.field724584;
        if (kind == HorseMix || kind == RavenMix)
        {
            // 0x44d0c7..0x44d363 and 0x44d379..0x44d608: the C1 04 86 built byte by byte with the XOR32, in the clear.
            if (auto sent = Ui::SendThrough(
                    context.sendNpcWindow, Protocol::Npc::WriteChaosMix(kind == HorseMix ? HorseMixKind : RavenMixKind),
                    "0x44d29c: el C1 04 86 del entrenador");
                !sent.HasValue())
                return sent;
        }
    }
    if (Inside(context, layout.boxClose) && mouse.pendingClick)
    {
        ConsumeTheClick(mouse);
        // 0x44d661: 0x65cae0(0x8000, 0).
        if (auto closed = panels.Close(Ui::TrainerPanel); !closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
    }
    // 0x44d666.
    ScanTheTrainerBox(context.world, context.random);
    return {};
}
} // namespace Client::PetTrainer
