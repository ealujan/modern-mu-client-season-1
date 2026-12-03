#include "Kernel/HeldModules.h"

#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/FullSetScan.h"
#include "Actors/MovementSpeed.h"
#include "Actors/PlayerActionSpeeds.h"
#include "Audio/MusicPlayer.h"
#include "Audio/Playback.h"
#include "Audio/SoundId.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/FullSetScanGlobals.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/HudState.h"
#include "Kernel/NamedBone.h"
#include "Kernel/PetStats.h"
#include "Kernel/QueuedHealthBar.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Effects/ModelEffects.h"
#include "Fauna/FaunaState.h"
#include "Hud/MapBanner.h"
#include "Kernel/CameraTour.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/ChosenNpc.h"
#include "Kernel/DuelState.h"
#include "Kernel/GameContext.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/ModelSounds.h"
#include "Kernel/MouseState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/ObjectCollapse.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/QuickSlots.h"
#include "Kernel/SceneId.h"
#include "Kernel/TradeState.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WarehouseLock.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldTextQueue.h"
#include "Particles/Particles.h"
#include "Player/ItemSetState.h"
#include "Tooltips/ItemHelpLevels.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/MessageArea.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/SlideBanner.h"
#include "Weather/Leaves.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The states Kernel/HeldModules.h and Kernel/WorldState.h hold without including them, with the initial values the
// Kernel structs gave their fields.
namespace Client::Session
{
struct HudStates
{
    Kernel::QuickSlots quickSlots{};
    Ui::ChatLogFrame chatFrame{};
    Ui::MessageFrameState messageFrame{};
    Ui::SlideBanner slides{};
    Hud::MapBanner mapBanner = Hud::MakeTheMapBanner();
    Tooltips::TooltipLines tooltip{};
    Tooltips::ItemHelpLevels itemHelp{};
};

struct MapStates
{
    Effects::ModelEffects effects;
};

struct WorldStates
{
    std::array<Actors::Drawing::CharacterCloth, Kernel::ActorPoolSize> actorCloths{};
    Player::ItemSetState itemSets;
    Particles::Particles particles{};
    Actors::PlayerActionSpeeds actionSpeeds;
    Fauna::FaunaState fauna;
    Weather::Leaves leaves{};
};
} // namespace Client::Session

