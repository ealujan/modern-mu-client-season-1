#include "Scenes/CharacterSelectScene.h"
#include "Session/MapLoad.h"
#include "Models/IModelLibrary.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Kernel/PoseBuffer.h"
#include "Math/HalfLifeMath.h"
#include "Audio/SoundId.h"
#include "Sound/SoundIds.h"
#include "Chat/ChatRuntime.h"
#include "Tables/ModelSlot.h"
#include "Ui/GameUiState.h"
#include <span>

#include "Session/ModuleStates.h"
#include "Session/ServerSession.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Tables/PlayerModels.h"
#include "Data/Textures/TextureSet.h"
#include "Kernel/CharacterAppearance.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Maps/MapId.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/Session/Logout.h"
#include "Render/Frame/SceneWorld.h"
#include "Models/Animation.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Models/ModelTextureSlots.h"
#include "Models/Pose.h"
#include "Models/RayPicking.h"
#include "Models/Skeleton.h"
#include "Render/OriginalQuad.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Actors/CharacterAnimation.h"
#include "Actors/ActorAppearance.h"
#include "Actors/ActorConstruction.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorsState.h"
#include "Actors/CharacterStep.h"
#include "Pets/DarkSpirit.h"
#include "Pets/HelperTable.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "FrontEnd/CharacterSlots.h"
#include "FrontEnd/CreatePreview.h"
#include "Assets/FaunaModels.h"
#include "Assets/GameModels.h"
#include "Assets/ModelTextureTable.h"
#include "Kernel/GameProjection.h"
#include "Actors/FullSetScan.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Tables/GameData.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Chat/GameMessages.h"
#include "Ui/ChatInput.h"
#include "Kernel/WorldEntryResources.h"
#include "Ui/PanelRegistry.h"
#include "Actors/Drawing/ItemDrawResources.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Session/ItemCreators.h"
#include "Camera/SceneCameras.h"
#include "FrontEnd/SelectionWorld.h"
#include "FrontEnd/SelectionInventory.h"
#include "Ui/MessageArea.h"
#include "Camera/GameCamera.h"
#include "Terrain/TerrainCulling.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/FrameScript.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Assets/SceneTextures.h"
#include "Render/ReferenceScreen.h"
#include "FrontEnd/SceneWorlds.h"
#include "FrontEnd/SelectionState.h"
#include "Social/SocialEvents.h"
#include "Camera/TerrainPolygonFrame.h"
#include "Assets/TextureSets.h"
#include "Session/RuntimeStates.h"
#include "Joints/JointPace.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Terrain/DynamicWorldLight.h"
#include "Data/Terrain/TerrainLight.h"
#include "Kernel/CharacterClass.h"
#include "Particles/Particles.h"
#include "Particles/SelectionParticleKernels.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"
#include "FrontEnd/CharacterBalloons.h"
#include "FrontEnd/SelectionDrawing.h"
#include "FrontEnd/SelectionViews.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/DeleteChecks.h"
#include "FrontEnd/EscapeDrawing.h"
#include "FrontEnd/EscapeWindow.h"
#include "Ui/GameCursor.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/NameChecks.h"
#include "Ui/NewUi.h"
#include "Ui/NoticeDrawing.h"
#include "Ui/Notices.h"
#include "Gui/WorldOptions.h"
#include "Ui/PanelRegistry.h"
#include "FrontEnd/SelectionBar.h"
#include "Ui/Widget.h"
#include "Tables/TextIndex.h"
#include "Tables/PlayerActions.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int4.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <ratio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Scenes
{
namespace
{

constexpr Audio::SoundId ButtonClickSound = Sound::ButtonClickSound;

// 0x4f2250 picks it by the pet, the wings and the weapon; the trace's is 3, with a one-handed weapon. The others are
// unread (P-C14 c): until then, 3.
constexpr Tables::PlayerAction StandingAction = Tables::OneHandedStandAction;

// 0x50ba30's light in scene 4: 0.4, and 0.5 for the "hero" (DAT_0743a170: 0x50d219), plus the +0xf4 that 0x634680
// sets, 1 for the chosen one. The hero is object 0, slot 0's, until the first world entry; after an F1 02 with 1, the
// slot the game drew (Q-C213).
constexpr float CharacterLight = 0.4f;
// The selection's DAT_006d5dc8: 0x729 and 0x6f1/2 look at it.
constexpr std::int32_t SelectionSceneId = 4;
constexpr float HeroLight = 0.5f;
constexpr float ChosenExtraLight = 1.0f;
// --auto-enter waits this many steps after the list arrives (the spike's 120, two seconds at 60 steps per second).
constexpr int AutoEnterWaitSteps = 120;

// The texts 0x622c70 looks for in a new one's name.
constexpr std::size_t OperationText = Tables::Texts::OperationText;
constexpr std::size_t ServerText = Tables::Texts::ServerNameText;
// 0x63420a: the message format with the list's two pkt[5] numbers.
constexpr std::size_t AccountNoticeText = 1240;

// The flags bit (+0x1d8) with which the bar's build shows texts 436 and 437.
constexpr std::uint8_t BlockedAccountFlag = 0x10;

// 0x5bb8d0 in the selection: 640, without the game windows (06 § El trapecio completo).
constexpr std::int32_t SelectionWorldWidth = Render::ReferenceWidth;

// Whether the entry is the same one that gave the character: a create on an occupied slot overwrites it.
bool SameEntry(const Protocol::FrontEnd::CharacterEntry& one, const Protocol::FrontEnd::CharacterEntry& other)
{
    return one.slot == other.slot && one.name == other.name && one.classByte == other.classByte &&
           one.equipment == other.equipment && one.withoutEquipment == other.withoutEquipment;
}

// What 0x634680 passes 0x5fbb00 (0x634736..0x63475c) and what 0x5fb570 reads from the globals: scene 4, the current
// world (0x6c9dd0, the 54), the selection's fixed point, the camera yaw (unused in the 54: it turns 45°), the
// published hero as the map 30 selector (only in scene 5) and 0x5bb8d0's width, 640 without the game windows (08
// P-C41 e). Map 6 does not reach the selection.
Terrain::TerrainPolygonInput SelectionPolygonInput(const Camera::GameCameraInput& input, const Render::Camera3D& camera)
{
    Terrain::TerrainPolygonInput polygon;
    polygon.scene = static_cast<std::int32_t>(Terrain::CullingScene::CharacterSelect);
    polygon.map = Maps::MapId{input.map};
    polygon.translation = Camera::SelectionCullingPoint;
    polygon.objectPosition = glm::vec2(input.hero.x, input.hero.y);
    polygon.cameraYaw = camera.angles.z;
    polygon.worldWidth = SelectionWorldWidth;
    return polygon;
}

// The two backgrounds, 0x621b60(0x717, 0, 25, 320, 320, …) and 0x718 at x 320, scaled from 640 × 480.
Render::OriginalQuad Background(std::uint16_t slot, float x)
{
    return Render::ScaledQuad(Render::TextureSlot{slot}, x, 25.0f, 320.0f, 320.0f);
}

FrontEnd::SelectionWorldStates SelectionWorldStatesOf(Kernel::WorldState& world)
{
    Session::RuntimeStates& runtime = world.States();
    return {.objects = runtime.worldObjects, .events = runtime.events};
}
} // namespace

CharacterSelectScene::CharacterSelectScene(const SceneContext& context, const Tables::GameData& data,
                                           const Models::IModelLibrary& models, Session::ServerSession* session,
                                           const Models::ModelTextureSlots* gameSlots)
    : m_context(context), m_stepHooks(context.states != nullptr ? &context.states->monsters : nullptr),
      m_characterDrawHooks(context.states != nullptr ? &context.states->monsters : nullptr),
      m_texts(data.text ? &*data.text : nullptr), m_items(data.items ? &data.items->table : nullptr), m_models(models),
      m_session(session), m_textures(context.textures, Assets::SelectionTextureSet),
      m_windowTextures(context.textures, Assets::WindowTextureSet), m_world(context.textures, context.log),
      m_notice([this](Render::TextureSlot slot) { return m_windowTextures.BufferSize(slot); }, m_texts),
      m_bar([this](Render::TextureSlot slot) { return m_textures.BufferSize(slot); }, m_texts),
      m_balloons([this](Render::TextureSlot slot) { return m_textures.BufferSize(slot); }, m_texts),
      m_nameFilters{.filterName = data.filterName,
                    .filter = data.filter,
                    .operation = Ui::TextAt(m_texts, OperationText).value_or(std::string_view{}),
                    .server = Ui::TextAt(m_texts, ServerText).value_or(std::string_view{})},
      m_create([this](Render::TextureSlot slot) { return BufferSize(slot); }, m_texts),
      m_escape([this](Render::TextureSlot slot) { return m_windowTextures.BufferSize(slot); }, m_texts),
      m_options(context.gui, context.settings, context.log), m_gameSlots(gameSlots)
{
}

CharacterSelectScene::CharacterSelectScene(const SceneContext& context, const Tables::GameData& data,
                                           Assets::GameModels& models, Session::ServerSession* session)
    : CharacterSelectScene(context, data, models, session, &models.TextureSlots())
{
}

CharacterSelectScene::CharacterSelectScene(const SceneContext& context, const Tables::GameData& data,
                                           Assets::GameModels& models, Session::ServerSession* session,
                                           const Models::ModelTextureSlots* gameSlots)
    : CharacterSelectScene(context, data, static_cast<const Models::IModelLibrary&>(models), session, gameSlots)
{
    m_startupModels = &models;
}

Assets::TextureBufferSize CharacterSelectScene::BufferSize(Render::TextureSlot slot) const
{
    const bool inTheWindows =
        std::ranges::any_of(Assets::WindowTextureSet,
                            [slot](const Data::Textures::TextureSetEntry& entry) { return entry.slot == slot.value; });
    return inTheWindows ? m_windowTextures.BufferSize(slot) : m_textures.BufferSize(slot);
}

Camera::GameCamera& CharacterSelectScene::CameraState()
{
    return m_context.camera != nullptr ? *m_context.camera : m_localCamera;
}

Camera::GameCameraInput& CharacterSelectScene::CameraInputState()
{
    return m_context.cameraInput != nullptr ? *m_context.cameraInput : m_localCameraInput;
}

FrontEnd::CreatePreview& CharacterSelectScene::Preview()
{
    return m_context.selection != nullptr ? m_context.selection->PreviewActor() : m_preview;
}

const FrontEnd::CreatePreview& CharacterSelectScene::Preview() const
{
    return m_context.selection != nullptr ? m_context.selection->PreviewActor() : m_preview;
}

Core::Expected<void, std::string> CharacterSelectScene::LoadTheSceneData()
{
    if (auto loaded = m_textures.Load(m_context.dataRoot); !loaded.HasValue())
    {
        return loaded;
    }
    if (auto loaded = m_windowTextures.Load(m_context.dataRoot); !loaded.HasValue())
    {
        return loaded;
    }
    // A missing NewFace texture closes the original (0x60d5f0 with its fifth argument at 1).
    const auto startupTexture =
        m_startupModels != nullptr ? m_startupModels->TakeStartupSelectionTexture(m_context.textures) : std::nullopt;
    return m_selectionModels.Load(m_context.dataRoot, m_context.textures, m_context.log, m_gameSlots, startupTexture);
}

void CharacterSelectScene::BuildTheUi()
{
    // 0x65f4b0 (CL8, milestone 8): the notice, the Esc one, the options, the bar and the create one, each at the head.
    // The original builds it with the list (0x633f20), and until then keeps the login's UI, of which only the notice
    // opens here; the bar opens with the list (StepTheScene; Q-C495). The options are built again (0x644120) with the
    // globals (0x6446e0).
    m_notice.Close();
    m_create.Close();
    m_bar.Close();
    // The login's UI releases the balloons (0x65f300 → 0x63ce50) and they are built with the list (0x65f4b0).
    m_balloons.Release();
    m_escape.Arm(Ui::NewUiMode::Selection);
    m_options.Close();
    const std::array<Ui::NewUiWindow*, 4> uiWindows{&m_notice, &m_escape, &m_bar, &m_create};
    m_ui.Build(Ui::NewUiMode::Selection, uiWindows);
    m_openedTheBar = false;
}

Core::Expected<void, std::string> CharacterSelectScene::Enter()
{
    m_previewCamera = FrontEnd::PreviewCamera();
    m_steps = 0;
    m_mouseClock = {};
    m_charactersPrepared = false;
    CameraInputState().scene = Terrain::CullingScene::CharacterSelect;
    if (m_context.selection != nullptr)
    {
        // From the login, the reset comes before the only RequestCharacterList at the end of Enter. On returning, F1/02
        // already did it: an F3/00 from the same Poll may have built the new list.
        if (m_session == nullptr || m_session->State() == FrontEnd::SessionState::LoggedIn)
            m_context.selection->BeginSelection();
        else
            m_context.selection->SetScene(Terrain::CullingScene::CharacterSelect);
    }
    if (auto loaded = LoadTheSceneData(); !loaded.HasValue())
    {
        return loaded;
    }
    // 0x633f20 → 0x65f4b0 → 0x63d1a0 → 0x63d7c0 → 0x63e3e0, on entering: the preview with the window's class (the Dark
    // Knight) and action 1.
    if (m_context.world == nullptr || m_context.cloth == nullptr || m_context.selection == nullptr)
    {
        FrontEnd::ChoosePreviewClass(Preview(), m_create.ChosenClass(), m_selectionModels);
    }
    BuildTheUi();
    // The F3 00 of the entry from the login (0x634dce). After an F1 02 with 1 the session already sent it (0x4c3653)
    // and waits for the list: no other is asked for.
    if (m_session != nullptr && m_session->State() == FrontEnd::SessionState::LoggedIn)
    {
        m_session->RequestCharacterList();
    }
    return {};
}

bool CharacterSelectScene::WaitingForTheList() const
{
    if (m_session == nullptr)
    {
        return false;
    }
    // 0x6342cb and 0x63469c compare [0x57678c0] with 0x33, the list's: what an F1 03, 04, 05 or 12 left there sleeps
    // the selection with its list (0x0b..0x0d) or wakes it without one (0x3e..0x47).
    if (const std::optional<std::uint8_t> reply = m_session->AccountReplyState())
    {
        return *reply < FrontEnd::SelectionAwakeState;
    }
    return !m_session->Characters().has_value() ||
           (m_context.selection != nullptr && !m_context.selection->HasReceivedList());
}

CharacterSelectScene::Character
CharacterSelectScene::MakeCharacter(const Protocol::FrontEnd::CharacterEntry& entry) const
{
    Character character;
    character.slot = entry.slot;
    if (m_context.selection != nullptr)
    {
        character.revision = m_context.selection->Slots()[entry.slot].revision;
    }
    character.entry = entry;
    const std::uint8_t characterClass = Protocol::FrontEnd::CharacterClassOf(entry.classByte);
    // The one the create reply built comes without equipment (0x517270 without 0x5139f0, Q-C103).
    character.appearance = entry.withoutEquipment ? Kernel::ClassAppearance(characterClass, 0)
                                                  : Kernel::AppearanceOf(characterClass, 0, entry.equipment);
    if (const Models::Skeleton* skeleton = m_models.SkeletonOf(Tables::PlayerSkeletonModelId))
    {
        Models::SetAction(character.animation.body, *skeleton, StandingAction);
    }
    return character;
}

void CharacterSelectScene::SyncTheCharacters()
{
    if (m_session == nullptr || !m_session->Characters())
    {
        return;
    }
    const std::vector<Protocol::FrontEnd::CharacterEntry>& entries = m_session->Characters()->characters;
    bool changed = !m_tookTheList || entries.size() != m_characters.size();
    std::vector<Character> synced;
    synced.reserve(entries.size());
    for (const Protocol::FrontEnd::CharacterEntry& entry : entries)
    {
        const FrontEnd::SelectionState* selection = m_context.selection;
        const auto same =
            std::ranges::find_if(m_characters,
                                 [&entry, selection](const Character& character)
                                 {
                                     return selection != nullptr
                                                ? character.slot == entry.slot &&
                                                      character.revision == selection->Slots()[entry.slot].revision
                                                : SameEntry(character.entry, entry);
                                 });
        if (same != m_characters.end())
        {
            synced.push_back(std::move(*same));
            continue;
        }
        synced.push_back(MakeCharacter(entry));
        changed = true;
    }
    // 0x634680 walks the pool's five records by index, not in the packet's order.
    std::ranges::sort(synced, {}, &Character::slot);
    m_characters = std::move(synced);
    if (!m_tookTheList)
    {
        m_tookTheList = true;
        // 0x63e820, once: some character of the five slots with flags bit 0x10.
        m_bar.SetBlockedAccount(std::ranges::any_of(entries, [](const Protocol::FrontEnd::CharacterEntry& entry)
                                                    { return (entry.flags & BlockedAccountFlag) != 0; }));
        // 0x4c20a0 → 0x622b20 → 0x63d7c0: classes 0 to pkt[4].
        m_create.EnableClasses(m_session->Characters()->creatableClasses);
        m_context.log.Info("la selección tiene {} personajes", m_characters.size());
    }
    else if (changed)
    {
        m_context.log.Info("la selección tiene ahora {} personajes", m_characters.size());
    }
}

bool CharacterSelectScene::ConstructThePreview(const Terrain::WorldTerrain& terrain)
{
    const Actors::ActorConstructionContext construction{.terrain = terrain,
                                                        .map = m_context.world->CurrentMap(),
                                                        .scene = Terrain::CullingScene::CharacterSelect,
                                                        .fixedHeight = CameraState().fixedHeight};
    constexpr std::uint8_t DefaultPreviewClass = Kernel::ClassNumberOf(Kernel::CharacterClass::DarkKnight);
    constexpr Tables::ModelSlot DefaultPreviewModel{FrontEnd::FirstNewFaceModel + DefaultPreviewClass};
    auto first = Actors::ConstructActor(Preview(), DefaultPreviewModel, {}, construction, *m_context.cloth);
    if (!first.HasValue())
    {
        m_failure = first.Error();
        return false;
    }
    Preview().characterClass = DefaultPreviewClass;
    Preview().kind = 0;
    auto window =
        FrontEnd::RebuildPreview(Preview(), m_create.ChosenClass(), m_selectionModels, construction, *m_context.cloth);
    if (!window.HasValue())
    {
        m_failure = window.Error();
        return false;
    }
    return true;
}

bool CharacterSelectScene::CloseTheSiegeWeapons()
{
    // 0x5bc0e5..0x5bc102: first it closes 0x400000, then 0x800000, with aux0; the trade is emptied only afterwards.
    // Both windows share mode 1/2 and their close sends the 31 before lowering that mode (0x657ba7/0x657dc1).
    Ui::PanelRegistry panels(*m_context.world, m_context.cloth->random);
    for (const auto id : {Ui::SiegeWeaponPanel, Ui::SecondSiegeWeaponPanel})
    {
        auto closed = panels.Close(id, false);
        if (!closed.HasValue())
        {
            m_failure = std::move(closed).Error();
            return false;
        }
    }
    return true;
}

bool CharacterSelectScene::OpenTheChat()
{
    // 0x634199..0x634227: the dialog fields off (0x77f3b68 the guild registration one, 0x77f3b69 the panels one and
    // 0x77f3b6a the zen mode, CL9 milestone 8), the chat field open (0x6c8e68), the 120 entries empty and, if either of
    // the list's two pkt[5] numbers (0x5767958 and 0x576795c, 0x4c20a0) is not 0, 1240 with them, as system and without
    // a name (nobody writes the name at 0x7d3a17c). Emptying the fields (0x553570) belongs to the chat input.
    Session::RuntimeStates& runtime = m_context.world->States();
    m_context.world->ChatInput().dialogFieldOn = false;
    m_context.world->ChatInput().otherInput = false;
    m_context.world->ChatInput().moneyField = 0;
    m_context.world->GameUi().chatOpen = true;
    if (auto emptied = Chat::AddTheEmptyMessages(*m_context.world, runtime.chat, m_context.textMeasure);
        !emptied.HasValue())
    {
        m_failure = emptied.Error();
        return false;
    }
    if (auto noticed = AddTheAccountNotice(); !noticed.HasValue())
    {
        m_failure = noticed.Error();
        return false;
    }
    return true;
}

bool CharacterSelectScene::PrepareTheCharacters()
{
    if (m_charactersPrepared)
    {
        return true;
    }
    if (m_context.world == nullptr || m_context.cloth == nullptr || m_context.selection == nullptr)
    {
        m_charactersPrepared = true;
        return true;
    }
    const auto* terrain = m_context.selection->Terrain();
    if (terrain == nullptr)
    {
        m_failure = "0x633f65: falta el terreno 54 del constructor de la vista previa";
        return false;
    }
    if (!ConstructThePreview(*terrain))
    {
        return false;
    }
    // 0x633f91: emptying before the partial reset; not the F3/10 one, which touches other fields and grids.
    FrontEnd::ClearSelectionInventory(*m_context.world, m_context.world->States().chaosMix, m_context.cloth->random);
    if (!CloseTheSiegeWeapons())
    {
        return false;
    }
    // 0x5bc107..0x5bc13f: then it empties the trade.
    Social::ClearTheTradeForSelection(m_context.world->Trade());
    // 0x634049..0x634177: the partial reset, with the close of 0x4fc450's same record.
    const Models::LogicalAccess access(m_context.world->OwnRecordDepth(), m_context.cloth->random,
                                       Models::OwnRecordCloseRandoms);
    m_context.world->OwnCharacter().ResetForSelection();
    m_charactersPrepared = true;
    if (!OpenTheChat())
    {
        return false;
    }
    // 0x634271..0x6342a0: the commands window ([0x6e592c]) closed and without a command.
    Ui::ResetTheCommands(m_context.world->Panels().delegated);
    return true;
}

Core::Expected<void, std::string> CharacterSelectScene::AddTheAccountNotice()
{
    if (m_session == nullptr || !m_session->Characters() || m_context.textMeasure == nullptr)
        return {};
    const std::uint8_t numbers = m_session->Characters()->notice;
    const unsigned general = numbers & 0xfu;
    const unsigned gladiator = static_cast<unsigned>(numbers >> 4);
    if (general == 0 && gladiator == 0)
        return {};
    const std::string first = std::to_string(general);
    const std::string second = std::to_string(gladiator);
    const std::array<std::string_view, 2> arguments{first, second};
    // The original uses the text as the sprintf format (Q-C61): MuRet puts the two numbers in their marks.
    const std::string text =
        Ui::PlaceArguments(Ui::TextAt(m_texts, AccountNoticeText).value_or(std::string_view{}), arguments);
    return Chat::AddGameMessage(*m_context.world, m_context.world->States().chat, *m_context.textMeasure, m_screen, {},
                                text, Ui::SystemMessage);
}

const Terrain::WorldTerrain* CharacterSelectScene::StepTerrain() const
{
    if (m_context.selection != nullptr && m_context.selection->Terrain() != nullptr)
        return m_context.selection->Terrain();
    return m_context.states != nullptr ? &m_context.states->terrain.current : nullptr;
}

Actors::CharacterStepContext CharacterSelectScene::CharacterContext()
{
    const float clock =
        m_context.clock != nullptr
            ? static_cast<float>(std::chrono::duration<double, std::milli>(m_context.clock->Now()).count())
            : 0.0f;
    return {.world = *m_context.world,
            .random = m_context.cloth->random,
            .scene = Kernel::SceneId::CharacterSelect,
            .playerSkeleton = m_models.SkeletonOf(Tables::PlayerSkeletonModelId),
            .items = m_items,
            .terrain = StepTerrain(),
            .darkSpiritSkeleton = m_models.SkeletonOf(Tables::ModelIdOf(Pets::DarkSpiritModel)),
            .particles = &m_context.world->Particles(),
            .worldClock = clock,
            .stepCounter = m_context.cloth,
            .newFaceSkeleton = m_selectionModels.SkeletonOf(Models::ModelId{Preview().type}),
            .soundRequest = [this](Audio::SoundId sound) { m_context.world->RequestSound(sound); },
            .soundAt = [this](Audio::SoundId sound, const glm::vec3& origin)
            { m_context.world->RequestSound(sound, origin); },
            .groundMarks = m_context.states != nullptr ? &m_context.states->terrain.groundMarks : nullptr,
            .trapezoid = m_context.states != nullptr ? &m_context.states->camera.trapezoid : nullptr,
            .dynamicLighting =
                m_context.states != nullptr ? &m_context.states->terrain.dynamicLight.Lighting() : nullptr,
            .faunaModels = m_context.states != nullptr ? &m_context.states->assets.fauna : nullptr,
            .reportedCell = m_context.states != nullptr ? &m_context.states->actors.reportedCell : nullptr,
            .hooks = &m_stepHooks,
            .effectSpawner = &m_effectSpawner};
}

// Q-C70: in the selection, an FD_CLOSE opens notice 0x70, as in the login, once. MuRet also opens it without a reply
// (NoReply), like the login (Q-C69).
bool CharacterSelectScene::ShowTheFailure()
{
    if (m_failureShown || m_session == nullptr || m_session->State() != FrontEnd::SessionState::Failed)
    {
        return false;
    }
    m_failureShown = true;
    m_context.log.Info("la sesión falló en la selección: se abre el aviso {:#04x}",
                       static_cast<int>(Ui::ConnectFailedNotice));
    OpenNotice(Ui::ConnectFailedNotice);
    return true;
}

bool CharacterSelectScene::TakeTheCreationResult()
{
    if (!m_waitingForTheCreation || m_session == nullptr ||
        m_session->State() == FrontEnd::SessionState::WaitingCreateResult)
    {
        return false;
    }
    m_waitingForTheCreation = false;
    const std::optional<std::uint8_t> result = m_session->CreateResult();
    // 0x4c23d2: with the created one, the balloons again (0x63cfb0), even if the session has dropped.
    if (result && !Ui::NoticeOfCreateResult(*result))
    {
        UpdateTheBalloons();
    }
    if (!result || m_failureShown)
    {
        return false;
    }
    const std::optional<Ui::NoticeId> notice = Ui::NoticeOfCreateResult(*result);
    if (!notice)
    {
        // Created: 0x65f6c0(+0x8) closes 0x5d; the new one is already in the list.
        if (m_notice.Notice() == Ui::PleaseWaitNotice)
        {
            m_ui.Close(m_notice);
        }
        return false;
    }
    // The window before the notice, which stays on top (0x6431b0), with the field empty.
    OpenTheCreateWindow();
    OpenNotice(*notice);
    return true;
}

void CharacterSelectScene::StepTheCreateWindow(const Input::InputState& input, Ui::NewUiTurn turn)
{
    if (m_create.Step(input, WindowCanvas().area, turn) == FrontEnd::CreateWindowEvent::Submitted)
    {
        SubmitTheCreation();
    }
    // At the end of 0x63d880, the logic (with the focus): the preview of the class that stayed, and its advance
    // (0x63e430).
    if (turn.logic)
    {
        StepThePreview();
    }
}

void CharacterSelectScene::OpenTheCreateWindow()
{
    m_create.Open();
    m_ui.Raise(m_create);
}

void CharacterSelectScene::OpenNotice(Ui::NoticeId notice, std::string_view argument)
{
    m_notice.Open(notice, argument);
    m_ui.Raise(m_notice);
}

void CharacterSelectScene::OpenTheEscapeWindow()
{
    m_escape.Open();
    m_ui.Raise(m_escape);
}

void CharacterSelectScene::OpenTheOptions()
{
    // 0x6446e0's globals, or the scene's own without the world.
    if (m_context.world == nullptr)
    {
        if (m_optionsTarget == nullptr)
            m_optionsTarget =
                std::make_unique<GameGui::LocalOptionsTarget>(m_localOptions, m_localDragons, m_context.settings);
        m_options.Open(GameGui::GameOptionsView(m_localOptions, m_localDragons), *m_optionsTarget, m_screen);
        return;
    }
    Kernel::WorldState& world = *m_context.world;
    Chat::ChatRuntime& chat = world.States().chat;
    if (m_optionsTarget == nullptr)
        m_optionsTarget = std::make_unique<GameGui::WorldOptionsTarget>(world, chat, m_context.settings);
    m_options.Open(GameGui::GameOptionsView(GameGui::OptionsSettingsOf(world, chat), world.GameUi().barDragons),
                   *m_optionsTarget, m_screen);
}

void CharacterSelectScene::StepTheOptions(const Input::InputState& input)
{
    if (!m_options.IsOpen())
        return;
    if (input.TakePress(Input::Key::Escape))
    {
        if (m_options.Escape() && m_context.world != nullptr)
            m_context.world->RequestSound(ButtonClickSound);
        return;
    }
    if (m_options.IsAsking() && input.TakePress(Input::Key::Enter))
    {
        if (m_options.Enter() && m_context.world != nullptr)
            m_context.world->RequestSound(ButtonClickSound);
        return;
    }
    static_cast<void>(m_options.Step(m_screen, Time().Length())); // 0x65fc30
}

void CharacterSelectScene::SubmitTheCreation()
{
    if (const std::optional<Ui::NoticeId> refused =
            Ui::NoticeOfNewName(m_create.Name(), m_create.Buffer(), m_nameFilters))
    {
        // The name does not go to the log: only the notice. The window stays below, with the name.
        m_context.log.Info("el nombre del personaje nuevo no pasa: el aviso {:#04x}", static_cast<int>(*refused));
        OpenNotice(*refused);
        return;
    }
    if (m_session == nullptr)
    {
        return;
    }
    m_session->CreateCharacter(m_create.Name(), m_create.ChosenClass());
    if (m_session->State() == FrontEnd::SessionState::WaitingCreateResult)
    {
        m_waitingForTheCreation = true;
        m_ui.Close(m_create);
        OpenNotice(Ui::PleaseWaitNotice);
    }
}

bool CharacterSelectScene::TakeTheDeletionResult()
{
    if (!m_waitingForTheDeletion || m_session == nullptr ||
        m_session->State() == FrontEnd::SessionState::WaitingDeleteResult)
    {
        return false;
    }
    m_waitingForTheDeletion = false;
    const std::optional<std::uint8_t> result = m_session->DeleteResult();
    // 0x643360..0x6433b3: notice 0x60 lowers the chosen one's +0 and sets the balloons again (0x63cfb0). In MuRet the
    // deleted one already left the session's list (Q-C104).
    if (result && Ui::NoticeOfDeleteResult(*result) == Ui::CharacterDeletedNotice)
    {
        UpdateTheBalloons();
    }
    // With the session dropped, the failure's 0x70 stays on top even if the reply arrived before.
    if (!result || m_failureShown)
    {
        return false;
    }
    OpenNotice(Ui::NoticeOfDeleteResult(*result));
    return true;
}

// The open notice has the mouse (Q-C84) and 0x634680 does not call 0x59ec80 (+0x8de8): the outline stays on the last
// one that was under the mouse. The OK of one that closes the game (0x70, Q-C69) says so in WantsToQuit; that of the
// delete confirmation opens the code one, and the code one sends the F3 02. The others just close.
void CharacterSelectScene::StepTheNotice(const Input::InputState& input, Ui::NewUiTurn turn)
{
    const std::optional<Ui::NoticeId> closed = m_notice.Step(input, WindowCanvas().area, turn);
    if (!closed)
    {
        return;
    }
    switch (Ui::FollowUpOf(*closed))
    {
    case Ui::NoticeFollowUp::Quit:
        m_context.log.Info("el OK del aviso cierra el juego (el {:#04x})", static_cast<int>(*closed));
        m_quit = true;
        break;
    case Ui::NoticeFollowUp::AskForTheCode:
        OpenNotice(Ui::DeletionCodeNotice);
        break;
    case Ui::NoticeFollowUp::SendTheDeletion:
        SendTheDeletion();
        break;
    case Ui::NoticeFollowUp::Close:
    case Ui::NoticeFollowUp::ReopenAtAccount:
    case Ui::NoticeFollowUp::ReopenAtPassword:
        break;
    }
}

void CharacterSelectScene::EnableTheBar()
{
    bool aFreeSlot = true;
    if (m_session != nullptr && m_session->Characters())
    {
        const std::vector<Protocol::FrontEnd::CharacterEntry>& entries = m_session->Characters()->characters;
        aFreeSlot = false;
        for (std::uint8_t slot = 0; slot <= Protocol::FrontEnd::MaxCharacterSlot; ++slot)
        {
            if (std::ranges::find(entries, slot, &Protocol::FrontEnd::CharacterEntry::slot) == entries.end())
            {
                aFreeSlot = true;
                break;
            }
        }
    }
    m_bar.Enable(aFreeSlot, m_session != nullptr && m_session->ChosenCharacter() != nullptr);
}

void CharacterSelectScene::OnTheBar(FrontEnd::SelectionBarClick click)
{
    switch (click)
    {
    case FrontEnd::SelectionBarClick::Connect:
        TryToEnter();
        break;
    case FrontEnd::SelectionBarClick::Menu:
        // 0x63eb90 with +0x31a: the Esc one (0x65f690).
        OpenTheEscapeWindow();
        break;
    case FrontEnd::SelectionBarClick::Create:
        OpenTheCreateWindow();
        break;
    case FrontEnd::SelectionBarClick::Delete:
        AskToDelete();
        break;
    }
}

void CharacterSelectScene::AskToDelete()
{
    const Protocol::FrontEnd::CharacterEntry* chosen = m_session != nullptr ? m_session->ChosenCharacter() : nullptr;
    if (chosen == nullptr)
    {
        return;
    }
    const Ui::NoticeId notice =
        FrontEnd::NoticeOfDeleteButton(*chosen, FrontEnd::FreeDeletionGroup(m_texts, m_session->ChosenServer()));
    m_context.log.Info("borrar el personaje del lugar {} abre el aviso {:#04x}", chosen->slot,
                       static_cast<int>(notice));
    // The name goes in the %s of text 1712 of 0x5e (0x6431b0); it does not go to the log.
    OpenNotice(notice, Protocol::FrontEnd::NameAsText(chosen->name));
}

void CharacterSelectScene::SendTheDeletion()
{
    if (m_session == nullptr)
    {
        return;
    }
    // The code, like the password, does not go to the log, and does not stay in the window.
    m_session->DeleteCharacter(Protocol::FrontEnd::DeleteCodeFromText(m_notice.TakeCode()));
    if (m_session->State() == FrontEnd::SessionState::WaitingDeleteResult)
    {
        m_waitingForTheDeletion = true;
        OpenNotice(Ui::PleaseWaitNotice);
    }
}

struct CharacterSelectScene::StepFrame
{
    CharacterSelectScene& scene;
    const Input::InputState& input;
    // What the characters' stages share: whether world 54 runs, the step's clock in ms and the common step's context.
    bool world = false;
    float worldClock = 0.0f;
    std::optional<Actors::CharacterStepContext> characters{};
};

void CharacterSelectScene::Step(const Input::InputState& input)
{
    if (m_failure)
    {
        return;
    }
    StepFrame step{.scene = *this, .input = input};
    if (auto stepped = RunTheStages(StepStages(), step); !stepped.HasValue())
        m_failure = stepped.Error();
}

std::span<const FrameStage<CharacterSelectScene::StepFrame>> CharacterSelectScene::StepStages()
{
    static constexpr std::array<FrameStage<StepFrame>, 2> Stages{{
        {"scene", 0x63778c, &OnTheScene<&CharacterSelectScene::StepTheScene>},
        {"cloth wind", 0x637cec, &OnTheScene<&CharacterSelectScene::BlowTheClothWind>},
    }};
    return Stages;
}

std::span<const FrameStage<CharacterSelectScene::StepFrame>> CharacterSelectScene::SceneStepStages()
{
    static constexpr std::array<FrameStage<StepFrame>, 8> Stages{{
        {"windows", 0x63778c, &OnTheScene<&CharacterSelectScene::StepTheNewUi>},
        {"session failure", 0, &OnTheScene<&CharacterSelectScene::NoticeTheSessionFailure>},
        {"entry", 0x6342e5, &OnTheScene<&CharacterSelectScene::EnterWithTheList>},
        {"light", 0x6342ea, &OnTheScene<&CharacterSelectScene::LightTheTerrain>},
        {"characters", 0x6342ef, &OnTheScene<&CharacterSelectScene::StepTheCharacters>},
        {"replies", 0, &OnTheScene<&CharacterSelectScene::TakeTheReplies>},
        {"enter or escape", 0x634341, &OnTheScene<&CharacterSelectScene::EnterOrEscape>},
        {"mouse", 0x6344d3, &OnTheScene<&CharacterSelectScene::FollowTheMouse>},
    }};
    return Stages;
}

std::span<const FrameStage<CharacterSelectScene::StepFrame>> CharacterSelectScene::CharacterStepStages()
{
    static constexpr std::array<FrameStage<StepFrame>, 8> Stages{{
        {"presentation", 0, &OnTheScene<&CharacterSelectScene::StepThePresentation>},
        {"objects", 0x6342ef, &OnTheScene<&CharacterSelectScene::StepTheObjects>},
        {"helpers", 0x6342f4, &OnTheScene<&CharacterSelectScene::StepTheHelpers>},
        {"characters", 0x6342f9, &OnTheScene<&CharacterSelectScene::StepTheListCharacters>},
        {"new face", 0x634303, &OnTheScene<&CharacterSelectScene::StepTheNewFace>},
        {"effects and joints", 0x63430b, &OnTheScene<&CharacterSelectScene::StepTheEffects>},
        {"particles", 0x634315, &OnTheScene<&CharacterSelectScene::StepTheParticles>},
        {"animations", 0, &OnTheScene<&CharacterSelectScene::FollowTheAnimations>},
    }};
    return Stages;
}

StageResult CharacterSelectScene::StepTheScene(StepFrame& step)
{
    return Then(RunTheStages(SceneStepStages(), step));
}

// 0x637cb2 → 0x6342c0 comes before the wind and the counter of 0x637cec/0x637f91.
StageResult CharacterSelectScene::BlowTheClothWind(StepFrame& /*step*/)
{
    if (m_context.cloth != nullptr && Time().ReferenceStep()) // 0x637cec
        Models::StepTheClothWorld(*m_context.cloth);
    return FrameFlow::Next;
}

// The new UI before the scene's step (0x63778c; Q-C490), with what opened up to the previous step: a notice that opens
// in this step is handled from the next one, and what was pressed in this one does not close it before it is seen. The
// step does not see the Esc or the Enter a window takes (Q-C45).
StageResult CharacterSelectScene::StepTheNewUi(StepFrame& step)
{
    StepTheOptions(step.input);
    StepTheWindows(step.input);
    if (m_failure)
        return Core::Unexpected(*m_failure);
    return m_quit ? FrameFlow::EndHere : FrameFlow::Next;
}

StageResult CharacterSelectScene::NoticeTheSessionFailure(StepFrame& /*step*/)
{
    static_cast<void>(ShowTheFailure());
    return FrameFlow::Next;
}

// 0x633f20: nothing until the list; then world 54 (0x61a560) and, once, the balloons (0x63ce70, at the start), the bar,
// with 0x65f690 (on top and with the focus), and the balloons with the records (0x63cfb0, at the end).
StageResult CharacterSelectScene::EnterWithTheList(StepFrame& /*step*/)
{
    if (WaitingForTheList())
        return FrameFlow::EndHere;
    if (m_context.selection != nullptr && m_session != nullptr && !m_context.selection->IsInitialized())
    {
        if (m_context.states == nullptr)
            return Core::Unexpected(std::string("0x633f20: la selección no carga su mundo sin los estados de los "
                                                "módulos"));
        // Only what an F1 03, 04 or 05 left in the state gets here without the list.
        if (!m_context.selection->HasReceivedList())
        {
            m_context.selection->WakeWithoutTheList();
        }
        if (auto initialized = m_context.selection->InitializeSelection(
                &Session::LoadTheSelectionMap, m_context.dataRoot, m_context.states->terrain, CameraInputState(),
                m_context.cloth != nullptr ? &m_context.cloth->random : nullptr, &m_context.states->assets.fauna);
            !initialized.HasValue())
        {
            return Core::Unexpected(initialized.Error());
        }
    }
    if (!m_openedTheBar)
    {
        m_balloons.Build();
        m_bar.Open();
        m_ui.Raise(m_bar);
        m_openedTheBar = true;
        UpdateTheBalloons();
    }
    return FrameFlow::Next;
}

// 0x5fbf60: the light copy and the waves of the range window with the step's clock.
StageResult CharacterSelectScene::LightTheTerrain(StepFrame& /*step*/)
{
    if (m_context.world == nullptr)
        return FrameFlow::Next;
    const Terrain::WorldTerrain* terrain = m_context.selection != nullptr ? m_context.selection->Terrain()
                                           : m_context.states != nullptr  ? &m_context.states->terrain.current
                                                                          : nullptr;
    if (m_context.states != nullptr && terrain != nullptr && terrain->lighting != nullptr)
    {
        m_context.states->terrain.dynamicLight.Update(*terrain->lighting);
    }
    if (HasTheWorld() && m_context.clock != nullptr)
    {
        m_world.StepWaves(m_context.clock->Now(), m_context.states->terrain.dynamicLight.Range(),
                          static_cast<std::uint8_t>(m_context.world->CurrentMap()));
    }
    return FrameFlow::Next;
}

// The list's characters as the session left them, once prepared, and their step.
StageResult CharacterSelectScene::StepTheCharacters(StepFrame& step)
{
    ++m_steps;
    m_mouseClock += Time().Length(); // 0x640940
    SyncTheCharacters();
    if (!PrepareTheCharacters())
        return FrameFlow::EndHere;
    return Then(RunTheStages(CharacterStepStages(), step));
}

// The F3 02 and F3 01 replies, and the bar's buttons with them.
StageResult CharacterSelectScene::TakeTheReplies(StepFrame& /*step*/)
{
    static_cast<void>(TakeTheDeletionResult());
    static_cast<void>(TakeTheCreationResult());
    EnableTheBar();
    return FrameFlow::Next;
}

// --auto-enter (MuRet only, for the crowd scene's measurement): once the list has been in the selection for
// AutoEnterWaitSteps steps, choose the first character and enter, once. The wait lets the scene draw before the entry.
bool CharacterSelectScene::AutoEnter()
{
    if (!m_context.autoEnter || m_autoEntered || m_session == nullptr || m_characters.empty() ||
        ++m_autoEnterSteps <= AutoEnterWaitSteps)
    {
        return false;
    }
    m_autoEntered = true;
    m_context.log.Info("--auto-enter: entra con el primer personaje");
    Choose(m_characters.front().slot);
    TryToEnter();
    return true;
}

// 0x634341: Enter (0x8001) with the notice, the create one, the Esc one and the options closed: TryToEnter. If Enter
// was not pressed, Esc with the same ones closed: sound 0x19 (0x41ed10, from CL10) and the Esc one (0x6344ce). A
// pressed Enter does not let Esc be read, even if it does not enter. The original loses a short press between two
// reads; MuRet sees it (Q-C45).
StageResult CharacterSelectScene::EnterOrEscape(StepFrame& step)
{
    const bool modal = m_notice.IsOpen() || m_create.IsOpen() || m_escape.IsOpen() || m_options.IsOpen();
    if (!modal && AutoEnter())
    {
        return FrameFlow::Next;
    }
    if (step.input.TakePress(Input::Key::Enter))
    {
        if (!modal)
        {
            if (m_session != nullptr && m_session->ChosenCharacter() != nullptr && m_context.world != nullptr)
            {
                m_context.world->RequestSound(ButtonClickSound);
            }
            TryToEnter();
        }
    }
    else if (step.input.TakePress(Input::Key::Escape) && !modal)
    {
        if (m_context.world != nullptr)
        {
            m_context.world->RequestSound(ButtonClickSound);
        }
        OpenTheEscapeWindow();
    }
    return FrameFlow::Next;
}

// 0x6344d3: with the mouse on a window, the UI has it (+0x8de8): the scene does not choose, does not do the double
// click and does not look for who is below, so the outline stays on the last one.
StageResult CharacterSelectScene::FollowTheMouse(StepFrame& step)
{
    const bool doubleClick = m_doubleClick.Step(step.input, m_mouseClock);
    if (m_ui.HasTheMouse())
        return FrameFlow::Next;
    m_hovered = UnderTheMouse(step.input);
    if (doubleClick && m_hovered)
    {
        // The double click chooses and enters like Enter, without the sound (0x6342c0).
        Choose(m_hovered);
        TryToEnter();
        return FrameFlow::Next;
    }
    if (step.input.WasPressed(Input::MouseButton::Left))
    {
        // 0x634671: chosen, 0x63eb40 enables the bar's buttons, which the next UI step already handles that way.
        Choose(m_hovered);
        EnableTheBar();
    }
    return FrameFlow::Next;
}

// The UI tests without WorldState or terrain keep the presentation animation.
StageResult CharacterSelectScene::StepThePresentation(StepFrame& step)
{
    if (m_context.world != nullptr && m_context.cloth != nullptr && m_context.selection != nullptr)
    {
        step.world = HasTheWorld();
        step.worldClock =
            m_context.clock != nullptr
                ? static_cast<float>(std::chrono::duration<double, std::milli>(m_context.clock->Now()).count())
                : 0.0f;
        return FrameFlow::Next;
    }
    for (Character& character : m_characters)
    {
        // What ends returns to the standing one (0x4fcb10), which in the selection is 3: since 3 repeats, it is the
        // current one, and SetAction changes nothing.
        static_cast<void>(Actors::StepCharacterAnimation(character.animation, character.appearance, m_models,
                                                         Models::AnimationScene::CharacterSelect, Time()));
    }
    return FrameFlow::EndHere;
}

// 0x6342ef: 0x606560, the 54's objects the last draw saw (0x4250f0).
StageResult CharacterSelectScene::StepTheObjects(StepFrame& step)
{
    if (!step.world)
        return FrameFlow::Next;
    const auto map = static_cast<std::uint8_t>(m_context.world->CurrentMap());
    if (auto loaded = m_world.Load(m_context.dataRoot, map, m_gameSlots, &m_models); !loaded.HasValue())
        return Core::Unexpected(loaded.Error());
    return Then(m_world.StepObjects(
        *m_context.world, SelectionWorldStatesOf(*m_context.world), m_context.states->terrain.current,
        m_context.states->terrain.dynamicLight.Lighting(), m_context.cloth->random, step.worldClock));
}

// 0x6342f4: 0x445230, the helpers, before the pool. Scene 4 does not turn off a dead rider's (Q-C293).
StageResult CharacterSelectScene::StepTheHelpers(StepFrame& step)
{
    if (auto helpers = Pets::StepHelpers(Pets::HelperStepContext{.world = *m_context.world,
                                                                 .models = &m_models,
                                                                 .random = m_context.cloth->random,
                                                                 .worldClock = step.worldClock,
                                                                 .scene = Kernel::SceneId::CharacterSelect,
                                                                 .terrain = StepTerrain(),
                                                                 .stepCounter = m_context.cloth});
        !helpers.HasValue())
    {
        return Core::Unexpected("0x6342f4 → " + helpers.Error());
    }
    return FrameFlow::Next;
}

// 0x6342f9: 0x508f00, the 400 records.
StageResult CharacterSelectScene::StepTheListCharacters(StepFrame& step)
{
    return Then(Actors::StepCharacters(step.characters.emplace(CharacterContext())));
}

// 0x634303: 0x508ea0, the NewFace object, before the UI.
StageResult CharacterSelectScene::StepTheNewFace(StepFrame& step)
{
    return Then(Actors::StepCharacter(Preview(), *step.characters));
}

// 0x63430b and 0x634310, after the NewFace: 0x52d220 and 0x53c670, the effects with a model and the joints.
// timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the scene clock in ms.
StageResult CharacterSelectScene::StepTheEffects(StepFrame& step)
{
    if (!step.world)
        return FrameFlow::Next;
    const auto systemTime =
        m_context.clock != nullptr
            ? static_cast<std::uint32_t>(
                  std::chrono::duration_cast<std::chrono::milliseconds>(m_context.clock->Now()).count())
            : 0U;
    return Then(m_world.StepEffects(*m_context.world, m_context.states->terrain.dynamicLight.Lighting(),
                                    *m_context.cloth, step.worldClock, TerrainHeight(), systemTime));
}

// 0x634315 → 0x5446e0, after the NewFace: it also draws the wind with the empty table.
StageResult CharacterSelectScene::StepTheParticles(StepFrame& step)
{
    Terrain::TerrainLighting* lighting =
        m_context.states != nullptr ? &m_context.states->terrain.dynamicLight.Lighting() : nullptr;
    return Then(
        m_world.StepParticles(*m_context.world, lighting, step.characters->random, step.worldClock, TerrainHeight()));
}

// What the step left in each list character's actor, to the animation the draw reads.
StageResult CharacterSelectScene::FollowTheAnimations(StepFrame& /*step*/)
{
    for (Character& character : m_characters)
    {
        const Kernel::ActorState& actor = m_context.world->Actors()[character.slot];
        character.animation.body = actor.animation;
        Actors::StepCharacterAttachments(character.animation, Actors::AppearanceOfActor(actor), m_models, Time());
    }
    return FrameFlow::Next;
}

void CharacterSelectScene::StepTheWindows(const Input::InputState& input)
{
    // The original passes each window the frame's milliseconds; MuRet, the step's (Q-C490).
    const double stepMs = std::chrono::duration<double, std::milli>(Time().Length()).count(); // 0x65fc30
    const Render::CanvasTransform windows = WindowCanvas();
    const Core::PixelSize screen = windows.area;
    m_ui.Step(
        input, windows,
        [&](Ui::NewUiWindow& window, Ui::NewUiTurn turn)
        {
            if (&window == &m_notice)
            {
                StepTheNotice(input, turn);
            }
            else if (&window == &m_escape)
            {
                if (const std::optional<FrontEnd::EscapeWindowEvent> event = m_escape.Step(input, screen, stepMs, turn))
                {
                    OnEscapeEvent(*event);
                }
            }
            else if (&window == &m_bar)
            {
                if (const std::optional<FrontEnd::SelectionBarClick> click = m_bar.Step(input, screen, turn))
                {
                    OnTheBar(*click);
                }
            }
            else if (&window == &m_create)
            {
                StepTheCreateWindow(input, turn);
            }
        },
        [this]
        {
            if (m_context.world != nullptr)
            {
                m_context.world->RequestSound(ButtonClickSound);
            }
        });
}

// The windows grow with the letters past 1,024 × 768 (ScreenLayout::Grown), as MuMain's selection does, on the scene
// canvas: the bar reaches the screen's edges and the windows that center themselves stay in the middle.
Render::CanvasTransform CharacterSelectScene::WindowCanvas() const
{
    return Render::ScreenLayout::For(m_screen).Grown(Render::Canvas::Scene);
}

void CharacterSelectScene::OnEscapeEvent(const FrontEnd::EscapeWindowEvent& event)
{
    switch (event.kind)
    {
    case FrontEnd::EscapeWindowEvent::Kind::Countdown:
        AddTheCountdown(event.seconds);
        return;
    case FrontEnd::EscapeWindowEvent::Kind::Quit:
        // 0x647d87: the original's log (0x41fa40) and the PostMessage with WM_CLOSE: Main does it.
        m_context.log.Info("> Menu - Exit game.");
        m_quit = true;
        return;
    case FrontEnd::EscapeWindowEvent::Kind::JoinAnotherServer:
        JoinAnotherServer();
        return;
    case FrontEnd::EscapeWindowEvent::Kind::Options:
        // 0x647e6c: 0x65f6c0 closes it and 0x65f690 opens the options.
        OpenTheOptions();
        return;
    case FrontEnd::EscapeWindowEvent::Kind::Closed:
        // With Esc, sound 0x19 (0x41ed10, from CL10).
        return;
    }
}

void CharacterSelectScene::AddTheCountdown(int seconds)
{
    // 0x647ef0: sprintf of 380 with what is left and 0x555190, as system and without a name.
    if (m_context.world == nullptr || m_context.textMeasure == nullptr)
    {
        return;
    }
    const std::string left = std::to_string(seconds);
    const std::array<std::string_view, 1> arguments{left};
    const std::string text =
        Ui::PlaceArguments(Ui::TextAt(m_texts, FrontEnd::LeavingTheGameText).value_or(std::string_view{}), arguments);
    if (auto added = Chat::AddGameMessage(*m_context.world, m_context.world->States().chat, *m_context.textMeasure,
                                          m_screen, {}, text, Ui::SystemMessage);
        !added.HasValue())
    {
        m_failure = added.Error();
    }
}

void CharacterSelectScene::JoinAnotherServer()
{
    // 0x647e08: the original's log (0x41fa40), the C3 F1 02 02 (0x647f60), and the Esc one (already closed in its step)
    // and the bar (+0x7f50, 0x647e48) close. What the GS answers, the return to the list, belongs to CL9 (Q-C79).
    m_context.log.Info("> Menu - Join another server.");
    if (m_context.cloth == nullptr)
    {
        m_context.log.Error("no se pide la salida: falta el rand() de la CRT del C3 F1 02 (0x647f60)");
    }
    else
    {
        // 0x648241: one rand() for the C3's padding; 0x64826b..: the serial (0x5767913) through the protection table,
        // one byte, which is encrypted again on closing with another.
        static_cast<void>(m_context.cloth->random.Next());
        std::uint8_t serialDepth = 0;
        {
            const Models::LogicalAccess serial(serialDepth, m_context.cloth->random, Models::SerialCloseRandoms);
        }
        if (m_session != nullptr)
        {
            m_session->RequestLogout(Protocol::Session::LogoutReturnsToServerList);
        }
    }
    m_ui.Close(m_escape);
    m_ui.Close(m_bar);
}

std::optional<std::uint8_t> CharacterSelectScene::UnderTheMouse(const Input::InputState& input) const
{
    if (!m_lastPass || m_characters.empty())
    {
        return std::nullopt;
    }
    const auto [origin, end] = m_lastPass->RayThrough(input.MouseX(), input.MouseY());
    std::vector<glm::vec3> positions;
    positions.reserve(m_characters.size());
    for (const Character& character : m_characters)
    {
        positions.push_back(ObjectOf(character).position);
    }
    const std::optional<std::size_t> nearest = Models::NearestHit(origin, end, positions);
    return nearest ? std::optional<std::uint8_t>{m_characters[*nearest].slot} : std::nullopt;
}

void CharacterSelectScene::Choose(std::optional<std::uint8_t> slot)
{
    if (m_session != nullptr)
    {
        m_session->ChooseCharacter(slot);
    }
}

void CharacterSelectScene::TryToEnter()
{
    if (m_session == nullptr)
    {
        return;
    }
    const Protocol::FrontEnd::CharacterEntry* chosen = m_session->ChosenCharacter();
    if (chosen == nullptr)
    {
        return;
    }
    if (Protocol::FrontEnd::IsLocked(*chosen))
    {
        OpenNotice(Ui::LockedCharacterNotice);
        return;
    }
    if (m_context.world != nullptr)
    {
        if (m_context.cloth == nullptr)
        {
            m_context.log.Error("no se entra al mundo: falta el rand() de la CRT para cerrar el registro propio");
            return;
        }
        // 06, "La entrada al mundo", step 1: the own record and scene 3's flag.
        m_context.world->PrepareSelectedActor(*chosen, m_context.cloth->random);
        // 0x61cc50 (0x633ef7, 0x634461 and 0x63462a), between the record's close and the flag: 0x6070a0 (0x61cc7c)
        // and 0x510f70(−1) (0x61cca3). The wait for the F3 03 steps nothing of the selection.
        Session::ReleaseTheFrontEndWorld(*m_context.world);
    }
    m_context.log.Info("se elige el personaje del lugar {} para entrar al mundo", chosen->slot);
    m_next = Kernel::SceneId::WorldLoading;
}

Models::ObjectTransform CharacterSelectScene::ObjectOf(const Character& character) const
{
    const FrontEnd::CharacterSlot& slot = FrontEnd::CharacterSlots[character.slot];
    const glm::vec3 position = m_context.selection != nullptr
                                   ? m_context.selection->Slots()[character.slot].position
                                   : glm::vec3(slot.position.x, slot.position.y, FrontEnd::CharacterSlotHeight);
    return Models::ObjectTransform{position, {0.0f, 0.0f, slot.angle}, character.appearance.scale, 0.0f};
}

Render::Camera3D CharacterSelectScene::StepTheCameraAndTheTrapezoid(const Camera::GameCameraInput& input,
                                                                    std::int32_t cullingWidth)
{
    // 0x6346ca: 0x635ae0.
    const Render::Camera3D camera = Camera::StepGameCamera(CameraState(), input);
    // 0x634736..0x63475c, after the backgrounds: 0x5fbb00(w · 0.0015625, &p) with 0x620db0(0, 0, w, 48), the pass that
    // does not draw. Nobody in MuRet reads the block range in the selection (08 P-C41 b); the trapezoid and its level
    // go to the globals (0x5fbeef → 0x5fb570). Nothing in 0x634736..0x634769 calls rand() (*static*). Without
    // WorldState there is nowhere to leave them: those are the tests that do not look at it.
    if (m_context.world == nullptr || m_context.states == nullptr)
    {
        return camera;
    }
    Terrain::TerrainPolygonInput polygonInput = SelectionPolygonInput(input, camera);
    polygonInput.worldWidth = cullingWidth;
    auto polygon = Camera::StepTheTerrainPolygon(m_context.states->camera, polygonInput, CameraState());
    if (!polygon.HasValue())
    {
        m_failure = polygon.Error();
        return camera;
    }
    m_polygon = polygon.Value();
    return camera;
}

struct CharacterSelectScene::DrawFrame
{
    CharacterSelectScene& scene;
    Render::Frame::SceneCanvas& canvas;
    std::optional<Render::Frame::SceneWorld> world{};
    std::uint8_t map = 0;
    Render::Camera3D camera{};
    Render::Pass3D pass{};
    // 0x5fbb00's first argument this frame, widened with the pass's picture (ADR 0031): 1 at 4:3.
    float cullingWidthFactor = 1.0f;
    // The global pose buffer the models publish to (0x68b181c), none without WorldState.
    Kernel::PoseBuffer* poseCarry = nullptr;
    // World 54's frame and the living chosen one, from 0x6347e9.
    std::optional<FrontEnd::SelectionWorldFrame> frame{};
    Kernel::ActorState* chosen = nullptr;
};

void CharacterSelectScene::Render(Render::Frame::SceneCanvas& canvas)
{
    if (m_failure)
    {
        return;
    }
    DrawFrame draw{.scene = *this, .canvas = canvas};
    if (auto drawn = RunTheStages(DrawStages(), draw); !drawn.HasValue())
        m_failure = drawn.Error();
}

std::span<const FrameStage<CharacterSelectScene::DrawFrame>> CharacterSelectScene::DrawStages()
{
    static constexpr std::array<FrameStage<DrawFrame>, 9> Stages{{
        {"list", 0, &OnTheScene<&CharacterSelectScene::WaitForTheList>},
        {"characters sync", 0, &OnTheScene<&CharacterSelectScene::SyncTheDrawnCharacters>},
        {"camera", 0x6346ca, &OnTheScene<&CharacterSelectScene::PlaceTheCamera>},
        {"backgrounds", 0x634702, &OnTheScene<&CharacterSelectScene::DrawTheBackgrounds>},
        {"world pass", 0x634785, &OnTheScene<&CharacterSelectScene::DrawTheWorldPass>},
        {"scene end", 0, &OnTheScene<&CharacterSelectScene::EndTheScene>},
        {"messages", 0x634949, &OnTheScene<&CharacterSelectScene::DrawTheNotices>},
        {"windows", 0x63497b, &OnTheScene<&CharacterSelectScene::DrawTheWindows>},
        {"cursor", 0x634980, &OnTheScene<&CharacterSelectScene::FinishWithTheCursor>},
    }};
    return Stages;
}

template <auto Stage> StageResult CharacterSelectScene::MakingJoints(DrawFrame& draw)
{
    return Joints::DrawMakingJoints(draw.scene.m_world.FrameTail().joints, [&draw] { return OnTheScene<Stage>(draw); });
}

std::span<const FrameStage<CharacterSelectScene::DrawFrame>> CharacterSelectScene::WorldPassStages()
{
    static constexpr std::array<FrameStage<DrawFrame>, 11> Stages{{
        {"records", 0x6347ba, &OnTheScene<&CharacterSelectScene::PlaceTheRecords>},
        {"without the world", 0, &OnTheScene<&CharacterSelectScene::DrawWithoutTheWorld>},
        {"world frame", 0, &OnTheScene<&CharacterSelectScene::BeginTheWorldFrame>},
        {"chosen light", 0x6347e9, &OnTheScene<&CharacterSelectScene::LightTheChosenOne>},
        {"terrain", 0x634844, &OnTheScene<&CharacterSelectScene::DrawTheTerrain>},
        {"objects", 0x63484c, &OnTheScene<&CharacterSelectScene::DrawTheObjects>},
        {"characters", 0x634851, &MakingJoints<&CharacterSelectScene::DrawTheCharacters>},
        {"helpers", 0x63486a, &MakingJoints<&CharacterSelectScene::DrawTheHelpers>},
        {"ribbons", 0x63486f, &OnTheScene<&CharacterSelectScene::DrawTheRibbons>},
        {"chosen particles", 0x634896, &OnTheScene<&CharacterSelectScene::LendTheChosenLight>},
        {"eye pass", 0x63490d, &OnTheScene<&CharacterSelectScene::DrawTheEyePass>},
    }};
    return Stages;
}

// Without the list, 0x634680 does not draw; the notice belongs to the UI, which does, and carries the cursor on top
// (the system one is hidden). Without a notice, the frame stays held (HoldsTheLastFrame).
StageResult CharacterSelectScene::WaitForTheList(DrawFrame& draw)
{
    m_screen = draw.canvas.screen;
    if (!WaitingForTheList() &&
        (m_context.selection == nullptr || m_session == nullptr || m_context.selection->IsInitialized()))
        return FrameFlow::Next;
    {
        const Render::CanvasScope center(draw.canvas.sprites, WindowCanvas());
        DrawTheNotice(draw.canvas);
    }
    if (m_notice.IsOpen())
    {
        DrawTheCursor(draw.canvas);
    }
    return FrameFlow::EndHere;
}

// The handlers rebuild or deactivate actors even if this frame does not run a logic step.
StageResult CharacterSelectScene::SyncTheDrawnCharacters(DrawFrame& /*draw*/)
{
    SyncTheCharacters();
    return FrameFlow::Next;
}

// 0x6346ca computes the camera with the current shared hero before drawing the characters, and 0x63475c the terrain
// trapezoid.
StageResult CharacterSelectScene::PlaceTheCamera(DrawFrame& draw)
{
    Camera::GameCameraInput& cameraInput = CameraInputState();
    cameraInput.scene = Terrain::CullingScene::CharacterSelect;
    draw.world = FrontEnd::WorldOf(Kernel::SceneId::CharacterSelect);
    draw.map = draw.world ? draw.world->map : 0;
    cameraInput.map = draw.map;
    cameraInput.time = &Time();
    // ADR 0031: the culling widens with the aspect of the pass's picture, so the sides a wide screen shows draw and
    // take their light; at 4:3 it is 0x5bb8d0's 640.
    const glm::ivec4 viewport = Render::ScreenLayout::For(draw.canvas.screen).SceneViewport(Camera::WorldViewport);
    const std::int32_t cullingWidth =
        Terrain::CullingWidthOf(SelectionWorldWidth, viewport, Camera::WorldViewport.height);
    draw.cullingWidthFactor = Terrain::WidthFactorOf(cullingWidth);
    draw.camera = StepTheCameraAndTheTrapezoid(cameraInput, cullingWidth);
    if (m_failure)
        return Core::Unexpected(*m_failure);
    draw.pass = Render::MakePass3D(draw.canvas.screen, viewport, 0, draw.camera);
    m_terrainRange = Terrain::TerrainRangeOf(draw.pass.view, draw.camera, draw.cullingWidthFactor);
    if (m_context.world != nullptr && m_context.states != nullptr)
    {
        m_context.states->terrain.dynamicLight.PublishRange(m_terrainRange);
    }
    m_lastPass = draw.pass;
    return FrameFlow::Next;
}

// The 2D (0x6219b0), the two backgrounds behind the pass across its width, and its end (0x621a90).
StageResult CharacterSelectScene::DrawTheBackgrounds(DrawFrame& draw)
{
    Render::SpriteBatch& sprites = draw.canvas.sprites;
    const Render::CanvasScope scene(sprites, Render::Canvas::Scene);
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    sprites.Quad(Background(0x717, 0.0f));
    sprites.Quad(Background(0x718, 320.0f));
    draw.canvas.flushSprites();
    return FrameFlow::Next;
}

// 0x620db0 (0x634785) to 0x6213f0 (0x634927). As in the game, the open batch is also flushed when the draw stops.
StageResult CharacterSelectScene::DrawTheWorldPass(DrawFrame& draw)
{
    Render::Frame::SceneCanvas& canvas = draw.canvas;
    canvas.models.Begin(draw.pass);
    if (draw.world)
    {
        canvas.world.Draw(*draw.world, draw.pass);
    }
    draw.poseCarry = m_context.world == nullptr ? nullptr : &m_context.world->PoseCarry();
    auto drawn = RunTheStages(WorldPassStages(), draw);
    canvas.flushModels();
    if (m_failure)
        return Core::Unexpected(*m_failure);
    return Then(std::move(drawn));
}

// MuRet's: the backgrounds and the world are the scene the render scale draws smaller; the rest is the interface.
StageResult CharacterSelectScene::EndTheScene(DrawFrame& draw)
{
    draw.canvas.endScene();
    return FrameFlow::Next;
}

// 0x634949..0x63495f: the notices and the old area.
StageResult CharacterSelectScene::DrawTheNotices(DrawFrame& draw)
{
    DrawTheMessages(draw.canvas);
    return FrameFlow::Next;
}

// The mode 4 UI (0x65fe00): through 0x63cf80 the balloons, before the windows; then the bar, the create window and the
// notice on top.
StageResult CharacterSelectScene::DrawTheWindows(DrawFrame& draw)
{
    Render::Frame::SceneCanvas& canvas = draw.canvas;
    DrawTheBalloons(canvas, draw.pass, draw.camera.fieldOfView);
    if (m_failure)
        return Core::Unexpected(*m_failure);
    // +0x511: the first 0D with 1 that arrived in the selection, which the game keeps.
    std::string_view serverNotice;
    if (m_context.world != nullptr && m_context.world->States().chat.selectionNotice)
        serverNotice = *m_context.world->States().chat.selectionNotice;
    Render::SpriteBatch& sprites = canvas.sprites;
    const Render::CanvasScope center(sprites, WindowCanvas());
    for (Ui::NewUiWindow* window : m_ui.DrawOrder())
    {
        if (window == &m_bar)
        {
            DrawTheBar(canvas, serverNotice);
        }
        else if (window == &m_create)
        {
            DrawTheCreateWindow(canvas);
        }
        else if (window == &m_notice)
        {
            DrawTheNotice(canvas);
        }
        else if (window == &m_escape)
        {
            DrawTheEscapeWindow(canvas);
        }
    }
    // The options panel over them, under the cursor.
    if (m_options.IsOpen())
    {
        canvas.flushSprites();
        m_options.Render(canvas.gui, canvas.screen);
        canvas.flushGui();
    }
    return FrameFlow::Next;
}

// 0x634980: the cursor.
StageResult CharacterSelectScene::FinishWithTheCursor(DrawFrame& draw)
{
    DrawTheCursor(draw.canvas);
    return FrameFlow::Next;
}

// 0x6347ba..0x6347e2, after 0x6346ca: Z163 and light +0xf4 at 0 on the pool's first five records, without checking
// alive or whether slot 0 is present, after 0x634680's wait for the list. The hero points at record 0 even when the
// received list is empty.
StageResult CharacterSelectScene::PlaceTheRecords(DrawFrame& /*draw*/)
{
    Camera::GameCameraInput& cameraInput = CameraInputState();
    if (m_context.selection != nullptr)
    {
        m_context.selection->DrawSelection(cameraInput);
    }
    else
    {
        cameraInput.hero.z = FrontEnd::CharacterSlotHeight;
    }
    return FrameFlow::Next;
}

// Without world 54, only the characters.
StageResult CharacterSelectScene::DrawWithoutTheWorld(DrawFrame& draw)
{
    if (HasTheWorld())
        return FrameFlow::Next;
    if (auto drawn = DrawTheCharacters(draw); !drawn.HasValue())
        return drawn;
    return FrameFlow::EndHere;
}

// World 54's models and the frame's tables.
StageResult CharacterSelectScene::BeginTheWorldFrame(DrawFrame& draw)
{
    Render::Frame::SceneCanvas& canvas = draw.canvas;
    if (auto loaded = m_world.Load(m_context.dataRoot, draw.map, m_gameSlots, &m_models); !loaded.HasValue())
        return Core::Unexpected(loaded.Error());
    m_world.BeginFrame(*m_context.world, SelectionWorldStatesOf(*m_context.world),
                       m_context.states->terrain.dynamicLight.Lighting(), *m_context.cloth);
    draw.frame.emplace(FrontEnd::SelectionWorldFrame{.batch = canvas.models,
                                                     .polygon = m_polygon,
                                                     .range = m_terrainRange,
                                                     .frameClock = canvas.frameClock,
                                                     .fixedHeight = CameraState().fixedHeight,
                                                     .widthFactor = draw.cullingWidthFactor,
                                                     .flushModels = canvas.flushModels});
    return FrameFlow::Next;
}

// 0x6347e9..0x63483e: the living chosen one takes its light to (1, 1, 1) and adds it to the dynamic buffer at its
// place, with radius 1 (0x5f9780), between 0x620a90 and 0x620980.
StageResult CharacterSelectScene::LightTheChosenOne(DrawFrame& draw)
{
    const Protocol::FrontEnd::CharacterEntry* chosen = m_session != nullptr ? m_session->ChosenCharacter() : nullptr;
    draw.chosen = chosen != nullptr && chosen->slot < Kernel::SelectionActorCount
                      ? &m_context.world->Actors()[chosen->slot]
                      : nullptr;
    if (draw.chosen != nullptr && !draw.chosen->alive)
    {
        draw.chosen = nullptr;
    }
    if (draw.chosen != nullptr)
    {
        draw.chosen->light = glm::vec3(1.0f);
        Terrain::AddTerrainLight(m_world.FrameLighting(), draw.chosen->position.x, draw.chosen->position.y,
                                 Data::Terrain::TerrainLightColor{1.0f, 1.0f, 1.0f}, 1);
    }
    return FrameFlow::Next;
}

// 0x634844: 0x5fc260(0), the terrain, the grass and the marks, with the byte +0x28 of their slot in the shared texture
// table: Effect\blood01.tga (0x5e3), which the return from the game does not release.
StageResult CharacterSelectScene::DrawTheTerrain(DrawFrame& draw)
{
    const Assets::ModelTextureTable& textureTable = m_context.states->assets.fauna.TextureTable();
    const auto components = [&textureTable](std::int32_t slot) -> std::optional<std::uint8_t>
    {
        const auto metadata = textureTable.Metadata(static_cast<std::uint32_t>(slot));
        return metadata ? std::optional(metadata->components) : std::nullopt;
    };
    return Then(m_world.DrawTerrain(*m_context.world, *m_context.selection->Terrain(),
                                    m_context.states->terrain.groundMarks, components, *draw.frame));
}

// 0x63484c: 0x6046a0, the 54's objects with their cases of 0x425260.
StageResult CharacterSelectScene::DrawTheObjects(DrawFrame& draw)
{
    if (draw.poseCarry == nullptr)
        return FrameFlow::Next;
    return Then(
        m_world.DrawObjects(*m_context.world, m_context.world->States().worldObjects, *draw.frame, *draw.poseCarry));
}

// 0x634851: 0x510d00, the characters (and 0x59ec80's outline with the one under the mouse).
StageResult CharacterSelectScene::DrawTheCharacters(DrawFrame& draw)
{
    for (Character& character : m_characters)
    {
        Kernel::ActorState* actor =
            m_context.world != nullptr && m_context.selection != nullptr && m_context.cloth != nullptr
                ? &m_context.world->Actors()[character.slot]
                : nullptr;
        if (actor != nullptr && (!actor->alive || !actor->seen))
        {
            continue;
        }
        const Kernel::CharacterAppearance appearance =
            actor != nullptr ? Actors::AppearanceOfActor(*actor) : character.appearance;
        const Actors::FullSetScan scan = ScanTheCharacter(appearance);
        Actors::Drawing::DrawnCharacter drawn = DrawnCharacterOf(draw, character, actor, appearance);
        if (actor != nullptr && draw.poseCarry != nullptr && HasTheWorld() && HasTheSkeleton())
        {
            DrawInTheWorld(draw, character, *actor, drawn, scan);
            if (m_failure)
                return Core::Unexpected(*m_failure);
        }
    }
    if (m_failure)
        return Core::Unexpected(*m_failure);
    return draw.poseCarry == nullptr ? FrameFlow::EndHere : FrameFlow::Next;
}

Actors::Drawing::DrawnCharacter CharacterSelectScene::DrawnCharacterOf(const DrawFrame& draw, Character& character,
                                                                       Kernel::ActorState* actor,
                                                                       const Kernel::CharacterAppearance& appearance)
{
    const Protocol::FrontEnd::CharacterEntry* chosen = m_session != nullptr ? m_session->ChosenCharacter() : nullptr;
    const std::size_t hero = m_context.world != nullptr ? m_context.world->HeroIndex() : 0;
    Actors::Drawing::DrawnCharacter drawn;
    drawn.appearance = appearance;
    if (actor != nullptr)
    {
        character.animation.body = actor->animation;
        drawn.headAngles = actor->headTurn.angles;
    }
    drawn.body = character.animation.body;
    drawn.pet = character.animation.pet.state;
    drawn.wings = character.animation.wings.state;
    drawn.object = ObjectOf(character);
    if (actor != nullptr)
    {
        drawn.object.angles = actor->angles;
        drawn.object.scale = actor->scale;
        drawn.alpha = actor->alpha;
        drawn.safeZone = actor->safeZone != 0;
        // 0x50bbff..0x50bc71: the shadow guards of the same 0x50ba30 (0x634851 → 0x510d00): the alpha from 0.5, without
        // +0x3e4 and outside the shadowless maps (the 54 is none of them).
        drawn.castsShadow = Actors::Drawing::CastsShadow(*actor, Maps::MapId{draw.map});
    }
    const bool isChosen = chosen != nullptr && chosen->slot == character.slot;
    // 0x50ba30: the slot's base plus +0xf4, which the draw left at 1 for the living chosen one and at 0 for the others
    // (without the world, the scene writes it here).
    if (actor != nullptr && !HasTheWorld())
    {
        actor->light = glm::vec3(isChosen ? ChosenExtraLight : 0.0f);
    }
    const float extra = actor != nullptr ? actor->light.x : (isChosen ? ChosenExtraLight : 0.0f);
    drawn.light = glm::vec3((static_cast<std::size_t>(character.slot) == hero ? HeroLight : CharacterLight) + extra);
    if (actor != nullptr)
    {
        actor->drawnLight = drawn.light;
    }
    drawn.outlined = m_hovered == character.slot;
    drawn.cloth = &character.cloth;
    drawn.clothWorld = m_context.cloth;
    drawn.time = &Time();
    drawn.map = draw.map;
    HookThePoses(drawn, draw.poseCarry, actor);
    return drawn;
}

// Q-C410: the list (0x4c20a0) and the create reply (0x4c2290) build each character with 0x517270 → 0x511290, which
// sets its +0x11c to 1 (0x511bf7) and gives it its bone buffer (+0x120, 0x5123c4..0x5123ff). 0x510d00 → 0x50ba30 →
// 0x6001b0 poses the body there (0x600259), which starts from what its previous draw left and not from the global;
// only what hangs goes to the global (0x68b181c).
void CharacterSelectScene::HookThePoses(Actors::Drawing::DrawnCharacter& drawn, Kernel::PoseBuffer* poseCarry,
                                        Kernel::ActorState* actor)
{
    if (poseCarry == nullptr)
        return;
    drawn.poseBones = [poseCarry, actor](std::uint16_t model)
    {
        if (Tables::ModelSlot{model} != Tables::PlayerSkeletonModel)
            return std::span<const Math::BoneTransform>(poseCarry->bones);
        return actor != nullptr ? std::span<const Math::BoneTransform>(actor->bodyPose)
                                : std::span<const Math::BoneTransform>();
    };
    drawn.onPose = [this, poseCarry](std::uint16_t model, std::span<const Math::BoneTransform> bones,
                                     const Models::ObjectTransform& transform, bool translated)
    {
        if (Tables::ModelSlot{model} == Tables::PlayerSkeletonModel)
            return;
        if (auto result = Actors::Drawing::PublishPoseRaw(*poseCarry, m_models, model, bones, transform, translated);
            !result.HasValue())
            m_failure = result.Error();
    };
}

void CharacterSelectScene::DrawInTheWorld(DrawFrame& draw, const Character& character, Kernel::ActorState& actor,
                                          Actors::Drawing::DrawnCharacter& drawn, const Actors::FullSetScan& scan)
{
    Render::Frame::SceneCanvas& canvas = draw.canvas;
    // 0x50cca9..0x50d211: the published hero (0x743a170, slot 0 since WinMain) opens and closes the own record for its
    // color, even with the bits off, also in scene 4, which then gives it 0.5 plus +0xf4 (0x50d219): 3848 rand() on
    // closing it, every frame.
    if (static_cast<std::size_t>(character.slot) == m_context.world->HeroIndex())
    {
        const Models::LogicalAccess access(m_context.world->OwnRecordDepth(), m_context.cloth->random,
                                           Models::OwnRecordCloseRandoms);
    }
    drawn.sprites = &m_world.FrameSprites();
    // The frame tables of world 54 for 0x60b3d0, for the parts and for what hangs.
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;
    const Actors::Drawing::ItemDrawResources itemResources{.frameClock = canvas.frameClock,
                                                           .random = m_world.FrameCloth().random,
                                                           .itemRender = m_world.FrameItemRender(),
                                                           .sprites = m_world.FrameSprites(),
                                                           .poseCarry = *draw.poseCarry,
                                                           .modelState = m_world.FrameModelState(),
                                                           .joints = m_world.FrameTail().joints,
                                                           .effects = m_world.FrameEffects(),
                                                           .map = m_context.world->CurrentMap(),
                                                           .glowDetail = m_context.world->GameUi().glowDetail,
                                                           .time = &Time()};
    Actors::Drawing::FillItemDrawContexts(special, itemContext, itemResources);
    Session::FillItemCreators(itemContext, itemResources);
    Actors::Drawing::DrawCharacter(canvas.models, m_models, drawn, canvas.frameClock,
                                   Actors::Drawing::CharacterDrawPass::Shadow);
    // 0x50bcec: the shadow copies the scale and the position to the 0x20b (WorldState::PlaceShadowModel).
    if (Actors::Drawing::DrawsTheShadow(drawn))
        m_context.world->PlaceShadowModel(actor);
    if (auto parts =
            Actors::Drawing::DrawPlayerParts(canvas.models, m_models, drawn, actor, canvas.frameClock, itemContext);
        !parts.HasValue())
    {
        m_failure = std::format("{}, en el personaje {} de la selección", parts.Error(), character.slot);
        return;
    }
    Actors::Drawing::DrawCharacter(canvas.models, m_models, drawn, canvas.frameClock,
                                   Actors::Drawing::CharacterDrawPass::Cloth);
    DrawTheTail(canvas, actor, character.slot, drawn, *draw.poseCarry, itemContext, scan);
}

// 0x63486a: 0x4453b0, the helpers, with scene 4's scale at 1 (0x4452f1), the terrain 54 light and the frame's sprites.
StageResult CharacterSelectScene::DrawTheHelpers(DrawFrame& draw)
{
    Render::Frame::SceneCanvas& canvas = draw.canvas;
    Kernel::PoseBuffer* poseCarry = draw.poseCarry;
    if (auto drawn = Pets::DrawHelpers(Pets::HelperDrawContext{
            .batch = canvas.models,
            .models = m_models,
            .world = *m_context.world,
            .random = m_world.FrameRandom(),
            .frameClock = canvas.frameClock,
            .onPose = [this, poseCarry](const Actors::Drawing::DrawnObject& object)
            { return Actors::Drawing::PublishPose(*poseCarry, m_models, object, true); },
            .posedMeshes = [poseCarry]() { return std::span<const Models::SkinnedMesh>(poseCarry->meshes); },
            .scene = Kernel::SceneId::CharacterSelect,
            .lighting = &m_world.FrameLighting(),
            .sprites = &m_world.FrameSprites(),
            .worldClock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count()),
            .effects = &m_world.FrameEffects(),
            .particles = &m_world.FrameParticles(),
            // timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the draw clock in ms.
            .systemTime = [systemTime = static_cast<std::uint32_t>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count())]()
            { return systemTime; },
            .globalPose = [poseCarry]() { return std::span<const Math::BoneTransform>(poseCarry->bones); },
            .trapezoid = &m_context.states->camera.trapezoid});
        !drawn.HasValue())
    {
        return Core::Unexpected("0x63486a → " + drawn.Error());
    }
    return FrameFlow::Next;
}

