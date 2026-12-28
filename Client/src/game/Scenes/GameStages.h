#pragma once

#include "Kernel/DrawTailState.h"
#include "Math/OriginalRotation.h"
#include "Camera/GameCamera.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Gui/WorldLabelWindows.h"
#include "Hud/BarView.h"
#include "Hud/WorldLabelsView.h"
#include "Maps/MapId.h"
#include "Npc/NpcWindows.h"
#include "Pathfinding/PathCell.h"
#include "Protocol/Outgoing.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameFrame.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

namespace Client::Render::Frame
{
struct SceneCanvas;
} // namespace Client::Render::Frame
namespace Client::Actors::Drawing
{
struct GameItemRenderState;
struct ItemDrawContext;
struct ItemSpecialDrawContext;
} // namespace Client::Actors::Drawing

namespace Client::Assets
{
class FaunaModels;
} // namespace Client::Assets

namespace Client::Chat
{
struct GameChatContext;
} // namespace Client::Chat

namespace Client::Effects
{
struct ArrowStepContext;
class ModelEffects;
} // namespace Client::Effects

namespace Client::Fauna
{
struct FaunaDrawContext;
} // namespace Client::Fauna

namespace Client::Input
{
class InputState;
} // namespace Client::Input

namespace Client::Items
{
struct InventoryServices;
} // namespace Client::Items

namespace Client::Kernel
{
struct GameDrawTailState;
class KalimaWater;
struct ObjectModelStepState;
struct PoseBuffer;
struct WorldObject;
} // namespace Client::Kernel

namespace Client::Models
{
struct ClothWorld;
} // namespace Client::Models

namespace Client::Particles
{
class FrameSprites;
class Particles;
} // namespace Client::Particles

namespace Client::Session
{
class ServerSession;
} // namespace Client::Session

namespace Client::Terrain
{
class DynamicWorldLight;
struct TerrainLighting;
struct WorldTerrain;
} // namespace Client::Terrain

