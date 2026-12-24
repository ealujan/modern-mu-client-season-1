#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Kernel/ActorState.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/HudState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/WorldState.h"
#include "Social/PersonalShopTitles.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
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

// The heads' states of data/heads/ (chat Task 2): the chat bubbles and the personal shop signs, in the places a
// projection gives them. Every character stands where the flat projection puts it (MakeAHudTalker) and speaks or
// sells through the game's own openers (Chat::AddChatBubble, Social::AddShopTitle); the fields no opener writes are
// named where they are written.
namespace Client::Tests
{
namespace
{
using Kernel::ActorState;

constexpr std::size_t FirstTalker = 20;
// Hand-written: the hero's guild index, a value no directory entry has (the same guild is a relation of its own).
constexpr std::uint16_t NoGuildOfTheHero = 0xfffe;
constexpr std::int32_t FadingBelow = 10;

Ui::Point PixelOf(const HudWorld& world, double fractionX, double fractionY)
{
    return Ui::Point{static_cast<int>(world.screen.width * fractionX),
                     static_cast<int>(world.screen.height * fractionY)};
}

ActorState& TalkerAt(HudWorld& world, std::size_t index)
{
    return world.world.Actors()[FirstTalker + index];
}

// A character `index` of the heads, standing at a pixel.
void Stand(HudWorld& world, std::size_t index, std::string_view name, Ui::Point pixel)
{
    world.world.Hero().word1f2 = NoGuildOfTheHero;
    MakeAHudTalker(world, FirstTalker + index, name, pixel.x, pixel.y);
}

Chat::ChatBubbleMeasure MeasureOf(HudWorld& world)
{
    return Chat::ChatBubbleMeasure{.measure = world.measure, .screen = world.screen, .texts = &*world.data.text};
}

void Say(HudWorld& world, std::size_t index, std::string_view name, std::string_view text,
         std::optional<std::uint8_t> color = std::nullopt)
{
    const auto said = Chat::AddChatBubble(world.world, world.world.States().chat, MeasureOf(world), name, text,
                                          FirstTalker + index, Chat::ChatBubbleMode::Chat, color);
    EXPECT_TRUE(said.HasValue()) << (said.HasValue() ? "" : said.Error());
}

void StandAndSay(HudWorld& world, std::string_view name, std::string_view text, Ui::Point pixel)
{
    Stand(world, 0, name, pixel);
    Say(world, 0, name, text);
}

// Hand-written: the guild directory's entry 0 (the 66 packet fills it) and the speaker's relation, post and guild byte.
void InAGuildOf(HudWorld& world, ActorState& actor, std::string_view guild, std::string_view alliance,
                std::uint8_t relation)
{
    Kernel::GuildTableEntry& entry = world.world.GuildDirectory().table[0];
    entry.key = 1;
    entry.guildName.fill('\0');
    entry.unionName.fill('\0');
    std::copy(guild.begin(), guild.end(), entry.guildName.begin());
    std::copy(alliance.begin(), alliance.end(), entry.unionName.begin());
    actor.word1f2 = 0;
    actor.byte370 = relation;
    actor.byte374 = 1;
    actor.guildStatus = 0;
}

void InAGuild(HudWorld& world, std::size_t index, std::string_view guild, std::string_view alliance,
              std::uint8_t relation)
{
    InAGuildOf(world, TalkerAt(world, index), guild, alliance, relation);
}

// The steps (0x557650) that age the live bubble until its lower line has `time` left.
void AgeTheBubble(HudWorld& world, std::int32_t time)
{
    Chat::ChatRuntime& chat = world.world.States().chat;
    const Chat::ChatBubbleStepInput input{.mouseX = -100, .mouseY = -100, .screen = world.screen};
    for (int guard = 0; guard < 4000; ++guard)
    {
        const bool aged = std::ranges::any_of(chat.bubbles, [time](const Chat::ChatBubble& bubble)
                                              { return bubble.time1 > 0 && bubble.time1 <= time; });
        if (aged)
            return;
        const auto stepped = Chat::StepTheChatBubbles(world.world, chat, input);
        EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
    }
    ADD_FAILURE() << "the bubble never reached " << time;
}

HudState BubbleState(std::string name, std::function<void(HudWorld&)> setUp, std::string twin = {})
{
    HudState state;
    state.name = std::move(name);
    state.layer = HudLayer::Bubbles;
    state.setUp = std::move(setUp);
    state.twin = std::move(twin);
    return state;
}

// The mouse over the first live bubble, in the reference units it keeps its box in (+0x278..+0x284).
Ui::Point OverTheBubble(const HudWorld& world)
{
    for (const Chat::ChatBubble& bubble : world.world.States().chat.bubbles)
    {
        if (bubble.nameTime > 0 || bubble.time1 > 0)
            return Ui::Point{bubble.x + 2, bubble.y + 2};
    }
    return HudAway;
}

constexpr std::string_view Hello = "hola";
constexpr std::string_view LongHello = "Hola a todos, vamos a Lorencia ahora mismo";

std::vector<HudState> PlainBubbleStates()
{
    const auto centered = [](HudWorld& world) { return PixelOf(world, 0.5, 0.5); };
    std::vector<HudState> states;
    states.push_back(BubbleState("bubble-one", [centered](HudWorld& world)
                                 { StandAndSay(world, "Zorzal", Hello, centered(world)); }));
    states.push_back(BubbleState(
        "bubble-two-lines", [centered](HudWorld& world) { StandAndSay(world, "Zorzal", LongHello, centered(world)); },
        "bubble-one"));
    states.push_back(BubbleState(
        "bubble-name-only", [centered](HudWorld& world) { StandAndSay(world, "Zorzal", "", centered(world)); },
        "bubble-one"));
    states.push_back(BubbleState(
        "bubble-lines-one-fading",
        [centered](HudWorld& world)
        {
            Stand(world, 0, "Zorzal", centered(world));
            Say(world, 0, "Zorzal", "primero");
            // The first line lives until a few steps are left, then the second one comes and the first one is the
            // upper one: the upper line fades (time below 10) and the lower one does not.
            AgeTheBubble(world, FadingBelow + 2);
            Say(world, 0, "Zorzal", "segundo");
            for (const auto& bubble : world.world.States().chat.bubbles)
            {
                if (bubble.time2 > 0 && bubble.time2 <= FadingBelow + 2)
                {
                    const Chat::ChatBubbleStepInput input{.mouseX = -100, .mouseY = -100, .screen = world.screen};
                    for (int step = 0; step < 3; ++step)
                        static_cast<void>(Chat::StepTheChatBubbles(world.world, world.world.States().chat, input));
                    break;
                }
            }
        },
        "bubble-two-lines"));
    states.push_back(BubbleState(
        "bubble-nandu", [centered](HudWorld& world) { StandAndSay(world, HudNandu, HudQuestion, centered(world)); },
        "bubble-one"));
    states.push_back(BubbleState(
        "bubble-1280-columns",
        [centered](HudWorld& world)
        {
            // A name of 230 letters, 6 pixels each with the fake letters: wider than the DIB's 5 boxes of 256.
            const std::string name(230, 'W');
            StandAndSay(world, name, Hello, centered(world));
        },
        "bubble-one"));
    return states;
}

std::vector<HudState> GuildBubbleStates()
{
    std::vector<HudState> states;
    const auto guild = [](std::uint8_t relation, std::string_view alliance)
    {
        return [relation, alliance](HudWorld& world)
        {
            Stand(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5));
            InAGuild(world, 0, "Aves", alliance, relation);
            Say(world, 0, "Zorzal", Hello);
        };
    };
    states.push_back(BubbleState("bubble-guild-post", guild(0, ""), "bubble-one"));
    states.push_back(BubbleState("bubble-alliance", guild(0, "Pajaros"), "bubble-guild-post"));
    for (const std::uint8_t relation : std::array<std::uint8_t, 4>{1, 2, 4, 8})
    {
        HudState state =
            BubbleState(std::format("bubble-relation-{}", relation), guild(relation, "Pajaros"), "bubble-alliance");
        // 0x513270 and 0x5132a0 take relations 2 and 8 alike.
        if (relation == 8)
            state.sameAs = "bubble-relation-2";
        states.push_back(std::move(state));
    }
    // The speaker of the hero's own guild takes relation 1 whatever its byte says (0x556690): it is drawn as
    // relation 1.
    HudState sameGuild = BubbleState(
        "bubble-same-guild",
        [](HudWorld& world)
        {
            Stand(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5));
            InAGuild(world, 0, "Aves", "Pajaros", 0);
            // Hand-written: the hero in the same guild as the speaker (0x556690).
            world.world.Hero().word1f2 = 0;
            Say(world, 0, "Zorzal", Hello);
        },
        "bubble-alliance");
    sameGuild.sameAs = "bubble-relation-1";
    states.push_back(std::move(sameGuild));
    states.push_back(BubbleState(
        "bubble-shop-title",
        [](HudWorld& world)
        {
            Stand(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5));
            Social::AddShopTitle(world.world, TalkerAt(world, 0).key, FirstTalker, "Vendo armas");
            Say(world, 0, "Zorzal", Hello);
        },
        "bubble-one"));
    return states;
}