namespace Client::Kernel
{
HudModules::HudModules() : HudModules(std::make_unique<Session::HudStates>()) {}

HudModules::HudModules(const HudModules& other) : HudModules(std::make_unique<Session::HudStates>(*other.m_states)) {}

HudModules::HudModules(HudModules&& other)
    : HudModules(std::make_unique<Session::HudStates>(std::move(*other.m_states)))
{
}

HudModules& HudModules::operator=(const HudModules& other)
{
    *m_states = *other.m_states;
    return *this;
}

HudModules& HudModules::operator=(HudModules&& other)
{
    if (this != &other)
        *m_states = std::move(*other.m_states);
    return *this;
}

HudModules::~HudModules() = default;

HudModules::HudModules(std::unique_ptr<Session::HudStates> states)
    : m_states(std::move(states)), quickSlots(m_states->quickSlots), chatFrame(m_states->chatFrame),
      messageFrame(m_states->messageFrame), slides(m_states->slides), mapBanner(m_states->mapBanner),
      tooltip(m_states->tooltip), itemHelp(m_states->itemHelp)
{
}

MapModules::MapModules() : MapModules(std::make_unique<Session::MapStates>()) {}

MapModules::~MapModules() = default;

MapModules::MapModules(std::unique_ptr<Session::MapStates> states)
    : m_states(std::move(states)), effects(m_states->effects)
{
}

GameContext::GameContext() : m_states(std::make_unique<Session::RuntimeStates>()) {}

GameContext::~GameContext() = default;

WorldState::WorldState() : m_modules(std::make_unique<Session::WorldStates>()) {}

WorldState::~WorldState() = default;

std::span<Actors::Drawing::CharacterCloth, ActorPoolSize> WorldState::ActorCloths()
{
    return m_modules->actorCloths;
}

std::span<const Actors::Drawing::CharacterCloth, ActorPoolSize> WorldState::ActorCloths() const
{
    return m_modules->actorCloths;
}

Player::ItemSetState& WorldState::ItemSets()
{
    return m_modules->itemSets;
}

const Player::ItemSetState& WorldState::ItemSets() const
{
    return m_modules->itemSets;
}

Particles::Particles& WorldState::Particles()
{
    return m_modules->particles;
}

const Particles::Particles& WorldState::Particles() const
{
    return m_modules->particles;
}

Actors::PlayerActionSpeeds& WorldState::ActionSpeeds()
{
    return m_modules->actionSpeeds;
}

const Actors::PlayerActionSpeeds& WorldState::ActionSpeeds() const
{
    return m_modules->actionSpeeds;
}

Fauna::FaunaState& WorldState::Fauna()
{
    return m_modules->fauna;
}

const Fauna::FaunaState& WorldState::Fauna() const
{
    return m_modules->fauna;
}

Weather::Leaves& WorldState::Leaves()
{
    return m_modules->leaves;
}

const Weather::Leaves& WorldState::Leaves() const
{
    return m_modules->leaves;
}

Ui::GameUiState& WorldState::GameUi()
{
    return m_context.States().ui;
}

const Ui::GameUiState& WorldState::GameUi() const
{
    return m_context.States().ui;
}

MouseState& WorldState::Mouse()
{
    return m_context.States().mouse;
}

const MouseState& WorldState::Mouse() const
{
    return m_context.States().mouse;
}

Ui::PanelState& WorldState::Panels()
{
    return m_context.States().panels;
}

const Ui::PanelState& WorldState::Panels() const
{
    return m_context.States().panels;
}

Ui::PanelTable& WorldState::PanelTable()
{
    return m_context.States().panelTable;
}

const Ui::PanelTable& WorldState::PanelTable() const
{
    return m_context.States().panelTable;
}

Ui::DialogState& WorldState::Dialogs()
{
    return m_context.States().dialogs;
}

const Ui::DialogState& WorldState::Dialogs() const
{
    return m_context.States().dialogs;
}

Ui::DialogBoxState& WorldState::DialogBox()
{
    return m_context.States().dialogBox;
}

const Ui::DialogBoxState& WorldState::DialogBox() const
{
    return m_context.States().dialogBox;
}

Ui::ChatInputState& WorldState::ChatInput()
{
    return m_context.States().chatInput;
}

const Ui::ChatInputState& WorldState::ChatInput() const
{
    return m_context.States().chatInput;
}

Ui::OldWindowManager& WorldState::OldWindows()
{
    return m_context.States().oldWindows;
}

const Ui::OldWindowManager& WorldState::OldWindows() const
{
    return m_context.States().oldWindows;
}

HudState& WorldState::Hud()
{
    return m_context.States().hud;
}

const HudState& WorldState::Hud() const
{
    return m_context.States().hud;
}

std::array<std::int32_t, 5>& WorldState::SelectedTargets()
{
    return m_context.States().selectedTargets;
}

const std::array<std::int32_t, 5>& WorldState::SelectedTargets() const
{
    return m_context.States().selectedTargets;
}

Kernel::ChosenNpc& WorldState::ChosenNpc()
{
    return m_context.States().chosenNpc;
}

const Kernel::ChosenNpc& WorldState::ChosenNpc() const
{
    return m_context.States().chosenNpc;
}

std::optional<std::string>& WorldState::FatalDataMessage()
{
    return m_context.States().fatalDataMessage;
}

const std::optional<std::string>& WorldState::FatalDataMessage() const
{
    return m_context.States().fatalDataMessage;
}

WorldTextQueue& WorldState::WorldTexts()
{
    return m_context.States().worldTexts;
}

const WorldTextQueue& WorldState::WorldTexts() const
{
    return m_context.States().worldTexts;
}

std::optional<Audio::SoundId>& WorldState::LastSoundId()
{
    return m_context.States().lastSoundId;
}

const std::optional<Audio::SoundId>& WorldState::LastSoundId() const
{
    return m_context.States().lastSoundId;
}

std::int32_t& WorldState::ObjectSelectionCount()
{
    return m_context.States().objectSelectionCount;
}

const std::int32_t& WorldState::ObjectSelectionCount() const
{
    return m_context.States().objectSelectionCount;
}

CrywolfGlobals& WorldState::Crywolf()
{
    return m_context.States().crywolf;
}

const CrywolfGlobals& WorldState::Crywolf() const
{
    return m_context.States().crywolf;
}

Kernel::CameraTour& WorldState::CameraTour()
{
    return m_context.States().cameraTour;
}

const Kernel::CameraTour& WorldState::CameraTour() const
{
    return m_context.States().cameraTour;
}

Kernel::ObjectCollapse& WorldState::ObjectCollapse()
{
    return m_context.States().objectCollapse;
}

const Kernel::ObjectCollapse& WorldState::ObjectCollapse() const
{
    return m_context.States().objectCollapse;
}

bool& WorldState::SerialEntry()
{
    return m_context.States().serialEntry;
}

const bool& WorldState::SerialEntry() const
{
    return m_context.States().serialEntry;
}

CastleSiegeFlags& WorldState::CastleFlags()
{
    return m_context.States().castleFlags;
}

const CastleSiegeFlags& WorldState::CastleFlags() const
{
    return m_context.States().castleFlags;
}

Kernel::GuildBattle& WorldState::GuildBattle()
{
    return m_context.States().guildBattle;
}

const Kernel::GuildBattle& WorldState::GuildBattle() const
{
    return m_context.States().guildBattle;
}

Kernel::NpcGrids& WorldState::NpcGrids()
{
    return m_context.States().npcGrids;
}

const Kernel::NpcGrids& WorldState::NpcGrids() const
{
    return m_context.States().npcGrids;
}

Kernel::WarehouseLock& WorldState::WarehouseLock()
{
    return m_context.States().warehouseLock;
}

const Kernel::WarehouseLock& WorldState::WarehouseLock() const
{
    return m_context.States().warehouseLock;
}

bool& WorldState::DrawingEnabled()
{
    return m_context.States().drawingEnabled;
}

const bool& WorldState::DrawingEnabled() const
{
    return m_context.States().drawingEnabled;
}

std::optional<SceneId>& WorldState::OrderedScene()
{
    return m_context.States().orderedScene;
}

const std::optional<SceneId>& WorldState::OrderedScene() const
{
    return m_context.States().orderedScene;
}

std::uint8_t& WorldState::LoadingOnceFlag()
{
    return m_context.States().loadingOnceFlag;
}

const std::uint8_t& WorldState::LoadingOnceFlag() const
{
    return m_context.States().loadingOnceFlag;
}

std::array<Kernel::PetStats, PetStatsCount>& WorldState::PetStats()
{
    return m_context.States().pets;
}

const std::array<Kernel::PetStats, PetStatsCount>& WorldState::PetStats() const
{
    return m_context.States().pets;
}

Actors::MovementSpeedSharedState& WorldState::MovementSpeed()
{
    return m_context.States().movementSpeed;
}

const Actors::MovementSpeedSharedState& WorldState::MovementSpeed() const
{
    return m_context.States().movementSpeed;
}

Actors::Drawing::GameItemRenderState& WorldState::ItemRender()
{
    return m_context.States().itemRender;
}

const Actors::Drawing::GameItemRenderState& WorldState::ItemRender() const
{
    return m_context.States().itemRender;
}

Kernel::PetTooltipQuery& WorldState::PetTooltipQuery()
{
    return m_context.States().petTooltipQuery;
}

const Kernel::PetTooltipQuery& WorldState::PetTooltipQuery() const
{
    return m_context.States().petTooltipQuery;
}

std::int32_t& WorldState::LastAttacker()
{
    return m_context.States().lastAttacker;
}

const std::int32_t& WorldState::LastAttacker() const
{
    return m_context.States().lastAttacker;
}

std::uint32_t& WorldState::LastShotSkill()
{
    return m_context.States().lastShotSkill;
}

const std::uint32_t& WorldState::LastShotSkill() const
{
    return m_context.States().lastShotSkill;
}

ModelSoundTable& WorldState::ModelSounds()
{
    return m_context.States().modelSounds;
}

const ModelSoundTable& WorldState::ModelSounds() const
{
    return m_context.States().modelSounds;
}

std::deque<QueuedHealthBar>& WorldState::HealthBars()
{
    return m_context.States().healthBars;
}

const std::deque<QueuedHealthBar>& WorldState::HealthBars() const
{
    return m_context.States().healthBars;
}

std::vector<NamedBone>& WorldState::NamedBones()
{
    return m_context.States().namedBones;
}

const std::vector<NamedBone>& WorldState::NamedBones() const
{
    return m_context.States().namedBones;
}

Audio::IPlayback*& WorldState::AudioPlayback()
{
    return m_context.States().audio;
}

Audio::IPlayback* const& WorldState::AudioPlayback() const
{
    return m_context.States().audio;
}

ISoundRequests*& WorldState::SoundRequests()
{
    return m_context.States().sounds;
}

ISoundRequests* const& WorldState::SoundRequests() const
{
    return m_context.States().sounds;
}

Audio::MusicPlayer& WorldState::Music()
{
    return m_context.States().music;
}

const Audio::MusicPlayer& WorldState::Music() const
{
    return m_context.States().music;
}

Kernel::GuildDirectory& WorldState::GuildDirectory()
{
    return m_context.States().guild;
}

const Kernel::GuildDirectory& WorldState::GuildDirectory() const
{
    return m_context.States().guild;
}

std::optional<Scan505820>& WorldState::FullSetScan()
{
    return m_context.States().fullSetScan;
}

const std::optional<Scan505820>& WorldState::FullSetScan() const
{
    return m_context.States().fullSetScan;
}

PartyState& WorldState::Party()
{
    return m_context.States().party;
}

const PartyState& WorldState::Party() const
{
    return m_context.States().party;
}

TradeState& WorldState::Trade()
{
    return m_context.States().trade;
}

const TradeState& WorldState::Trade() const
{
    return m_context.States().trade;
}

DuelState& WorldState::Duel()
{
    return m_context.States().duel;
}

const DuelState& WorldState::Duel() const
{
    return m_context.States().duel;
}

PersonalShopState& WorldState::PersonalShop()
{
    return m_context.States().personalShop;
}

const PersonalShopState& WorldState::PersonalShop() const
{
    return m_context.States().personalShop;
}

// 0x41ed10: the request goes to Sound through the port, and lastSoundId keeps it (CL10).
void WorldState::RequestSound(Audio::SoundId id, std::optional<glm::vec3> origin, bool loop)
{
    Session::RuntimeStates& states = m_context.States();
    states.lastSoundId = id;
    if (states.sounds != nullptr)
        states.sounds->Request(id, origin, loop);
}

void WorldState::StopSound(Audio::SoundId id, bool rewind)
{
    if (Kernel::ISoundRequests* sounds = m_context.States().sounds; sounds != nullptr)
        sounds->Stop(id, rewind);
}

void WorldState::SetSoundVolume(std::uint8_t level)
{
    if (Kernel::ISoundRequests* sounds = m_context.States().sounds; sounds != nullptr)
        sounds->SetEffectsVolume(level);
}
} // namespace Client::Kernel
