#pragma once

#include "GameApi.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Render/CanvasTransform.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Pass3D.h"
#include "Camera/GameCamera.h"

#include "Joints/EffectSpawner.h"
#include "Joints/JointPace.h"
#include "Session/CharacterDrawHooks.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Core/PixelSize.h"
#include "FrontEnd/LoginViews.h"
#include "Tables/TextTable.h"
#include "Kernel/CharacterAppearance.h"
#include "Input/InputState.h"
#include "Models/ModelTextureSlots.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Kernel/CharacterHead.h"
#include "Kernel/HelperTable.h"
#include "Actors/FullSetScan.h"
#include "Tables/GameData.h"
#include "Scenes/FrameScript.h"
#include "Scenes/IScene.h"
#include "Assets/LoadedWorld.h"
#include "Session/ModuleStates.h"
#include "Terrain/DynamicWorldLight.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainLighting.h"
#include "Weather/Leaves.h"
#include "Particles/ParticleDrawing.h"
#include "Particles/Sprites.h"
#include "Kernel/WorldObject.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Render/Frame/SceneWorld.h"
#include "FrontEnd/LoginModels.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Assets/SceneTextures.h"
#include "Assets/WorldModels.h"
#include "Kernel/WorldState.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginWindow.h"
#include "Ui/MenuBar.h"
#include "Ui/NewUi.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"
#include "FrontEnd/ServerListWindow.h"
#include "Gui/LoginWindows.h"
#include "Gui/MessageWindows.h"
#include "Gui/OptionsPanelWindow.h"
#include "Gui/OptionsTarget.h"
#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Kernel
{
struct HudState;
struct PoseBuffer;
} // namespace Client::Kernel

namespace Client::Actors::Drawing
{
struct ItemDrawResources;
} // namespace Client::Actors::Drawing

namespace Client::Effects
{
struct ModelEffectStepServices;
} // namespace Client::Effects

// Scene 2: the login of 0x634c60, entered with 0x6349a0 and drawn with 0x6350b0 (06 § «El login, al entrar» and §
// «El login, el dibujo»), with the logo and the character (FrontEnd/LoginModels.h) and without the music. With the
// session, its UI: the server list while the session waits for the choice, with the bottom bar, which opens with it
// and stays until leaving; the account while it waits for account and password, and the notices of 06 § Los avisos.
// The session says which window goes: the scene checks it on each step and, with what the player asks, calls it.
//
// Each step handles only the top window (the notice, the account or the list): so the Enter that closes one does not
// reach the one that opens in the same step. Without a notice, also the bar, whose buttons do not overlap the
// account's or the list's (Q-C84). The OK of notices 0x1a, 0x1c, 0x6f and 0x70 closes the game (Q-C69): the scene
// says so in WantsToQuit.
namespace Client::Scenes
{
// The three bottom texts, by their index in Text.bmd.
inline constexpr std::size_t LoginLeftText = 454;
inline constexpr std::size_t LoginRightText = 455;
inline constexpr std::size_t LoginVersionText = 456;

// The 456 with the version, like 0x635464's sprintf but without using the text as a format (Q-C61): the first "%s"
// becomes `version` and the rest stays as is, other "%" too. Without "%s", the text as is.
[[nodiscard]] GAME_API std::string PlaceVersion(std::string_view text, std::string_view version);

class GAME_API LoginScene final : public IScene
{
public:
    // `data`, `models` and `session` must outlive the scene. `session` is nullptr without a server (Main without host):
    // the scene draws and does not connect. `version` is the game's, as WinMain builds it (0x4b91ad). `models` has the
    // character's (GameModels). `seed` is the one of the rand() of the character's action (0x634c60) without the
    // context's ClothWorld, which brings the CRT's rand() that Main uses: the tests fix it. `gameSlots` is the
    // loading's slot table (GameModels::TextureSlots), which the world continues from 0x41c like the original's global;
    // without it, an empty one.
    LoginScene(const SceneContext& context, const Tables::GameData& data, const Models::IModelLibrary& models,
               Session::ServerSession* session, std::string_view version, std::mt19937::result_type seed,
               const Models::ModelTextureSlots* gameSlots = nullptr);

