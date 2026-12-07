#include "Scenes/GameStepStages.h"

#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Camera/GameCamera.h"
#include "Chat/ChatBubbles.h"
#include "Chat/GameChat.h"
#include "Combat/DamageNumberDrawing.h"
#include "Core/Expected.h"
#include "Core/PixelPoint.h"
#include "Fauna/FaunaState.h"
#include "FrontEnd/SelectionState.h"
#include "FrontEnd/SessionState.h"
#include "Hud/GameUi.h"
#include "Items/InventoryMoves.h"
#include "Kernel/SceneId.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Messenger/GameLetters.h"
#include "Models/Cloth.h"
#include "Pets/HelperTable.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "Scenes/SceneContext.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Session/ServerSession.h"
#include "Session/SessionContexts.h"
#include "Skills/SkillDelays.h"
#include "Social/PersonalShopTitles.h"
#include "Terrain/DynamicWorldLight.h"
#include "Terrain/GroundMarks.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/WorldTerrain.h"
#include "Ui/UiCanvas.h"
#include "Ui/GameCursor.h"
#include "Ui/GameUiContext.h"
#include "Ui/Widget.h"

#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace Client::Scenes
{
namespace
{
// 0x636dce: what remains of the camera shake (0x7d325c8) on each step, the 0.2 of 0x6b8854.
constexpr float ShakeDecay = std::bit_cast<float>(std::uint32_t{0x3e4ccccd});

template <Core::Expected<void, std::string> (*Step)(GameFrame&)> StageResult Stage(GameFrame& frame)
{
    return Then(Step(frame));
}

// 0x4eb620, at the start of an original frame and before its steps: in scene 5, 0x552f10 with the ms of
// timeGetTime() since the previous frame (no cap: 02, "Lo que va por reloj"). The scene's first one, with 0
// (Q-C1238); the frames the wait holds do not start one, and the next takes all its time (P-C267).
StageResult StartTheFrame(GameFrame& frame)
{
    if (!frame.frameStarts || frame.context.world == nullptr || frame.context.cloth == nullptr)
        return FrameFlow::Next;
    frame.frameStarts = false;
    const std::uint32_t now = SystemTimeOf(frame);
    const auto elapsed = static_cast<std::int32_t>(now - frame.lastFrameStart.value_or(now));
    frame.lastFrameStart = now;
    return Then(Skills::CountDownSkillDelays(
        elapsed, {.world = *frame.context.world, .random = frame.context.cloth->random, .skills = frame.skills}));
}

StageResult StepTheLoadedWorld(GameFrame& frame)
{
    return Then(RunTheStages(GameWorldStepStages(), frame));
}

// 0x637cec: the cloth's wind, after the scene's logic (02, "Qué corre en cada paso").
StageResult BlowTheClothWind(GameFrame& frame)
{
    if (frame.context.cloth == nullptr)
        return FrameFlow::Next;
    // The wind's walk, the water's texture frame and the logic step count go on the 40 ms marks (ADR 0030).
    if (frame.context.world != nullptr && !frame.context.world->Time().ReferenceStep()) // 0x637cec
        return FrameFlow::Next;
    Models::StepTheClothWorld(*frame.context.cloth);
    return FrameFlow::Next;
}

// The SetCursorPos (0x6b84f4) the step requested, placed with the step's mouse (06, "El cursor del sistema").
StageResult PlaceTheCursorRequests(GameFrame& frame)
{
    if (frame.context.world == nullptr)
        return FrameFlow::Next;
    const Ui::Point mouse = Ui::MouseInReferenceUnits(*frame.input, frame.screen);
    const std::optional<Core::PixelPoint> warp =
        TakeTheCursorRequests(frame.context.world->States(), mouse.x, mouse.y, frame.screen);
    // The warps follow the world as the windows narrow it; on an anchored screen it does not narrow (ADR 0031), so the
    // cursor stays where it is.
    if (warp && Render::ScreenLayout::For(frame.screen).Kind() == Render::LayoutKind::Original)
        frame.cursorWarp = warp;
    return FrameFlow::Next;
}

// What the step's windows left for the chat rooms with a friend (Enter in a chat, the chats that were released, also
// 0x48ea50's): the original sends it at once, through each room's connection.
StageResult SendTheChatRoomOrders(GameFrame& frame)
{
    if (frame.context.world != nullptr)
        Messenger::FlushTheChatRoomOrders(frame.context.world->OldWindows().chatRooms, frame.session);
    return FrameFlow::Next;
}

// 0x636da3: state 0x3d marks the world loaded; without it and with the world not loaded, the step ends here
// (0x636dbc). Enter does not allow entering without the world, the CRT and the modules' states.
StageResult EnterTheLoadedWorld(GameFrame& frame)
{
    if (frame.context.world == nullptr || frame.context.cloth == nullptr || frame.context.states == nullptr)
        return FrameFlow::EndHere;
    ObserveMapLoad(frame);
    if (frame.session != nullptr && frame.session->State() == FrontEnd::SessionState::InWorld)
        frame.context.world->DrawingEnabled() = true;
    else if (!frame.context.world->DrawingEnabled())
        return FrameFlow::EndHere;
    return FrameFlow::Next;
}

// 0x636dc2..0x636ddb: the camera shake shrinks on each step; the x87 multiplies and stores to float, like the exact
// product in double rounded once.
StageResult CalmTheCameraShake(GameFrame& frame)
{
    Camera::GameCameraInput& cameraInput = CameraInputState(frame);
    const float decay = frame.context.world->Time().Decay(ShakeDecay); // 0x636dce
    cameraInput.shake = Math::F32(static_cast<double>(cameraInput.shake) * static_cast<double>(decay));
    return FrameFlow::Next;
}

// 0x636dd4..0x636de3: only with the initial marker 0x43 does it look for the first siege skill.
StageResult LookForTheSiegeSkill(GameFrame& frame)
{
    if (frame.context.world->Hero().byte371 == 0x43)
        CastleSiege::InitializeTheBattleSkill(*frame.context.world, frame.context.cloth->random);
    return FrameFlow::Next;
}

// 0x636de8: 0x5fbf60, the wave of the cells of the last draw's range window, with the step's clock (0x723c50's
// branch, P-C24 c, does not turn on in MuRet). Copying the shaded light to the dynamic buffer comes before the object
// and fauna lights (06 § Terreno). The range and the waves belong to the scene: the original shares them with the
// selection (08 P-C41).
StageResult LightTheWaves(GameFrame& frame)
{
    const Terrain::WorldTerrain* stepTerrain = &MapTerrain(frame);
    if (frame.context.world->CurrentMap() == Maps::CharacterSelectMap && frame.context.selection != nullptr &&
        frame.context.selection->Terrain() != nullptr)
        stepTerrain = frame.context.selection->Terrain();
    if (stepTerrain->lighting != nullptr)
        DynamicLight(frame).Update(*stepTerrain->lighting);
    if (frame.context.clock != nullptr)
        Terrain::UpdateWaves(frame.water, frame.context.clock->Now(), DynamicLight(frame).Range(),
                             static_cast<std::uint8_t>(frame.context.world->CurrentMap()));
    return FrameFlow::Next;
}

// What the fauna asked to sound in the last step, before the objects' and the fauna's step ask again.
StageResult ForgetTheFaunaSounds(GameFrame& frame)
{
    frame.context.world->Fauna().ClearSounds();
    return FrameFlow::Next;
}

// The world clock the floor items, the characters and the effects read, once per step.
StageResult ReadTheWorldClock(GameFrame& frame)
{
    frame.worldClock = WorldClockOf(frame);
    return FrameFlow::Next;
}

// 0x6370f4: 0x445230, the helpers, also during the wait.
StageResult StepTheHelpers(GameFrame& frame)
{
    return Then(Pets::StepHelpers(Pets::HelperStepContext{.world = *frame.context.world,
                                                          .models = frame.models,
                                                          .random = frame.context.cloth->random,
                                                          .worldClock = frame.worldClock,
                                                          .scene = Kernel::SceneId::Game,
                                                          .terrain = &MapTerrain(frame),
                                                          .stepCounter = frame.context.cloth,
                                                          .cameraShake = &CameraInputState(frame).shake}));
}

// 0x6370f9: 0x557650, the bubbles.
StageResult StepTheChatBubbles(GameFrame& frame)
{
    const Ui::Point mouse = Ui::MouseInReferenceUnits(*frame.input, frame.screen);
    return Then(Chat::StepTheChatBubbles(
        *frame.context.world, frame.context.world->States().chat,
        Chat::ChatBubbleStepInput{.mouseX = mouse.x, .mouseY = mouse.y, .screen = frame.screen}));
}

// 0x6370fe..0x637105: 0x451c10, the personal shop signs (0x7245c8) that changed key or type.
StageResult CheckTheShopKeys(GameFrame& frame)
{
    Social::CheckTheShopKeys(*frame.context.world);
    return FrameFlow::Next;
}

// 0x637114: 0x548f40, the damage numbers.
StageResult StepTheDamageNumbers(GameFrame& frame)
{
    Combat::StepDamage(frame.context.world->DrawTail().damage, frame.context.world->Time());
    return FrameFlow::Next;
}

// 0x63712d: 0x549090, the ground marks, without rand(). It also runs in the wait, and here it does not: the table
// stays empty while MuRet has nothing to fill it (08 P-C49).
StageResult StepTheGroundMarks(GameFrame& frame)
{
    Terrain::StepGroundMarks(frame.context.states->terrain.groundMarks, frame.context.world->Time());
    return FrameFlow::Next;
}

// 0x63717f: 0x5ac8d0, the function keys. CL9 milestone 5: the bar picks the item up from the floor with C1 05 22
// (InventoryContext).
StageResult StepTheFunctionKeys(GameFrame& frame)
{
    const Ui::Point mouse = Ui::MouseInReferenceUnits(*frame.input, frame.screen);
    const Chat::GameChatContext chat = ChatContext(frame);
    const Items::InventoryServices inventory = InventoryContext(frame);
    const Ui::GameUiContext context{.world = *frame.context.world,
                                    .random = frame.context.cloth->random,
                                    .input = *frame.input,
                                    .mouseX = mouse.x,
                                    .mouseY = mouse.y,
                                    .measure = frame.context.textMeasure,
                                    .screen = frame.screen,
                                    .chat = &chat,
                                    .inventory = &inventory,
                                    .fixedHeight = CameraState(frame).fixedHeight,
                                    .worldEntry = frame.context.worldEntry,
                                    .terrain = &MapTerrain(frame),
                                    .pacing = frame.context.pacing};
    // The function keys act on the bar and what it holds: the center canvas (ADR 0031).
    return Then(Hud::StepTheFunctionKeys(Ui::OnCanvas(context, Render::Canvas::Center),
                                         Session::HudModuleStatesOf(*frame.context.world)));
}

// 0x636290 and, then, 0x637700's part for the cloth: the wind (0x637cec) and the step counter (0x637f8c) go after the
// scene's logic (02, "Qué corre en cada paso").
constexpr std::array<FrameStage<GameFrame>, 8> StepStages{{
    {"frame start", 0x4eb620, &StartTheFrame},
    {"lost connection", 0x638640, &Stage<&FollowTheLostConnection>},
    {"dialogs", 0x623e70, &Stage<&StepTheDialogs>},
    {"entry", 0x6362b2, &Stage<&StepEntry>},
    {"world", 0x636da3, &StepTheLoadedWorld},
    {"cloth wind", 0x637cec, &BlowTheClothWind},
    {"cursor requests", 0, &PlaceTheCursorRequests},
    {"chat room orders", 0, &SendTheChatRoomOrders},
}};

constexpr std::array<FrameStage<GameFrame>, 23> WorldStepStages{{
    {"world loaded", 0x636da3, &EnterTheLoadedWorld},
    {"camera shake", 0x636dc2, &CalmTheCameraShake},
    {"siege skill", 0x636dd4, &LookForTheSiegeSkill},
    {"light and waves", 0x636de8, &LightTheWaves},
    {"interface", 0x636ded, &Stage<&StepTheUi>},
    {"fauna sounds", 0, &ForgetTheFaunaSounds},
    {"objects", 0x63706a, &Stage<&StepTheObjects>},
    {"world clock", 0, &ReadTheWorldClock},
    {"floor items", 0x637078, &Stage<&StepTheFloorItems>},
    {"leaves", 0x637082, &Stage<&StepTheLeaves>},
    {"birds and fish", 0x6370ea, &Stage<&StepTheFauna>},
    {"helpers", 0x6370f4, &StepTheHelpers},
    {"chat bubbles", 0x6370f9, &StepTheChatBubbles},
    {"shop keys", 0x6370fe, &CheckTheShopKeys},
    {"hero", 0x63710a, &Stage<&StepTheHero>},
    {"characters", 0x63710f, &Stage<&StepTheCharacters>},
    {"damage numbers", 0x637114, &StepTheDamageNumbers},
    {"model effects", 0x63711e, &Stage<&StepTheModelEffects>},
    {"joints", 0x637123, &Stage<&StepTheJoints>},
    {"particles", 0x637128, &Stage<&StepTheParticles>},
    {"ground marks", 0x63712d, &StepTheGroundMarks},
    {"camera tour", 0x637138, &Stage<&StepTheCameraTour>},
    {"function keys", 0x63717f, &StepTheFunctionKeys},
}};
} // namespace

std::span<const FrameStage<GameFrame>> GameStepStages()
{
    return StepStages;
}

std::span<const FrameStage<GameFrame>> GameWorldStepStages()
{
    return WorldStepStages;
}
} // namespace Client::Scenes