std::vector<HudState> ColorBubbleStates()
{
    std::vector<HudState> states;
    // Colour 0 is what a bubble says with no colour at all (bubble-one), so the list starts at 1.
    for (std::uint8_t color = 1; color < 7; ++color)
    {
        states.push_back(BubbleState(
            std::format("bubble-color-{}", color),
            [color](HudWorld& world)
            {
                Stand(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5));
                Say(world, 0, "Zorzal", Hello, color);
            },
            "bubble-one"));
    }
    return states;
}

std::vector<HudState> PlacedBubbleStates()
{
    struct Place
    {
        const char* name;
        double x;
        double y;
    };
    const std::array<Place, 4> edges{
        {{"left", 0.0, 0.5}, {"right", 1.0, 0.5}, {"top", 0.5, 0.0}, {"bottom", 0.5, 1.0}}};
    std::vector<HudState> states;
    for (const Place& edge : edges)
    {
        states.push_back(BubbleState(
            std::format("bubble-edge-{}", edge.name), [edge](HudWorld& world)
            { StandAndSay(world, "Zorzal", LongHello, PixelOf(world, edge.x, edge.y)); }, "bubble-two-lines"));
    }
    const auto pair = [](double gap)
    {
        return [gap](HudWorld& world)
        {
            Stand(world, 0, "Zorzal", PixelOf(world, 0.5 - gap, 0.5));
            Say(world, 0, "Zorzal", LongHello);
            Stand(world, 1, "Hornero", PixelOf(world, 0.5 + gap, 0.5));
            Say(world, 1, "Hornero", LongHello);
        };
    };
    states.push_back(BubbleState("bubble-pair-apart", pair(0.2)));
    states.push_back(BubbleState("bubble-pair-overlapping", pair(0.01), "bubble-pair-apart"));
    const auto siege = [](bool active)
    {
        return [active](HudWorld& world)
        {
            Stand(world, 0, "Zorzal", PixelOf(world, 0.3, 0.5));
            Say(world, 0, "Zorzal", Hello);
            Stand(world, 1, "Hornero", PixelOf(world, 0.7, 0.5));
            Say(world, 1, "Hornero", Hello);
            // Hand-written: the siege on, the hero and the first speaker on a side, the second on the other (+0x360)
            // and flagged to be seen only by its side (+0x78 & 0x4000).
            world.world.CastleFlags().siegeActive = active;
            world.world.Hero().byte360 = 9;
            TalkerAt(world, 0).byte360 = 9;
            TalkerAt(world, 1).byte360 = 10;
            TalkerAt(world, 1).flags78 |= 0x4000;
        };
    };
    states.push_back(BubbleState("bubble-siege-both-seen", siege(false)));
    states.push_back(BubbleState("bubble-siege-other-side-hidden", siege(true), "bubble-siege-both-seen"));
    return states;
}

