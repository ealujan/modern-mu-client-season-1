#pragma once

#include "Audio/SoundId.h"
#include "Audio/MusicPlayer.h"
#include "Audio/Playback.h"
#include "GameApi.h"
#include "Kernel/CameraTour.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/DuelState.h"
#include "Kernel/FullSetScanGlobals.h"
#include "Kernel/GameContext.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/HudState.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/ModelSounds.h"
#include "Kernel/NamedBone.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/ObjectCollapse.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/PetStats.h"
#include "Kernel/QueuedHealthBar.h"
#include "Kernel/SceneId.h"
#include "Kernel/TextEncodings.h"
#include "Kernel/TradeState.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WorldTextQueue.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Kernel/ActorState.h"
#include "Kernel/ChosenNpc.h"
#include "Kernel/MouseState.h"
#include "Tables/ModelSlot.h"
#include "Kernel/CursorItem.h"
#include "Kernel/HelperTable.h"
#include "Kernel/PoseBuffer.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/JointRequest.h"
#include "Core/Expected.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldMap.h"
#include "Maps/MapId.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <span>
#include <memory>
#include <vector>

namespace Client::Crt
{
class CrtRandom;
}

namespace Client::Actors
{
class PlayerActionSpeeds;
struct MovementSpeedSharedState;
} // namespace Client::Actors

namespace Client::Actors::Drawing
{
class CharacterCloth;
struct GameItemRenderState;
} // namespace Client::Actors::Drawing

namespace Client::Fauna
{
class FaunaState;
} // namespace Client::Fauna

namespace Client::Particles
{
class Particles;
} // namespace Client::Particles

namespace Client::Player
{
struct ItemSetState;
} // namespace Client::Player

namespace Client::Ui
{
struct ChatInputState;
struct DialogBoxState;
struct DialogState;
struct GameUiState;
struct OldWindowManager;
struct PanelState;
class PanelTable;
} // namespace Client::Ui

namespace Client::Weather
{
class Leaves;
} // namespace Client::Weather

namespace Client::Session
{
struct RuntimeStates;
struct WorldStates;
} // namespace Client::Session

// What WinMain zeroes and lasts from one scene to another: the pool of 401 character records (REP STOSD at
// 0x4bafa6..0x4bafb3, with the hero in the first, 0x4bafdf), the own record ([0x7681eb0], 0x4bafbc..0x4bafc2), the own
// inventory's grids (0x78a9bb0 and 0x78ab0b8, in the .bss), the 10 helpers of 0x7d335d0 (also in the .bss:
// HelperTable.h) and the plain globals (Session/RuntimeStates.h). Also what 0x550d10 leaves in the sets' object
// ([0x6eed3c], the static of 0x6e5930), which starts at zero and nobody clears again. main is its only owner and lends
// it: it is neither copied nor moved, so there is no other copy of the history. Contract:
// Client/docs/research/06-render-escenas-y-ui.md, "Los personajes de la lista".
namespace Client::Kernel
{
class IEffectSpawner;
class StepTime;

// 0x4c20a0 puts each list character in chars[place], with the place from 0 to 4.
inline constexpr std::size_t SelectionActorCount = 5;

// +0x68 and +0x6c..+0x74 of a shared model (0x5769ad8 + type · 0xe0): the scale and the position of the last object
// of that type that copied them. 0x4ec110 with Translate at 1 adds them to the bones it is passed, even if they belong
// to another object of the same type.
struct SharedModelPlacement
{
    float scale = 0.0f;
    glm::vec3 origin{};
    // BYTE +0xa0: published before the body; the actor's action can change afterwards.
    std::uint8_t action = 0;
};

// 0x6b88d4 (0.01f): with less alpha, 0x6001b0 leaves without copying anything to the model.
inline constexpr float PlayerModelAlpha = 0.01f;

class GAME_API WorldState
{
public:
    WorldState();
    ~WorldState();
    WorldState(const WorldState&) = delete;
    WorldState& operator=(const WorldState&) = delete;
    WorldState(WorldState&&) = delete;
    WorldState& operator=(WorldState&&) = delete;