// The game scene's stages and the parts they share, over its GameFrame: what GameScene's step (0x636290, the tables
// of GameStepStages.cpp) and draw (0x63723a) run. Internal to the scene.
namespace Client::Scenes
{
// 0x6362b2..0x63693a: only the scene's first step.
[[nodiscard]] Core::Expected<void, std::string> StepEntry(GameFrame& frame);
// 0x638640..0x638699 (Q-C70): with the GameServer connection closed, dialog 0x70 again on every step; the first
// time, the log line (0x7d3a148) and, if the server closed it (FD_CLOSE, 0x4b321a), text 3 as a system message.
[[nodiscard]] Core::Expected<void, std::string> FollowTheLostConnection(GameFrame& frame);
// MuRet: the options panel at the dialogs' step point, before them, so its Esc is read first (GameSceneUi.cpp).
[[nodiscard]] Core::Expected<void, std::string> StepTheOptionsPanel(GameFrame& frame);
// The WndProc's mouse buttons and 0x623e70, the dialogs, before the scene's logic (GameSceneUi.cpp).
[[nodiscard]] Core::Expected<void, std::string> StepTheDialogs(GameFrame& frame);
// 0x636ded..0x63705b: the step's UI block.
[[nodiscard]] Core::Expected<void, std::string> StepTheUi(GameFrame& frame);
// What the chat input reads and where it sends through (Session::ServerSession::WorldSender).
[[nodiscard]] Chat::GameChatContext ChatContext(GameFrame& frame);
// What picking up, dropping and equipping ask for outside: those of SceneContext::worldEntry and sending the 24
// (Items::Out::SendItemMove).
[[nodiscard]] Items::InventoryServices InventoryContext(GameFrame& frame);
// 0x5fc260(1) and 0x5fac90 with the mouse ray (MoveHero and the C1 23): the terrain cell under the mouse or
// nothing.
[[nodiscard]] Core::Expected<std::optional<Pathfinding::PathCell>, std::string> GroundUnderTheMouse(GameFrame& frame);
// Sending the NPC windows through the session (Session::ServerSession::WorldSender); without it, empty.
[[nodiscard]] Npc::NpcWindowSender NpcWindowSenderOf(Session::ServerSession* session);
// 0x637078: 0x608880, the floor items that fall.
[[nodiscard]] Core::Expected<void, std::string> StepTheFloorItems(GameFrame& frame);
// 0x63710f: 0x508f00, the characters on the last draw's retained trapezoid; Ctrl for 0x558eb0 in the hero's skill
// (CL9 milestone 3).
[[nodiscard]] Core::Expected<void, std::string> StepTheCharacters(GameFrame& frame);
// 0x63711e: 0x52d220, the effects with a model.
[[nodiscard]] Core::Expected<void, std::string> StepTheModelEffects(GameFrame& frame);
// 0x637123: 0x53c670, the joints.
[[nodiscard]] Core::Expected<void, std::string> StepTheJoints(GameFrame& frame);
// 0x637128: 0x5446e0, the wind and the particles.
[[nodiscard]] Core::Expected<void, std::string> StepTheParticles(GameFrame& frame);
// 0x637138: 0x403590, the camera tour.
[[nodiscard]] Core::Expected<void, std::string> StepTheCameraTour(GameFrame& frame);
// What an arrow's step and hit (0x5208a0, 0x520170) read from the frame; `terrainHeight` is TerrainHeightOf's.
[[nodiscard]] Effects::ArrowStepContext ArrowContext(GameFrame& frame,
                                                     const std::function<double(float, float)>& terrainHeight);
// 0x63710a: 0x59adf0, MoveHero, with the step's mouse.
[[nodiscard]] Core::Expected<void, std::string> StepTheHero(GameFrame& frame);
[[nodiscard]] Core::Expected<void, std::string> StepTheFauna(GameFrame& frame);
[[nodiscard]] Core::Expected<void, std::string> StepTheLeaves(GameFrame& frame);
[[nodiscard]] const Terrain::WorldTerrain& StepTerrain(const GameFrame& frame);
// The current map's terrain (Terrain::TerrainState::current); StepTerrain adds the selection's in map 54.
[[nodiscard]] const Terrain::WorldTerrain& MapTerrain(const GameFrame& frame);
// The dynamic light (Terrain::TerrainState::dynamicLight), the one the login and the selection leave.
[[nodiscard]] Terrain::DynamicWorldLight& DynamicLight(const GameFrame& frame);
// The models a creation loads (Assets::AssetsState::fauna), which outlive the map.
[[nodiscard]] Assets::FaunaModels& LoadedFaunaModels(const GameFrame& frame);
// 0x63706a: 0x606560 with the seen objects (StepGameWorldObjects); the other maps stop if there is one.
[[nodiscard]] Core::Expected<void, std::string> StepTheObjects(GameFrame& frame);
// The object models of `map` (0x616ec0, WorldModels) and their textures, which the original reads in 0x61a560, on
// loading; MuRet, the first time the draw or the step asks for them.
[[nodiscard]] Core::Expected<void, std::string> LoadTheObjectModels(GameFrame& frame, Maps::MapId map);
// The tiles and the grass of `map` on the GPU, which the original uploads in 0x61a560, on loading.
[[nodiscard]] Core::Expected<void, std::string> UploadTheTiles(GameFrame& frame, std::uint8_t map);
// The world pass's stages (0x637410, GameDrawStages.cpp's table), over the frame's canvas, trapezoid and pass.
[[nodiscard]] StageResult SetTheCastleSiegeFog(GameFrame& frame);
[[nodiscard]] StageResult CastTheMouseRay(GameFrame& frame);
[[nodiscard]] StageResult DrawTheTerrainPass(GameFrame& frame);
[[nodiscard]] StageResult DrawTheObjects(GameFrame& frame);
[[nodiscard]] StageResult DrawTheGroundEffects(GameFrame& frame);
[[nodiscard]] StageResult DrawTheBirds(GameFrame& frame);
[[nodiscard]] StageResult DrawTheCharacters(GameFrame& frame);
[[nodiscard]] StageResult DrawTheFloorItems(GameFrame& frame);
[[nodiscard]] StageResult DrawTheFish(GameFrame& frame);
[[nodiscard]] StageResult DrawTheHelpers(GameFrame& frame);
[[nodiscard]] StageResult RunTheEyePasses(GameFrame& frame);
[[nodiscard]] StageResult LiftTheCastleSiegeFog(GameFrame& frame);
// 0x637641: 0x59ec80, the frame's picking; then the map banner's upload and the 2D pass (0x637646..0x6376eb,
// GameInterfacePass.cpp).
[[nodiscard]] StageResult PickInTheFrame(GameFrame& frame);
[[nodiscard]] StageResult CheckTheMapBanner(GameFrame& frame);
[[nodiscard]] StageResult DrawThe2D(GameFrame& frame);
// What the birds and the fish (0x446b60, 0x6370f0) are drawn with: the frame's trapezoid, light and copies.
[[nodiscard]] Fauna::FaunaDrawContext FaunaDrawContextOf(GameFrame& frame);
// The step's input in the draw; without one, an input with nothing down.
[[nodiscard]] const Input::InputState& DrawInputOf(const GameFrame& frame);
// The frame's 0x60b3d0 globals, shared by what hangs from the characters (0x509340) and the floor items (0x608a00):
// `item` points at `special`.
void FillTheItemContexts(GameFrame& frame, Actors::Drawing::ItemSpecialDrawContext& special,
                         Actors::Drawing::ItemDrawContext& item, Core::Duration frameClock);
[[nodiscard]] Kernel::PoseBuffer& FramePoseCarry(GameFrame& frame);
[[nodiscard]] Particles::FrameSprites& FrameSpritesForDraw(GameFrame& frame);
void ObserveMapLoad(GameFrame& frame);
[[nodiscard]] Kernel::GameDrawTailState& FrameTail(GameFrame& frame);
[[nodiscard]] Terrain::TerrainLighting& FrameLighting(GameFrame& frame);
[[nodiscard]] Models::ClothWorld& FrameCloth(GameFrame& frame);
[[nodiscard]] Kernel::ObjectModelStepState& FrameModelState(GameFrame& frame);
[[nodiscard]] Actors::Drawing::GameItemRenderState& FrameItemRender(GameFrame& frame);
[[nodiscard]] Effects::ModelEffects& FrameEffects(GameFrame& frame);
[[nodiscard]] Particles::Particles& FrameParticles(GameFrame& frame);
[[nodiscard]] std::span<Kernel::WorldObject> FrameObjects(GameFrame& frame);
[[nodiscard]] Kernel::KalimaWater* FrameKalima(GameFrame& frame);
[[nodiscard]] std::uint8_t ReadFrameHeroCell(GameFrame& frame, bool x);
[[nodiscard]] Core::Expected<void, std::string> DrawKalimaWater(GameFrame& frame, Render::Frame::SceneCanvas& canvas);
Camera::GameCamera& CameraState(GameFrame& frame);
// timeGetTime() with the scene clock, in ms; without a clock, 0.
[[nodiscard]] std::uint32_t SystemTimeOf(const GameFrame& frame);
// The world clock (0x5767b88) with the scene clock, in ms; without a clock, 0.
[[nodiscard]] float WorldClockOf(const GameFrame& frame);
// "mapa N", for the errors that name the map.
[[nodiscard]] std::string MapText(Maps::MapId map);
// Sending through the session's GameServer (Session::ServerSession::WorldSender); without a session, empty.
[[nodiscard]] std::function<void(Protocol::Outgoing)> WorldSendOf(Session::ServerSession* session);
// 0x5f93c0, the terrain height of the step's terrain with the camera's fixed height; empty without heights or
// attributes.
[[nodiscard]] std::function<double(float, float)> TerrainHeightOf(GameFrame& frame);
Camera::GameCameraInput& CameraInputState(GameFrame& frame);
// The bar's documents for the HUD's step and draw (Hud::ModuleStates::bar); none without them.
[[nodiscard]] const Hud::BarPorts* BarPortsOf(const GameFrame& frame);
// The inventory's documents and their ports in RuntimeStates, opened at Enter and closed at Leave
// (GameSceneInventory.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheInventory(GameFrame& frame);
void CloseTheInventory(GameFrame& frame);
// The document of the numbers of every grid but the inventory's and its port in RuntimeStates, opened at Enter and
// closed at Leave (GameSceneGridNumbers.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheGridNumbers(GameFrame& frame);
void CloseTheGridNumbers(GameFrame& frame);
// The damage numbers' document, opened at Enter and closed at Leave; none without a GUI host (GameSceneDamage.cpp).
[[nodiscard]] Core::Expected<void, std::string> OpenTheDamage(GameFrame& frame);
void CloseTheDamage(GameFrame& frame);
// The pool's numbers of `mode`'s pass, over the world at the frame's draw point.
void DrawTheDamage(GameFrame& frame, std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
                   const Math::OriginalMatrix& view);
// The documents of the NPC's windows and their ports in NpcWindowState, opened at Enter and closed at Leave
// (GameSceneNpcWindows.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheNpcWindows(GameFrame& frame);
void CloseTheNpcWindows(GameFrame& frame);

// The documents of the chaos box, of the warehouse's keypad and of the pet trainer and their ports
// (GameSceneChaosAndTrainer.cpp).
[[nodiscard]] Core::Expected<void, std::string> OpenTheChaosAndTheTrainer(GameFrame& frame);
void CloseTheChaosAndTheTrainer(GameFrame& frame);

// The trade's document and its port (GameSceneTrade.cpp). Closing a window of these also gives its places back to the
// original's.
[[nodiscard]] Core::Expected<void, std::string> OpenTheTrade(GameFrame& frame);
void CloseTheTrade(GameFrame& frame);
// The personal shops' document and its port, the same way.
[[nodiscard]] Core::Expected<void, std::string> OpenThePersonalShop(GameFrame& frame);
void CloseThePersonalShop(GameFrame& frame);
// The character window's document and its port in RuntimeStates, opened at Enter and closed at Leave
// (GameSceneCharacter.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheCharacter(GameFrame& frame);
void CloseTheCharacter(GameFrame& frame);
// The pet window's and the raven label's documents and their port in PetWindowState, opened at Enter and closed at
// Leave (GameScenePet.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenThePet(GameFrame& frame);
void CloseThePet(GameFrame& frame);

// The quest window's document and its port in QuestState, opened at Enter and closed at Leave (GameSceneQuest.cpp);
// none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheQuests(GameFrame& frame);
void CloseTheQuests(GameFrame& frame);
// The event NPC windows' documents, with a GUI host: their ports and zones in the world (GameSceneEvents.cpp).
[[nodiscard]] Core::Expected<void, std::string> OpenTheEventWindows(GameFrame& frame);
void CloseTheEventWindows(GameFrame& frame);
// The castle windows' documents, as the event windows' (GameSceneCastle.cpp).
[[nodiscard]] Core::Expected<void, std::string> OpenTheCastleWindows(GameFrame& frame);
void CloseTheCastleWindows(GameFrame& frame);
// The castle battle's documents, as the castle windows' (GameSceneSiege.cpp).
[[nodiscard]] Core::Expected<void, std::string> OpenTheSiegeDocuments(GameFrame& frame);
void CloseTheSiegeDocuments(GameFrame& frame);
// Crywolf's documents (GameSceneCrywolf.cpp).
[[nodiscard]] Core::Expected<void, std::string> OpenTheCrywolfWindows(GameFrame& frame);
void CloseTheCrywolfWindows(GameFrame& frame);
[[nodiscard]] Core::Expected<void, std::string> OpenTheEventNotices(GameFrame& frame);
void CloseTheEventNotices(GameFrame& frame);
// The party's, the commands' and the duel's documents and their ports in RuntimeStates, opened at Enter and closed at
// Leave (GameSceneParty.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheParty(GameFrame& frame);
void CloseTheParty(GameFrame& frame);
// The tooltips' documents and their port, opened at Enter and closed at Leave (GameSceneTooltips.cpp); none without a
// GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheTooltips(GameFrame& frame);
void CloseTheTooltips(GameFrame& frame);

// The cursor's and the map banner's documents and their ports, opened at Enter and closed at Leave
// (GameSceneCursor.cpp); none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheCursor(GameFrame& frame);
void CloseTheCursor(GameFrame& frame);
// The documents of the labels over the world, opened at Enter and closed at Leave (GameSceneWorldLabels.cpp), and the
// ports that show and draw them on a frame's canvas; none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheWorldLabels(GameFrame& frame);
void CloseTheWorldLabels(GameFrame& frame);
[[nodiscard]] Hud::WorldLabelPorts WorldLabelPortsOf(GameGui::WorldLabelWindows* windows,
                                                     Render::Frame::SceneCanvas& canvas);
// The chat's documents and their ports, opened and closed like the party's.
[[nodiscard]] Core::Expected<void, std::string> OpenTheChat(GameFrame& frame);
void CloseTheChat(GameFrame& frame);
// The messages' documents (GameSceneMessages.cpp), opened at Enter and closed at Leave; none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheMessages(GameFrame& frame);
void CloseTheMessages(GameFrame& frame);
// The HUD's notices' and the banner's documents (GameSceneHudNotices.cpp), opened and closed like the messages'.
[[nodiscard]] Core::Expected<void, std::string> OpenTheHudNotices(GameFrame& frame);
void CloseTheHudNotices(GameFrame& frame);
[[nodiscard]] Core::Expected<void, std::string> OpenTheHeads(GameFrame& frame);
void CloseTheHeads(GameFrame& frame);
// The guild's documents, with their ports in GuildState::ports.
[[nodiscard]] Core::Expected<void, std::string> OpenTheGuild(GameFrame& frame);
void CloseTheGuild(GameFrame& frame);
// The old windows' documents (GameSceneFriends.cpp), opened at Enter and closed at Leave; none without a GUI host.
[[nodiscard]] Core::Expected<void, std::string> OpenTheOldWindows(GameFrame& frame);
void CloseTheOldWindows(GameFrame& frame);

// The dialogs' documents and their ports in RuntimeStates, opened at Enter and closed at Leave; in a draw the open
// dialog's document is drawn where the ported dialog was.
[[nodiscard]] Core::Expected<void, std::string> OpenTheDialogs(GameFrame& frame);
void CloseTheDialogs(GameFrame& frame);

} // namespace Client::Scenes