std::vector<HudState> HoverBubbleStates()
{
    // Hand-written: the chat field open (0x6c8e68) and the hero in the safe zone, the two things the swap asks of the
    // world besides the mouse.
    const auto open = [](HudWorld& world)
    {
        StandAndSay(world, "Zorzal", LongHello, PixelOf(world, 0.5, 0.5));
        world.world.GameUi().chatOpen = true;
        world.world.Hero().safeZone = 1;
    };
    std::vector<HudState> states;
    // The chat open in the safe zone with the mouse away draws the bubble as it is (the open chat only shows in the end
    // of the frame).
    HudState away = BubbleState("bubble-hover-away", open, "bubble-two-lines");
    away.sameQuadsAs = "bubble-two-lines";
    states.push_back(std::move(away));
    HudState hovered = BubbleState("bubble-hover-swap", open, "bubble-hover-away");
    // The first frame places the bubble; the second finds the mouse over it, with the message area's blink
    // (hand-written) at 0, in the half of its cycle where the colors swap.
    hovered.warm = 1;
    hovered.each = [](HudWorld& world, int) { world.world.Hud().messageFrame.areaBlink = 0; };
    hovered.aim = OverTheBubble;
    states.push_back(std::move(hovered));
    return states;
}

// Neither the speaker nor the hero has a guild: the name takes the ally's background (the original's same guild), and
// under the mouse its text takes it. Hand-written: the hero's guild index at 0xffff, as the speaker's.
std::vector<HudState> GuildlessBubbleStates()
{
    const auto guildless = [](HudWorld& world)
    {
        StandAndSay(world, "Zorzal", LongHello, PixelOf(world, 0.5, 0.5));
        world.world.Hero().word1f2 = 0xffff;
    };
    HudState hovered = BubbleState(
        "bubble-both-guildless-swap",
        [guildless](HudWorld& world)
        {
            guildless(world);
            world.world.GameUi().chatOpen = true;
            world.world.Hero().safeZone = 1;
        },
        "bubble-both-guildless");
    hovered.warm = 1;
    hovered.each = [](HudWorld& world, int) { world.world.Hud().messageFrame.areaBlink = 0; };
    hovered.aim = OverTheBubble;
    std::vector<HudState> states;
    states.push_back(BubbleState("bubble-both-guildless", guildless, "bubble-two-lines"));
    states.push_back(std::move(hovered));
    return states;
}

