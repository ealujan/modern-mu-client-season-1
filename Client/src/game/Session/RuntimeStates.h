#pragma once

#include "Warehouse/KeypadView.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/MovementSpeed.h"
#include "Audio/MusicPlayer.h"
#include "Audio/Playback.h"
#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "ChaosMix/ChaosMixState.h"
#include "Chat/ChatRuntime.h"
#include "Events/EventsState.h"
#include "Guild/GuildState.h"
#include "Hud/CharacterView.h"
#include "Hud/CommandsView.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Items/ItemsState.h"
#include "Kernel/CameraTour.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/ChosenNpc.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/DuelState.h"
#include "Kernel/FullSetScanGlobals.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/HudState.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/ModelSounds.h"
#include "Kernel/MouseState.h"
#include "Kernel/NamedBone.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/ObjectCollapse.h"
#include "Kernel/PartyMembers.h"
#include "Party/PartyView.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/PetStats.h"
#include "Kernel/QueuedHealthBar.h"
#include "Kernel/SceneId.h"
#include "Kernel/TradeState.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WorldTextQueue.h"
#include "MapScripts/Crywolf/CrywolfObjectState.h"
#include "Movement/GameMovementState.h"
#include "Npc/NpcWindowState.h"
#include "Pets/PetWindowState.h"
#include "Quests/QuestState.h"
#include "Session/SessionGlobals.h"
#include "Skills/SkillsState.h"
#include "Social/SocialState.h"
#include "Tables/TablesState.h"
#include "Hud/MoveWindowView.h"
#include "Hud/PersonalShopView.h"
#include "Hud/TradeView.h"
#include "Ui/DialogView.h"
#include "Ui/ChatInput.h"
#include "Ui/CursorView.h"
#include "Hud/MapBannerView.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Weather/WeatherState.h"
#include "WorldObjects/WorldObjectsState.h"

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

// What the world holds for the modules (ADR 0029, Decision 2, amended in AR6.4k): Kernel::GameContext owns it and
// WorldState hands it out whole (WorldState::States) to the composition root (Session, Scenes, App) and the tests,
// which pass each module its own state. The states every module reads come through WorldState's accessors. They start
// with the values the original's .bss and .data give them.
namespace Client::Session
{
// .data[0x6c8c5c] = 1e 00 00 00; the weather's other four fields are in the .bss.
inline constexpr std::int32_t InitialLeafCount = 30;

struct RuntimeStates
{
    Actors::Drawing::GameItemRenderState itemRender{};
    Ui::PanelState panels{};
    Ui::PanelTable panelTable{};
    Ui::DialogState dialogs{};
    CastleSiege::CastleSiegeState castleSiege{};
    Guild::GuildState guild{};
    Ui::DialogBoxState dialogBox{};
    Ui::GameUiState ui{};
    Npc::NpcWindowState npcWindows{};
    ChaosMix::ChaosMixState chaosMix{};
    Ui::OldWindowManager oldWindows{};
    Ui::ChatInputState chatInput{};
    Chat::ChatRuntime chat{};
    Movement::GameMovementState movement{};
    Quests::QuestState quest{};
    Events::EventsState events{};
    Actors::MovementSpeedSharedState movementSpeed;
    std::optional<Kernel::Scan505820> fullSetScan = Kernel::Scan505820{};
    Social::SocialState social{};
    Kernel::PartyState party{};
    Kernel::TradeState trade{};
    Kernel::DuelState duel{};
    Kernel::PersonalShopState personalShop{};
    Weather::WeatherState weather{.leaves = {.firstWave = InitialLeafCount}};
    Items::ItemsState items{};
    Tables::TablesState tables{};
    Pets::PetWindowState petWindow{};
    Skills::SkillsState skills{};
    WorldObjects::WorldObjectsState worldObjects{};
    MapScripts::Crywolf::CrywolfObjectState crywolfObjects{};
    SessionGlobals session{};
    std::optional<std::string> fatalDataMessage{};
    Kernel::HudState hud{};
    // What the inventory's documents answer the HUD: a scene that shows them fills it (the panels are built before
    // the scene, with their pointer to it); empty, the HUD draws no inventory window and only the ported place falls
    // back.
    Hud::InventoryPorts inventoryPorts{};
    Ui::CursorPorts cursorPorts{};
    Hud::MapBannerPorts mapBannerPorts{};
    // The other grids' numbers: the same, for stage 28.
    Hud::GridNumbersPorts gridNumbersPorts{};
    // The party's documents (its window, list and life bars) and the commands' window's: the same, for their stages.
    Party::PartyWindowState partyWindow{};
    Hud::CommandsPorts commandsPorts{};
    Hud::TradePorts tradePorts{};
    Warehouse::KeypadPorts keypadPorts{};
    Hud::PersonalShopPorts personalShopPorts{};
    // The dialogs' documents: the same, for the dialogs' stage.
    Ui::DialogPorts dialogPorts{};
    Hud::MovePorts movePorts{};
    // The character window's document: empty, nothing draws the window.
    Hud::CharacterPorts characterPorts{};
    Kernel::MouseState mouse{};
    std::array<std::int32_t, 5> selectedTargets{-1, -1, -1, -1, -1};
    Kernel::ChosenNpc chosenNpc{};
    Kernel::WorldTextQueue worldTexts{};
    std::optional<Audio::SoundId> lastSoundId{};
    std::int32_t objectSelectionCount = 0;
    Kernel::CrywolfGlobals crywolf{};
    Kernel::CameraTour cameraTour{};
    Kernel::ObjectCollapse objectCollapse{};
    bool serialEntry = false;
    Kernel::CastleSiegeFlags castleFlags{};
    Kernel::GuildBattle guildBattle{};
    Kernel::NpcGrids npcGrids{};
    Kernel::WarehouseLock warehouseLock{};
    bool drawingEnabled = false;
    std::optional<Kernel::SceneId> orderedScene{};
    std::uint8_t loadingOnceFlag = 0;
    std::array<Kernel::PetStats, Kernel::PetStatsCount> pets{};
    Kernel::PetTooltipQuery petTooltipQuery{};
    std::int32_t lastAttacker = 0;
    std::uint32_t lastShotSkill = 0;
    Kernel::ModelSoundTable modelSounds{};
    std::deque<Kernel::QueuedHealthBar> healthBars{};
    std::vector<Kernel::NamedBone> namedBones{};
    Audio::IPlayback* audio = nullptr;
    Kernel::ISoundRequests* sounds = nullptr;
    Audio::MusicPlayer music{};
};
} // namespace Client::Session