    // The windows keep this (the size of the textures): it is neither copied nor moved.
    LoginScene(const LoginScene&) = delete;
    LoginScene& operator=(const LoginScene&) = delete;
    ~LoginScene() override;

    // Like 0x6349a0, on each entry: world 55's terrain (0x61a560, LoadedWorld; without it, the login goes without
    // terrain and the terrain light is 0), its objects (0x616ec0, WorldModels and the .obj; without them, only the
    // logo), LoginTextureSet (0x61c7c0), the logo and its textures (from the next slot the world leaves),
    // WindowTextureSet (from 0x61ccb0), the ConnectServer (0x4c1340, ServerSession::Start), the logo and the character
    // in place and the route count at −1. A missing texture stops before connecting; an unreadable Logo03.bmd does not
    // (0x60da30 skips it).
    Core::Expected<void, std::string> Enter() override;
    // 0x634c60: the character's action (with the context's clock), the objects and the logo (0x606560), the character
    // (0x508f00) and the routes (0x633920); then the UI in the step (Q-C81): what the session asks for, the top window
    // and, without a notice, the bar. The SceneManager runs the session before.
    void Step(const Input::InputState& input) override;
    // 0x6350b0 without the fade (Q-C66) or what is common to the scenes: in the 3D pass, the terrain, the character
    // (0x510d00), the horse and the objects with the logo (0x6046a0), except with the credits open; at the end the UI,
    // each window with the normal blend.
    void Render(Render::Frame::SceneCanvas& canvas) override;
    // Closes the windows and releases their slots, the world's, the logo's and the credits' illustrations, and with
    // them the map's objects, the pools and the actors (0x61c9f0).
    void Leave() override;
    // The selection with the login accepted (SessionState::LoggedIn), like 0x634dce with the 0x14.
    [[nodiscard]] std::optional<Kernel::SceneId> Next() const override;
    // With the OK of a notice that closes the game (Q-C69).
    [[nodiscard]] bool WantsToQuit() const override;
    // The three texts, the server list, the Esc window and the account window's title.
    void TextsChanged() override;
    // With the account window open: it is the top one, because a notice closes it on opening.
    [[nodiscard]] bool WantsTextInput() const override;
    // While the session connects to the CS or the GS, and until a scene step saw the current state: the original uses a
    // blocking connect (0x4c1340, which calls 0x4e8570: to the CS from 0x6349a0, before the login's first frame, and
    // from cancel, 0x642837; to the GS from 0x4e3396), and the last frame stays on screen until it ends (Q-C85). So the
    // first frame drawn after it brings what the step opened. Until the step and not only while connecting: a connect
    // that fails right away comes out in the Poll, which can come without a step before the draw (after Enter, or in a
    // frame without steps).
    [[nodiscard]] bool HoldsTheLastFrame() const override;
    // During a connect, discards the undrawn time of the object effects, the cloth and the scepter: the next draw runs
    // one frame of each. Keeps the pool, the samples, the cloths and the other clocks.
    // The character's head as the last step left it (0x505de0), the one it draws.
    [[nodiscard]] const Kernel::CharacterHead& Head() const;
    [[nodiscard]] std::optional<std::string> Failure() const override;

    // The windows as the last step left them, read by the tests' probes.
    struct Windows
    {
        const Ui::NewUi& ui;
        const FrontEnd::ServerListWindow& serverList;
        const Ui::MenuBar& menuBar;
        const FrontEnd::LoginWindow& login;
        const Ui::NoticeWindow& notice;
        const FrontEnd::EscapeWindow& escape;
        const FrontEnd::CreditsWindow& credits;
    };
    [[nodiscard]] Windows WindowsNow() const;
    // The character the frame draws (0x510d00 → 0x50ba30): the step's body and head, the terrain light at its place
    // plus its own, and its cloth and the scene's sprite table. What hangs (the scepter with its glow) goes apart, with
    // DrawCharacterTail.
    [[nodiscard]] Actors::Drawing::DrawnCharacter TheCharacterToDraw();
    // 0x505820 with the drawn character (Actors/FullSetScan.h), on WorldState: it reads the full set from the effect
    // tail.
    Actors::FullSetScan ScanTheCharacter(const Kernel::CharacterAppearance& appearance);

