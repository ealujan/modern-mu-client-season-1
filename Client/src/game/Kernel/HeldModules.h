#pragma once

#include "GameApi.h"

#include <memory>
#include <optional>

namespace Client::Actors
{
struct MovementSpeedSharedState;
} // namespace Client::Actors

namespace Client::Actors::Drawing
{
struct GameItemRenderState;
} // namespace Client::Actors::Drawing

namespace Client::CastleSiege
{
struct CastleSiegeState;
} // namespace Client::CastleSiege

namespace Client::ChaosMix
{
struct ChaosMixState;
} // namespace Client::ChaosMix

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Effects
{
class ModelEffects;
} // namespace Client::Effects

namespace Client::Events
{
struct EventsState;
} // namespace Client::Events

namespace Client::Guild
{
struct GuildState;
} // namespace Client::Guild

namespace Client::Hud
{
struct MapBanner;
} // namespace Client::Hud

namespace Client::Items
{
struct ItemsState;
} // namespace Client::Items

namespace Client::MapScripts::Crywolf
{
struct CrywolfObjectState;
} // namespace Client::MapScripts::Crywolf

namespace Client::Movement
{
struct GameMovementState;
} // namespace Client::Movement

namespace Client::Npc
{
struct NpcWindowState;
} // namespace Client::Npc

namespace Client::Pets
{
struct PetWindowState;
} // namespace Client::Pets

namespace Client::Quests
{
struct QuestState;
} // namespace Client::Quests

namespace Client::Skills
{
struct SkillsState;
} // namespace Client::Skills

namespace Client::Social
{
struct SocialState;
} // namespace Client::Social

namespace Client::Tables
{
struct TablesState;
} // namespace Client::Tables

namespace Client::Tooltips
{
struct ItemHelpLevels;
struct TooltipLines;
} // namespace Client::Tooltips

namespace Client::Ui
{
struct ChatInputState;
struct ChatLogFrame;
struct DialogBoxState;
struct DialogState;
struct GameUiState;
struct MessageFrameState;
struct OldWindowManager;
struct PanelState;
class PanelTable;
struct SlideBanner;
} // namespace Client::Ui

namespace Client::Weather
{
struct WeatherState;
} // namespace Client::Weather

namespace Client::WorldObjects
{
struct WorldObjectsState;
} // namespace Client::WorldObjects

namespace Client::Session
{
struct HudStates;
struct MapStates;
struct RuntimeStates;
struct SessionGlobals;
} // namespace Client::Session

// The modules' states that HudState, WorldRuntime and WorldMap hold (ADR 0029, Decision 2): Session defines and
// builds them (Session/HeldModules.cpp), so Kernel includes none of their headers, and each field is a reference into
// its holder's own states. A copy copies the states and a move moves them, each into the holder's own, so a field never
// names another holder's.
namespace Client::Kernel
{
struct DuelState;
struct GuildDirectory;
struct PartyState;
struct PersonalShopState;
struct QuickSlots;
struct Scan505820;
struct TradeState;

class GAME_API HudModules
{
public:
    HudModules();
    HudModules(const HudModules& other);
    HudModules(HudModules&& other);
    HudModules& operator=(const HudModules& other);
    HudModules& operator=(HudModules&& other);
    ~HudModules();

private:
    explicit HudModules(std::unique_ptr<Session::HudStates> states);

