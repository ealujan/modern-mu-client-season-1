#include "Events/EventNoticeFill.h"
#include "Hud/WorldSands.h"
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
#include "Gui/OldWindowDocuments.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/GameHover.h"
#include "Hud/FriendIconsPorts.h"
#include "Hud/GameHud.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GameUi.h"
#include "Hud/MapBanner.h"
#include "Hud/ModuleStates.h"
#include "Hud/WorldLabelsView.h"
#include "Hud/WorldTexts.h"
#include "Input/Key.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/TickCount.h"
#include "Kernel/GameProjection.h"
#include "Kernel/MouseState.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Math/HalfLifeMath.h"
#include "Messenger/GameFriends.h"
#include "Messenger/LetterPortrait.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameDrawStages.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/SceneContext.h"
#include "Scenes/SceneHudNotices.h"
#include "Scenes/SceneMessages.h"
#include "Scenes/SceneBubbles.h"
#include "Scenes/SceneUiRequests.h"
#include "Session/SessionContexts.h"
#include "Social/GameSocialDrawing.h"
#include "Tooltips/GameTooltips.h"
#include "Ui/ChatInput.h"
#include "Ui/GameCursor.h"
#include "Ui/GameKeys.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameUiState.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldEditInput.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <ratio>
#include <span>
#include <string>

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

StageResult PickInTheFrame(GameFrame& frame)
{
    const Input::InputState& input = DrawInputOf(frame);
    // 0x637641: 0x59ec80, the frame's picking.
    return Then(Hud::PickInTheFrame(Hud::FramePickingContext{
        .world = *frame.context.world,
        .random = FrameCloth(frame).random,
        .ownRecordDepth = frame.context.world->OwnRecordDepth(),
        .targets = frame.context.world->SelectedTargets(),
        .altDown = input.IsDown(Input::Key::Alt),
        .ray = frame.mouseRay,
        // The party list sits on the world's right edge, the right canvas's (ADR 0031).
        .mouse = Ui::MouseInReferenceUnits(input, frame.canvas->Layout(), Render::Canvas::Right),
        .cameraPosition = frame.drawnCamera.position,
        .floorItems = FrameTail(frame).floorItems,
        .objects = FrameObjects(frame),
        .terrain = &MapTerrain(frame)}));
}

StageResult CheckTheMapBanner(GameFrame& frame)
{
    // The image 0x65dc30 loaded on reaching the map (0x63bd00): the first draw that follows checks it.
    return Then(Hud::CheckTheMapBanner(frame.context.world->Hud().mapBanner, frame.context.dataRoot));
}

namespace
{
// What the 2D pass reads of the frame.
Ui::GameHudContext HudContextOf(GameFrame& frame, const Kernel::GameProjection* projection)
{
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    const Input::InputState& input = DrawInputOf(frame);
    Kernel::ActorState& hero = frame.context.world->Hero();
    Session::RuntimeStates& runtime = frame.context.world->States();
    Ui::GameHudContext hud{
        .world = *frame.context.world,
        .random = FrameCloth(frame).random,
        .ownRecordDepth = frame.context.world->OwnRecordDepth(),
        .cellXDepth = hero.cellXAccesses,
        .cellYDepth = hero.cellYAccesses,
        .hud = frame.context.world->Hud(),
        .sound = frame.context.world->LastSoundId(),
        .soundRequest = [&world = *frame.context.world](Audio::SoundId sound) { world.RequestSound(sound); },
        .projection = projection,
        .canvas = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Stretch),
        .measure = canvas.measure,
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
        .input = &input,
        .leftDown = input.MouseMessages().leftDown,
        .arrowHeld = Ui::AnArrowIsDown(input),
        .controlDown = input.IsDown(Input::Key::Ctrl),
        .chosenServer = frame.session != nullptr ? frame.session->ChosenServer() : std::nullopt,
        .guildMarks = &frame.guildMarks,
        .tooltips = &frame.tooltipPorts};
    if (frame.session != nullptr)
    {
        if (const auto* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            hud.chosenSlot = chosen->slot;
    }
    return hud;
}

// The portrait's 2D pieces on the old windows' canvas, where the scene has their documents.
std::function<std::optional<Kernel::LayoutBox>(const Ui::LetterPortraitView&)> PortraitPiecesOf(GameFrame& frame)
{
    return [&frame](const Ui::LetterPortraitView& view) -> std::optional<Kernel::LayoutBox>
    {
        if (frame.oldWindows == nullptr)
            return std::nullopt;
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        const Render::CanvasTransform hud = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Hud);
        return frame.oldWindows->PresentThePortrait(view, hud, canvas.gui, canvas.flushSprites, canvas.flushGui);
    };
}

