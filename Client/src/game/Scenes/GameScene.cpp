#include "Scenes/GameScene.h"

#include "Assets/AssetsState.h"
#include "Assets/MonsterModelTable.h"
#include "Assets/TerrainTiles.h"
#include "Assets/WorldModels.h"
#include "Audio/Playback.h"
#include "Camera/GameCamera.h"
#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Fauna/FaunaEffects.h"
#include "FrontEnd/SessionState.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiBox.h"
#include "Hud/BarView.h"
#include "Hud/MapBanner.h"
#include "Hud/Slides.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/SceneId.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "MapScripts/Tarkan/TarkanObjectStep.h"
#include "Maps/MapId.h"
#include "Models/LogicalAccess.h"
#include "Models/ModelTextureSlots.h"
#include "Movement/GameMovementState.h"
#include "Npc/NpcWindows.h"
#include "Npc/NpcWindowState.h"
#include "Quests/Out/QuestRequests.h"
#include "Quests/QuestState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/FrameScript.h"
#include "Scenes/GameDrawStages.h"
#include "Scenes/GameStages.h"
#include "Scenes/GameStepStages.h"
#include "Scenes/SceneContext.h"
#include "Sound/MonsterSounds.h"
#include "Tables/GateTable.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Terrain/TerrainPickingSegment.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/FriendModel.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/LetterModel.h"
#include "Ui/MessageArea.h"
#include "Ui/OldWindows.h"
#include "WorldObjects/WorldObjectsState.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Scenes
{
namespace
{
// The documents of the event NPC windows, the castle's and the event notices.
Core::Expected<void, std::string> OpenTheEventAndCastleWindows(GameFrame& frame)
{
    if (auto opened = OpenTheEventWindows(frame); !opened.HasValue())
        return opened;
    if (auto opened = OpenTheCastleWindows(frame); !opened.HasValue())
        return opened;
    if (auto opened = OpenTheSiegeDocuments(frame); !opened.HasValue())
        return opened;
    if (auto opened = OpenTheCrywolfWindows(frame); !opened.HasValue())
        return opened;
    return OpenTheEventNotices(frame);
}

// 0x636838: the game camera's yaw on the first step, 0xc2340000.
constexpr float EntryYaw = -45.0f;
// 0x4b321c: the FD_CLOSE's message (0x76bd560, text 3).
constexpr std::size_t DisconnectedText = 3;

// The Hud canvas where the HUD reads the mouse now: in a draw the drawn screen's, in a step the last drawn one's
// (GameFrame::screen, the 640 × 480 reference before the first draw), at the interface size now.
Render::CanvasTransform HudCanvasOf(const GameFrame& frame)
{
    const Core::PixelSize screen = frame.canvas != nullptr ? frame.canvas->screen : frame.screen;
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}

// A layer of the bar at its point of the frame: the view shown on the Hud canvas and, in a draw, its document drawn
// there, over what came before it and under what follows.
void ShowTheBarLayer(const GameFrame& frame, GameGui::BarWindows& bar, Hud::BarLayer layer, const Hud::BarView& view)
{
    const Render::CanvasTransform hud = HudCanvasOf(frame);
    bar.Show(layer, view, hud);
    if (frame.canvas == nullptr)
        return;
    Render::Frame::SceneCanvas& canvas = *frame.canvas;
    canvas.flushSprites();
    bar.Draw(layer, hud, canvas.gui);
    canvas.flushGui();
}

// The bar's documents on the scene's GUI host, if it has one, and the HUD's ports on them: their zones, asked on the
// Hud canvas where the ported steps and helps compared the mouse with their rectangles, and each layer shown and drawn
// on it at its point of the frame (bar Task 7).
Core::Expected<void, std::string> OpenTheBar(GameFrame& frame)
{
    frame.bar.reset();
    if (frame.context.gui == nullptr)
        return {};
    auto opened = GameGui::BarWindows::Open(*frame.context.gui);
    if (!opened.HasValue())
        return Core::Unexpected("la barra no abre: " + opened.Error());
    frame.bar = std::move(opened).Value();
    GameGui::BarWindows& bar = *frame.bar;
    auto inZone = [&frame, &bar](std::string_view zone, int index)
    {
        bar.Place(HudCanvasOf(frame));
        return bar.InZone(zone, index);
    };
    auto box = [&frame, &bar](std::string_view zone, int index) -> std::optional<Kernel::LayoutBox>
    {
        bar.Place(HudCanvasOf(frame));
        const std::optional<Gui::GuiBox> found = bar.ZoneBox(zone, index);
        if (!found.has_value())
            return std::nullopt;
        return GameGui::WholeUnitsBox(*found);
    };
    auto show = [&frame, &bar](Hud::BarLayer layer, const Hud::BarView& view)
    { ShowTheBarLayer(frame, bar, layer, view); };
    frame.barPorts = Hud::BarPorts{.inZone = std::move(inZone), .box = std::move(box), .show = std::move(show)};
    return {};
}

// The scene's documents and their ports, opened in this order; the first that fails stops the rest.
constexpr std::array<Core::Expected<void, std::string> (*)(GameFrame&), 22> DocumentOpeners{
    OpenTheBar,
    OpenTheInventory,
    OpenTheGridNumbers,
    OpenTheNpcWindows,
    OpenTheTrade,
    OpenThePersonalShop,
    OpenTheChaosAndTheTrainer,
    OpenTheCharacter,
    OpenThePet,
    OpenTheQuests,
    OpenTheParty,
    OpenTheChat,
    OpenTheMessages,
    OpenTheHudNotices,
    OpenTheHeads,
    OpenTheDialogs,
    OpenTheGuild,
    OpenTheEventAndCastleWindows,
    OpenTheOldWindows,
    OpenTheDamage,
    OpenTheCursor,
    OpenTheWorldLabels};

Core::Expected<void, std::string> OpenTheDocuments(GameFrame& frame)
{
    for (const auto open : DocumentOpeners)
    {
        if (auto opened = open(frame); !opened.HasValue())
            return opened;
    }
    return OpenTheTooltips(frame);
}

// What Session::LoadMap calls, with this load already counted: seeing it here, and not in the next frame, keeps the
// frame from loading the models again after the packets' NPCs took the slots that follow theirs.
Core::Expected<void, std::string> LoadTheModelsOfAMapLoad(GameFrame& frame, Maps::MapId map)
{
    ObserveMapLoad(frame);
    return LoadTheObjectModels(frame, map);
}

// The scene's texture table, seeded with the game's slots, and the load of a map's object models.
void BindTheSceneModels(GameFrame& frame)
{
    auto& textureTable = LoadedFaunaModels(frame).TextureTable();
    textureTable.Bind(frame.context.textures);
    if (frame.gameSlots != nullptr)
    {
        textureTable.Seed(*frame.gameSlots, frame.models);
    }
    frame.tiles.BindTextureTable(textureTable);
    frame.context.states->assets.objectModels = [&frame](Maps::MapId map)
    { return LoadTheModelsOfAMapLoad(frame, map); };
}
} // namespace

GameScene::GameScene(const SceneContext& context, Session::ServerSession* session, const Models::IModelLibrary* models,
                     const Tables::ItemTable* items, const Models::ModelTextureSlots* gameSlots,
                     const Tables::GateTable* gates, const Tables::SkillTable* skills, const Tables::TextTable* texts,
                     GameChatTables chat)
    : m_frame(std::make_unique<GameFrame>(context, session, models, items, gameSlots, gates, skills, texts, chat))
{
}

GameScene::~GameScene()
{
    // The inventory's, the grid numbers', the NPC windows', the trade's, the personal shop's, the chaos box's, the
    // keypad's, the trainer's, the character's, the pet's, the quest's, the party's, the commands', the duel's, the
    // chat's and the event windows' ports live in the world, which outlives the scene.
    CloseTheInventory(*m_frame);
    CloseTheGridNumbers(*m_frame);
    CloseTheDamage(*m_frame);
    CloseTheNpcWindows(*m_frame);
    CloseTheTrade(*m_frame);
    CloseThePersonalShop(*m_frame);
    CloseTheChaosAndTheTrainer(*m_frame);
    CloseTheCharacter(*m_frame);
    CloseThePet(*m_frame);
    CloseTheQuests(*m_frame);
    CloseTheParty(*m_frame);
    CloseTheDialogs(*m_frame);
    CloseTheGuild(*m_frame);
    CloseTheEventWindows(*m_frame);
    CloseTheCastleWindows(*m_frame);
    CloseTheSiegeDocuments(*m_frame);
    CloseTheCrywolfWindows(*m_frame);
    CloseTheEventNotices(*m_frame);
    CloseTheOldWindows(*m_frame);
    CloseTheTooltips(*m_frame);
    CloseTheCursor(*m_frame);
    CloseTheWorldLabels(*m_frame);
}

Core::Expected<void, std::string> GameScene::Enter()
{
    if (m_frame->context.world == nullptr || m_frame->context.cloth == nullptr)
    {
        return Core::Unexpected(std::string("el juego no entra sin el WorldState y el rand() de la CRT: el contador "
                                            "de la espera vive ahí y sus cierres gastan rand()"));
    }
    if (m_frame->context.states == nullptr)
    {
        return Core::Unexpected(std::string("the game does not enter without the modules' states"));
    }
    m_frame->firstStep = true;
    m_frame->holdFrame = true;
    // Outside scene 5, 0x4eb620 does not lower the waits. Its first frame in 5 takes the ms since the previous scene's
    // last (0x4eb746 writes 0x5767b7c in all); MuRet starts with 0 (07, Q-C1238).
    m_frame->frameStarts = true;
    m_frame->lastFrameStart.reset();
    BindTheSceneModels(*m_frame);
    // The original uploads them in the load (0x61ccb0) and in the login (0x61c7c0) and does not release them; MuRet,
    // with each scene.
    if (auto loaded = m_frame->windowTextures.Load(m_frame->context.dataRoot); !loaded.HasValue())
        return loaded;
    return OpenTheDocuments(*m_frame);
}

const Hud::BarPorts* BarPortsOf(const GameFrame& frame)
{
    return frame.bar != nullptr ? &frame.barPorts : nullptr;
}

void TakeTheCursorRequests(Session::RuntimeStates& runtime)
{
    runtime.npcWindows.cursorWarpRequested = false;
    runtime.trade.cursorMoveRequested = 0;
    runtime.movement.cursorWarpRequest.reset();
}

// The game's step as GameStepStages lists it (GameStepStages.cpp). A step cut leaves the scene in Failure without the
// cloth; after a cut, of the step or the draw, nothing.
void GameScene::Step(const Input::InputState& input)
{
    if (m_frame->failure)
    {
        return;
    }
    m_frame->input = &input;
    if (auto stepped = RunTheStages(GameStepStages(), *m_frame); !stepped.HasValue())
        m_frame->failure = stepped.Error();
    m_frame->input = nullptr;
}

Core::Expected<void, std::string> FollowTheLostConnection(GameFrame& frame)
{
    if (frame.session == nullptr || frame.context.world == nullptr ||
        frame.session->State() != FrontEnd::SessionState::Failed)
        return {};
    Session::RuntimeStates& runtime = frame.context.world->States();
    if (!frame.connectionLost)
    {
        frame.connectionLost = true;
        frame.context.log.Info("la conexión con el GameServer está cerrada: se abre la ventana {:#04x}",
                               Ui::DisconnectDialog);
        if (frame.session->Failure() == FrontEnd::SessionFailure::GameServerLost)
        {
            const std::optional<std::string_view> text = Ui::TextAt(frame.texts, DisconnectedText);
            if (!text)
                return Core::Unexpected(std::format("0x4b3226: falta el texto {} de Text.bmd", DisconnectedText));
            if (frame.context.textMeasure == nullptr)
                return Core::Unexpected(std::string("0x4b3226: falta el medidor de los textos (0x555190)"));
            if (auto added = Chat::AddGameMessage(*frame.context.world, runtime.chat, *frame.context.textMeasure,
                                                  frame.screen, {}, *text, Ui::SystemMessage);
                !added.HasValue())
                return added;
        }
    }
    Ui::PushDialog(frame.context.world->Dialogs(), Ui::DisconnectDialog);
    return {};
}

// 0x63693a: the C3 A0 with which the entry asks for the hero's quests. The original sends it before the F3 03; here it
// waits for the server's answer, whose load of the character clears what it had.
void AskForTheQuests(GameFrame& frame)
{
    if (frame.questsAsked || frame.context.world == nullptr ||
        frame.session->State() != FrontEnd::SessionState::InWorld)
        return;
    frame.questsAsked = true;
    if (frame.context.world->States().quest.characterClass == Quests::QuestClassUnknown)
        Quests::Out::RequestQuestList(frame.session->WorldSender());
}

Core::Expected<void, std::string> StepEntry(GameFrame& frame)
{
    // 0x636838: only the first step of scene 5 writes the yaw, without resetting the other globals.
    if (frame.firstStep)
    {
        if (frame.context.camera != nullptr)
            frame.context.camera->yaw = EntryYaw;
        frame.firstStep = false;
        // 0x636843..0x6368f4: the text fields (0x553570(1)), the chat field closed (0x6c8e68), 0x77f3b69 at 0, the two
        // Tab fields (0x6c8e6c; 0x6c8e70, 0x6c8e78 and 0x6c8e7c belong to the input without EDIT), 120 empty entries,
        // the login's EDIT empty and hidden (0x469420 and 0x469450(3), which MuRet does not have in the game), the chat
        // input (0x469320), the focus to the game window, the record empty (the vtable + 0x2c, 0x478d10) and the filter
        // too (0x45db50).
        if (frame.context.world != nullptr)
        {
            Session::RuntimeStates& runtime = frame.context.world->States();
            Ui::ChatInputState& input = frame.context.world->ChatInput();
            Ui::ResetTheTextBuffers(input, true);
            frame.context.world->GameUi().chatOpen = false;
            input.otherInput = false;
            input.fieldCount = Ui::ChatFieldCount;
            if (auto emptied = Chat::AddTheEmptyMessages(*frame.context.world, runtime.chat, frame.context.textMeasure);
                !emptied.HasValue())
                return emptied;
            Ui::ResetTheChatInput(input, &frame.context.world->GameUi().focusedList);
            input.focus = Ui::ChatFocus::Game;
            Ui::ClearTheLog(runtime.chat.log, frame.context.world->GameUi().chatModes);
            Ui::ClearTheChatFilter(runtime.chat.log);
            // 0x6368f9..0x636915: the old windows (0x48ea50), the friends (0x49bac0) and the letters (0x49f260: the
            // list and, with 0x4a0560, the copies of 0x4a03c0).
            Ui::ResetTheOldWindows(frame.context.world->OldWindows(), frame.context.world->GameUi().pressedButton);
            Ui::ClearTheFriends(frame.context.world->OldWindows().friendModel);
            Ui::ClearTheLetters(frame.context.world->OldWindows().letterModel);
            // 0x636920: 0x46b010, the queues of the Slide.bmd banner, its timer 0x3eb and 0x46b0e0 (the own record and
            // a Slide.bmd text, with their rand() calls).
            const std::uint32_t now = SystemTimeOf(frame);
            if (frame.context.cloth != nullptr)
                Hud::StartTheSlides(*frame.context.world, runtime.chat, frame.context.cloth->random, now);
            // 0x636925..0x63692b: 0x65dc00, the map name banner off and without a map.
            Hud::ResetTheMapBanner(frame.context.world->Hud().mapBanner, now);
            // 0x636935: the guild table (0x447ae0). F1 00 (0x4c1e54) and the character list (0x4c1f14) also empty it,
            // but before there is a world: entering the game leaves the same.
            Kernel::ResetTheGuildTable(frame.context.world->GuildDirectory());
        }
    }
    if (frame.session == nullptr)
        return {};
    if (frame.sent)
    {
        AskForTheQuests(frame);
        return {};
    }
    frame.sent = true;
    frame.session->EnterWorld();
    return {};
}

void GameScene::PrepareFrame()
{
    m_frame->holdFrame = true;
    if (m_frame->context.world == nullptr || m_frame->context.cloth == nullptr || m_frame->context.states == nullptr)
    {
        return;
    }
    ObserveMapLoad(*m_frame);
    Session::RuntimeStates& runtime = m_frame->context.world->States();
    // 0x6371a6: without the world loaded it returns 0 without reading the counter.
    if (!m_frame->context.world->DrawingEnabled())
    {
        return;
    }
    std::int32_t counter = 0;
    {
        // 0x6371b7..0x637229: it reads it with an access that closes (0x40b800) even if it then does not draw.
        const Models::LogicalAccess access(runtime.movement.warpDepth, m_frame->context.cloth->random,
                                           Models::SmallLogicalCloseRandoms);
        counter = runtime.movement.warpCounter;
    }
    // 0x63722e: cmp esi, 0x1e and jle, signed.
    m_frame->holdFrame = counter > Movement::WaitDrawThreshold;
}

void GameScene::Render(Render::Frame::SceneCanvas& canvas)
{
    if (m_frame->failure || m_frame->holdFrame || m_frame->context.world == nullptr ||
        m_frame->context.cloth == nullptr || m_frame->context.states == nullptr)
    {
        return;
    }
    m_frame->canvas = &canvas;
    if (auto drawn = RunTheStages(GameDrawStages(), *m_frame); !drawn.HasValue())
        m_frame->failure = drawn.Error();
    m_frame->canvas = nullptr;
}

void ObserveMapLoad(GameFrame& frame)
{
    const auto revision = frame.context.world->Map().loadRevision;
    if (frame.loadedRevision == revision)
        return;
    // The same map number can also have another load, even after a failure. These owners are MuRet caches: not writes
    // or counters of the original.
    frame.tiles.Release();
    frame.worldModels.Release();
    frame.worldModelsMap.reset();
    frame.context.world->States().worldObjects.modelState.unlitMeshes.clear();
    frame.loadedRevision = revision;
}

Core::Expected<void, std::string> UploadTheTiles(GameFrame& frame, std::uint8_t map)
{
    if (frame.tiles.LoadedMap() == map)
    {
        return {};
    }
    std::vector<std::string> skipped;
    if (auto loaded = frame.tiles.Load(frame.context.dataRoot, map, skipped, Assets::GrassTextures::Upload);
        !loaded.HasValue())
    {
        return Core::Unexpected("0x61a560: los tiles del terreno: " + loaded.Error());
    }
    for (const std::string& tile : skipped)
    {
        frame.context.log.Warning("el juego va sin una textura del terreno, que el original saltea: {}", tile);
    }
    return {};
}

Core::Expected<void, std::string> LoadTheObjectModels(GameFrame& frame, Maps::MapId map)
{
    if (frame.worldModelsMap == map)
    {
        return {};
    }
    frame.worldModels.Release();
    frame.worldModelsMap.reset();
    // The load recreates durable BMDs.
    frame.context.world->States().worldObjects.modelState.unlitMeshes.clear();
    if (auto loaded = frame.worldModels.Load(frame.context.dataRoot, static_cast<std::uint8_t>(map),
                                             frame.context.textures, frame.context.log, frame.gameSlots, frame.models,
                                             &LoadedFaunaModels(frame).TextureTable());
        !loaded.HasValue())
    {
        return Core::Unexpected("0x616ec0: los modelos de los objetos del " + MapText(map) + ": " + loaded.Error());
    }
    // 0x42aa6b: the 30's spearman (0x612d90(0x4d)) reserves its .wav before publishing the table (0x6151fc, 0x61520f
    // and 0x615232), if it loaded with meshes.
    constexpr std::int32_t SpearmanMonster = 0x4d;
    if (const auto* spearman = frame.worldModels.Find(Models::ModelId{Assets::SpearmanModel});
        spearman != nullptr && !spearman->meshes.empty())
    {
        if (Audio::IPlayback* audio = frame.context.world->AudioPlayback())
            for (const Assets::MonsterModelOp& op : Assets::MonsterModelCaseOf(SpearmanMonster).ops)
                if (op.kind == Assets::MonsterModelOpKind::Sound)
                    audio->RegisterSound(static_cast<std::int32_t>(op.value), op.path);
        Sound::WriteMonsterSounds(SpearmanMonster, frame.context.world->ModelSounds());
    }
    frame.worldModelsMap = map;
    MapScripts::Tarkan::SeedTarkanModelState(static_cast<std::uint8_t>(map),
                                             frame.context.world->States().worldObjects.modelState);
    LoadedFaunaModels(frame).Bind(&frame.worldModels);
    return {};
}

Kernel::PoseBuffer& FramePoseCarry(GameFrame& frame)
{
    return frame.context.world->PoseCarry();
}

Particles::FrameSprites& FrameSpritesForDraw(GameFrame& frame)
{
    return frame.sprites;
}

void GameScene::Leave()
{
    m_frame->options.Close();
    if (m_frame->context.world != nullptr)
        m_frame->context.world->Dialogs().optionsPanel = false;
    m_frame->bar.reset();
    m_frame->barPorts = {};
    CloseTheInventory(*m_frame);
    CloseTheGridNumbers(*m_frame);
    CloseTheDamage(*m_frame);
    CloseTheNpcWindows(*m_frame);
    CloseTheTrade(*m_frame);
    CloseThePersonalShop(*m_frame);
    CloseTheChaosAndTheTrainer(*m_frame);
    CloseTheCharacter(*m_frame);
    CloseThePet(*m_frame);
    CloseTheQuests(*m_frame);
    CloseTheParty(*m_frame);
    CloseTheChat(*m_frame);
    CloseTheMessages(*m_frame);
    CloseTheHudNotices(*m_frame);
    CloseTheHeads(*m_frame);
    CloseTheDialogs(*m_frame);
    CloseTheGuild(*m_frame);
    CloseTheEventWindows(*m_frame);
    CloseTheCastleWindows(*m_frame);
    CloseTheSiegeDocuments(*m_frame);
    CloseTheCrywolfWindows(*m_frame);
    CloseTheEventNotices(*m_frame);
    CloseTheOldWindows(*m_frame);
    CloseTheTooltips(*m_frame);
    CloseTheCursor(*m_frame);
    CloseTheWorldLabels(*m_frame);
    if (m_frame->context.states != nullptr)
    {
        LoadedFaunaModels(*m_frame).Bind(nullptr);
        m_frame->context.states->assets.objectModels = {};
    }
    m_frame->tiles.Release();
    m_frame->worldModels.Release();
    m_frame->worldModelsMap.reset();
    m_frame->windowTextures.Release();
}

// Q-C70: without a connection, the game goes on under dialog 0x70 (FollowTheLostConnection).
std::optional<Kernel::SceneId> GameScene::Next() const
{
    return std::nullopt;
}

// 0x62828e: the OK of dialogs 0x70, 0x6f, 0x1a and 0x1c sends WM_DESTROY to the window.
bool GameScene::WantsToQuit() const
{
    return m_frame->context.world != nullptr && m_frame->context.world->GameUi().destroyRequested;
}

// While the chat field is open, one of its EDITs has the focus and receives the WM_CHAR.
bool GameScene::WantsTextInput() const
{
    if (m_frame->context.world == nullptr)
        return false;
    // The open chat, the EDIT of an old window with the focus (CL9 milestone 9) or one of the dialogs' two: that of
    // [0x5763504] (milestone 11 and CL9 milestone 8) or that of [0x5763508] (CL9 milestone 8). The one with the Windows
    // focus receives the WM_CHAR.
    const Ui::ChatFocus focus = m_frame->context.world->ChatInput().focus;
    return m_frame->context.world->GameUi().chatOpen || focus == Ui::ChatFocus::OldWindow ||
           focus == Ui::ChatFocus::Dialog || focus == Ui::ChatFocus::NumberField;
}

bool GameScene::HoldsTheLastFrame() const
{
    return m_frame->holdFrame;
}

std::optional<std::string> GameScene::Failure() const
{
    return m_frame->failure;
}

const std::optional<Terrain::TerrainPickingSegment>& GameScene::MouseRay() const
{
    return m_frame->mouseRay;
}

const Ui::TooltipPorts& GameScene::TooltipPort() const
{
    return m_frame->tooltipPorts;
}

Camera::GameCamera& CameraState(GameFrame& frame)
{
    return frame.context.camera != nullptr ? *frame.context.camera : frame.localCamera;
}

Camera::GameCameraInput& CameraInputState(GameFrame& frame)
{
    return frame.context.cameraInput != nullptr ? *frame.context.cameraInput : frame.localCameraInput;
}
} // namespace Client::Scenes