    // The entry, the step and the draw as tables of stages (Scenes/FrameScript.h), in the original's order. Their
    // frames are defined in LoginScene.cpp.
    struct EnterFrame;
    struct StepFrame;
    struct DrawFrame;
    // 0x6349a0, from world 55 (0x6349bc) to the commands window (0x634bf0); MuRet requests the music (0x634c31) on the
    // first step.
    [[nodiscard]] static std::span<const FrameStage<EnterFrame>> EnterStages();
    // The original's frame around the login's step: the connect, the scene and the cloth's wind (0x637cec).
    [[nodiscard]] static std::span<const FrameStage<StepFrame>> StepStages();
    // The scene with its session: what the session changed, the new UI (0x63778c, before 0x634c60), the world, the Esc
    // (0x634d2c) and what the scene asked of the session.
    [[nodiscard]] static std::span<const FrameStage<StepFrame>> SceneStepStages();
    // 0x634c60's world, from the gesture (0x634cca) to the routes (0x634d27); the open credits end it (0x634cf0).
    [[nodiscard]] static std::span<const FrameStage<StepFrame>> WorldStepStages();
    // 0x6350b0, from the camera (0x635101) to the cursor (0x635560).
    [[nodiscard]] static std::span<const FrameStage<DrawFrame>> DrawStages();
    // 0x6350b0's 3D pass, from the credits (0x6351f0), which end it, to the leaves (0x63522b).
    [[nodiscard]] static std::span<const FrameStage<DrawFrame>> WorldPassStages();

private:
    // ADR 0030: a draw stage whose joints live their life in draws (Joints/JointPace.h).
    template <auto Stage> static StageResult MakingJoints(DrawFrame& draw);
    // 0x60da30 and 0x60d5f0 with the 0xa2 (LoginLogoFile), without a 0x60d530 before (Q-C92).
    [[nodiscard]] Core::Expected<void, std::string> LoadTheLogo();
    StageResult ResetTheEntry(EnterFrame& entry);
    StageResult LoadTheWorld(EnterFrame& entry);
    StageResult LoadTheTextures(EnterFrame& entry);
    StageResult LoadTheWindowTextures(EnterFrame& entry);
    StageResult ArmTheWindows(EnterFrame& entry);
    StageResult ConnectToTheServer(EnterFrame& entry);
    StageResult EmptyTheMessages(EnterFrame& entry);
    StageResult CloseTheCommands(EnterFrame& entry);
    void LoadTheTerrain();
    void RetainTheTerrain();
    void LoadTheObjects();
    // 0x604ab0 with the 0xa2: the routes' light and the advance to +0xd8.
    void StepTheLogo(Kernel::WorldObject& logo) const;
    StageResult PlaceTheModels(EnterFrame& entry);
    void DetachTheDragonOwner();
    [[nodiscard]] Core::Expected<void, std::string> PlaceTheCharacter();
    StageResult FollowTheConnection(StepFrame& step);
    StageResult StepTheScene(StepFrame& step);
    StageResult BlowTheClothWind(StepFrame& step);
    StageResult FollowTheSession(StepFrame& step);
    StageResult StepTheNewUi(StepFrame& step);
    StageResult StepTheWorld(StepFrame& step);
    StageResult OpenTheEscapeWindowOnEsc(StepFrame& step);
    StageResult FollowTheSessionAgain(StepFrame& step);
    StageResult TakeTheGesture(StepFrame& step);
    StageResult StopForTheCredits(StepFrame& step);
    StageResult LightTheTerrain(StepFrame& step);
    StageResult StepTheObjects(StepFrame& step);
    StageResult StepTheHorse(StepFrame& step);
    StageResult StepTheEmbers(StepFrame& step);
    StageResult StepTheCharacters(StepFrame& step);
    // 0x52d220 (0x634d18): 0x44dc40(0, 0, 0) and 0x5208a0 with each live effect of the world's table, in its order,
    // with the CRT's rand(): the dragon through Effects::StepGameModelEffect and the 0x59's meteor 0xc2/9 through
    // Effects::StepWizardModelEffect.
    StageResult StepTheModelEffects(StepFrame& step);
    [[nodiscard]] Effects::ModelEffectStepServices ModelEffectServices(Kernel::WorldState& world,
                                                                       Models::ClothWorld& cloth);
    // 0x53c670 (0x634d1d), between the model effects and the particles: the step of the world's joints
    // (WorldState::DrawTail), with the game's globals, like the selection (SelectionWorld::StepEffects).
    StageResult StepTheJoints(StepFrame& step);
    // 0x5446e0 (0x634d22): the game scene's, with the owner of the particles that follow an effect (the meteor's trail
    // 0x5f2/0x24).
    StageResult StepTheParticles(StepFrame& step);
    StageResult AdvanceTheRoutes(StepFrame& step);
    // 0x5f93c0 on the login's terrain, or nothing without it.
    [[nodiscard]] std::function<double(float, float)> TerrainHeight();
    // 0x5767b88: the world clock in ms, or 0 without a clock.
    [[nodiscard]] float WorldClock() const;
    // 0x444010 (0x44453f..0x4445d9), after the horse's step: the breath, with `drawn`, the horse as the previous draw
    // left it (before this step).
    void BreatheTheHorse(const Kernel::DarkHorse& drawn);
    // Where `offset` lands on bone `bone` of the global pose buffer (0x68b181c) when the step arrives: left by the last
    // model posed without its own buffer in the previous draw that has that bone and is not dummy (LastPosedBonePoint),
    // in the world: the dragon (0x52d620) goes after the horse (0x4453b0), but its bone 27 is dummy, so the horse's
    // stays at
    // 27. Before the first draw, (0, 0, 0).
    [[nodiscard]] glm::vec3 GlobalPosePoint(std::size_t bone, const glm::vec3& offset,
                                            const Kernel::DarkHorse& drawnHorse) const;
    StageResult PlaceTheCamera(DrawFrame& draw);
    StageResult DrawTheBackgrounds(DrawFrame& draw);
    StageResult CutTheTrapezoid(DrawFrame& draw);
    StageResult DrawTheWorldPass(DrawFrame& draw);
    StageResult DrawTheEyePass(DrawFrame& draw);
    StageResult DrawTheSands(DrawFrame& draw);
    StageResult EndTheScene(DrawFrame& draw);
    StageResult DrawTheTexts(DrawFrame& draw);
    StageResult DrawTheNotices(DrawFrame& draw);
    StageResult DrawTheWindows(DrawFrame& draw);
    StageResult DrawTheCursor(DrawFrame& draw);
    StageResult SkipTheWorldForTheCredits(DrawFrame& draw);
    StageResult DrawTheTerrain(DrawFrame& draw);
    StageResult DrawTheCharacters(DrawFrame& draw);
    void DrawTheCharacter(DrawFrame& draw, Kernel::ActorState& actor);
    StageResult DrawTheHorse(DrawFrame& draw);
    StageResult DrawTheObjects(DrawFrame& draw);
    StageResult DrawTheJoints(DrawFrame& draw);
    StageResult DrawTheModelEffects(DrawFrame& draw);
    StageResult MarkTheSpritesSeen(DrawFrame& draw);
    StageResult DrawTheLeaves(DrawFrame& draw);
    // 0x5fc35b..0x5fc36a, in 0x5fc260(0): the ground marks the game left on (Q-C233), over the terrain.
    void DrawTheGroundMarks(Render::ModelBatch& batch);
    // 0x4182f0: the raven, if it passes the trapezoid (if not, MissTheView), and its pose for the spark.
    void DrawTheRaven(Render::Frame::SceneCanvas& canvas, Kernel::PoseBuffer* carry = nullptr);
    // 0x50db57..0x510a7a with the character, after its body, with the item tables of its parts; an error stays in
    // m_failure.
    void DrawTheTail(Render::Frame::SceneCanvas& canvas, Kernel::ActorState& actor,
                     const Actors::Drawing::DrawnCharacter& character, const Actors::Drawing::ItemDrawResources& items,
                     const Actors::FullSetScan& scan);
    void CopyTheTailSprites();
    // The particle pass's cut, in the log: once per entry.
    void ReportParticleFailure(const Particles::ParticleDrawingFailure& failure);
    // The terrain light at (x, y), or 0 without the world's.
    [[nodiscard]] glm::vec3 TerrainLightAt(const glm::vec3& position) const;
    // The bottom texts, measured as they are drawn (`screen` is the physical screen): the two on the center canvas's
    // area and the version on the left one's.
    [[nodiscard]] FrontEnd::LoginTextsView TextsView(const Render::Text::ITextMeasure& measure,
                                                     Core::PixelSize screen) const;
    // 0x63552a..0x63553f: the notices and the old area, before the UI.
    void DrawTheMessages(Render::Frame::SceneCanvas& canvas, Kernel::HudState& hud);
    // What changed in the session since the last step: opens or closes the windows.
    void FollowSession();
    void ShowTheServerList();
    void AskForTheCredentials();
    // The reply to F4 03 (0x4e3341), whether it connects or not: the 481 in the message area, once per address.
    void NoticeTheServerAddress();
    // 0x555190 with Text.bmd text `index` as system and without a name: 0x6e57a4's and 0x5767974's are at 0.
    // `arguments` go to the text's marks, which the original uses as a format (Q-C61).
    void AddTheMessage(std::size_t index, std::span<const std::string_view> arguments = {});
    void OnServerClick(const FrontEnd::ServerClick& click);
    void OnLoginRequest(FrontEnd::LoginRequest& request);
    void OnNoticeClosed(Ui::NoticeId notice);
    // 0x6411b0: the menu opens the Esc one and the credit button, the credits.
    void OnMenuBarClick(Ui::MenuBarClick click);
    // 0x647d40: what happened in the Esc one.
    void OnEscapeEvent(const FrontEnd::EscapeWindowEvent& event);
    // 0x641203: the F4 06, the credits with 0x65f690 and what happened when opening them.
    void OpenTheCredits();
    // What happened in the credits on opening them or in a step: each close (0x63f9a0) sends the F4 06, and a new
    // illustration (0x63fc50) is uploaded.
    void FollowTheCredits(const FrontEnd::CreditsStep& step);
    void ReleaseTheIllustrations();
    // 0x634c31: main_theme.mp3, once per entry. The original asks after its blocking connect to the CS (0x6349eb), so
    // here the first step with that connect over asks, and the held loading frame stays silent.
    void RequestTheMusic();
    // 0x65fc30 at the start of the step, like 0x637700 before 0x634c60: each window in its turn.
    void StepTheWindows(const Input::InputState& input);
    void StepTheWindow(Ui::NewUiWindow& window, Ui::NewUiTurn turn, const Input::InputState& input);
    // Where the windows lie (ADR 0031): the scene canvas of the last frame's screen, so the ones that center
    // themselves stay in the middle and the bar reaches the screen's edges, as in the original.
    [[nodiscard]] Render::CanvasTransform WindowCanvas() const;
    // The credits keep the center canvas: their illustrations scale by each side of their screen.
    [[nodiscard]] Render::CanvasTransform CreditsCanvas() const;
    // Opens the documents and gives each window its zones; or, with no host or a document that fails to open, leaves
    // every window with the original's boxes (LoginSceneGui.cpp).
    void OpenTheDocuments();
    // The texts' and the windows' documents at their turns of the frame (LoginSceneGui.cpp).
    void DrawTheTextsOn(Render::Frame::SceneCanvas& canvas);
    void DrawTheWindowsOn(Render::Frame::SceneCanvas& canvas, Kernel::HudState& hud);
    void DrawTheCursorOn(Render::Frame::SceneCanvas& canvas, const Input::InputState& input);
    // The windows back to their original boxes, before the documents whose zones they read go.
    void CloseTheDocuments();
    // 0x65f690: opens the window with its own and raises it with the focus.
    void OpenNotice(Ui::NoticeId notice);
    void OpenTheEscapeWindow();
    void OpenTheOptions();
    // The panel in place of the options (+0x7e8), before the windows: Esc closes it with sound 0x19 (0x41ed10) and
    // takes the press, an open list of it first and without sound; its accept() and cancel() close it without sound, as
    // the old close button did. While it is open the account window gets no keys (StepTheWindow).
    void StepTheOptions(const Input::InputState& input);
    // The account window, with the chosen server's title. With `focus`, 0x643560's reopening: 0x469370 on that field.
    void OpenLogin(std::optional<FrontEnd::LoginFocus> focus = std::nullopt);
    // The notice of a failed session: 0x6f with another version, 0x70 with the rest.
    void ShowFailure();
    [[nodiscard]] std::string LoginTitle() const;
    // The three bottom texts, from the table.
    void ReadTheTexts();
    [[nodiscard]] Assets::TextureBufferSize BufferSize(Render::TextureSlot slot) const;

