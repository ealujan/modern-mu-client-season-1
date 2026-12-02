#include "Kernel/HeldModules.h"

#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/FullSetScan.h"
#include "Actors/MovementSpeed.h"
#include "Actors/PlayerActionSpeeds.h"
#include "Audio/MusicPlayer.h"
#include "Audio/Playback.h"
#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "ChaosMix/ChaosMixState.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Chat/ChatRuntime.h"
#include "Effects/ModelEffects.h"
#include "Events/EventsState.h"
#include "Fauna/FaunaState.h"
#include "Guild/GuildState.h"
#include "Hud/MapBanner.h"
#include "Items/ItemsState.h"
#include "Kernel/CameraTour.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/ChosenNpc.h"
#include "Kernel/DuelState.h"
#include "Kernel/GameContext.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/ItemState.h"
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
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldTextQueue.h"
#include "Movement/GameMovementState.h"
#include "Npc/NpcWindowState.h"
#include "Particles/Particles.h"
#include "Pets/PetWindowState.h"
#include "Player/ItemSetState.h"
#include "Quests/QuestState.h"
#include "Session/SessionGlobals.h"
#include "Skills/SkillsState.h"
#include "Social/SocialState.h"
#include "Tables/TablesState.h"
#include "Tooltips/ItemHelpLevels.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/MessageArea.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/SlideBanner.h"
#include "Weather/WeatherState.h"
#include "Weather/Leaves.h"
#include "WorldObjects/WorldObjectsState.h"
#include "MapScripts/Crywolf/CrywolfObjectState.h"

#include <array>
#include <cstddef>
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
    Weather::WeatherState weather{.leaves = {.firstWave = Kernel::InitialLeafCount}};
    Items::ItemsState items{};
    Tables::TablesState tables{};
    Pets::PetWindowState petWindow{};
    Skills::SkillsState skills{};
    WorldObjects::WorldObjectsState worldObjects{};
    MapScripts::Crywolf::CrywolfObjectState crywolfObjects{};
    SessionGlobals session{};
    std::optional<std::string> fatalDataMessage{};
    Kernel::HudState hud{};
    Kernel::MouseState mouse{};
    std::array<std::int32_t, 5> selectedTargets{-1, -1, -1, -1, -1};
    Kernel::ChosenNpc chosenNpc{};
    Kernel::WorldTextQueue worldTexts{};
    Kernel::ItemState cursorItem{};
    std::int32_t cursorItemCount = 0;
    Kernel::CursorGrid cursorGrid = Kernel::CursorGrid::None;
    std::optional<Audio::SoundId> lastSoundId{};
    std::int32_t objectSelectionCount = 0;
    Kernel::CrywolfGlobals crywolf{};
    Kernel::CameraTour cameraTour{};
    Kernel::ObjectCollapse objectCollapse{};
    bool serialEntry = false;
    std::int32_t map = -1;
    Kernel::CastleSiegeFlags castleFlags{};
    Kernel::GuildBattle guildBattle{};
    Kernel::NpcGrids npcGrids{};
    Kernel::WarehouseLock warehouseLock{};
    bool drawingEnabled = false;
    std::optional<Kernel::SceneId> orderedScene{};
    std::uint8_t loadingOnceFlag = 0;
    std::uint8_t ownRecordDepth = 0;
    std::array<std::uint8_t, 256> skillDepths{};
    std::array<Kernel::PetStats, Kernel::PetStatsCount> pets{};
    Kernel::PetTooltipQuery petTooltipQuery{};
    std::int32_t heroSlot = 0;
    std::size_t hero = 0;
    std::int32_t slot78a6758 = 0;
    std::int32_t heroCellLayer = 0;
    std::int32_t lastAttacker = 0;
    std::uint32_t lastShotSkill = 0;
    Kernel::ModelSoundTable modelSounds{};
    std::deque<Kernel::QueuedHealthBar> healthBars{};
    std::vector<Kernel::NamedBone> namedBones{};
    Audio::IPlayback* audio = nullptr;
    Kernel::ISoundRequests* sounds = nullptr;
    Audio::MusicPlayer music{};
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

RuntimeModules::RuntimeModules() : RuntimeModules(std::make_unique<Session::RuntimeStates>()) {}

RuntimeModules::RuntimeModules(const RuntimeModules& other)
    : RuntimeModules(std::make_unique<Session::RuntimeStates>(*other.m_states))
{
}

RuntimeModules::RuntimeModules(RuntimeModules&& other)
    : RuntimeModules(std::make_unique<Session::RuntimeStates>(std::move(*other.m_states)))
{
}