// 0x63486f..0x634883: the ribbons, the joints(0), the effects with a model(0) and 0x549510.
StageResult CharacterSelectScene::DrawTheRibbons(DrawFrame& draw)
{
    return Then(m_world.DrawAfterCharacters(*m_context.world, *m_context.selection->Terrain(), *draw.frame, draw.camera,
                                            *draw.poseCarry));
}

// 0x634896..0x6348dc: the chosen one with light 0.15 (0x3e19999a), lent by the two 0x729 (the wide light and Impack03's
// that rises) at its place and with its angles, with scale 1 and no owner.
StageResult CharacterSelectScene::LendTheChosenLight(DrawFrame& draw)
{
    Kernel::ActorState* chosen = draw.chosen;
    if (chosen == nullptr)
        return FrameFlow::Next;
    chosen->light = glm::vec3(std::bit_cast<float>(0x3e19999au));
    for (const std::int32_t subtype : {0, 1})
    {
        const auto created = m_world.FrameParticles().CreateOwnedChecked(
            {Particles::ChaseLightParticle, chosen->position, chosen->angles, chosen->light, subtype, 1.0f},
            static_cast<float>(std::chrono::duration<double, std::milli>(draw.canvas.frameClock).count()),
            m_world.FrameRandom(), SelectionSceneId);
        if (!created.HasValue())
        {
            return Core::Unexpected(std::format("0x53fe70: la 0x729/{} del elegido falla con error {}", subtype,
                                                static_cast<unsigned>(created.Error())));
        }
    }
    // 0x634906→0x4129f0 stores the name in the object at [0x6eed7c] for B1/01 (0x412bb0), it does not draw a sign.
    // PrepareSelectedActor already keeps it in the own record; the transfer consumer is H13.
    return FrameFlow::Next;
}