    // The shared core, which the accessors below forward to.
    [[nodiscard]] Kernel::GameContext& Context();
    [[nodiscard]] const Kernel::GameContext& Context() const;
    [[nodiscard]] std::span<ActorState, ActorPoolSize> Actors();
    [[nodiscard]] std::span<const ActorState, ActorPoolSize> Actors() const;
    // The hero's actor, as GameContext::Hero reads it.
    [[nodiscard]] ActorState& Hero();
    [[nodiscard]] const ActorState& Hero() const;
    // The places and the cell layer of GameContext.
    [[nodiscard]] std::size_t HeroIndex() const;
    void SetHero(std::size_t index);
    [[nodiscard]] std::int32_t& HeroSlot();
    [[nodiscard]] const std::int32_t& HeroSlot() const;
    [[nodiscard]] std::int32_t& HeroCellLayer();
    [[nodiscard]] const std::int32_t& HeroCellLayer() const;
    [[nodiscard]] std::span<Actors::Drawing::CharacterCloth, ActorPoolSize> ActorCloths();
    [[nodiscard]] std::span<const Actors::Drawing::CharacterCloth, ActorPoolSize> ActorCloths() const;
    [[nodiscard]] OwnCharacterRecord& OwnCharacter();
    [[nodiscard]] const OwnCharacterRecord& OwnCharacter() const;
    [[nodiscard]] std::uint8_t& OwnRecordDepth();
    [[nodiscard]] const std::uint8_t& OwnRecordDepth() const;
    [[nodiscard]] std::array<std::uint8_t, 256>& SkillDepths();
    [[nodiscard]] const std::array<std::uint8_t, 256>& SkillDepths() const;
    [[nodiscard]] CursorItem& Cursor();
    [[nodiscard]] const CursorItem& Cursor() const;
    // What the F3 10 fills outside the equipment (06, "El F3 10, el inventario").
    [[nodiscard]] OwnInventory& Inventory();
    [[nodiscard]] const OwnInventory& Inventory() const;
    [[nodiscard]] Kernel::TextEncodings& Encodings();
    [[nodiscard]] const Kernel::TextEncodings& Encodings() const;
    // The modules' states the world holds, whole (Session/RuntimeStates.h): the composition root hands each module its
    // own.
    [[nodiscard]] Session::RuntimeStates& States();
    [[nodiscard]] const Session::RuntimeStates& States() const;
    // The states every module reads: the UI's, the mouse's, the panels', the dialogs', the chat input's, the old
    // windows', the HUD's, the five mouse selectors and the chosen NPC.
    [[nodiscard]] Ui::GameUiState& GameUi();
    [[nodiscard]] const Ui::GameUiState& GameUi() const;
    [[nodiscard]] MouseState& Mouse();
    [[nodiscard]] const MouseState& Mouse() const;
    [[nodiscard]] Ui::PanelState& Panels();
    [[nodiscard]] const Ui::PanelState& Panels() const;
    // The session's panel owners (Session::GamePanelSet registers them): which module answers each panel id.
    [[nodiscard]] Ui::PanelTable& PanelTable();
    [[nodiscard]] const Ui::PanelTable& PanelTable() const;
    [[nodiscard]] Ui::DialogState& Dialogs();
    [[nodiscard]] const Ui::DialogState& Dialogs() const;
    [[nodiscard]] Ui::DialogBoxState& DialogBox();
    [[nodiscard]] const Ui::DialogBoxState& DialogBox() const;
    [[nodiscard]] Ui::ChatInputState& ChatInput();
    [[nodiscard]] const Ui::ChatInputState& ChatInput() const;
    [[nodiscard]] Ui::OldWindowManager& OldWindows();
    [[nodiscard]] const Ui::OldWindowManager& OldWindows() const;
    [[nodiscard]] HudState& Hud();
    [[nodiscard]] const HudState& Hud() const;
    [[nodiscard]] std::array<std::int32_t, 5>& SelectedTargets();
    [[nodiscard]] const std::array<std::int32_t, 5>& SelectedTargets() const;
    [[nodiscard]] Kernel::ChosenNpc& ChosenNpc();
    [[nodiscard]] const Kernel::ChosenNpc& ChosenNpc() const;
    // The Kernel's states that several modules read: the scenes' and the sound's globals, the events', the
    // NPC windows' grids, the pets' stats, the characters' shared lists, the guild directory and the social states.
    [[nodiscard]] std::optional<std::string>& FatalDataMessage();
    [[nodiscard]] const std::optional<std::string>& FatalDataMessage() const;
    [[nodiscard]] WorldTextQueue& WorldTexts();
    [[nodiscard]] const WorldTextQueue& WorldTexts() const;
    [[nodiscard]] std::optional<Audio::SoundId>& LastSoundId();
    [[nodiscard]] const std::optional<Audio::SoundId>& LastSoundId() const;
    [[nodiscard]] std::int32_t& ObjectSelectionCount();
    [[nodiscard]] const std::int32_t& ObjectSelectionCount() const;
    [[nodiscard]] CrywolfGlobals& Crywolf();
    [[nodiscard]] const CrywolfGlobals& Crywolf() const;
    [[nodiscard]] Kernel::CameraTour& CameraTour();
    [[nodiscard]] const Kernel::CameraTour& CameraTour() const;
    [[nodiscard]] Kernel::ObjectCollapse& ObjectCollapse();
    [[nodiscard]] const Kernel::ObjectCollapse& ObjectCollapse() const;
    [[nodiscard]] bool& SerialEntry();
    [[nodiscard]] const bool& SerialEntry() const;
    [[nodiscard]] CastleSiegeFlags& CastleFlags();
    [[nodiscard]] const CastleSiegeFlags& CastleFlags() const;
    [[nodiscard]] Kernel::GuildBattle& GuildBattle();
    [[nodiscard]] const Kernel::GuildBattle& GuildBattle() const;
    [[nodiscard]] Kernel::NpcGrids& NpcGrids();
    [[nodiscard]] const Kernel::NpcGrids& NpcGrids() const;
    [[nodiscard]] Kernel::WarehouseLock& WarehouseLock();
    [[nodiscard]] const Kernel::WarehouseLock& WarehouseLock() const;
    [[nodiscard]] bool& DrawingEnabled();
    [[nodiscard]] const bool& DrawingEnabled() const;
    [[nodiscard]] std::optional<SceneId>& OrderedScene();
    [[nodiscard]] const std::optional<SceneId>& OrderedScene() const;
    [[nodiscard]] std::uint8_t& LoadingOnceFlag();
    [[nodiscard]] const std::uint8_t& LoadingOnceFlag() const;
    [[nodiscard]] std::array<Kernel::PetStats, PetStatsCount>& PetStats();
    [[nodiscard]] const std::array<Kernel::PetStats, PetStatsCount>& PetStats() const;
    [[nodiscard]] Kernel::PetTooltipQuery& PetTooltipQuery();
    [[nodiscard]] const Kernel::PetTooltipQuery& PetTooltipQuery() const;
    [[nodiscard]] std::int32_t& LastAttacker();
    [[nodiscard]] const std::int32_t& LastAttacker() const;
    [[nodiscard]] std::uint32_t& LastShotSkill();
    [[nodiscard]] const std::uint32_t& LastShotSkill() const;
    [[nodiscard]] ModelSoundTable& ModelSounds();
    [[nodiscard]] const ModelSoundTable& ModelSounds() const;
    [[nodiscard]] std::deque<QueuedHealthBar>& HealthBars();
    [[nodiscard]] const std::deque<QueuedHealthBar>& HealthBars() const;
    [[nodiscard]] std::vector<NamedBone>& NamedBones();
    [[nodiscard]] const std::vector<NamedBone>& NamedBones() const;
    [[nodiscard]] Audio::IPlayback*& AudioPlayback();
    [[nodiscard]] Audio::IPlayback* const& AudioPlayback() const;
    [[nodiscard]] ISoundRequests*& SoundRequests();
    [[nodiscard]] ISoundRequests* const& SoundRequests() const;
    [[nodiscard]] Audio::MusicPlayer& Music();
    [[nodiscard]] const Audio::MusicPlayer& Music() const;
    [[nodiscard]] Kernel::GuildDirectory& GuildDirectory();
    [[nodiscard]] const Kernel::GuildDirectory& GuildDirectory() const;
    [[nodiscard]] std::optional<Scan505820>& FullSetScan();
    [[nodiscard]] const std::optional<Scan505820>& FullSetScan() const;
    [[nodiscard]] PartyState& Party();
    [[nodiscard]] const PartyState& Party() const;
    [[nodiscard]] TradeState& Trade();
    [[nodiscard]] const TradeState& Trade() const;
    [[nodiscard]] DuelState& Duel();
    [[nodiscard]] const DuelState& Duel() const;
    [[nodiscard]] PersonalShopState& PersonalShop();
    [[nodiscard]] const PersonalShopState& PersonalShop() const;
    // 0x41ed10 and the stop and volume requests, through the runtime's sound port.
    void RequestSound(Audio::SoundId id, std::optional<glm::vec3> origin = std::nullopt, bool loop = false);
    void StopSound(Audio::SoundId id, bool rewind);
    void SetSoundVolume(std::uint8_t level);
    // What the last map load (0x61a560) left on the CPU.
    [[nodiscard]] WorldMap& Map();
    [[nodiscard]] const WorldMap& Map() const;
    [[nodiscard]] Maps::MapId& CurrentMap();
    [[nodiscard]] const Maps::MapId& CurrentMap() const;
    [[nodiscard]] Player::ItemSetState& ItemSets();
    [[nodiscard]] const Player::ItemSetState& ItemSets() const;
    // The game's helpers (0x7d335d0): each rider's dark horse.
    [[nodiscard]] HelperTable& Helpers();
    [[nodiscard]] const HelperTable& Helpers() const;
    // 0x743a198 and its wind: one pool for the login, the selection and the game, on the heap because of its size.
    [[nodiscard]] Particles::Particles& Particles();
    [[nodiscard]] const Particles::Particles& Particles() const;
    [[nodiscard]] Actors::PlayerActionSpeeds& ActionSpeeds();
    [[nodiscard]] const Actors::PlayerActionSpeeds& ActionSpeeds() const;
    // 0x7d3a0d0 and 0x7d3a0d4, Fenrir's speed: one for all characters.
    [[nodiscard]] Actors::MovementSpeedSharedState& MovementSpeed();
    [[nodiscard]] const Actors::MovementSpeedSharedState& MovementSpeed() const;
    // The items' floor angles, glow pulse and set selections, which every drawing of an item reads and writes.
    [[nodiscard]] Actors::Drawing::GameItemRenderState& ItemRender();
    [[nodiscard]] const Actors::Drawing::GameItemRenderState& ItemRender() const;
    [[nodiscard]] Fauna::FaunaState& Fauna();
    [[nodiscard]] const Fauna::FaunaState& Fauna() const;
    [[nodiscard]] PoseBuffer& PoseCarry();
    [[nodiscard]] const PoseBuffer& PoseCarry() const;
    [[nodiscard]] Kernel::GameDrawTailState& DrawTail();
    [[nodiscard]] const Kernel::GameDrawTailState& DrawTail() const;
    // The composition root lends its Joints::EffectSpawner.
    void LendEffectSpawner(const IEffectSpawner& spawner);
    // The app lends the time base of its steps (ADR 0030); until then, the original's 25 steps.
    void LendStepTime(const StepTime& time);
    [[nodiscard]] const StepTime& Time() const;
    // 0x530860 into `joints`, or into DrawTail's. Without the lent creation, an error before reading the request or the
    // RNG.
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    CreateJoint(std::span<JointState> joints, const JointRequest& request, Crt::CrtRandom& random,
                JointOwnerKind ownerKind = JointOwnerKind::ByType) const;
    [[nodiscard]] Core::Expected<std::optional<std::size_t>, std::string>
    CreateJoint(const JointRequest& request, Crt::CrtRandom& random,
                JointOwnerKind ownerKind = JointOwnerKind::ByType) const;
    [[nodiscard]] Weather::Leaves& Leaves();
    [[nodiscard]] const Weather::Leaves& Leaves() const;
    // Player.bmd (0x20a), shared by all players: each one's step (0x505ec6) and its body's pose (0x6001b0, with alpha
    // from 0.01) copy it, in the game, the login and the selection. The raven reads it in the safe zone (0x4178d2 and
    // 0x4179a5), before its owner's 0x505ec6 (Q-C412). It starts at zero: before the first copy, MuRet adds nothing.
    [[nodiscard]] SharedModelPlacement& PlayerModel();
    [[nodiscard]] const SharedModelPlacement& PlayerModel() const;
    // What 0x505ec6 and 0x6001b0 copy from `actor` if it is a 0x20a; with another type, to another model.
    void PlacePlayerModel(const ActorState& actor);
    // The same with origin `origin`: 0x6001b0's in 0x50ba30 is the position before Blood Castle's shadow floor
    // (0x600247..0x600256 runs at 0x50bbf7, before 0x50bcaf).
    void PlacePlayerModel(const ActorState& actor, const glm::vec3& origin);
    // What 0x60cf70 copies from `actor` to the 0x20b (Player\Shadow01) when 0x50ba30 draws its shadow (0x50bcec): the
    // scale (+0x68, 0x60cff1) and the origin (+0x6c, 0x60d009); the action (+0xa0) stays as it was. Joint 0x632/0 and
    // /1 read it on reaching the ground (0x53c1eb).
    void PlaceShadowModel(const ActorState& actor);
    // 0x505ec6 and 0x4ec110: copies the scale and the origin to its type's shared model (the 0x20a, to PlayerModel).
    void PlaceModel(const ActorState& actor);
    void PlaceModel(Tables::ModelSlot type, const SharedModelPlacement& placement);
    // The scale and the position model `type` holds (0x5769ad8 + type · 0xe0, +0x68 and +0x6c). Zero until the first
    // copy, like Player.bmd's. 0x4ec110 publishes it when it draws the body in a frame of the original (P-C241 g).
    [[nodiscard]] SharedModelPlacement ModelPlacement(Tables::ModelSlot type) const;