    [[nodiscard]] Camera::GameCamera& CameraState();
    [[nodiscard]] Camera::GameCameraInput& CameraInputState();
    // The global trapezoid of the last 0x5fb570 (Camera::CameraState::trapezoid), any scene's.
    [[nodiscard]] Terrain::TerrainPolygon& SharedTerrainPolygon();
    [[nodiscard]] Kernel::WorldState& CharacterWorld() const;
    // The dynamic light (Terrain::TerrainState::dynamicLight), which the selection and the game go on with.
    [[nodiscard]] Terrain::DynamicWorldLight& DynamicLight() const;
    // The context's module states, or the local ones of the tests without them.
    [[nodiscard]] Session::ModuleStates& States() const;
    [[nodiscard]] Models::ClothWorld& CharacterRandomWorld();

    SceneContext m_context;
    // View tests without main's globals use the same pool and step, with a local owner on the heap.
    std::unique_ptr<Kernel::WorldState> m_localWorld;
    std::unique_ptr<Session::ModuleStates> m_localStates;
    Models::ClothWorld m_localCloth;
    std::optional<std::string> m_failure;
    // Explicit fallback for tests without a full context; main always provides both globals.
    Camera::GameCamera m_localCamera;
    Camera::GameCameraInput m_localCameraInput;
    std::vector<std::optional<int>> m_objectEffectRandoms;
    const Models::IModelLibrary& m_models;
    Session::ServerSession* m_session;
    const Tables::TextTable* m_texts;
    Assets::SceneTextures m_textures;
    Assets::SceneTextures m_windowTextures;
    // The one from SceneWorlds.h: the 55.
    std::optional<Render::Frame::SceneWorld> m_world;
    Assets::LoadedWorld m_terrain;
    // The terrain's block range with the login camera (0x5fbb00): the loading initializes it; each draw updates it for
    // the next step. The trapezoid (0x5fb570) is the world's global.
    Terrain::TerrainRange m_terrainRange;
    Render::Camera3D m_drawnCamera;
    // The light alone, if the terrain could not be read and its light could (Terrain::LoadTerrainLighting).
    std::unique_ptr<Terrain::TerrainLighting> m_lighting;
    const Models::ModelTextureSlots* m_gameSlots;
    // The models of Object56\ and the records of EncTerrain56.obj, from each entry.
    Assets::WorldModels m_worldModels;
    std::vector<Data::Terrain::TerrainObject> m_objectRecords;
    // The world objects as 0x606660 creates them, MuRet's own after them (Terrain::AddedObjectsOf), and the logo at the
    // end (0x61c7c0 creates it after the world load).
    std::vector<Kernel::WorldObject> m_objects;
    // The rand() of MuRet's own objects' draw (Kernel::WorldObject::addedByMuRet).
    Crt::CrtRandom m_addedRandom;
    std::optional<std::size_t> m_logoIndex;
    // A frame's sprites (0x760f990): the cloth's sparkles and the scepter's glow.
    Particles::FrameSprites m_sprites;
    // What each joint's own step left for the draw, for the 60 FPS steps up to the next mark (Joints/JointPace.h).
    Joints::JointEmissions m_jointEmissions;
    // The leaves (0x75e34b8): on map 55, the 80 embers.
    Weather::Leaves m_leaves;
    // Whether a frame was drawn since entering: before, the global pose buffer has nothing of the login (P-C26).
    bool m_drawnSinceEntering = false;
    // Whether a step ran since entering: before, 0x6350b0 does not draw (0x7d3a13d, which the step sets).
    bool m_steppedSinceEntering = false;
    bool m_musicRequested = false;
    bool m_particleFailureReported = false;
    // The sprites of what hangs and of the character's effects (the scepter's glow, 0x509340), copied to the scene's.
    Particles::FrameSprites m_tailSprites;
    // The logo: its model, its meshes' slots from where the world ended and its textures.
    FrontEnd::SingleModelLibrary m_logo;
    std::optional<Models::ModelTextureSlots> m_logoSlots;
    std::optional<Assets::SceneTextures> m_logoTextures;
    FrontEnd::LoginRoutes m_routes;
    // The horse it rides (0x443fa0(0xbf, …) of 0x6349a0): it follows the character.
    Kernel::DarkHorse m_horse;
    // The Dark Lord's cloth (0x50ba30), between frames.
    Actors::Drawing::CharacterCloth m_characterCloth;
    // The game's version, which the third text names.
    std::string m_gameVersion;
    // The three texts, or empty without Text.bmd. The version one, already built.
    std::optional<std::string_view> m_left;
    std::optional<std::string_view> m_right;
    std::optional<std::string> m_version;