// 0x63490d..0x634927: the eye pass.
StageResult CharacterSelectScene::DrawTheEyePass(DrawFrame& draw)
{
    draw.canvas.flushModels();
    if (auto drawn = m_world.DrawEye(draw.pass, *draw.frame, m_textures, m_context.world->DrawTail().damage);
        !drawn.HasValue())
    {
        return Core::Unexpected(drawn.Error());
    }
    draw.canvas.models.Begin(draw.pass);
    return FrameFlow::Next;
}

std::array<FrontEnd::BalloonRecord, FrontEnd::BalloonCount> CharacterSelectScene::BalloonRecords() const
{
    std::array<FrontEnd::BalloonRecord, FrontEnd::BalloonCount> records{};
    if (m_context.world == nullptr)
    {
        return records;
    }
    const Protocol::FrontEnd::CharacterList* list =
        m_session != nullptr && m_session->Characters() ? &*m_session->Characters() : nullptr;
    for (std::size_t slot = 0; slot < FrontEnd::BalloonCount; ++slot)
    {
        const Kernel::ActorState& actor = m_context.world->Actors()[slot];
        const bool listed =
            m_session == nullptr ||
            (list != nullptr &&
             std::ranges::any_of(list->characters, [slot](const Protocol::FrontEnd::CharacterEntry& entry)
                                 { return entry.slot == slot; }));
        records[slot] = FrontEnd::BalloonRecord{.alive = actor.alive && listed,
                                                .characterClass = actor.characterClass,
                                                .level = actor.level,
                                                .controlCode = actor.controlCode,
                                                .name = Protocol::FrontEnd::NameAsText(actor.name),
                                                .guildStatus = actor.guildStatus};
    }
    return records;
}

