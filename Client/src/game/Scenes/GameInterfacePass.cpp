#include "Kernel/GameContext.h"

#include "Actors/ActorPickingBox.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Chat/GameChat.h"
#include "Chat/GameMessages.h"
#include "Core/Expected.h"
#include "Guild/GuildDrawing.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/GameHover.h"
#include "Hud/GameHud.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GameUi.h"
#include "Hud/MapBanner.h"
#include "Hud/ModuleStates.h"
#include "Hud/WorldTexts.h"
#include "Input/Key.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/FaithfulPacer.h"
#include "Kernel/GameProjection.h"
#include "Kernel/MouseState.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Math/HalfLifeMath.h"
#include "Messenger/GameFriends.h"
#include "Messenger/LetterPortrait.h"
#include "Models/Animation.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameDrawStages.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameSceneFrameProjection.h"
#include "Scenes/GameStages.h"
#include "Scenes/SceneContext.h"
#include "Scenes/SceneUiRequests.h"
#include "Session/SessionContexts.h"
#include "Social/GameSocialDrawing.h"
#include "Tooltips/GameTooltips.h"
#include "Ui/ChatInput.h"
#include "Ui/GameCursor.h"
#include "Ui/GameKeys.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameUiState.h"
#include "Ui/OldEditInput.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <utility>

namespace Client::Scenes
{
// What the 2D pass's stages share: the frame, the HUD's context and the UI items' context.
struct GameInterface
{
    GameFrame& frame;
    Ui::GameHudContext& hud;
    const Hud::ModuleStates& states;
    Actors::Drawing::ItemDrawContext& itemContext;
    const Kernel::GameProjection* projection;
};

namespace
{
// In an intermediate draw, what the picking writes to the characters' +0xe8 and light goes back after it.
class ProjectionTintRestore
{
public:
    ProjectionTintRestore(std::span<Kernel::ActorState> actors, bool active) : m_actors(actors), m_active(active)
    {
        if (!m_active)
            return;
        for (std::size_t slot = 0; slot < m_actors.size(); ++slot)
        {
            m_byteE8[slot] = m_actors[slot].byteE8;
            m_light[slot] = m_actors[slot].light;
        }
    }

    ~ProjectionTintRestore()
    {
        Restore();
    }