// 0x49a1d0 and 0x498800 → 0x497c10: the letters' portrait, with SceneContext::worldEntry's set, the models (the
// character's and, for the helper, the world's) and the frame's things.
// Without the set or the models, none: the portrait in view stops. A pose that cannot be published goes to
// `poseFailure`.
std::optional<Messenger::LetterPortraitDraw> LetterPortraitDrawOf(GameInterface& ui,
                                                                  std::optional<std::string>& poseFailure)
{
    GameFrame& frame = ui.frame;
    if (frame.models == nullptr || frame.context.worldEntry == nullptr)
        return std::nullopt;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    return Messenger::LetterPortraitDraw{
        .hud = ui.hud,
        .batch = canvas.models,
        .flushSprites = canvas.flushSprites,
        .flushModels = canvas.flushModels,
        .showPieces = PortraitPiecesOf(frame),
        .characters =
            Actors::Drawing::GameCharacterPass{
                .dynamicLighting = &FrameLighting(frame),
                .clothWorld = &FrameCloth(frame),
                .frameClock = canvas.frameClock,
                .sprites = &FrameSpritesForDraw(frame),
                .poseCarry = &FramePoseCarry(frame),
                .joints = FrameTail(frame).joints,
                .particles = &FrameParticles(frame),
                .effects = &FrameEffects(frame),
                .itemContext = &ui.itemContext,
                .onPose =
                    [&frame, &poseFailure](std::uint16_t model, std::span<const Math::BoneTransform> bones,
                                           const Models::ObjectTransform& transform, bool translated)
                {
                    const auto published = Actors::Drawing::PublishPoseRaw(FramePoseCarry(frame), *frame.models, model,
                                                                           bones, transform, translated);
                    if (!published.HasValue() && !poseFailure)
                        poseFailure = published.Error();
                },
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
        .globalPose = [&frame]() { return std::span<const Math::BoneTransform>(FramePoseCarry(frame).bones); }};
}

// What the old windows' draw reads of the step's globals.
struct OldWindowState
{
    Ui::GameUiState& ui;
    Kernel::MouseState& mouse;
    Ui::ChatFocus& focus;
};

Ui::OldWindowGlobals OldWindowGlobalsOf(GameFrame& frame, const OldWindowState& state)
{
    return Ui::OldWindowGlobals{.leftHeld = state.mouse.leftHeld,
                                .leftClick = state.mouse.pendingClick,
                                .releasedClick = state.mouse.releasedClick,
                                .mouseOnUi = state.ui.mouseOnUi,
                                .hovered = state.ui.hovered,
                                .capture = state.ui.capture,
                                .pressedButton = state.ui.pressedButton,
                                .keyboardFocus = state.focus,
                                .sound = frame.context.world->LastSoundId(),
                                .focusedList = state.ui.focusedList,
                                .wheel = state.ui.wheel,
                                .rightClick = state.ui.rightClick,
                                .doubleClick = state.ui.doubleClick,
                                .mouseUpdateTime = &state.mouse.updateTime,
                                .mouseUpdateTimeMax = &state.mouse.updateTimeMax,
                                .soundRequest = [&world = *frame.context.world](Audio::SoundId sound)
                                { world.RequestSound(sound); }};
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
                               .send = [&requests = parts.requests](const Ui::FriendSend& send)
                               { requests.SendFriendPacket(Messenger::FriendPacketOf(send)); }};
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
                                            .terrain = &MapTerrain(frame)},
                          ui.states.chat);
    step.field78abaac = drawUi.field78abaac;
    return step;
}