void CharacterSelectScene::UpdateTheBalloons()
{
    const std::array<FrontEnd::BalloonRecord, FrontEnd::BalloonCount> records = BalloonRecords();
    if (auto updated = m_balloons.Update(records); !updated.HasValue() && !m_failure)
    {
        m_failure = updated.Error();
    }
}

void CharacterSelectScene::DrawTheBalloons(Render::Frame::SceneCanvas& canvas, const Render::Pass3D& pass,
                                           float fieldOfView)
{
    if (!m_balloons.IsBuilt())
    {
        return;
    }
    std::array<std::optional<FrontEnd::BalloonHead>, FrontEnd::BalloonCount> heads{};
    if (m_context.world != nullptr)
    {
        const auto projection = Kernel::MakeGameProjection(pass, fieldOfView);
        for (std::size_t slot = 0; slot < FrontEnd::BalloonCount; ++slot)
        {
            if (!m_balloons.IsShown(slot))
            {
                continue;
            }
            if (!projection.HasValue())
            {
                m_failure = "0x63ca76 → " + projection.Error();
                return;
            }
            // 0x63ca20: the record's x and y, and z plus 280 (0x6b8c78, a double) in a float's fstp.
            const Kernel::ActorState& actor = m_context.world->Actors()[slot];
            const glm::vec3 head{actor.position.x, actor.position.y,
                                 static_cast<float>(static_cast<double>(actor.position.z) +
                                                    static_cast<double>(FrontEnd::BalloonHeadHeight))};
            const auto point = Kernel::ProjectGamePoint(projection.Value(), head);
            if (!point.HasValue())
            {
                m_failure = "0x63ca76 → " + point.Error();
                return;
            }
            heads[slot] = FrontEnd::BalloonHead{.point = Ui::Point{point.Value().x, point.Value().y},
                                                .controlCode = actor.controlCode};
        }
    }
    // The balloons grow with the letters too: their boxes are the original's pixels.
    const Render::CanvasScope projected(canvas.sprites,
                                        Render::ScreenLayout::For(canvas.screen).Grown(Render::Canvas::Projected));
    const Core::PixelSize screen = canvas.sprites.Screen();
    const Core::Expected<FrontEnd::BalloonsView, std::string> view = m_balloons.View(heads, screen);
    if (!view.HasValue())
    {
        m_failure = view.Error();
        return;
    }
    const Ui::TextureSizes sizes = [this](Render::TextureSlot slot) { return m_textures.BufferSize(slot); };
    FrontEnd::DrawBalloons(view.Value(), canvas.sprites, canvas.text, sizes, screen);
}