// The hero speaks: his bubble has colours of its own (OwnBackground and OwnPrefix) and the hover swap skips his name.
// Hand-written: the hero stands where the flat projection puts him (MakeAHudTalker) and in the guild of entry 0.
void TheHeroSays(HudWorld& world, bool inAGuild)
{
    const std::size_t hero = world.world.HeroIndex();
    MakeAHudTalker(world, hero, "Halcon", PixelOf(world, 0.5, 0.5).x, PixelOf(world, 0.5, 0.5).y);
    if (inAGuild)
        InAGuildOf(world, world.world.Actors()[hero], "Aves", "", 0);
    const auto said = Chat::AddChatBubble(world.world, world.world.States().chat, MeasureOf(world), "Halcon", Hello,
                                          hero, Chat::ChatBubbleMode::Chat);
    EXPECT_TRUE(said.HasValue()) << (said.HasValue() ? "" : said.Error());
}

std::vector<HudState> HeroBubbleStates()
{
    std::vector<HudState> states;
    states.push_back(BubbleState("bubble-hero", [](HudWorld& world) { TheHeroSays(world, false); }, "bubble-one"));
    states.push_back(
        BubbleState("bubble-hero-guild", [](HudWorld& world) { TheHeroSays(world, true); }, "bubble-hero"));
    // The mouse over his own bubble with the chat open in the safe zone: the colours do not swap (the swap asks for a
    // name other than the hero's), so the frame is the one without the mouse. bubble-hover-swap is the control.
    HudState hovered = BubbleState(
        "bubble-hero-hover",
        [](HudWorld& world)
        {
            TheHeroSays(world, true);
            world.world.GameUi().chatOpen = true;
            world.world.Hero().safeZone = 1;
        },
        "bubble-hero");
    hovered.warm = 1;
    hovered.each = [](HudWorld& world, int) { world.world.Hud().messageFrame.areaBlink = 0; };
    hovered.aim = OverTheBubble;
    hovered.sameQuadsAs = "bubble-hero-guild";
    states.push_back(std::move(hovered));
    return states;
}