    void Restore()
    {
        if (!m_active)
            return;
        for (std::size_t slot = 0; slot < m_actors.size(); ++slot)
        {
            m_actors[slot].byteE8 = m_byteE8[slot];
            m_actors[slot].light = m_light[slot];
        }
        m_active = false;
    }

private:
    std::span<Kernel::ActorState> m_actors;
    std::array<std::uint8_t, Kernel::ActorPoolSize> m_byteE8{};
    std::array<glm::vec3, Kernel::ActorPoolSize> m_light{};
    bool m_active = false;
};
} // namespace

StageResult PickInTheFrame(GameFrame& frame)
{
    const Input::InputState& input = DrawInputOf(frame);
    // 0x637641: 0x59ec80, the frame's picking. A MuRet intermediate draw runs it on the copies: the rand(), the own
    // record's depth and the chosen ones, which its hover reads.
    frame.projectedTargets = frame.context.world->SelectedTargets();
    ProjectionTintRestore tintRestore(frame.context.world->Actors(), frame.projectingFrame);
    auto picked = Hud::PickInTheFrame(Hud::FramePickingContext{
        .world = *frame.context.world,
        .random = FrameCloth(frame).random,
        .ownRecordDepth =
            frame.projectingFrame ? frame.projection->ownRecordDepth : frame.context.world->OwnRecordDepth(),
        .targets = frame.projectingFrame ? frame.projectedTargets : frame.context.world->SelectedTargets(),
        .altDown = input.IsDown(Input::Key::Alt),
        .ray = frame.mouseRay,
        .mouse = Ui::MouseInReferenceUnits(input, frame.canvas->screen),
        .cameraPosition = frame.drawnCamera.position,
        .pickingBoxes = frame.projectingFrame ? std::span(frame.projection->actorPickingBoxes)
                                              : std::span<Actors::ActorPickingBox>{},
        .floorItems = FrameTail(frame).floorItems,
        .objects = FrameObjects(frame),
        .terrain = &MapTerrain(frame)});
    tintRestore.Restore();
    return Then(std::move(picked));
}

StageResult UploadTheMapBanner(GameFrame& frame)
{
    // The image 0x65dc30 loaded into slot 0x66a on reaching the map (0x63bd00): the packet has no GPU, so the first
    // draw that follows uploads it, on the real banner and not on an intermediate draw's copy.
    return Then(
        Hud::UploadTheMapBanner(frame.context.world->Hud().mapBanner, frame.context.dataRoot, frame.context.textures));
}

namespace
{
// What the 2D pass reads of the frame. A MuRet intermediate draw draws with the copies: the rand(), the access counts,
// the HUD globals, the Crywolf smoke and the sound.
Ui::GameHudContext HudContextOf(GameFrame& frame, const Kernel::GameProjection* projection)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Input::InputState& input = DrawInputOf(frame);
    Kernel::ActorState& hero = frame.context.world->Hero();
    Session::RuntimeStates& runtime = frame.context.world->States();
    Ui::GameHudContext hud{
        .world = *frame.context.world,
        .random = FrameCloth(frame).random,
        .ownRecordDepth =
            frame.projectingFrame ? frame.projection->ownRecordDepth : frame.context.world->OwnRecordDepth(),
        .cellXDepth = frame.projectingFrame ? frame.projection->heroXDepth : hero.cellXAccesses,
        .cellYDepth = frame.projectingFrame ? frame.projection->heroYDepth : hero.cellYAccesses,
        .hud = frame.projectingFrame ? frame.projection->hud : frame.context.world->Hud(),
        .crywolfSandOverlay =
            frame.projectingFrame ? frame.projection->crywolfSandOverlay : frame.context.world->Crywolf().sandOverlay,
        .crywolfInterface =
            frame.projectingFrame ? &frame.projection->crywolfInterface : &frame.context.world->Crywolf().ui,
        .sound = frame.projectingFrame ? frame.projection->sound : frame.context.world->LastSoundId(),
        .soundRequest = !frame.projectingFrame
                            ? std::function<void(Audio::SoundId)>{[&world = *frame.context.world](Audio::SoundId sound)
                                                                  { world.RequestSound(sound); }}
                            : std::function<void(Audio::SoundId)>{},
        .oldWindows = frame.projectingFrame ? &frame.projection->oldWindows : &frame.context.world->OldWindows(),
        .projecting = frame.projectingFrame,
        .projection = projection,
        .sprites = canvas.sprites,
        .text = canvas.text,
        .texts = frame.texts,
        .items = frame.items,
        .skills = frame.skills,
        .setOptions = frame.chatTables.setOptions,
        .setTypes = frame.chatTables.itemSetTables != nullptr ? &frame.chatTables.itemSetTables->types : nullptr,
        .tables = &runtime.tables,
        .taxes = &runtime.castleSiege.taxes,
        .itemsState = &runtime.items,
        .worldClock = static_cast<float>(std::chrono::duration<double, std::milli>(canvas.frameClock).count()),
        .tickCount = Kernel::TickCountMs(canvas.frameClock),
        .mouse = Ui::MouseInReferenceUnits(input, canvas.screen),
        .leftDown = input.MouseMessages().leftDown,
        .arrowHeld = Ui::AnArrowIsDown(input),
        .controlDown = input.IsDown(Input::Key::Ctrl),
        .chosenServer = frame.session != nullptr ? frame.session->ChosenServer() : std::nullopt,
        .guildMarks = &frame.guildMarks,
        .pacing = frame.context.pacing};
    if (frame.session != nullptr)
    {
        if (const auto* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            hud.chosenSlot = chosen->slot;
    }
    return hud;
}

// 0x49a1d0 and 0x498800 → 0x497c10: the letters' portrait, with SceneContext::worldEntry's set, the models (the
// character's and, for the helper, the world's) and the frame's things, or their copies in an intermediate draw.
// Without the set or the models, none: the portrait in view stops. A pose that cannot be published goes to
// `poseFailure`.
std::optional<Messenger::LetterPortraitDraw> LetterPortraitDrawOf(GameInterface& ui,
                                                                  std::optional<std::string>& poseFailure)
{
    GameFrame& frame = ui.frame;
    if (frame.models == nullptr || frame.context.worldEntry == nullptr)
        return std::nullopt;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const bool originalFrame = !frame.projectingFrame;
    return Messenger::LetterPortraitDraw{
        .hud = ui.hud,
        .batch = canvas.models,
        .flushSprites = canvas.flushSprites,
        .flushModels = canvas.flushModels,
        .characters =
            Actors::Drawing::GameCharacterPass{
                .dynamicLighting = &FrameLighting(frame),
                .clothWorld = &FrameCloth(frame),
                .frameClock = canvas.frameClock,
                .originalFrames = originalFrame ? 1 : 0,
                .sprites = &FrameSpritesForDraw(frame),
                .poseCarry = &FramePoseCarry(frame),
                .joints = FrameTail(frame).joints,
                .particles = &FrameParticles(frame),
                .effects = &FrameEffects(frame),
                .itemContext = &ui.itemContext,
                .pace = originalFrame ? Models::OriginalFramePace::OncePerDraw : OriginalFramePaceOf(frame.context),
                .onPose =
                    [&frame, &poseFailure](std::uint16_t model, std::span<const Math::BoneTransform> bones,
                                           const Models::ObjectTransform& transform, bool translated)
                {
                    const auto published = Actors::Drawing::PublishPoseRaw(FramePoseCarry(frame), *frame.models, model,
                                                                           bones, transform, translated);
                    if (!published.HasValue() && !poseFailure)
                        poseFailure = published.Error();
                },
                .publishProjectedPose = true,
                .poseBones = [&frame](std::uint16_t)
                { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
                .worldModels = frame.worldModelsMap ? &frame.worldModels : nullptr,
                .fixedHeight = CameraState(frame).fixedHeight,
                .terrain = &MapTerrain(frame),
                .faunaModels = &LoadedFaunaModels(frame),
                .drawBuffers = &frame.characterBuffers,
                .hooks = &frame.characterDrawHooks,
                .effectSpawner = &frame.effectSpawner},
        .helperModels = &frame.worldModels,
        .onHelperPose = [&frame](const Actors::Drawing::DrawnObject& object)
        { return Actors::Drawing::PublishPose(FramePoseCarry(frame), frame.worldModels, object, true); },
        .posedMeshes = [&frame]() { return std::span<const Models::SkinnedMesh>(FramePoseCarry(frame).meshes); },
        // timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the draw clock in ms.
        .systemTime = [systemTime = static_cast<std::uint32_t>(
                           std::chrono::duration_cast<std::chrono::milliseconds>(canvas.frameClock).count())]()
        { return systemTime; },
        .globalPose = [&frame]() { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); },
        .originalFrame = originalFrame};
}

// What the old windows' draw reads of the step's globals, on the draw's own copies in an intermediate pass, which
// publishes no network effects.
struct OldWindowState
{
    Ui::GameUiState& ui;
    Kernel::MouseState& mouse;
    Ui::ChatFocus& focus;
};

Ui::OldWindowGlobals OldWindowGlobalsOf(GameFrame& frame, const OldWindowState& state)
{
    return Ui::OldWindowGlobals{
        .leftHeld = state.mouse.leftHeld,
        .leftClick = state.mouse.pendingClick,
        .releasedClick = state.mouse.releasedClick,
        .mouseOnUi = state.ui.mouseOnUi,
        .hovered = state.ui.hovered,
        .capture = state.ui.capture,
        .pressedButton = state.ui.pressedButton,
        .keyboardFocus = state.focus,
        .sound = frame.projectingFrame ? frame.projection->sound : frame.context.world->LastSoundId(),
        .focusedList = state.ui.focusedList,
        .wheel = state.ui.wheel,
        .rightClick = state.ui.rightClick,
        .doubleClick = state.ui.doubleClick,
        .mouseUpdateTime = &state.mouse.updateTime,
        .mouseUpdateTimeMax = &state.mouse.updateTimeMax,
        .soundRequest = !frame.projectingFrame
                            ? std::function<void(Audio::SoundId)>{[&world = *frame.context.world](Audio::SoundId sound)
                                                                  { world.RequestSound(sound); }}
                            : std::function<void(Audio::SoundId)>{}};
}

// What the old windows' draw can do as the step does: the keys, the friends' packets and the game's hooks.
struct OldWindowStepParts
{
    const Ui::OldWindowTexts& friendTexts;
    const Ui::OldWindowMeasure& measure;
    SceneUiRequests& requests;
    const Chat::GameChatContext& chat;
};

Ui::OldWindowStepView OldWindowStepViewOf(GameInterface& ui, Ui::GameUiState& drawUi, const OldWindowStepParts& parts)
{
    GameFrame& frame = ui.frame;
    const Input::InputState& input = DrawInputOf(frame);
    Ui::OldWindowStepView step{.mouseX = ui.hud.mouse.x,
                               .mouseY = ui.hud.mouse.y,
                               .keyEdge = [&drawUi, &input](std::uint8_t key)
                               { return Ui::OldWindowKeyEdge(drawUi, input, key); },
                               .chatOpen = drawUi.chatOpen,
                               .texts = &parts.friendTexts,
                               .measure = &parts.measure,
                               .send =
                                   [&frame, &requests = parts.requests](const Ui::FriendSend& send)
                               {
                                   if (!frame.projectingFrame)
                                       requests.SendFriendPacket(Messenger::FriendPacketOf(send));
                               }};
    // The rest the step reads from the game, like the UI's (the portrait, the saved letter, the filter): a command that
    // arrives in the draw (0x45aa50) cannot find less than in the step.
    std::optional<std::uint8_t> chosenSlot;
    if (frame.session != nullptr)
    {
        if (const Protocol::FrontEnd::CharacterEntry* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            chosenSlot = chosen->slot;
    }
    Hud::LendTheGameHooks(step,
                          Ui::GameUiContext{.world = *frame.context.world,
                                            .random = frame.context.cloth->random,
                                            .input = input,
                                            .mouseX = ui.hud.mouse.x,
                                            .mouseY = ui.hud.mouse.y,
                                            .measure = frame.context.textMeasure,
                                            .screen = frame.screen,
                                            .chat = &parts.chat,
                                            .texts = frame.texts,
                                            .chosenSlot = chosenSlot,
                                            .requests = &parts.requests,
                                            .worldEntry = frame.context.worldEntry,
                                            .terrain = &MapTerrain(frame),
                                            .pacing = frame.context.pacing},
                          ui.states.chat, !frame.projectingFrame);
    step.field78abaac = drawUi.field78abaac;
    return step;
}

StageResult DrawTheWorldTexts(GameInterface& ui)
{
    Render::Frame::SceneCanvas& canvas = *ui.frame.canvas;
    // 0x63764b: 0x4383f0, the 3D texts.
    Hud::WorldTextDrawContext worldTexts{.queue = ui.frame.context.world->WorldTexts(),
                                         .projection = ui.projection,
                                         .sprites = canvas.sprites,
                                         .text = canvas.text,
                                         .hud = ui.hud.hud,
                                         .projecting = ui.frame.projectingFrame};
    return Then(Hud::DrawTheWorldTexts(worldTexts));
}

StageResult DrawTheHover(GameInterface& ui)
{
    GameFrame& frame = ui.frame;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x637650: 0x5bbbc0, the hover and Alt.
    Hud::GameHoverContext hover{
        .world = *frame.context.world,
        .chat = ui.states.chat,
        .tail = FrameTail(frame),
        .random = FrameCloth(frame).random,
        .targets = frame.projectingFrame ? frame.projectedTargets : frame.context.world->SelectedTargets(),
        .hud = ui.hud.hud,
        .altLatch = frame.projectingFrame ? frame.projection->altLatch
                                          : frame.context.world->GameUi().keyLatches[Ui::AltVirtualKey],
        .altNames = frame.projectingFrame ? frame.projection->altNames : frame.context.world->GameUi().altNames,
        .altDown = DrawInputOf(frame).IsDown(Input::Key::Alt),
        .sprites = canvas.sprites,
        .text = canvas.text,
        .projecting = frame.projectingFrame,
        .texts = frame.texts,
        .names = &ui.hud};
    return Then(Hud::DrawTheHover(hover));
}

StageResult DrawTheHud(GameInterface& ui)
{
    // 0x637660: 0x5a7320(1), the HUD, with 0x7d36899 at 0.
    return Then(Hud::DrawTheHud(ui.hud, ui.states));
}

StageResult DrawTheEventTime(GameInterface& ui)
{
    // 0x637668: 0x5a7eb0, the time and the F3 24 outcome, even with the HUD hidden.
    return Then(Guild::DrawTheEventTimeAndOutcome(ui.hud));
}

using PortraitDrawer = std::function<Core::Expected<void, std::string>(Ui::OldPortraitPart&)>;

PortraitDrawer PortraitDrawerOf(const GameFrame& frame,
                                const std::optional<Messenger::LetterPortraitDraw>& portraitDraw,
                                const std::optional<std::string>& portraitPoseFailure)
{
    if (!portraitDraw)
        return {};
    return [&frame, &portraitDraw, &portraitPoseFailure](Ui::OldPortraitPart& part) -> Core::Expected<void, std::string>
    {
        auto drawn = Messenger::DrawTheLetterPortrait(part, *portraitDraw, *frame.context.worldEntry);
        if (drawn.HasValue() && portraitPoseFailure)
            return Core::Unexpected(*portraitPoseFailure);
        return drawn;
    };
}

StageResult DrawTheOldWindows(GameInterface& ui)
{
    GameFrame& frame = ui.frame;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x637673: 0x490390, the old windows, and 0x637680: the window list, always. A MuRet intermediate draw draws them
    // on its copy.
    Ui::OldWindowManager& oldWindows =
        frame.projectingFrame ? frame.projection->oldWindows : frame.context.world->OldWindows();
    const Ui::OldWindowDrawContext windowContext{.sprites = canvas.sprites,
                                                 .text = canvas.text,
                                                 .dcFont = ui.hud.hud.dcFont,
                                                 .textColors = ui.hud.hud.textColors,
                                                 .arrowHeld = ui.hud.arrowHeld};
    // 0x659290(1) takes no rand(): it can be checked before the window that asks for it.
    Ui::PanelRegistry panels(*frame.context.world, FrameCloth(frame).random);
    // The friends window's texts, the list with the keyboard arrows (0x5762ec0), the EDIT with the Windows focus
    // (GetFocus() of 0x468320: the old windows' one, with ChatFocus::OldWindow) and where the chat record goes
    // (0x6c7a88).
    const Ui::OldWindowTexts friendTexts = Messenger::OldWindowTextsOf(frame.texts);
    const bool editFocused = frame.context.world->ChatInput().focus == Ui::ChatFocus::OldWindow;
    std::optional<std::string> portraitPoseFailure;
    std::optional<Messenger::LetterPortraitDraw> portraitDraw = LetterPortraitDrawOf(ui, portraitPoseFailure);
    const PortraitDrawer drawThePortrait = PortraitDrawerOf(frame, portraitDraw, portraitPoseFailure);
    // An intermediate pass starts from the same state as its copy of the manager and publishes no network effects.
    Ui::GameUiState projectedUi = frame.context.world->GameUi();
    Kernel::MouseState projectedMouse = frame.context.world->Mouse();
    Ui::ChatFocus projectedFocus = frame.context.world->ChatInput().focus;
    const OldWindowState drawState{.ui = frame.projectingFrame ? projectedUi : frame.context.world->GameUi(),
                                   .mouse = frame.projectingFrame ? projectedMouse : frame.context.world->Mouse(),
                                   .focus =
                                       frame.projectingFrame ? projectedFocus : frame.context.world->ChatInput().focus};
    const Ui::OldWindowGlobals drawGlobals = OldWindowGlobalsOf(frame, drawState);
    const Ui::OldWindowMeasure drawMeasure{
        .measure = canvas.text, .dcFont = ui.hud.hud.dcFont, .screen = canvas.screen};
    SceneUiRequests drawRequests(frame.session, frame.context.log, frame.context.dataRoot);
    const Chat::GameChatContext drawChat = ChatContext(frame);
    Ui::OldWindowStepView drawStep =
        OldWindowStepViewOf(ui, drawState.ui, {friendTexts, drawMeasure, drawRequests, drawChat});
    const Ui::OldWindowDrawView windowView{.mouseX = ui.hud.mouse.x,
                                           .mouseY = ui.hud.mouse.y,
                                           .leftClick = frame.context.world->Mouse().pendingClick,
                                           .friendsOpen = panels.IsOpen(Ui::FriendsPanel),
                                           .texts = &friendTexts,
                                           .focusedList = frame.context.world->GameUi().focusedList,
                                           .focusedEdit = editFocused ? oldWindows.focusedEdit : 0,
                                           .chatPlacement = frame.context.world->GameUi().chatModes.placement,
                                           .portrait = drawThePortrait,
                                           .globals = &drawGlobals,
                                           .stepView = &drawStep};
    if (auto windows = Ui::DrawTheOldWindows(oldWindows, windowContext, windowView); !windows.HasValue())
        return Core::Unexpected(windows.Error());
    return Then(Ui::DrawTheWindowList(oldWindows, windowContext, windowView));
}

StageResult DrawTheDuelRequest(GameInterface& ui)
{
    // 0x637683: 0x5f37f0, the duel request, with 0x78abad9, which the AC sets.
    return Then(Social::DrawTheDuelRequest(ui.hud));
}

StageResult DrawTheDialogs(GameInterface& ui)
{
    // 0x637696: 0x62db60, the dialogs, in scene 5.
    return Then(Hud::Dialogs::DrawTheGameDialogs(ui.hud, ui.states));
}

StageResult DrawTheTooltips(GameInterface& ui)
{
    // 0x63769b: 0x5f7bc0, the tooltips.
    return Then(Tooltips::DrawTheTooltips(ui.hud));
}

StageResult DrawTheMessages(GameInterface& ui)
{
    // 0x6376a0..0x6376b6: the notices and, with the chat record in its window, the old area.
    const Render::Frame::SceneCanvas& canvas = *ui.frame.canvas;
    Chat::DrawTheMessages(*ui.frame.context.world, ui.states.chat, ui.hud.hud, canvas.sprites, canvas.text,
                          ui.hud.mouse, true);
    return FrameFlow::Next;
}

StageResult DrawTheOverlays(GameInterface& ui)
{
    // 0x6376bb: 0x5b0550, the overlays.
    return Then(Hud::DrawTheOverlays(ui.hud, ui.states));
}

StageResult DrawTheSetLabel(GameInterface& ui)
{
    // 0x6376c6: 0x40eca0, the set label, with +0x9305 (the chat opens it with its name). 0x6376cb: 0x65ee60 →
    // 0x65fe00, the new UI.
    return Then(Tooltips::DrawTheSetLabel(ui.hud));
}

StageResult DrawTheCursor(GameInterface& ui)
{
    // 0x6376d7: 0x5ac2d0, the cursor, and 0x6376e1: the cursor again, the same quad.
    return Then(Hud::DrawTheGameCursor(ui.hud, ui.states));
}

StageResult DrawTheDialogItem(GameInterface& ui)
{
    // 0x6376dc: 0x633110, the dialog's 3D item, with this frame's world far (0x6d5d44).
    return Then(Hud::DrawTheDialogItem(ui.hud, ui.states.items, ui.frame.drawnCamera.farPlane));
}

// 0x637646..0x6376e6: the 2D pass, in this order (06 § El dibujo del juego).
constexpr std::array<FrameStage<GameInterface>, 14> InterfaceStages{{
    {"world texts", 0x63764b, &DrawTheWorldTexts},
    {"hover", 0x637650, &DrawTheHover},
    {"hud", 0x637660, &DrawTheHud},
    {"event time", 0x637668, &DrawTheEventTime},
    {"old windows", 0x637673, &DrawTheOldWindows},
    {"duel request", 0x637683, &DrawTheDuelRequest},
    {"dialogs", 0x637696, &DrawTheDialogs},
    {"tooltips", 0x63769b, &DrawTheTooltips},
    {"messages", 0x6376a0, &DrawTheMessages},
    {"overlays", 0x6376bb, &DrawTheOverlays},
    {"set label", 0x6376c6, &DrawTheSetLabel},
    {"cursor", 0x6376d7, &DrawTheCursor},
    {"dialog item", 0x6376dc, &DrawTheDialogItem},
    {"cursor again", 0x6376e1, &DrawTheCursor},
}};
} // namespace

std::span<const FrameStage<GameInterface>> GameInterfaceStages()
{
    return InterfaceStages;
}

StageResult DrawThe2D(GameFrame& frame)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x6203c0 of the world pass: the projection the HUD bubbles read (0x5a9050 → 0x6205b0). Without it, it stops only
    // if there is a live bubble.
    const auto projection = Kernel::MakeGameProjection(frame.drawPass, frame.drawnCamera.fieldOfView);
    const Kernel::GameProjection* projected = projection.HasValue() ? &projection.Value() : nullptr;
    Ui::GameHudContext hud = HudContextOf(frame, projected);
    // 0x5ac120: the 3D pass of the UI items, with the item models, the global pose buffer and the frame's 0x60b3d0
    // contexts (or their copies in an intermediate draw). Without the library, no draw.
    Actors::Drawing::ItemSpecialDrawContext itemSpecial;
    Actors::Drawing::ItemDrawContext itemContext;
    std::optional<Items::UiItemResources> uiItems;
    if (frame.models != nullptr)
    {
        auto pass = Items::MakeUiItemPass(canvas.screen);
        if (!pass.HasValue())
            return Core::Unexpected(pass.Error());
        FillTheItemContexts(frame, itemSpecial, itemContext, canvas.frameClock, frame.projectingFrame ? 0 : 1);
        uiItems.emplace(Items::UiItemResources{.batch = canvas.models,
                                               .models = *frame.models,
                                               .poseCarry = FramePoseCarry(frame),
                                               .itemContext = itemContext,
                                               .frameClock = canvas.frameClock,
                                               .flushSprites = canvas.flushSprites,
                                               .flushModels = canvas.flushModels,
                                               .pass = pass.Value()});
        hud.uiItems = &*uiItems;
    }
    // 0x42403d: the pet tooltip's A9 goes through the game session, like the pet button's.
    if (frame.session != nullptr && !frame.projectingFrame)
        hud.send = WorldSendOf(frame.session);
    // 0x637646: 0x6219b0 starts the 2D (gluOrtho2D and identity MODELVIEW, with push): SceneCanvas's batch. 0x6376e6:
    // 0x621a90 and 0x620fc0 close it: whoever presents the frame draws the batch.
    const Hud::ModuleStates states = Session::HudModuleStatesOf(*frame.context.world);
    GameInterface ui{.frame = frame, .hud = hud, .states = states, .itemContext = itemContext, .projection = projected};
    return Then(RunTheStages(GameInterfaceStages(), ui));
}
} // namespace Client::Scenes