// 0x63ec00: the bar's fill and its drawing, on the center canvas the scene set.
void CharacterSelectScene::DrawTheBar(Render::Frame::SceneCanvas& canvas, std::string_view serverNotice)
{
    if (!m_bar.IsOpen())
        return;
    const Ui::TextureSizes sizes = [this](Render::TextureSlot slot) { return m_textures.BufferSize(slot); };
    const Core::PixelSize screen = canvas.sprites.Screen();
    FrontEnd::DrawSelectionBar(m_bar.View(serverNotice, screen), canvas.sprites, canvas.text, sizes, screen);
}

const Kernel::StepTime& CharacterSelectScene::Time() const
{
    return m_context.world != nullptr ? m_context.world->Time() : Kernel::OriginalStepTime();
}

bool CharacterSelectScene::HasTheWorld() const
{
    constexpr Maps::MapId SelectionWorldMap = Maps::CharacterSelectMap;
    return m_context.world != nullptr && m_context.cloth != nullptr && m_context.selection != nullptr &&
           m_context.states != nullptr && m_context.selection->IsInitialized() &&
           m_context.selection->Terrain() != nullptr && m_context.world->CurrentMap() == SelectionWorldMap;
}

std::function<double(float, float)> CharacterSelectScene::TerrainHeight()
{
    const Terrain::WorldTerrain* terrain = m_context.selection != nullptr ? m_context.selection->Terrain() : nullptr;
    if (terrain == nullptr || !terrain->heights || !terrain->attributes)
    {
        return {};
    }
    return [terrain, this](float x, float y)
    { return Terrain::TerrainHeightAt(*terrain->heights, *terrain->attributes, x, y, CameraState().fixedHeight); };
}