// ---- the signs -----------------------------------------------------------------------------------------------

HudState SignState(std::string name, std::function<void(HudWorld&)> setUp, std::string twin = {})
{
    HudState state;
    state.name = std::move(name);
    state.layer = HudLayer::Signs;
    state.setUp = std::move(setUp);
    state.twin = std::move(twin);
    return state;
}

void Sell(HudWorld& world, std::size_t index, std::string_view name, Ui::Point pixel, std::string_view title)
{
    Stand(world, index, name, pixel);
    Social::AddShopTitle(world.world, TalkerAt(world, index).key, FirstTalker + index, title);
}

constexpr std::string_view ShortTitle = "Vendo armas";
constexpr std::string_view LongTitle = "Vendo armas y joyas baratas hoy";

std::vector<HudState> PlainSignStates()
{
    std::vector<HudState> states;
    states.push_back(
        SignState("sign-one", [](HudWorld& world) { Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), ShortTitle); }));
    states.push_back(SignState(
        "sign-two-lines", [](HudWorld& world) { Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), LongTitle); },
        "sign-one"));
    states.push_back(SignState(
        "sign-name-only", [](HudWorld& world) { Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), ""); }, "sign-one"));
    const auto pair = [](double gap)
    {
        return [gap](HudWorld& world)
        {
            Sell(world, 0, "Zorzal", PixelOf(world, 0.5 - gap, 0.5), LongTitle);
            Sell(world, 1, "Hornero", PixelOf(world, 0.5 + gap, 0.5), LongTitle);
        };
    };
    states.push_back(SignState("sign-pair-apart", pair(0.2)));
    states.push_back(SignState("sign-pair-overlapping", pair(0.005), "sign-pair-apart"));
    struct Place
    {
        const char* name;
        double x;
        double y;
    };
    const std::array<Place, 5> places{{{"edge-left", 0.0, 0.5},
                                       {"edge-right", 1.0, 0.5},
                                       {"edge-top", 0.5, 0.0},
                                       {"edge-bottom", 0.5, 1.0},
                                       // The row of a sign low on the screen stops at the bar's line (Q-C976).
                                       {"bar-line", 0.5, 0.97}}};
    for (const Place& place : places)
    {
        HudState state = SignState(
            std::format("sign-{}", place.name), [place](HudWorld& world)
            { Sell(world, 0, "Zorzal", PixelOf(world, place.x, place.y), LongTitle); }, "sign-two-lines");
        // The bottom edge and the bar's line put the rows on the same line (Q-C976).
        if (std::string_view(place.name) == "bar-line")
        {
            state.sameQuadsAs = "sign-edge-bottom";
        }
        states.push_back(std::move(state));
    }
    states.push_back(SignState(
        "sign-hidden-still-pushes",
        [](HudWorld& world)
        {
            Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), LongTitle);
            Sell(world, 1, "Hornero", PixelOf(world, 0.5, 0.5), LongTitle);
            world.world.PersonalShop().titles.at(FirstTalker + 1).visible = false;
        },
        "sign-two-lines"));
    return states;
}