    FrontEnd::ServerListWindow m_serverList;
    // The list opens it and it stays open until leaving (06 § Las ventanas de la UI nueva).
    Ui::MenuBar m_menuBar;
    FrontEnd::LoginWindow m_login;
    Ui::NoticeWindow m_notice;
    FrontEnd::EscapeWindow m_escape;
    // The options panel in place of the options (+0x7e8), and what it changes, which outlives its window.
    std::unique_ptr<GameGui::OptionsTarget> m_optionsTarget;
    GameGui::OptionsPanelWindow m_options;
    // The credits (+0x4578), with GameData's credit.bmd table.
    FrontEnd::CreditsWindow m_credits;
    // The login's season1 documents (front end Task 4): none without a GUI host, and then nothing of the windows is
    // drawn and each keeps its original boxes.
    std::unique_ptr<GameGui::LoginWindows> m_documents;
    // The message area's and the centred notices' documents.
    std::unique_ptr<GameGui::MessageWindows> m_messages;
    // The credits' illustration pair (0x6f8 and 0x6f9) that the last 0x63fc50 uploaded.
    std::optional<Assets::SceneTextures> m_illustrations;
    // The new UI's manager: the windows' order, focus and mouse.
    Ui::NewUi m_ui;
    // The session state the last step saw, to open each window once.
    std::optional<FrontEnd::SessionState> m_seen;
    // Whether the last step saw the F4 03 address in the session.
    bool m_sawTheAddress = false;
    // The last frame's screen: the windows place themselves and read the mouse on its center canvas. Until the first,
    // the reference one.
    Core::PixelSize m_screen = Render::ReferenceScreen;
    bool m_quit = false;
    // Who creates the joints of the character's draw (0x530860).
    Session::CharacterDrawHooks m_characterDrawHooks;
    Joints::EffectSpawner m_effectSpawner;
};
} // namespace Client::Scenes