bool CharacterSelectScene::HasTheSkeleton() const
{
    const Models::Skeleton* skeleton = m_models.SkeletonOf(Tables::PlayerSkeletonModelId);
    return skeleton != nullptr && !skeleton->actions.empty();
}

// 0x50db57..0x510ac2 on the body already drawn (GameCharacters.h, DrawCharacterTail), with the parts' item context (the
// frame tables of world 54). The light of what hangs (0x50db94,
// [ebp−0x44] plus +0xf4) is scene 4's, a fixed 0.4 (0x50cc29), or 0.5 on the published hero, which its color branch
// overwrites (0x50d231); with +0x375 from 6, (1, 0.1, 0.1). The raven of a listed Dark Lord (EquipSelectionActor) goes
// with the selection's trapezoid.
void CharacterSelectScene::DrawTheTail(Render::Frame::SceneCanvas& canvas, Kernel::ActorState& actor, std::size_t slot,
                                       const Actors::Drawing::DrawnCharacter& drawn, Kernel::PoseBuffer& poseCarry,
                                       const Actors::Drawing::ItemDrawContext& itemContext,
                                       const Actors::FullSetScan& scan)
{
    Kernel::WorldState& world = *m_context.world;
    constexpr std::uint8_t RedPk = 6;
    const float base = slot == world.HeroIndex() ? HeroLight : CharacterLight;
    actor.drawnLight = actor.pk >= RedPk ? glm::vec3{1.0f, 0.1f, 0.1f} : glm::vec3(base) + actor.light;
    const Actors::Drawing::GameCharacterPass pass{.dynamicLighting = &m_world.FrameLighting(),
                                                  .clothWorld = &m_world.FrameCloth(),
                                                  .frameClock = canvas.frameClock,
                                                  .sprites = &m_world.FrameSprites(),
                                                  .poseCarry = &poseCarry,
                                                  .joints = m_world.FrameTail().joints,
                                                  .particles = &m_world.FrameParticles(),
                                                  .effects = &m_world.FrameEffects(),
                                                  .itemContext = &itemContext,
                                                  .polygon = &m_polygon,
                                                  .fixedHeight = CameraState().fixedHeight,
                                                  .terrain = StepTerrain(),
                                                  .hooks = &m_characterDrawHooks,
                                                  .effectSpawner = &m_effectSpawner};
    if (auto drawnTail =
            Actors::Drawing::DrawCharacterTail(canvas.models, m_models, world, actor, slot, drawn, pass, scan);
        !drawnTail.HasValue())
        m_failure = std::format("{}, en el personaje {} de la selección", drawnTail.Error(), slot);
}