RuntimeModules& RuntimeModules::operator=(const RuntimeModules& other)
{
    *m_states = *other.m_states;
    return *this;
}

RuntimeModules& RuntimeModules::operator=(RuntimeModules&& other)
{
    if (this != &other)
        *m_states = std::move(*other.m_states);
    return *this;
}

RuntimeModules::~RuntimeModules() = default;

RuntimeModules::RuntimeModules(std::unique_ptr<Session::RuntimeStates> states)
    : m_states(std::move(states)), itemRender(m_states->itemRender), panels(m_states->panels),
      panelTable(m_states->panelTable), dialogs(m_states->dialogs), castleSiege(m_states->castleSiege),
      guild(m_states->guild), guildDirectory(m_states->guild), dialogBox(m_states->dialogBox), ui(m_states->ui),
      npcWindows(m_states->npcWindows), chaosMix(m_states->chaosMix), oldWindows(m_states->oldWindows),
      chatInput(m_states->chatInput), chat(m_states->chat), movement(m_states->movement), quest(m_states->quest),
      events(m_states->events), movementSpeed(m_states->movementSpeed), fullSetScan(m_states->fullSetScan),
      social(m_states->social), party(m_states->party), trade(m_states->trade), duel(m_states->duel),
      personalShop(m_states->personalShop), weather(m_states->weather), items(m_states->items),
      tables(m_states->tables), petWindow(m_states->petWindow), skills(m_states->skills),
      worldObjects(m_states->worldObjects), crywolfObjects(m_states->crywolfObjects), session(m_states->session)
{
}

Session::RuntimeStates& RuntimeModules::States()
{
    return *m_states;
}

const Session::RuntimeStates& RuntimeModules::States() const
{
    return *m_states;
}

WorldRuntime::WorldRuntime() : WorldRuntime(std::make_unique<Session::RuntimeStates>()) {}

WorldRuntime::WorldRuntime(const WorldRuntime& other)
    : WorldRuntime(std::make_unique<Session::RuntimeStates>(other.States()))
{
}

WorldRuntime::WorldRuntime(WorldRuntime&& other)
    : WorldRuntime(std::make_unique<Session::RuntimeStates>(std::move(other.States())))
{
}

WorldRuntime& WorldRuntime::operator=(const WorldRuntime& other)
{
    RuntimeModules::operator=(other);
    return *this;
}

WorldRuntime& WorldRuntime::operator=(WorldRuntime&& other)
{
    RuntimeModules::operator=(std::move(other));
    return *this;
}

WorldRuntime::~WorldRuntime() = default;

WorldRuntime::WorldRuntime(std::unique_ptr<Session::RuntimeStates> states)
    : RuntimeModules(std::move(states)), fatalDataMessage(States().fatalDataMessage), hud(States().hud),
      mouse(States().mouse), selectedTargets(States().selectedTargets), chosenNpc(States().chosenNpc),
      worldTexts(States().worldTexts), cursorItem(States().cursorItem), cursorItemCount(States().cursorItemCount),
      cursorGrid(States().cursorGrid), lastSoundId(States().lastSoundId),
      objectSelectionCount(States().objectSelectionCount), crywolf(States().crywolf), cameraTour(States().cameraTour),
      objectCollapse(States().objectCollapse), serialEntry(States().serialEntry), map(States().map),
      castleFlags(States().castleFlags), guildBattle(States().guildBattle), npcGrids(States().npcGrids),
      warehouseLock(States().warehouseLock), drawingEnabled(States().drawingEnabled),
      orderedScene(States().orderedScene), loadingOnceFlag(States().loadingOnceFlag),
      ownRecordDepth(States().ownRecordDepth), skillDepths(States().skillDepths), pets(States().pets),
      petTooltipQuery(States().petTooltipQuery), heroSlot(States().heroSlot), hero(States().hero),
      slot78a6758(States().slot78a6758), heroCellLayer(States().heroCellLayer), lastAttacker(States().lastAttacker),
      lastShotSkill(States().lastShotSkill), modelSounds(States().modelSounds), healthBars(States().healthBars),
      namedBones(States().namedBones), audio(States().audio), sounds(States().sounds), music(States().music)
{
}

MapModules::MapModules() : MapModules(std::make_unique<Session::MapStates>()) {}

MapModules::~MapModules() = default;

MapModules::MapModules(std::unique_ptr<Session::MapStates> states)
    : m_states(std::move(states)), effects(m_states->effects)
{
}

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
} // namespace Client::Kernel