    // What the selection does when it goes to scene 3 with `chosen` (06, "La lógica" and "La entrada al mundo", step
    // 1; the three paths: Enter 0x6343e2..0x634470, double click 0x634546..0x634638 and 0x633c10's button, up to
    // 0x633f05): it opens the own record, copies the level, the class, the skin and the name into it, closes it with
    // its 3,848 rand() calls of `random` if no access is left (0x40f370 or 0x40b4d0) and clears loadingOnceFlag. The
    // scene frees its own with 0x61cc50: the objects, the pools and the actors right after this
    // (Session::ReleaseTheFrontEndWorld), the textures and the models in its Leave.
    void PrepareSelectedActor(const Protocol::FrontEnd::CharacterEntry& chosen, Crt::CrtRandom& random);

private:
    Kernel::GameContext m_context;
    // The modules' cloths, sets, particles, speeds, fauna and leaves, which Session defines and builds
    // (Session/HeldModules.cpp): on the heap, for the same reason as the actor pool (GameContext.h).
    std::unique_ptr<Session::WorldStates> m_modules;
    HelperTable m_helpers{};
    PoseBuffer m_poseCarry;
    std::unique_ptr<Kernel::GameDrawTailState> m_drawTail = std::make_unique<Kernel::GameDrawTailState>();
    const IEffectSpawner* m_effectSpawner = nullptr;
    const StepTime* m_time = nullptr;
    SharedModelPlacement m_playerModel;
    std::map<Tables::ModelSlot, SharedModelPlacement> m_modelPlacements;
};
} // namespace Client::Kernel