// 0x50ba30 with each one of the list, at 0x50c91e: they are 0x20a with +0x7c and +0x3e4 at 0 (0x517270), and the
// create window's preview is not. Without Player.bmd's actions it leaves early (0x50ba87), like DrawCharacter without
// its skeleton.
Actors::FullSetScan CharacterSelectScene::ScanTheCharacter(const Kernel::CharacterAppearance& appearance)
{
    if (m_context.world == nullptr || m_context.cloth == nullptr ||
        m_models.SkeletonOf(Tables::PlayerSkeletonModelId) == nullptr)
    {
        return {};
    }
    return Actors::ScanTheDrawnCharacter(*m_context.world, Actors::ScannedCharacterOf(appearance),
                                         m_context.cloth->random);
}

void CharacterSelectScene::DrawTheMessages(Render::Frame::SceneCanvas& canvas)
{
    if (m_context.world == nullptr)
        return;
    Kernel::HudState& hud = m_context.world->Hud();
    const Render::CanvasScope left(canvas.sprites, Render::Canvas::Left);
    const Ui::Point mouse = m_context.input != nullptr
                                ? Ui::MouseInReferenceUnits(*m_context.input, Render::ScreenLayout::For(canvas.screen),
                                                            Render::Canvas::Left)
                                : Ui::Point{};
    Chat::DrawTheMessages(*m_context.world, m_context.world->States().chat, hud, canvas.sprites, canvas.text, mouse,
                          false);
}

