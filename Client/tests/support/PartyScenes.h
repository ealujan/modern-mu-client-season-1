#pragma once

#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameProjection.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/RecordingSink.h"
#include "support/WindowPanels.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// The party's, the commands' and the duel's scenes (interface step 6, social Task 2): a HUD frame's world with the
// states the three windows' drawings are recorded in (data/party/), and the same states drawn again after the split.
namespace Client::Tests
{
// A HUD frame's world, its rand() and its 2D, fresh for each state, with the texts drawn into the batch by the fake
// letters (so that a text is a textured quad, named by its pixels).
struct PartyScene
{
    static constexpr std::uint32_t Seed = 0x2468ace1u;

    explicit PartyScene(const Tables::GameData& tables) : data(tables) {}

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    WindowPanels windowPanels{world, random};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer text{cache, sprites, log};
    Ui::Point mouse{};
    bool leftDown = false;
    const Tables::GameData& data;
    std::optional<Kernel::GameProjection> projection;
    // The game's texts, or Text.bmd's as loaded.
    const Tables::TextTable* texts = nullptr;
};

// The HUD's context over a scene, as the windows' tests build it.
inline Ui::GameHudContext PartyContextOf(PartyScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
    context.texts = scene.texts != nullptr ? scene.texts : &*scene.data.text;
    context.mouse = scene.mouse;
    context.leftDown = scene.leftDown;
    context.projection = scene.projection ? &*scene.projection : nullptr;
    return context;
}

// A name as the game keeps it: the bytes and a zero.
template <std::size_t Size> inline void PutName(std::array<std::byte, Size>& name, std::string_view text)
{
    name = {};
    for (std::size_t at = 0; at < text.size() && at + 1 < Size; ++at)
        name[at] = static_cast<std::byte>(text[at]);
}

// The three members of the party the windows show: Tejon (in view, the leader), Brezal (not in view, 300 of 200 life)
// and Zorzal (in view, with +0x78 & 8), and the hero as slot `hero`.
inline void ThreeMembers(PartyScene& scene, std::size_t hero)
{
    Kernel::PartyState& party = scene.world.Party();
    constexpr std::array<std::string_view, 3> Names{"Tejon", "Brezal", "Zorzal"};
    for (std::size_t slot = 0; slot < Names.size(); ++slot)
        PutName(party.slots[slot].name, Names[slot]);
    party.slots[0] = {.name = party.slots[0].name,
                      .number = 1,
                      .map = 0,
                      .x = 130,
                      .y = 120,
                      .life = 50,
                      .maxLife = 100,
                      .tenths = 5,
                      .actorIndex = 0};
    party.slots[1] = {.name = party.slots[1].name,
                      .number = 2,
                      .map = 2,
                      .x = 5,
                      .y = 7,
                      .life = 300,
                      .maxLife = 200,
                      .tenths = 12,
                      .actorIndex = -1};
    party.slots[2] = {.name = party.slots[2].name,
                      .number = 3,
                      .map = 10,
                      .x = 200,
                      .y = 9,
                      .life = 1,
                      .maxLife = 3,
                      .tenths = 0,
                      .actorIndex = 4,
                      .actorFlags = 8};
    PutName(scene.world.Hero().name, Names[hero]);
    scene.world.Hud().partyCount = 3;
}

// The window's corner is (450, 0): the kick button of slot s is at (590, 55 + 35 s), 24 square; the close button at
// (475, 395).
inline void TheOpenParty(PartyScene& scene)
{
    scene.world.Panels().party = 1;
}

inline void TheEmptyParty(PartyScene& scene)
{
    TheOpenParty(scene);
}

inline void TheLeadingParty(PartyScene& scene)
{
    TheOpenParty(scene);
    ThreeMembers(scene, 0);
}

inline void TheSecondInTheParty(PartyScene& scene)
{
    TheOpenParty(scene);
    ThreeMembers(scene, 1);
}

template <int Slot> inline void TheKickHelp(PartyScene& scene)
{
    TheLeadingParty(scene);
    scene.mouse = Ui::Point{595, 60 + 35 * Slot};
}

inline void TheKickPressed(PartyScene& scene)
{
    TheKickHelp<1>(scene);
    scene.leftDown = true;
}

inline void TheOwnKickHelp(PartyScene& scene)
{
    TheSecondInTheParty(scene);
    scene.mouse = Ui::Point{595, 95};
}

inline void TheNotMyKick(PartyScene& scene)
{
    TheSecondInTheParty(scene);
    scene.mouse = Ui::Point{595, 60};
}

inline void TheCloseHelp(PartyScene& scene)
{
    TheLeadingParty(scene);
    scene.mouse = Ui::Point{480, 400};
}

inline void AnUnknownMap(PartyScene& scene)
{
    TheLeadingParty(scene);
    scene.world.Party().slots[1].map = 200;
    scene.world.Party().slots[2].maxLife = 0;
}

// The party closed: the list on the right, from the world's width − 50 (the world is 640 wide with nothing open).
inline void TheClosedList(PartyScene& scene)
{
    ThreeMembers(scene, 0);
}

inline void TheClosedListUnderTheMouse(PartyScene& scene)
{
    TheClosedList(scene);
    scene.mouse = Ui::Point{600, 30};
}

inline void TheListBesideTheInventory(PartyScene& scene)
{
    TheClosedList(scene);
    scene.world.Panels().inventory = 1;
}

inline void TheListWithNoMembers(PartyScene& scene)
{
    scene.world.Panels().inventory = 1;
}

// Two members in view, one with the mouse over its bar; a third not in the viewport and a fourth with a stray index
// the way the projection leaves it (not needed: only the first two have a character).
inline void TwoLifeBars(PartyScene& scene, bool hovered)
{
    ThreeMembers(scene, 0);
    // The test projection: the eye at (x − 10000, y − 10000, −1000), 10 world units per point from the center.
    scene.projection = Kernel::GameProjection{
        .view = {1.0f, 0.0f, 0.0f, -10000.0f, 0.0f, 1.0f, 0.0f, -10000.0f, 0.0f, 0.0f, 0.0f, -1000.0f},
        .horizontalScale = -0.01f,
        .verticalScale = -0.01f,
        .centerX = 320,
        .centerY = 240,
        .screenWidth = 640,
        .screenHeight = 480};
    const auto actors = scene.world.Actors();
    actors[0].position = glm::vec3{10100.0f, 10200.0f, 0.0f};
    actors[0].boundsTop = 0.0f;
    actors[4].position = glm::vec3{10500.0f, 10300.0f, 0.0f};
    actors[4].boundsTop = 30.0f;
    if (hovered)
    {
        const auto projected = Kernel::ProjectGamePoint(*scene.projection, glm::vec3{10100.0f, 10200.0f, 100.0f});
        // The point is the whole screen's and the mouse the bars' canvas's.
        const Render::ScreenLayout layout = Render::ScreenLayout::For(scene.sprites.PixelScreen());
        const float pixel = layout.Transform(Render::Canvas::Projected).X(static_cast<float>(projected.Value().x));
        const float head = layout.Transform(Render::Canvas::Right).ToReference({pixel, 0.0f}).x;
        scene.mouse = Ui::Point{static_cast<std::int32_t>(std::lround(head)) - 19 + 5, projected.Value().y};
    }
}

inline void TheLifeBars(PartyScene& scene)
{
    TwoLifeBars(scene, false);
}

inline void TheLifeBarUnderTheMouse(PartyScene& scene)
{
    TwoLifeBars(scene, true);
}

inline void TheLifeBarsWithTenOver(PartyScene& scene)
{
    TwoLifeBars(scene, false);
    scene.world.Party().slots[0].tenths = 10;
    scene.world.Party().slots[2].tenths = 3;
}

// The commands: the corner is (450, 0); the button of command c is at (495, 53 + 28 c), 108 × 20; the close button at
// (475, 395).
inline void TheOpenCommands(PartyScene& scene)
{
    scene.world.Panels().delegated.commands = 1;
}

inline void TheCommandsWithNoChoice(PartyScene& scene)
{
    TheOpenCommands(scene);
}

inline void Command3Chosen(PartyScene& scene)
{
    TheOpenCommands(scene);
    scene.world.Panels().delegated.commandsWindow.chosen = 3;
}

inline void Command11Hovered(PartyScene& scene)
{
    TheOpenCommands(scene);
    scene.mouse = Ui::Point{500, 365};
}

inline void Command11HoveredAndPressed(PartyScene& scene)
{
    Command11Hovered(scene);
    scene.world.Mouse().pendingClick = true;
}

inline void TheCommandsCloseHelp(PartyScene& scene)
{
    TheOpenCommands(scene);
    scene.mouse = Ui::Point{480, 400};
}

// A player of type 0x20a at actor 5, the chosen one (0x6c8e30), named Brezal.
inline void APlayerIsChosen(PartyScene& scene)
{
    TheOpenCommands(scene);
    Kernel::ActorState& player = scene.world.Actors()[5];
    player.kind = 1;
    player.type = 0x20a;
    PutName(player.name, "Brezal");
    scene.world.SelectedTargets()[2] = 5;
    scene.mouse = Ui::Point{200, 150};
}

// The chosen command is for them and ready.
inline void TheCardReady(PartyScene& scene)
{
    APlayerIsChosen(scene);
    scene.world.Panels().delegated.commandsWindow.chosen = 3;
    scene.world.Panels().delegated.commandsWindow.target = 5;
}

// The chosen command is not for them (two cells too far).
inline void TheCardNotReady(PartyScene& scene)
{
    APlayerIsChosen(scene);
    scene.world.Panels().delegated.commandsWindow.chosen = 3;
    scene.world.Panels().delegated.commandsWindow.target = -1;
}

inline void TheCardWithoutACommand(PartyScene& scene)
{
    APlayerIsChosen(scene);
}

template <std::int32_t Command, std::uint8_t State> inline void TheNotice(PartyScene& scene)
{
    TheOpenCommands(scene);
    Ui::CommandsWindowState& window = scene.world.Panels().delegated.commandsWindow;
    window.chosen = Command;
    window.states[static_cast<std::size_t>(Command)] = State;
}

template <std::int32_t Command, std::uint8_t State> inline void TheNoticeWithTheCard(PartyScene& scene)
{
    APlayerIsChosen(scene);
    Ui::CommandsWindowState& window = scene.world.Panels().delegated.commandsWindow;
    window.chosen = Command;
    window.target = 5;
    window.states[static_cast<std::size_t>(Command)] = State;
}

// The duel request with a ten-letter name; the yes button is at (237, 250) and no at (332, 250), 70 × 21 (the mouse
// boxes are 0xed..0x133 and 0x14c..0x192 across, y 0xfa..0x10f).
inline void TheDuelRequest(PartyScene& scene)
{
    scene.world.GameUi().field78abad9 = 1;
    PutName(scene.world.Duel().rivalName, "Abcdefghij");
}

inline void TheYesHovered(PartyScene& scene)
{
    TheDuelRequest(scene);
    scene.mouse = Ui::Point{250, 255};
}

inline void TheNoHovered(PartyScene& scene)
{
    TheDuelRequest(scene);
    scene.mouse = Ui::Point{350, 255};
}

inline void TheDuelScore(PartyScene& scene)
{
    Kernel::DuelState& duel = scene.world.Duel();
    duel.active = 1;
    duel.ownScore = 3;
    duel.rivalScore = 1;
    PutName(scene.world.Hero().name, "Tejon");
    PutName(duel.rivalName, "Zorzal");
}

inline void TheDuelScoreBesideTheInventory(PartyScene& scene)
{
    TheDuelScore(scene);
    scene.world.Panels().inventory = 1;
}

inline void NoDuel(PartyScene&) {}

// The piece of each state: the party's window, its list (the party closed), its life bars, the commands window, the
// duel's score and its request.
enum class PartyPiece : std::uint8_t
{
    Window,
    List,
    Life,
    Commands,
    Score,
    Request,
};

struct PartyState
{
    std::string_view name;
    PartyPiece piece = PartyPiece::Window;
    void (*setUp)(PartyScene& scene) = nullptr;
};

inline constexpr std::array<PartyState, 41> PartyStates{{
    {"empty", PartyPiece::Window, TheEmptyParty},
    {"leading", PartyPiece::Window, TheLeadingParty},
    {"second", PartyPiece::Window, TheSecondInTheParty},
    {"kick-0-help", PartyPiece::Window, TheKickHelp<0>},
    {"kick-1-help", PartyPiece::Window, TheKickHelp<1>},
    {"kick-2-help", PartyPiece::Window, TheKickHelp<2>},
    {"kick-1-pressed", PartyPiece::Window, TheKickPressed},
    {"own-kick-help", PartyPiece::Window, TheOwnKickHelp},
    {"not-my-kick", PartyPiece::Window, TheNotMyKick},
    {"close-help", PartyPiece::Window, TheCloseHelp},
    {"unknown-map", PartyPiece::Window, AnUnknownMap},
    {"closed-list", PartyPiece::List, TheClosedList},
    {"closed-list-hover", PartyPiece::List, TheClosedListUnderTheMouse},
    {"list-with-inventory", PartyPiece::List, TheListBesideTheInventory},
    {"list-with-no-members", PartyPiece::List, TheListWithNoMembers},
    {"life-bars", PartyPiece::Life, TheLifeBars},
    {"life-bar-hover", PartyPiece::Life, TheLifeBarUnderTheMouse},
    {"life-bars-full", PartyPiece::Life, TheLifeBarsWithTenOver},
    {"no-choice", PartyPiece::Commands, TheCommandsWithNoChoice},
    {"command-3", PartyPiece::Commands, Command3Chosen},
    {"command-11-hover", PartyPiece::Commands, Command11Hovered},
    {"command-11-pressed", PartyPiece::Commands, Command11HoveredAndPressed},
    {"commands-close-help", PartyPiece::Commands, TheCommandsCloseHelp},
    {"card-ready", PartyPiece::Commands, TheCardReady},
    {"card-not-ready", PartyPiece::Commands, TheCardNotReady},
    {"card-no-command", PartyPiece::Commands, TheCardWithoutACommand},
    {"notice-5-refused", PartyPiece::Commands, TheNotice<5, 0>},
    {"notice-6-refused", PartyPiece::Commands, TheNotice<6, 0>},
    {"notice-10-refused", PartyPiece::Commands, TheNotice<10, 0>},
    {"notice-3-refused", PartyPiece::Commands, TheNotice<3, 0>},
    {"notice-4-refused", PartyPiece::Commands, TheNotice<4, 0>},
    {"notice-not-master", PartyPiece::Commands, TheNotice<5, 0xff>},
    {"notice-not-member", PartyPiece::Commands, TheNotice<6, 0xfe>},
    {"notice-with-the-card", PartyPiece::Commands, TheNoticeWithTheCard<5, 0xff>},
    {"request", PartyPiece::Request, TheDuelRequest},
    {"request-yes", PartyPiece::Request, TheYesHovered},
    {"request-no", PartyPiece::Request, TheNoHovered},
    {"request-closed", PartyPiece::Request, NoDuel},
    {"score-3-1", PartyPiece::Score, TheDuelScore},
    {"score-with-inventory", PartyPiece::Score, TheDuelScoreBesideTheInventory},
    {"score-no-duel", PartyPiece::Score, NoDuel},
}};

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> PartyScreens{{{1024, 768}, {1920, 1080}}};
} // namespace Client::Tests