    std::unique_ptr<Session::HudStates> m_states;

public:
    QuickSlots& quickSlots;
    // What the chat's drawings write (milestone 3): the log's frame (the step sets its corner), the widths and the
    // blinks of the old area and the notices.
    Ui::ChatLogFrame& chatFrame;
    Ui::MessageFrameState& messageFrame;
    // [0x5763528]: Slide.bmd's banner (0x46aea0), which the 15 draws (0x46b090) and writes while drawing (the opacity,
    // the shift, the scrolling text and 0x5762ee4). The 0x3eb timer and the 0D fill it, and the UI step advances it.
    Ui::SlideBanner& slides;
    // [0x5763534]: the banner with the map's name (Scenes/MapBanner.h), which the 19 draws (0x65dd70).
    Hud::MapBanner& mapBanner;
    // 0x78793c8, 0x787a560 and 0x78a9230: the tooltips' lines, their colors and their bold flags (CL8 milestone 5).
    Tooltips::TooltipLines& tooltip;
    // 0x787a15c and 0x6c9334: the item help's per-level table and its item (−1 in the .data), which 0x5afc00 fills.
    Tooltips::ItemHelpLevels& itemHelp;
};

class GAME_API RuntimeModules
{
public:
    RuntimeModules();
    RuntimeModules(const RuntimeModules& other);
    RuntimeModules(RuntimeModules&& other);
    RuntimeModules& operator=(const RuntimeModules& other);
    RuntimeModules& operator=(RuntimeModules&& other);
    ~RuntimeModules();

protected:
    explicit RuntimeModules(std::unique_ptr<Session::RuntimeStates> states);
    // WorldRuntime binds its own values to the same states.
    [[nodiscard]] Session::RuntimeStates& States();
    [[nodiscard]] const Session::RuntimeStates& States() const;

private:
    std::unique_ptr<Session::RuntimeStates> m_states;

public:
    Actors::Drawing::GameItemRenderState& itemRender;
    // The panels' bytes (0x7d53708..0x7d53718 and the globals their functions write), the dialogs (0x7d3a10c,
    // 0x7d3a110) and the rest of the game UI (CL8 milestone 1): the .bss, which nobody clears on a scene change.
    Ui::PanelState& panels;
    // The session's panel owners (Session::GamePanelSet registers them): which module answers each panel id.
    Ui::PanelTable& panelTable;
    Ui::DialogState& dialogs;
    // What the castle packets keep outside the battle (CL9 milestone 12): the .bss 0x7d5c504..0x7d5c658, the fields of
    // [0x7d536f8] and [0x7d53700] they write, and 0x78aba30/0x78aba34.
    CastleSiege::CastleSiegeState& castleSiege;
    // The guild, the alliance and the war (CL9 milestone 8): the guild table (0x787aa48), the members (0x787a5e8), the
    // war's globals and what the packets keep in the two guild windows.
    Guild::GuildState& guild;
    // The same guild's table, members, war and hero's guild, as the modules that only read them see it.
    GuildDirectory& guildDirectory;
    // 0x7d36a98, 0x7d368e4, 0x7d368b8 and 0x7d3a0f4..0x7d3a0f9: the old boxes' text and buttons (milestone 6).
    Ui::DialogBoxState& dialogBox;
    Ui::GameUiState& ui;
    // The NPC windows' globals (CL9 milestone 6); their grids are WorldRuntime::npcGrids.
    Npc::NpcWindowState& npcWindows;
    // The chaos box's mix and the jewel mix (CL9 milestone 6).
    ChaosMix::ChaosMixState& chaosMix;
    // *(0x5763514), the old windows' manager, and [0x5763524]'s window list (milestone 7): WinMain builds them and
    // they last the whole game.
    Ui::OldWindowManager& oldWindows;
    // The chat input (the EDITs of [0x57634f8], their buffers, the throttle and the macros), which every window that
    // types uses.
    Ui::ChatInputState& chatInput;
    Chat::ChatRuntime& chat;
    Movement::GameMovementState& movement;
    // [0x710148]: the quests' object (CL9 milestone 2). main.cpp copies quest.bmd's records (GameData::quests).
    Quests::QuestState& quest;
    // Devil Square's, Blood Castle's and Chaos Castle's (CL9 milestone 11).
    Events::EventsState& events;
    // 0x7d3a0d0 and 0x7d3a0d4, Fenrir's: one for all characters (06, "Caminar", the speed). 0x4f2250 zeroes the first
    // (0x4f22a4). The DTO's zeros do not claim the original's initial value.
    Actors::MovementSpeedSharedState& movementSpeed;
    // [0x743a178] and [0x743a17c], what the last 0x505820 left (06, "El conjunto completo de 0x505820"): in the .bss,
    // 0 at start. 0x512a30 writes it with the published hero, and so do the characters' drawing (0x50ba30 at
    // 0x50c91e), the login's and the selection's (ScanTheDrawnCharacter). nullopt after a game frame that reaches the
    // characters (0x6374dd → 0x510d00), which MuRet does not draw: what it left is unknown, and 0x550990 stops with an
    // error if it reads it.
    std::optional<Scan505820>& fullSetScan;
    // The confirmation box (CL9 milestone 7).
    Social::SocialState& social;
    // The party, the trade, the duel and the personal shops (CL9 milestone 7), which the inventory, the chat, the
    // picking and the drawing read.
    PartyState& party;
    TradeState& trade;
    DuelState& duel;
    PersonalShopState& personalShop;
    // The leaves' rain and Crywolf's weather.
    Weather::WeatherState& weather;
    // The inventory's globals outside the grids: the floor items', the dialogs' item, the move's target, the label's
    // copy and the repair's flag.
    Items::ItemsState& items;
    // The tables main.cpp copies from GameData.
    Tables::TablesState& tables;
    Pets::PetWindowState& petWindow;
    Skills::SkillsState& skills;
    // The objects' model state, draw counter and Land of Trials' ambience time.
    WorldObjects::WorldObjectsState& worldObjects;
    // Crywolf's objects' frame count and glow turn.
    MapScripts::Crywolf::CrywolfObjectState& crywolfObjects;
    Session::SessionGlobals& session;
};

// WorldMap is neither copied nor moved: one per world, like its globals.
class GAME_API MapModules
{
public:
    MapModules();
    MapModules(const MapModules&) = delete;
    MapModules(MapModules&&) = delete;
    MapModules& operator=(const MapModules&) = delete;
    MapModules& operator=(MapModules&&) = delete;
    ~MapModules();

private:
    explicit MapModules(std::unique_ptr<Session::MapStates> states);

    std::unique_ptr<Session::MapStates> m_states;

public:
    // The effects with a model (0x7491fd8), the arrival effect's (0x61f) included.
    Effects::ModelEffects& effects;
};
} // namespace Client::Kernel