// The windows' art, which the notice and the Esc window draw with.
void CharacterSelectScene::DrawTheNotice(Render::Frame::SceneCanvas& canvas)
{
    if (!m_notice.IsOpen())
        return;
    const Ui::TextureSizes sizes = [this](Render::TextureSlot slot) { return m_windowTextures.BufferSize(slot); };
    const Core::PixelSize screen = canvas.sprites.Screen();
    Ui::DrawNotice(m_notice.View(screen), canvas.sprites, canvas.text, sizes, screen);
}

void CharacterSelectScene::DrawTheEscapeWindow(Render::Frame::SceneCanvas& canvas) const
{
    if (!m_escape.IsOpen())
        return;
    const Ui::TextureSizes sizes = [this](Render::TextureSlot slot) { return m_windowTextures.BufferSize(slot); };
    const Core::PixelSize screen = canvas.sprites.Screen();
    FrontEnd::DrawEscapeWindow(m_escape.View(screen), canvas.sprites, canvas.text, sizes, screen);
}

void CharacterSelectScene::DrawTheCursor(Render::Frame::SceneCanvas& canvas) const
{
    if (m_context.input != nullptr)
    {
        Ui::DrawGameCursor(canvas.sprites, *m_context.input, canvas.screen);
    }
}

void CharacterSelectScene::Leave()
{
    m_escape.Close();
    m_options.Close();
    m_ui.Clear();
    // 0x63e9ce: the bar, released with its window list (0x669d55, from 0x65f2b0), takes the next first notice again.
    if (m_context.world != nullptr)
        m_context.world->States().chat.selectionNoticeTaken = false;
    m_world.Release();
    m_textures.Release();
    m_windowTextures.Release();
    // 0x61cc50 releases slots 0x6f8 to 0x71d.
    m_selectionModels.Release();
    if (m_startupModels != nullptr && m_startupModels->TakeStartupSelectionTexture(m_context.textures))
        m_context.textures.Release(Render::TextureSlot{Assets::StartupSelectionTextureSlot});
}

void CharacterSelectScene::StepThePreview()
{
    if (!m_create.IsOpen())
    {
        return;
    }
    // 0x63d880 → 0x63d7c0 → 0x63e3e0: the class this step's click chose builds the preview again, which then advances.
    if (m_create.ChosenClass() != Preview().characterClass)
    {
        if (m_context.world != nullptr && m_context.cloth != nullptr && m_context.selection != nullptr)
        {
            const Actors::ActorConstructionContext construction{.terrain = *m_context.selection->Terrain(),
                                                                .map = m_context.world->CurrentMap(),
                                                                .scene = Terrain::CullingScene::CharacterSelect,
                                                                .fixedHeight = CameraState().fixedHeight};
            if (auto rebuilt = FrontEnd::RebuildPreview(Preview(), m_create.ChosenClass(), m_selectionModels,
                                                        construction, *m_context.cloth);
                !rebuilt.HasValue())
            {
                m_failure = rebuilt.Error();
                return;
            }
        }
        else
        {
            FrontEnd::ChoosePreviewClass(Preview(), m_create.ChosenClass(), m_selectionModels);
        }
    }
    FrontEnd::StepPreview(Preview(), m_selectionModels, Time());
}

// 0x66a050: the window's base; 0x63e460: the preview in its own pass, without clearing the depth (it is tested
// against the selection pass's, as in the original); and 0x63e0a0: the rest, on top.
void CharacterSelectScene::DrawTheCreateWindow(Render::Frame::SceneCanvas& canvas)
{
    if (!m_create.IsOpen())
    {
        return;
    }
    const Render::CanvasTransform windows = WindowCanvas();
    const Render::CanvasScope center(canvas.sprites, windows);
    const Core::PixelSize screen = canvas.sprites.Screen();
    m_create.DrawBase(canvas.sprites);
    canvas.flushSprites();
    const Ui::Rect box = m_create.PreviewBox(screen);
    m_previewCamera = FrontEnd::PreviewCamera(Preview());
    const Actors::Drawing::DrawnObject drawn = FrontEnd::DrawnPreview(Preview());
    const Render::Pass3D pass = Render::MakePass3D(
        canvas.screen,
        Render::ScreenLayout::For(canvas.screen).PanelViewport(windows, FrontEnd::PreviewViewportOf(box, screen)), 0,
        m_previewCamera);
    canvas.models.Begin(pass);
    if (m_context.world != nullptr)
    {
        // Q-C410: 0x63e3e0 builds it with 0x511290 (0x63e409), which sets its +0x11c to 1 and gives it its buffer
        // (+0x120); 0x63e637 → 0x50ba30 → 0x602e90 → 0x5ffdf0 poses it there (0x5fff13..0x5fff4c) and not in the
        // global. 0x50ba30 calls with the second argument at 1
        // (0x5ffdf0 at 0x50baed, 0x602e90 at 0x50bd81): the bones stay in the model (0x4eb860 with the flag at 0) and
        // 0x4ebc80 runs with Translate at 1, the normal without the class scale (5.9 to 9.1) for the per-vertex light.
        Kernel::PoseBuffer own;
        own.bones = Preview().bodyPose;
        if (auto result = Actors::Drawing::PublishPose(own, m_selectionModels, drawn, false); !result.HasValue())
        {
            m_failure = result.Error();
            return;
        }
        Actors::Drawing::DrawObjectFromMeshes(canvas.models, m_selectionModels, drawn, canvas.frameClock, own.meshes);
        Preview().bodyPose = std::move(own.bones);
    }
    else
        Actors::Drawing::DrawObject(canvas.models, m_selectionModels, drawn, canvas.frameClock);
    canvas.flushModels();
    const Ui::TextureSizes sizes = [this](Render::TextureSlot slot) { return BufferSize(slot); };
    FrontEnd::DrawCreateWindow(m_create.View(canvas.text, screen), canvas.sprites, canvas.text, sizes, screen);
}

std::optional<Kernel::SceneId> CharacterSelectScene::Next() const
{
    return m_next;
}

bool CharacterSelectScene::WantsToQuit() const
{
    return m_quit;
}

bool CharacterSelectScene::WantsTextInput() const
{
    return m_notice.WantsTextInput() || m_create.WantsTextInput();
}

std::optional<std::string> CharacterSelectScene::Failure() const
{
    return m_failure;
}

CharacterSelectScene::Windows CharacterSelectScene::WindowsNow() const
{
    return Windows{
        m_ui, m_bar, m_create, m_notice, m_escape, m_hovered, m_waitingForTheDeletion, m_waitingForTheCreation};
}

const Kernel::ActorState& CharacterSelectScene::PreviewActor() const
{
    return Preview();
}

bool CharacterSelectScene::HoldsTheLastFrame() const
{
    // 0x634680 returns with al = 0 while 0x7d3a13f is 0 or the state is before 0x33, and without that true 0x637700
    // does not present the frame (0x6385e1..0x6385f7): the login's last one stays. Until a step saw the list (and
    // counted the first of its own), except with an open notice, which MuRet shows.
    return m_session != nullptr && (m_steps == 0 || WaitingForTheList()) && !m_notice.IsOpen();
}
} // namespace Client::Scenes
