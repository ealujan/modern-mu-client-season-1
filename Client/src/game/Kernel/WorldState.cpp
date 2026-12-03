#include "Kernel/WorldState.h"

#include "Kernel/GameContext.h"

#include "Tables/PlayerModels.h"

#include "Audio/MusicPlayer.h"
#include "Audio/Playback.h"
#include "Audio/SoundId.h"
#include "Crt/CrtRandom.h"
#include "Kernel/CameraTour.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/ChosenNpc.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/CursorItem.h"
#include "Kernel/DuelState.h"
#include "Kernel/FullSetScanGlobals.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/HudState.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/ModelSounds.h"
#include "Kernel/MouseState.h"
#include "Kernel/NamedBone.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/ObjectCollapse.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/PetStats.h"
#include "Kernel/QueuedHealthBar.h"
#include "Kernel/SceneId.h"
#include "Kernel/TradeState.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WorldTextQueue.h"
#include "Maps/MapId.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Kernel/HelperTable.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/EffectSpawner.h"
#include "Kernel/JointRequest.h"
#include "Core/Expected.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/PoseBuffer.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <span>
#include <vector>

namespace Client::Kernel
{
Kernel::GameContext& WorldState::Context()
{
    return m_context;
}

const Kernel::GameContext& WorldState::Context() const
{
    return m_context;
}

std::span<ActorState, ActorPoolSize> WorldState::Actors()
{
    return m_context.Actors();
}

std::span<const ActorState, ActorPoolSize> WorldState::Actors() const
{
    return m_context.Actors();
}

ActorState& WorldState::Hero()
{
    return m_context.Hero();
}

const ActorState& WorldState::Hero() const
{
    return m_context.Hero();
}

OwnCharacterRecord& WorldState::OwnCharacter()
{
    return m_context.OwnCharacter();
}

const OwnCharacterRecord& WorldState::OwnCharacter() const
{
    return m_context.OwnCharacter();
}

OwnInventory& WorldState::Inventory()
{
    return m_context.Inventory();
}

const OwnInventory& WorldState::Inventory() const
{
    return m_context.Inventory();
}

std::size_t WorldState::HeroIndex() const
{
    return m_context.HeroIndex();
}

void WorldState::SetHero(std::size_t index)
{
    m_context.SetHero(index);
}

std::int32_t& WorldState::HeroSlot()
{
    return m_context.HeroSlot();
}

const std::int32_t& WorldState::HeroSlot() const
{
    return m_context.HeroSlot();
}

std::int32_t& WorldState::HeroCellLayer()
{
    return m_context.HeroCellLayer();
}

const std::int32_t& WorldState::HeroCellLayer() const
{
    return m_context.HeroCellLayer();
}

std::uint8_t& WorldState::OwnRecordDepth()
{
    return m_context.OwnRecordDepth();
}

const std::uint8_t& WorldState::OwnRecordDepth() const
{
    return m_context.OwnRecordDepth();
}

std::array<std::uint8_t, 256>& WorldState::SkillDepths()
{
    return m_context.SkillDepths();
}

const std::array<std::uint8_t, 256>& WorldState::SkillDepths() const
{
    return m_context.SkillDepths();
}

CursorItem& WorldState::Cursor()
{
    return m_context.Cursor();
}

const CursorItem& WorldState::Cursor() const
{
    return m_context.Cursor();
}

Maps::MapId& WorldState::CurrentMap()
{
    return m_context.CurrentMap();
}

const Maps::MapId& WorldState::CurrentMap() const
{
    return m_context.CurrentMap();
}

WorldRuntime& WorldState::Runtime()
{
    return m_context.Runtime();
}

const WorldRuntime& WorldState::Runtime() const
{
    return m_context.Runtime();
}

Ui::GameUiState& WorldState::GameUi()
{
    return m_context.Runtime().ui;
}

const Ui::GameUiState& WorldState::GameUi() const
{
    return m_context.Runtime().ui;
}

MouseState& WorldState::Mouse()
{
    return m_context.Runtime().mouse;
}

const MouseState& WorldState::Mouse() const
{
    return m_context.Runtime().mouse;
}

Ui::PanelState& WorldState::Panels()
{
    return m_context.Runtime().panels;
}

const Ui::PanelState& WorldState::Panels() const
{
    return m_context.Runtime().panels;
}

Ui::PanelTable& WorldState::PanelTable()
{
    return m_context.Runtime().panelTable;
}

const Ui::PanelTable& WorldState::PanelTable() const
{
    return m_context.Runtime().panelTable;
}

Ui::DialogState& WorldState::Dialogs()
{
    return m_context.Runtime().dialogs;
}

const Ui::DialogState& WorldState::Dialogs() const
{
    return m_context.Runtime().dialogs;
}

Ui::DialogBoxState& WorldState::DialogBox()
{
    return m_context.Runtime().dialogBox;
}

const Ui::DialogBoxState& WorldState::DialogBox() const
{
    return m_context.Runtime().dialogBox;
}

Ui::ChatInputState& WorldState::ChatInput()
{
    return m_context.Runtime().chatInput;
}

const Ui::ChatInputState& WorldState::ChatInput() const
{
    return m_context.Runtime().chatInput;
}

Ui::OldWindowManager& WorldState::OldWindows()
{
    return m_context.Runtime().oldWindows;
}

const Ui::OldWindowManager& WorldState::OldWindows() const
{
    return m_context.Runtime().oldWindows;
}

HudState& WorldState::Hud()
{
    return m_context.Runtime().hud;
}

const HudState& WorldState::Hud() const
{
    return m_context.Runtime().hud;
}

std::array<std::int32_t, 5>& WorldState::SelectedTargets()
{
    return m_context.Runtime().selectedTargets;
}

const std::array<std::int32_t, 5>& WorldState::SelectedTargets() const
{
    return m_context.Runtime().selectedTargets;
}

Kernel::ChosenNpc& WorldState::ChosenNpc()
{
    return m_context.Runtime().chosenNpc;
}

const Kernel::ChosenNpc& WorldState::ChosenNpc() const
{
    return m_context.Runtime().chosenNpc;
}

std::optional<std::string>& WorldState::FatalDataMessage()
{
    return m_context.Runtime().fatalDataMessage;
}

const std::optional<std::string>& WorldState::FatalDataMessage() const
{
    return m_context.Runtime().fatalDataMessage;
}

WorldTextQueue& WorldState::WorldTexts()
{
    return m_context.Runtime().worldTexts;
}

const WorldTextQueue& WorldState::WorldTexts() const
{
    return m_context.Runtime().worldTexts;
}

std::optional<Audio::SoundId>& WorldState::LastSoundId()
{
    return m_context.Runtime().lastSoundId;
}

const std::optional<Audio::SoundId>& WorldState::LastSoundId() const
{
    return m_context.Runtime().lastSoundId;
}

std::int32_t& WorldState::ObjectSelectionCount()
{
    return m_context.Runtime().objectSelectionCount;
}

const std::int32_t& WorldState::ObjectSelectionCount() const
{
    return m_context.Runtime().objectSelectionCount;
}

CrywolfGlobals& WorldState::Crywolf()
{
    return m_context.Runtime().crywolf;
}

const CrywolfGlobals& WorldState::Crywolf() const
{
    return m_context.Runtime().crywolf;
}

Kernel::CameraTour& WorldState::CameraTour()
{
    return m_context.Runtime().cameraTour;
}

const Kernel::CameraTour& WorldState::CameraTour() const
{
    return m_context.Runtime().cameraTour;
}

Kernel::ObjectCollapse& WorldState::ObjectCollapse()
{
    return m_context.Runtime().objectCollapse;
}

const Kernel::ObjectCollapse& WorldState::ObjectCollapse() const
{
    return m_context.Runtime().objectCollapse;
}

bool& WorldState::SerialEntry()
{
    return m_context.Runtime().serialEntry;
}

const bool& WorldState::SerialEntry() const
{
    return m_context.Runtime().serialEntry;
}

CastleSiegeFlags& WorldState::CastleFlags()
{
    return m_context.Runtime().castleFlags;
}

const CastleSiegeFlags& WorldState::CastleFlags() const
{
    return m_context.Runtime().castleFlags;
}

Kernel::GuildBattle& WorldState::GuildBattle()
{
    return m_context.Runtime().guildBattle;
}

const Kernel::GuildBattle& WorldState::GuildBattle() const
{
    return m_context.Runtime().guildBattle;
}

Kernel::NpcGrids& WorldState::NpcGrids()
{
    return m_context.Runtime().npcGrids;
}

const Kernel::NpcGrids& WorldState::NpcGrids() const
{
    return m_context.Runtime().npcGrids;
}

Kernel::WarehouseLock& WorldState::WarehouseLock()
{
    return m_context.Runtime().warehouseLock;
}

const Kernel::WarehouseLock& WorldState::WarehouseLock() const
{
    return m_context.Runtime().warehouseLock;
}

bool& WorldState::DrawingEnabled()
{
    return m_context.Runtime().drawingEnabled;
}

const bool& WorldState::DrawingEnabled() const
{
    return m_context.Runtime().drawingEnabled;
}

std::optional<SceneId>& WorldState::OrderedScene()
{
    return m_context.Runtime().orderedScene;
}

const std::optional<SceneId>& WorldState::OrderedScene() const
{
    return m_context.Runtime().orderedScene;
}

std::uint8_t& WorldState::LoadingOnceFlag()
{
    return m_context.Runtime().loadingOnceFlag;
}

const std::uint8_t& WorldState::LoadingOnceFlag() const
{
    return m_context.Runtime().loadingOnceFlag;
}

std::array<Kernel::PetStats, PetStatsCount>& WorldState::PetStats()
{
    return m_context.Runtime().pets;
}

const std::array<Kernel::PetStats, PetStatsCount>& WorldState::PetStats() const
{
    return m_context.Runtime().pets;
}

Actors::MovementSpeedSharedState& WorldState::MovementSpeed()
{
    return m_context.Runtime().movementSpeed;
}

const Actors::MovementSpeedSharedState& WorldState::MovementSpeed() const
{
    return m_context.Runtime().movementSpeed;
}

Actors::Drawing::GameItemRenderState& WorldState::ItemRender()
{
    return m_context.Runtime().itemRender;
}

const Actors::Drawing::GameItemRenderState& WorldState::ItemRender() const
{
    return m_context.Runtime().itemRender;
}

Kernel::PetTooltipQuery& WorldState::PetTooltipQuery()
{
    return m_context.Runtime().petTooltipQuery;
}

const Kernel::PetTooltipQuery& WorldState::PetTooltipQuery() const
{
    return m_context.Runtime().petTooltipQuery;
}

std::int32_t& WorldState::LastAttacker()
{
    return m_context.Runtime().lastAttacker;
}

const std::int32_t& WorldState::LastAttacker() const
{
    return m_context.Runtime().lastAttacker;
}

std::uint32_t& WorldState::LastShotSkill()
{
    return m_context.Runtime().lastShotSkill;
}

const std::uint32_t& WorldState::LastShotSkill() const
{
    return m_context.Runtime().lastShotSkill;
}

ModelSoundTable& WorldState::ModelSounds()
{
    return m_context.Runtime().modelSounds;
}

const ModelSoundTable& WorldState::ModelSounds() const
{
    return m_context.Runtime().modelSounds;
}

std::deque<QueuedHealthBar>& WorldState::HealthBars()
{
    return m_context.Runtime().healthBars;
}

const std::deque<QueuedHealthBar>& WorldState::HealthBars() const
{
    return m_context.Runtime().healthBars;
}

std::vector<NamedBone>& WorldState::NamedBones()
{
    return m_context.Runtime().namedBones;
}

const std::vector<NamedBone>& WorldState::NamedBones() const
{
    return m_context.Runtime().namedBones;
}

Audio::IPlayback*& WorldState::AudioPlayback()
{
    return m_context.Runtime().audio;
}

Audio::IPlayback* const& WorldState::AudioPlayback() const
{
    return m_context.Runtime().audio;
}

ISoundRequests*& WorldState::SoundRequests()
{
    return m_context.Runtime().sounds;
}

ISoundRequests* const& WorldState::SoundRequests() const
{
    return m_context.Runtime().sounds;
}

Audio::MusicPlayer& WorldState::Music()
{
    return m_context.Runtime().music;
}

const Audio::MusicPlayer& WorldState::Music() const
{
    return m_context.Runtime().music;
}

Kernel::GuildDirectory& WorldState::GuildDirectory()
{
    return m_context.Runtime().guildDirectory;
}

const Kernel::GuildDirectory& WorldState::GuildDirectory() const
{
    return m_context.Runtime().guildDirectory;
}

std::optional<Scan505820>& WorldState::FullSetScan()
{
    return m_context.Runtime().fullSetScan;
}

const std::optional<Scan505820>& WorldState::FullSetScan() const
{
    return m_context.Runtime().fullSetScan;
}

PartyState& WorldState::Party()
{
    return m_context.Runtime().party;
}

const PartyState& WorldState::Party() const
{
    return m_context.Runtime().party;
}

TradeState& WorldState::Trade()
{
    return m_context.Runtime().trade;
}

const TradeState& WorldState::Trade() const
{
    return m_context.Runtime().trade;
}

DuelState& WorldState::Duel()
{
    return m_context.Runtime().duel;
}

const DuelState& WorldState::Duel() const
{
    return m_context.Runtime().duel;
}

PersonalShopState& WorldState::PersonalShop()
{
    return m_context.Runtime().personalShop;
}

const PersonalShopState& WorldState::PersonalShop() const
{
    return m_context.Runtime().personalShop;
}

void WorldState::RequestSound(Audio::SoundId id, std::optional<glm::vec3> origin, bool loop)
{
    m_context.Runtime().RequestSound(id, origin, loop);
}

void WorldState::StopSound(Audio::SoundId id, bool rewind)
{
    m_context.Runtime().StopSound(id, rewind);
}

void WorldState::SetSoundVolume(std::uint8_t level)
{
    m_context.Runtime().SetSoundVolume(level);
}

WorldMap& WorldState::Map()
{
    return m_context.Map();
}

const WorldMap& WorldState::Map() const
{
    return m_context.Map();
}

HelperTable& WorldState::Helpers()
{
    return m_helpers;
}

const HelperTable& WorldState::Helpers() const
{
    return m_helpers;
}

SharedModelPlacement& WorldState::PlayerModel()
{
    return m_playerModel;
}

const SharedModelPlacement& WorldState::PlayerModel() const
{
    return m_playerModel;
}

void WorldState::PlacePlayerModel(const ActorState& actor)
{
    PlacePlayerModel(actor, actor.position);
}

void WorldState::PlacePlayerModel(const ActorState& actor, const glm::vec3& origin)
{
    if (actor.type != Tables::PlayerSkeletonModel)
    {
        return;
    }
    m_playerModel.scale = actor.scale;
    m_playerModel.origin = origin;
    m_playerModel.action = actor.animation.action;
}

void WorldState::PlaceShadowModel(const ActorState& actor)
{
    SharedModelPlacement placement = ModelPlacement(Tables::PlayerShadowModel);
    placement.scale = actor.scale;
    placement.origin = actor.position;
    PlaceModel(Tables::PlayerShadowModel, placement);
}

void WorldState::PlaceModel(const ActorState& actor)
{
    PlaceModel(actor.type,
               SharedModelPlacement{.scale = actor.scale, .origin = actor.position, .action = actor.animation.action});
}

void WorldState::PlaceModel(std::uint16_t type, const SharedModelPlacement& placement)
{
    if (type == Tables::PlayerSkeletonModel)
    {
        m_playerModel = placement;
        return;
    }
    m_modelPlacements[type] = placement;
}

SharedModelPlacement WorldState::ModelPlacement(std::uint16_t type) const
{
    if (type == Tables::PlayerSkeletonModel)
        return m_playerModel;
    const auto found = m_modelPlacements.find(type);
    return found != m_modelPlacements.end() ? found->second : SharedModelPlacement{};
}

PoseBuffer& WorldState::PoseCarry()
{
    return m_poseCarry;
}
const PoseBuffer& WorldState::PoseCarry() const
{
    return m_poseCarry;
}
Kernel::GameDrawTailState& WorldState::DrawTail()
{
    return *m_drawTail;
}
const Kernel::GameDrawTailState& WorldState::DrawTail() const
{
    return *m_drawTail;
}

void WorldState::LendEffectSpawner(const IEffectSpawner& spawner)
{
    m_effectSpawner = &spawner;
}

Core::Expected<std::optional<std::size_t>, std::string> WorldState::CreateJoint(std::span<JointState> joints,
                                                                                const JointRequest& request,
                                                                                Crt::CrtRandom& random,
                                                                                JointOwnerKind ownerKind) const
{
    if (m_effectSpawner == nullptr)
        return Core::Unexpected(std::string("0x530860: the joint creation is not lent"));
    return m_effectSpawner->SpawnJoint(joints, request, random, ownerKind);
}

Core::Expected<std::optional<std::size_t>, std::string>
WorldState::CreateJoint(const JointRequest& request, Crt::CrtRandom& random, JointOwnerKind ownerKind) const
{
    return CreateJoint(m_drawTail->joints, request, random, ownerKind);
}

// The original copies from chars[chosen] what 0x4c20a0 set with the list (0x4c21dd..0x4c220c): 0x517270's class,
// skin 0 (0x4c21d9; the creation's is the preview's, which nothing writes), the level of [0xc] and the ten name bytes
// with +0x1e3's zero. MuRet takes them from the entry.
void WorldState::PrepareSelectedActor(const Protocol::FrontEnd::CharacterEntry& chosen, Crt::CrtRandom& random)
{
    WorldRuntime& runtime = m_context.Runtime();
    {
        OwnCharacterRecord& own = m_context.OwnCharacter();
        const Models::LogicalAccess access(m_context.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
        own.level = chosen.level;
        own.characterClass = Protocol::FrontEnd::CharacterClassOf(chosen.classByte);
        own.skin = 0;
        // 0x634433..0x63444e: a strcpy from +0x1d9. It copies up to the first zero, included, and the rest of the
        // record stays as it was.
        std::size_t length = 0;
        while (length < chosen.name.size() && chosen.name[length] != std::byte{0})
        {
            own.name[length] = chosen.name[length];
            ++length;
        }
        own.name[length] = std::byte{0};
    }
    runtime.loadingOnceFlag = 0;
}
} // namespace Client::Kernel