StageResult DrawTheWorldTexts(GameInterface& ui)
{
    Render::Frame::SceneCanvas& canvas = *ui.frame.canvas;
    // 0x63764b: 0x4383f0, the 3D texts.
    Hud::WorldTextContext worldTexts{.queue = ui.frame.context.world->WorldTexts(),
                                     .projection = ui.projection,
                                     .screen = ui.hud.canvas.area,
                                     .measure = canvas.measure,
                                     .hud = ui.hud.hud};
    return Then(Hud::ShowTheWorldTexts(worldTexts, ui.states.worldLabels));
}

StageResult DrawTheHover(GameInterface& ui)
{
    GameFrame& frame = ui.frame;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x637650: 0x5bbbc0, the hover and Alt.
    Hud::GameHoverContext hover{.world = *frame.context.world,
                                .chat = ui.states.chat,
                                .tail = FrameTail(frame),
                                .random = FrameCloth(frame).random,
                                .targets = frame.context.world->SelectedTargets(),
                                .hud = ui.hud.hud,
                                .altLatch = frame.context.world->GameUi().keyLatches[Ui::AltVirtualKey],
                                .altNames = frame.context.world->GameUi().altNames,
                                .altDown = DrawInputOf(frame).IsDown(Input::Key::Alt),
                                .canvas = ui.hud.canvas,
                                .measure = canvas.measure,
                                .texts = frame.texts,
                                .names = &ui.hud};
    return Then(Hud::ShowTheHover(hover, ui.states.worldLabels));
}

StageResult DrawTheHud(GameInterface& ui)
{
    // 0x637660: 0x5a7320(1), the HUD, with 0x7d36899 at 0. Its sands (0x5a7520) go in the frame's batch.
    Hud::DrawTheSands(ui.frame.canvas->sprites, ui.hud, ui.hud.world.Crywolf().sandOverlay);
    return Then(Hud::DrawTheHud(ui.hud, ui.states));
}

StageResult DrawTheEventTime(GameInterface& ui)
{
    // 0x637668: 0x5a7eb0, the time and the F3 24 outcome, even with the HUD hidden.
    return Then(Events::DrawTheEventTimeAndOutcome(ui.hud, ui.hud.world.States().events));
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

// Each old window at its turn: its document where it has one, over what came before it and under what follows. Without
// documents (a scene without a skin) nothing is shown.
std::function<void(const Ui::OldWindowView&)> ShowTheOldWindow(GameFrame& frame)
{
    return [&frame](const Ui::OldWindowView& view)
    {
        if (frame.oldWindows == nullptr)
            return;
        Render::Frame::SceneCanvas& canvas = *frame.canvas;
        const Render::CanvasTransform hud = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Hud);
        frame.oldWindows->Present(view, hud, canvas.gui, canvas.flushSprites, canvas.flushGui);
    };
}

StageResult DrawTheOldWindows(GameInterface& ui)
{
    GameFrame& frame = ui.frame;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    // 0x637673: 0x490390, the old windows, and 0x637680: the window list, always.
    Ui::OldWindowManager& oldWindows = frame.context.world->OldWindows();
    const Ui::OldWindowDrawContext windowContext{.screen = ui.hud.canvas.area,
                                                 .measure = canvas.measure,
                                                 .dcFont = ui.hud.hud.dcFont,
                                                 .textColors = ui.hud.hud.textColors,
                                                 .arrowHeld = ui.hud.arrowHeld,
                                                 .server = frame.context.world->Encodings().server};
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
    const OldWindowState drawState{.ui = frame.context.world->GameUi(),
                                   .mouse = frame.context.world->Mouse(),
                                   .focus = frame.context.world->ChatInput().focus};
    const Ui::OldWindowGlobals drawGlobals = OldWindowGlobalsOf(frame, drawState);
    const Ui::OldWindowMeasure drawMeasure{
        .measure = canvas.measure, .dcFont = ui.hud.hud.dcFont, .screen = canvas.screen};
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
    const std::function<void(const Ui::OldWindowView&)> show = ShowTheOldWindow(frame);
    if (auto windows = Ui::WalkTheOldWindows(oldWindows, windowContext, windowView, show); !windows.HasValue())
        return Core::Unexpected(windows.Error());
    return Then(Ui::WalkTheWindowList(oldWindows, windowContext, windowView, show));
}

