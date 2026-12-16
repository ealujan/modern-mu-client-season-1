#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Items/HudItems.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Protocol/Party/Party.h"
#include "Render/PackedColor.h"
#include "Social/In/SocialReplies.h"
#include "Social/PersonalShopTitles.h"
#include "Tables/GameData.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "Tables/ModelSlot.h"
#include "Ui/ChatInput.h"
#include "Ui/PanelRegistry.h"
#include "Ui/SlideBanner.h"
#include "Ui/Widget.h"
#include "support/HudNoticeScenes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The states of data/hud-notices/ and data/heads/ (chat Task 2). A state's setUp gives the world what the ported code
// reads of it, through the game's own openers where there is one (the chat bubbles, the shop signs, the party's list,
// the banner's queue and step, the message clocks) and by hand where there is none; each hand-written field is named
// at the helper that writes it, and the test's report lists them.
namespace Client::Tests
{
namespace
{
using Kernel::ActorState;
using Kernel::ItemState;
namespace Codes = Tables::ItemCodes;

// The world's time for the slides' queues, in timeGetTime milliseconds.
constexpr std::uint32_t SlideNow = 1000;

// ---- the helpers a state's setUp calls ------------------------------------------------------------------------

// Hand-written: the hero's own flags (+0x78), which the viewport packets bring with the whole world's entry.
void ShowTheIcons(HudWorld& world, std::uint32_t bits)
{
    world.world.Hero().flags78 = bits;
}

constexpr std::array<std::uint32_t, 8> IconBits{0x200, 0x400, 0x800, 0x1000, 0x2000, 0x4000, 0x8000, 0x10000};
constexpr std::uint32_t AllIcons = 0x200 | 0x400 | 0x800 | 0x1000 | 0x2000 | 0x4000 | 0x8000 | 0x10000;

Ui::Point OverTheIcon(std::size_t index)
{
    const int x = 180 + 25 * static_cast<int>(index);
    return Ui::Point{x + 10, 13};
}

// Hand-written: an equipped item (the F3 10 and the 24 bring them) with `percent` of its largest durability.
void Wear(HudWorld& world, std::size_t slot, Tables::ItemCode code, int percent)
{
    ItemState& item = world.world.OwnCharacter().equipment[slot];
    item.id = Tables::Word(code);
    item.scalar1Low = 0;
    const auto record = Tables::ItemRecordAt(world.data.items->table, static_cast<std::size_t>(Tables::Number(code)));
    ASSERT_TRUE(record.has_value()) << "item " << Tables::Number(code);
    const int largest = Items::MaxDurability(item, *record, 0);
    item.durability = static_cast<std::uint8_t>(percent <= 0 ? 0 : std::max(1, largest * percent / 100));
    item.warning = 0;
}

void WearAmmo(HudWorld& world, std::size_t slot, Tables::ItemCode code, std::uint8_t count)
{
    ItemState& item = world.world.OwnCharacter().equipment[slot];
    item.id = Tables::Word(code);
    item.durability = count;
}

// The 42 of the party with one member: the opener the server's packet takes. The slot's actor index is left at -1
// (hand-written) so that the party's life bars of stage 3 find nobody in view.
void JoinTheParty(HudWorld& world, bool windowOpen)
{
    Protocol::Party::PartyList list;
    list.members.resize(1);
    list.members[0].number = 1;
    list.members[0].life = 50;
    list.members[0].maxLife = 100;
    Social::In::ApplyPartyList(list, world.world, world.log);
    world.world.Party().slots[0].actorIndex = -1;
    world.world.Panels().party = windowOpen ? 1 : 0;
}

void Pet(HudWorld& world, Tables::ItemCode code, Tables::ModelSlot model)
{
    Wear(world, 8, code, 100);
    world.world.Hero().pet.model = Tables::Word(model);
}

// ---- the status icons --------------------------------------------------------------------------------------------

HudState IconState(std::string name, std::uint32_t bits, int percent = 100)
{
    HudState state;
    state.name = std::move(name);
    state.layer = HudLayer::Icons;
    state.setUp = [bits](HudWorld& world) { ShowTheIcons(world, bits); };
    state.percent = percent;
    return state;
}

HudState HelpState(std::string name, std::size_t index, int percent = 100)
{
    HudState state = IconState(std::move(name), AllIcons, percent);
    state.layer = HudLayer::StatusHelp;
    state.iconIndex = index;
    state.aim = [index](const HudWorld&) { return OverTheIcon(index); };
    state.twin = percent == 100 ? "icons-all" : "icons-all-75";
    return state;
}

std::vector<HudState> StatusStates()
{
    std::vector<HudState> states;
    for (const std::uint32_t bit : IconBits)
        states.push_back(IconState(std::format("icon-bit-{:x}", bit), bit));
    states.push_back(IconState("icons-all", AllIcons));
    // The interface size does not change the canvas at 1024 wide (the same quads there).
    HudState small = IconState("icons-all-75", AllIcons, 75);
    small.sameAs = "icons-all";
    small.sameOnlyAtWidth = 1024;
    states.push_back(std::move(small));
    for (std::size_t index = 0; index < IconBits.size(); ++index)
        states.push_back(HelpState(std::format("help-icon-{:x}", IconBits[index]), index));
    HudState smallHelp = HelpState("help-icon-10000-75", 7, 75);
    smallHelp.sameAs = "help-icon-10000";
    smallHelp.sameOnlyAtWidth = 1024;
    states.push_back(std::move(smallHelp));
    // Q-C597: the icon without help text keeps the lines the earlier help left, so the second hover is over 0x400
    // after the frame over 0x800.
    HudState keeps = HelpState("help-icon-400-keeps-the-lines", 1);
    keeps.warm = 1;
    keeps.warmAims = {[](const HudWorld&) { return OverTheIcon(2); }};
    keeps.twin = "help-icon-400";
    // The box draws the same quads (the fake letters tell the texts of one length apart only in the after line).
    keeps.sameQuadsAs = "help-icon-400";
    states.push_back(std::move(keeps));
    return states;
}

// ---- the hero's warnings -----------------------------------------------------------------------------------------

HudState WarningState(std::string name, std::function<void(HudWorld&)> setUp, std::string twin = {})
{
    HudState state;
    state.name = std::move(name);
    state.layer = HudLayer::Warnings;
    state.setUp = std::move(setUp);
    state.twin = std::move(twin);
    return state;
}

std::vector<HudState> AmmoStates()
{
    std::vector<HudState> states;
    states.push_back(WarningState("arrows-100", [](HudWorld& world) { WearAmmo(world, 0, Codes::Arrow, 100); }));
    states.push_back(
        WarningState("bolts-30", [](HudWorld& world) { WearAmmo(world, 1, Codes::Bolt, 30); }, "arrows-100"));
    states.push_back(WarningState(
        "arrows-and-bolts",
        [](HudWorld& world)
        {
            WearAmmo(world, 0, Codes::Arrow, 100);
            WearAmmo(world, 1, Codes::Bolt, 30);
        },
        "arrows-100"));
    states.push_back(WarningState(
        "arrows-party-open",
        [](HudWorld& world)
        {
            WearAmmo(world, 0, Codes::Arrow, 100);
            JoinTheParty(world, true);
        },
        "arrows-100"));
    states.back().windows = true;
    states.push_back(WarningState(
        "arrows-party-closed",
        [](HudWorld& world)
        {
            WearAmmo(world, 0, Codes::Arrow, 100);
            JoinTheParty(world, false);
        },
        "arrows-party-open"));
    return states;
}

struct PetCase
{
    const char* name;
    Tables::ItemCode code;
    Tables::ModelSlot model;
};

std::vector<HudState> HelperStates()
{
    const std::array<PetCase, 6> pets{{{"guardian-angel", Codes::GuardianAngel, Tables::ItemModels::GuardianAngel},
                                       {"imp", Codes::Imp, Tables::ItemModels::Imp},
                                       {"uniria", Codes::HornOfUnilia, Tables::ItemModels::HornOfUnilia},
                                       {"dinorant", Codes::HornOfDinorant, Tables::ItemModels::HornOfDinorant},
                                       {"dark-horse", Codes::DarkHorse, Tables::ItemModels::DarkHorse},
                                       {"fenrir", Codes::HornOfDoom, Tables::ItemModels::HornOfDoom}}};
    std::vector<HudState> states;
    for (const PetCase& pet : pets)
    {
        states.push_back(WarningState(
            std::format("helper-{}", pet.name), [pet](HudWorld& world) { Pet(world, pet.code, pet.model); },
            states.empty() ? "" : "helper-guardian-angel"));
    }
    states.push_back(WarningState(
        "helper-with-arrows",
        [](HudWorld& world)
        {
            Pet(world, Codes::GuardianAngel, Tables::ItemModels::GuardianAngel);
            WearAmmo(world, 0, Codes::Arrow, 100);
        },
        "helper-guardian-angel"));
    states.push_back(WarningState("summon-100", [](HudWorld& world) { world.world.Hud().summonLife = 100; }));
    states.push_back(
        WarningState("summon-37", [](HudWorld& world) { world.world.Hud().summonLife = 37; }, "summon-100"));
    return states;
}

// A worn item at a share of its durability, in the slot the brief lists.
struct WornCase
{
    const char* name;
    std::size_t slot;
    Tables::ItemCode code;
    int percent;
    std::uint8_t warning;
};

std::vector<HudState> DurabilityStates()
{
    const std::array<WornCase, 5> worn{{{"broken", 0, Codes::Katana, 0, 8},
                                        {"20", 2, Codes::BronzeHelm, 15, 7},
                                        {"30", 3, Codes::PadArmor, 25, 6},
                                        {"50", 4, Codes::PlatePants, 45, 5},
                                        {"healthy", 5, Codes::PlateGloves, 100, 0}}};
    std::vector<HudState> states;
    for (const WornCase& one : worn)
    {
        states.push_back(WarningState(
            std::format("durability-{}", one.name), [one](HudWorld& world)
            { Wear(world, one.slot, one.code, one.percent); }, one.percent == 100 ? "" : "durability-healthy"));
    }
    states.push_back(WarningState(
        "durability-requirements",
        [](HudWorld& world)
        {
            Wear(world, 6, Codes::PlateBoots, 100);
            // Hand-written: a strength requirement no hero has (the item's +0x1e).
            world.world.OwnCharacter().equipment[6].requiredStrength = 60000;
        },
        "durability-healthy"));
    states.push_back(WarningState(
        "durability-transformation-ring",
        [](HudWorld& world)
        {
            Wear(world, 10, Codes::TransformationRing, 100);
            // Hand-written: 40 of the ring's 200 (the 20 %, which 0x5aaf6d reads against 200 whatever Item.bmd says).
            world.world.OwnCharacter().equipment[10].durability = 40;
        },
        "durability-healthy"));
    states.push_back(WarningState(
        "durability-every-slot",
        [](HudWorld& world)
        {
            const std::array<Tables::ItemCode, 12> codes{
                Codes::Katana,        Codes::BronzeShield,       Codes::BronzeHelm, Codes::PadArmor,
                Codes::PlatePants,    Codes::PlateGloves,        Codes::PlateBoots, Codes::WingsOfElf,
                Codes::GuardianAngel, Codes::PendantOfLightning, Codes::RingOfIce,  Codes::RingOfPoison};
            for (std::size_t slot = 0; slot < codes.size(); ++slot)
            {
                if (slot != 8)
                    Wear(world, slot, codes[slot], 10);
            }
        },
        "durability-broken"));
    states.push_back(WarningState(
        "durability-trade-open",
        [](HudWorld& world)
        {
            Wear(world, 0, Codes::Katana, 0);
            world.world.Panels().trade = 1;
        },
        "durability-broken"));
    states.back().windows = true;
    return states;
}

std::vector<HudState> WarningStates()
{
    std::vector<HudState> states = AmmoStates();
    for (HudState& state : HelperStates())
        states.push_back(std::move(state));
    for (HudState& state : DurabilityStates())
        states.push_back(std::move(state));
    return states;
}

// ---- the macro time -----------------------------------------------------------------------------------------------

// The macro brake as the macros leave it (SayTheMacros: Ui::MacroLockSteps) after `steps` of the game's steps
// (0x637d44).
HudState MacroState(int steps)
{
    HudState state;
    state.name = std::format("macro-{}", Ui::MacroLockSteps - steps);
    state.layer = HudLayer::Macro;
    state.setUp = [steps](HudWorld& world)
    {
        world.world.Hud().macroTime = Ui::MacroLockSteps;
        Chat::ChatRuntime& chat = world.world.States().chat;
        for (int step = 0; step < steps; ++step)
        {
            const auto stepped = Chat::StepTheMessageClocks(world.world, chat, world.measure, world.screen);
            EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
        }
    };
    if (steps > 0)
        state.twin = "macro-100";
    return state;
}

// ---- the slide banner ---------------------------------------------------------------------------------------------

constexpr std::string_view LongSlide = "Bienvenidos a MuRet: el servidor de aprendizaje que reconstruye el cliente";

// What the notice 0x0D of types 10 to 15 does (Chat/In/ChatReceive: 0x46b720 with the speed byte times 0.1f), and the
// step of the UI that moves its first entry into the queue's text (0x46b7b0).
void Slide(HudWorld& world, int type, std::string_view text)
{
    constexpr std::uint8_t SpeedByte = 25;
    const auto speed = static_cast<float>(static_cast<double>(SpeedByte) * static_cast<double>(0.1f));
    Kernel::HudState& hud = world.world.Hud();
    Ui::QueueTheSlide(hud.slides, 1, 0, text, type - 10, speed, Render::PackedColor{0xff8cdcffu});
    const auto stepped = Ui::StepTheSlides(
        hud.slides,
        Ui::SlideStepContext{.measure = &world.measure, .dcFont = hud.dcFont, .screen = world.screen, .now = SlideNow});
    EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
}

void OpenTheBanner(HudWorld& world)
{
    // 0x46b010's first game step: the queues without text at (0, 0x1ad).
    Ui::ResetTheSlideQueues(world.world.Hud().slides, SlideNow);
}

HudState BannerState(std::string name, int warm, std::function<void(HudWorld&)> setUp, std::string twin = {})
{
    HudState state;
    state.name = std::move(name);
    state.layer = HudLayer::Banner;
    state.warm = warm;
    state.setUp = [setUp = std::move(setUp)](HudWorld& world)
    {
        OpenTheBanner(world);
        setUp(world);
    };
    state.twin = std::move(twin);
    return state;
}

// The mouse over the band of the queue (0x46a910: its x from 0 and its y three above to the line's height plus six).
Ui::Point OverTheBand(const HudWorld& world, bool bold)
{
    const Ui::SlideQueue& queue = bold ? world.world.Hud().slides.bold : world.world.Hud().slides.normal;
    return Ui::Point{queue.x + 20, queue.y + queue.lineHeight / 2};
}

std::vector<HudState> BannerStates()
{
    // The frames after which the spaces that lead the text are gone and its first letters are at the left edge, at both
    // sizes.
    constexpr int ClippedFrames = 260;
    std::vector<HudState> states;
    states.push_back(BannerState("banner-normal-fading-in", 2, [](HudWorld& world) { Slide(world, 10, LongSlide); }));
    states.push_back(BannerState(
        "banner-normal-scrolling", 40, [](HudWorld& world) { Slide(world, 10, LongSlide); },
        "banner-normal-fading-in"));
    states.push_back(BannerState(
        "banner-normal-clipped-at-left", ClippedFrames, [](HudWorld& world) { Slide(world, 10, LongSlide); },
        "banner-normal-scrolling"));
    HudState bold = BannerState(
        "banner-bold-clipped-at-left", ClippedFrames, [](HudWorld& world) { Slide(world, 13, LongSlide); },
        "banner-normal-clipped-at-left");
    // The fake letters are one size in both fonts: the font shows in the after line (the DC's font and the queue).
    bold.sameQuadsAs = "banner-normal-clipped-at-left";
    states.push_back(std::move(bold));
    HudState chunk = BannerState(
        "banner-chunk-dropped", 13, [](HudWorld& world) { Slide(world, 10, LongSlide); }, "banner-normal-fading-in");
    // At 1024 wide the frame after 13 steps is the one after 40 (the text is clipped at the same letter); the dropped
    // chunk shows in the queue's text, which the test compares with the faded-in state's.
    chunk.sameQuadsAs = "banner-normal-scrolling";
    chunk.sameOnlyAtWidth = 1024;
    states.push_back(std::move(chunk));
    HudState waits = BannerState(
        "banner-bold-waits-for-normal", 4, [](HudWorld& world) { Slide(world, 10, LongSlide); },
        "banner-normal-fading-in");
    // The bold text arrives while the normal one scrolls: the normal one fades out first and the bold one waits.
    waits.each = [](HudWorld& world, int frame)
    {
        if (frame == 3)
            Slide(world, 13, "Aviso grueso del servidor");
    };
    states.push_back(std::move(waits));
    HudState hovered = BannerState(
        "banner-mouse-over-the-band", 40, [](HudWorld& world) { Slide(world, 10, LongSlide); },
        "banner-normal-scrolling");
    // The mouse is over the band in the warm frames too, so the drawn frame is the slowed one (its scroll differs).
    hovered.warmAims.assign(40, [](const HudWorld& world) { return OverTheBand(world, false); });
    hovered.aim = [](const HudWorld& world) { return OverTheBand(world, false); };
    states.push_back(std::move(hovered));
    HudState off = BannerState(
        "banner-slides-off", 40,
        [](HudWorld& world)
        {
            Slide(world, 10, LongSlide);
            world.world.States().chat.slidesOn = false;
        },
        "banner-normal-scrolling");
    states.push_back(std::move(off));
    return states;
}

} // namespace

std::span<const HudState> HudNoticeStates()
{
    static const std::vector<HudState> states = []
    {
        std::vector<HudState> all = StatusStates();
        for (HudState& state : WarningStates())
            all.push_back(std::move(state));
        for (std::size_t steps : {std::size_t{0}, std::size_t{49}, std::size_t{99}})
            all.push_back(MacroState(static_cast<int>(steps)));
        for (HudState& state : BannerStates())
            all.push_back(std::move(state));
        return all;
    }();
    return states;
}
} // namespace Client::Tests