std::vector<HudState> PkSignStates()
{
    std::vector<HudState> states;
    // PK 0 is a plain sign (sign-one), so the list starts at 4.
    for (const std::uint8_t pk : std::array<std::uint8_t, 3>{4, 5, 6})
    {
        states.push_back(SignState(
            std::format("sign-pk-{}", pk),
            [pk](HudWorld& world)
            {
                Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), ShortTitle);
                TalkerAt(world, 0).pk = pk;
            },
            "sign-one"));
    }
    return states;
}

// The shop command of the commands window with the sign's owner chosen: the chosen sign blinks (0x451c6c).
std::vector<HudState> ChosenSignStates()
{
    const auto choosing = [](HudWorld& world)
    {
        Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), ShortTitle);
        // Hand-written: the commands window open on its command 2 and the chosen target (the mouse's pick, 0x6c8e30).
        world.world.Panels().delegated.commands = 1;
        world.world.Panels().delegated.commandsWindow.chosen = 2;
        world.world.SelectedTargets()[2] = static_cast<std::int32_t>(FirstTalker);
    };
    std::vector<HudState> states;
    HudState lit = SignState("sign-chosen-blinking-on", choosing, "sign-one");
    lit.windows = true;
    HudState dark = SignState("sign-chosen-blinking-off", choosing, "sign-chosen-blinking-on");
    // The sign is not lit in this frame: it is drawn as the plain one (the blink shows in the probe).
    dark.sameQuadsAs = "sign-one";
    // The sign's count runs 1, 2, ... in each drawn frame and the chosen one shows while it is below 3.
    dark.warm = 3;
    dark.windows = true;
    states.push_back(std::move(lit));
    states.push_back(std::move(dark));
    return states;
}
// With the macro time on, the batch reaches stages 12 and 13 opaque and without alpha test (stage 10): a bubble sets
// the alpha blend back and a sign draws in the one it finds. Hand-written: the macro brake as SayTheMacros leaves it.
std::vector<HudState> MacroHeadStates()
{
    const auto braking = [](HudWorld& world) { world.world.Hud().macroTime = Ui::MacroLockSteps; };
    HudState bubble = BubbleState("bubble-with-macro",
                                  [braking](HudWorld& world)
                                  {
                                      StandAndSay(world, "Zorzal", Hello, PixelOf(world, 0.5, 0.5));
                                      braking(world);
                                  });
    bubble.idle = braking;
    // The bubble sets its own blend, so only what the frame leaves tells it from bubble-one.
    bubble.sameQuadsAs = "bubble-one";
    HudState sign = SignState(
        "sign-with-macro",
        [braking](HudWorld& world)
        {
            Sell(world, 0, "Zorzal", PixelOf(world, 0.5, 0.5), ShortTitle);
            braking(world);
        },
        "sign-one");
    sign.idle = braking;
    std::vector<HudState> states;
    states.push_back(std::move(bubble));
    states.push_back(std::move(sign));
    return states;
}
} // namespace

std::span<const HudState> HeadStates()
{
    static const std::vector<HudState> states = []
    {
        std::vector<HudState> all;
        for (auto make : {PlainBubbleStates, GuildBubbleStates, ColorBubbleStates, PlacedBubbleStates,
                          HoverBubbleStates, HeroBubbleStates, GuildlessBubbleStates, PlainSignStates, PkSignStates,
                          ChosenSignStates, MacroHeadStates})
        {
            for (HudState& state : make())
                all.push_back(std::move(state));
        }
        return all;
    }();
    return states;
}
} // namespace Client::Tests