StageResult DrawTheDuelRequest(GameInterface& ui)
{
    // 0x637683: 0x5f37f0, the duel request, with 0x78abad9, which the AC sets.
    return Then(Social::DrawTheDuelRequest(ui.hud, &ui.hud.world.States().social.duelPorts));
}

StageResult DrawTheDialogs(GameInterface& ui)
{
    // 0x637696: 0x62db60, the dialogs, in scene 5.
    return Then(Hud::Dialogs::DrawTheGameDialogs(ui.hud, ui.states));
}

// MuRet: the options panel where dialog 0x93 was drawn, over the 2D so far, on the Hud canvas.
StageResult DrawTheOptionsPanel(GameInterface& ui)
{
    GameFrame& frame = ui.frame;
    if (!frame.options.IsOpen())
        return FrameFlow::Next;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    frame.options.Render(canvas.gui, canvas.screen);
    canvas.flushGui();
    return FrameFlow::Next;
}

StageResult DrawTheTooltips(GameInterface& ui)
{
    // 0x63769b: 0x5f7bc0, the tooltips.
    return Then(Tooltips::DrawTheTooltips(ui.hud));
}

StageResult DrawTheMessages(GameInterface& ui)
{
    // 0x6376a0..0x6376b6: the notices and, with the chat record in its window, the old area.
    Render::Frame::SceneCanvas& canvas = *ui.frame.canvas;
    const ScopedMessagePorts documents(ui.states.chat, ui.frame.messages.get(), canvas);
    Chat::DrawTheMessages(*ui.frame.context.world, ui.states.chat, ui.hud.hud, ui.hud.canvas, canvas.measure,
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
    return Then(Hud::ShowTheGameCursor(ui.hud, ui.states));
}

StageResult DrawTheDialogItem(GameInterface& ui)
{
    // 0x6376dc: 0x633110, the dialog's 3D item, with this frame's world far (0x6d5d44).
    return Then(Hud::DrawTheDialogItem(ui.hud, ui.states.items, ui.frame.drawnCamera.farPlane, ui.states.dialogs));
}

// ADR 0031: the stage drawn on `Where`, its documents and mouse. Pieces on another canvas open their own scope.
template <Render::Canvas Where, StageResult (*Draw)(GameInterface&)> StageResult DrawnOn(GameInterface& ui)
{
    const Ui::HudCanvasScope scope(ui.hud, Where);
    return Draw(ui);
}

using Render::Canvas;

// 0x637646..0x6376e6: the 2D pass, in this order (06 § El dibujo del juego), each stage on its canvas. The old
// message area lies on the screen's top edge, from the left (ADR 0031 decision 10).
constexpr std::array<FrameStage<GameInterface>, 15> InterfaceStages{{
    {"world texts", 0x63764b, &DrawnOn<Canvas::Projected, &DrawTheWorldTexts>},
    {"hover", 0x637650, &DrawnOn<Canvas::Projected, &DrawTheHover>},
    {"hud", 0x637660, &DrawnOn<Canvas::Hud, &DrawTheHud>},
    {"event time", 0x637668, &DrawnOn<Canvas::Hud, &DrawTheEventTime>},
    {"old windows", 0x637673, &DrawnOn<Canvas::Hud, &DrawTheOldWindows>},
    {"duel request", 0x637683, &DrawnOn<Canvas::Hud, &DrawTheDuelRequest>},
    {"dialogs", 0x637696, &DrawnOn<Canvas::Hud, &DrawTheDialogs>},
    {"options panel", 0, &DrawnOn<Canvas::Hud, &DrawTheOptionsPanel>},
    {"tooltips", 0x63769b, &DrawnOn<Canvas::Right, &DrawTheTooltips>},
    {"messages", 0x6376a0, &DrawnOn<Canvas::LeftTop, &DrawTheMessages>},
    {"overlays", 0x6376bb, &DrawnOn<Canvas::Hud, &DrawTheOverlays>},
    {"set label", 0x6376c6, &DrawnOn<Canvas::Hud, &DrawTheSetLabel>},
    {"cursor", 0x6376d7, &DrawnOn<Canvas::Projected, &DrawTheCursor>},
    {"dialog item", 0x6376dc, &DrawnOn<Canvas::Hud, &DrawTheDialogItem>},
    {"cursor again", 0x6376e1, &DrawnOn<Canvas::Projected, &DrawTheCursor>},
}};
// 0x5a9ddb: the bar's friends icons, between barra.rml and barra-frente.rml, shown by their document on the Hud canvas;
// without documents nothing is shown. `frame` and `canvas` outlive the ports.
Hud::FriendIconsPorts FriendIconsPortsOf(GameFrame& frame, Render::Frame::SceneCanvas& canvas)
{
    return Hud::FriendIconsPorts{.show = [&frame, &canvas](const Ui::FriendIconsView& icons)
                                 {
                                     if (frame.oldWindows == nullptr)
                                         return;
                                     const Render::CanvasTransform barCanvas =
                                         Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Hud);
                                     frame.oldWindows->ShowTheIcons(icons, barCanvas);
                                     frame.oldWindows->DrawTheIcons(barCanvas, canvas.gui);
                                     if (canvas.gui.Commands().empty())
                                         return;
                                     canvas.flushSprites();
                                     canvas.flushGui();
                                 }};
}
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
    // contexts. Without the library, no draw.
    Actors::Drawing::ItemSpecialDrawContext itemSpecial;
    Actors::Drawing::ItemDrawContext itemContext;
    std::optional<Items::UiItemResources> uiItems;
    if (frame.models != nullptr)
    {
        auto pass = Items::MakeUiItemPass(canvas.screen);
        if (!pass.HasValue())
            return Core::Unexpected(pass.Error());
        FillTheItemContexts(frame, itemSpecial, itemContext, canvas.frameClock);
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
    if (frame.session != nullptr)
        hud.send = WorldSendOf(frame.session);
    // 0x637646: 0x6219b0 starts the 2D (gluOrtho2D and identity MODELVIEW, with push): SceneCanvas's batch. 0x6376e6:
    // 0x621a90 and 0x620fc0 close it: whoever presents the frame draws the batch.
    Hud::ModuleStates states = Session::HudModuleStatesOf(*frame.context.world);
    states.bar = BarPortsOf(frame);
    const Hud::FriendIconsPorts friendIcons = FriendIconsPortsOf(frame, canvas);
    states.friendIcons = &friendIcons;
    const HudNoticePorts notices = HudNoticePortsOf(frame.hudNotices.get(), canvas, hud);
    states.heroNotices = &notices.notices;
    states.slides = &notices.slides;
    const ScopedHeadPorts heads(frame.context.world->States().chat, frame.heads.get(), canvas, hud);
    states.shopSigns = &heads.Signs();
    const Hud::WorldLabelPorts labels = WorldLabelPortsOf(frame.worldLabels.get(), canvas);
    states.worldLabels = &labels;
    GameInterface ui{.frame = frame, .hud = hud, .states = states, .itemContext = itemContext, .projection = projected};
    return Then(RunTheStages(GameInterfaceStages(), ui));
}
} // namespace Client::Scenes
