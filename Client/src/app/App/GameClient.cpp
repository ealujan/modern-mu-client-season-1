#include "App/GameClient.h"

#include "App/AutoLogin.h"
#include "Scenes/ILoopClient.h"
#include "Session/Connection.h"
#include "Session/GamePanelSet.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Maps/FrameBackground.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelPoint.h"
#include "Crt/CrtRandom.h"
#include "Input/Key.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/CharacterSelectScene.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Chat/GameMessages.h"
#include "Scenes/GameScene.h"
#include "Scenes/IScene.h"
#include "Scenes/LoadingScene.h"
#include "Scenes/LoginScene.h"
#include "Monsters/NpcNames.h"
#include "Joints/FaunaJointCreation.h"
#include "Network/Connection.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/PacingMode.h"
#include "Kernel/StepTime.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Scenes/SceneTransitions.h"
#include "Scenes/Screenshots.h"
#include "Scenes/WinMainLoop.h"
#include "Scenes/WorldLoadingScene.h"
#include "Session/RuntimeStates.h"
#include "Protocol/Outgoing.h"
#include "Tables/GameData.h"
#include "Tables/TablesState.h"
#include "Ui/SlideBanner.h"
#include "Ui/ChatInput.h"
#include "Quests/QuestState.h"
#include "Ui/GameUiState.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <utility>

namespace Client::App
{
std::optional<GameExit> GameExitOf(const std::optional<std::string>& fatalDataMessage,
                                   const std::optional<std::string>& sceneFailure,
                                   const std::optional<std::string>& selectionFailure, bool serverOrderedTheQuit,
                                   bool sceneWantsToQuit)
{
    // Q-C180: the message box of a data error comes before anything else closes the game.
    if (fatalDataMessage)
    {
        return GameExit{.kind = GameExitKind::DataError, .message = *fatalDataMessage};
    }
    if (sceneFailure)
    {
        return GameExit{.kind = GameExitKind::SceneFailure, .message = *sceneFailure};
    }
    if (selectionFailure)
    {
        return GameExit{.kind = GameExitKind::SelectionFailure, .message = *selectionFailure};
    }
    // Q-C106: F1 02 with 0.
    if (serverOrderedTheQuit)
    {
        return GameExit{.kind = GameExitKind::ServerOrder, .message = {}};
    }
    // Q-C69: the OK of a notice that closes the game.
    if (sceneWantsToQuit)
    {
        return GameExit{.kind = GameExitKind::PlayerQuit, .message = {}};
    }
    return std::nullopt;
}

namespace
{
// The panels' wires: the session's, or without a server, a warning to the log and nothing for the NPC windows.
Session::GamePanelWires PanelWiresOf(Session::ServerSession* session, Core::Log& log)
{
    if (session != nullptr)
        return Session::WiresOf(*session);
    return Session::GamePanelWires{.send = [&log](const Protocol::Outgoing& /*packet*/)
                                   { log.Warning("no sale el paquete de las ventanas: no hay servidor"); }};
}
} // namespace

struct GameClient::Online
{
    Online(const GameClientServer& server, Core::IClock& clock, Core::Log& log,
           const Kernel::WorldEntryResources& world)
        : connection(server.socket, server.obfuscation, clock, log, server.paddingSeed),
          session(connection, clock, log, server.keys, server.settings, &world)
    {
        if (server.autoLogin)
        {
            autoLogin.emplace(session, *server.autoLogin, log);
        }
        // 0x49de50: one socket per friend chat room.
        if (server.chatRooms)
        {
            session.EnableChatRooms(*server.chatRooms);
        }
    }

    Network::Connection connection;
    Session::ServerSession session;
    std::optional<AutoLogin> autoLogin;
};

GameClient::GameClient(const Tables::GameData& data, const GameClientDevices& devices, GameClientOptions options,
                       std::optional<GameClientServer> server)
    : m_data(data), m_devices(devices), m_sounds(devices.playback), m_options(std::move(options)),
      m_pacing{.mode = m_options.pacing, .time = Kernel::StepTime(Kernel::StepRateOf(m_options.pacing))},
      m_cloth{.random = Crt::CrtRandom(m_options.crtSeed)}, m_selection(m_world, m_world.States().guild),
      m_onScreenMessages(m_world, m_world.States().chat, devices.textMeasure, devices.screen),
      m_worldEntry{.world = m_world,
                   .selection = m_selection,
                   .dataRoot = m_options.dataRoot,
                   .cloth = m_cloth,
                   .camera = m_camera,
                   .cameraInput = m_cameraInput,
                   .models = m_models,
                   .items = data.items ? &data.items->table : nullptr,
                   .itemSetTables = data.itemSets ? &*data.itemSets : nullptr,
                   .log = devices.log,
                   .clock = &devices.clock,
                   .textMeasure = &devices.textMeasure,
                   .screen = devices.screen,
                   // 0x6d5dc8, the scene that 00 and 0D read.
                   .scene = [this] { return m_manager.Current(); },
                   .texts = data.text ? &*data.text : nullptr,
                   .skills = data.skills ? &*data.skills : nullptr,
                   .states = &m_states,
                   .characterStepHooks = &m_characterStepHooks,
                   .onScreenMessages = &m_onScreenMessages,
                   .effectSpawner = &m_effectSpawner,
                   .helperHooks = &m_helperHooks},
      m_online(server ? std::make_unique<Online>(*server, devices.clock, devices.log, m_worldEntry) : nullptr),
      m_panels(m_worldEntry, PanelWiresOf(m_online ? &m_online->session : nullptr, devices.log)),
      m_context{.dataRoot = m_options.dataRoot,
                .textures = devices.textures,
                .log = devices.log,
                .clock = &devices.clock,
                .cloth = &m_cloth,
                .input = &devices.input,
                .pacing = &m_pacing,
                .camera = &m_camera,
                .cameraInput = &m_cameraInput,
                .selection = &m_selection,
                .world = &m_world,
                .textMeasure = &devices.textMeasure,
                .worldEntry = &m_worldEntry,
                .clipboard = devices.clipboard,
                .states = &m_states,
                .savedAccount = m_options.savedAccount},
      m_manager([this](Kernel::SceneId id) { return MakeScene(id); }, devices.frame, devices.clock, *this, devices.log)
{
    m_world.LendEffectSpawner(m_effectSpawner);
    m_world.LendStepTime(m_pacing.time);
    AttachTheAudio();
    KeepTheTables(data);
    // 0x4bada2..0x4bade0: the angle table, once, with WinMain's CRT.
    Actors::Drawing::InitializeGameItemRenderState(m_world.States().itemRender, m_cloth.random);
}

// The music with the config's switch and, with a device, the sounds at the window's volume.
void GameClient::AttachTheAudio()
{
    m_world.Music().SetEnabled(m_options.music);
    m_world.Music().Attach(m_devices.music);
    if (m_devices.playback != nullptr)
    {
        m_world.AudioPlayback() = m_devices.playback;
        m_world.SoundRequests() = &m_sounds;
        m_world.SetSoundVolume(static_cast<std::uint8_t>(m_world.GameUi().volume));
    }
}

// What WinMain keeps of the data before scene 1 (0x61ee30), where the game reads it.
void GameClient::KeepTheTables(const Tables::GameData& data)
{
    Session::RuntimeStates& runtime = m_world.States();
    // 0x61ee30 → 0x61c1c0: Data\Macro.txt in 0x77f1db0.
    m_world.ChatInput().macros = data.macros;
    // 0x61ec8f: 0x448440 keeps movereq.bmd in the list of 0x723c68.
    runtime.tables.moves = data.moves;
    // 0x61eb69 and 0x61eb7c: Dialog.bmd in 0x7688ac0, quest.bmd in the records of [0x710148].
    runtime.tables.dialogs = data.dialogs;
    runtime.quest.records = data.quests;
    // 0x61ecdf: 0x54a440 keeps MonsterSkill.bmd in [0x7437670].
    runtime.tables.monsterSkills = data.monsterSkills;
    // 0x61ed05: 0x54e7f0 keeps NpcName(%s).txt in the records of 0x7681eb8.
    runtime.tables.npcNames = Monsters::NpcNameTableOf(data.npcNames);
    runtime.tables.addedEmotes = data.addedEmotes;
    m_models.UseAddedEmotes(data.addedEmotes);
    // 0x61ed18: 0x46b3b0 keeps Slide.bmd in the banner of [0x5763528].
    if (data.slides)
    {
        Ui::LoadTheSlides(m_world.Hud().slides, *data.slides);
    }
}

// 0x4be644: WinMain's exit deletes the old windows' owner (0x4aeda0), and its chats leave their rooms.
GameClient::~GameClient()
{
    if (m_online)
    {
        m_online->session.ReleaseTheOldWindowsOnExit();
    }
}

Core::Expected<void, std::string> GameClient::Start()
{
    if (m_pacing.mode == Kernel::PacingMode::Smooth)
    {
        WarnThatSixtyFpsIsExperimental();
    }
    Scenes::StepTheWinMainLoop(m_winMainLoop.counters, m_cloth.random);
    return m_manager.Start(Scenes::FirstScene);
}

Kernel::PacingControl& GameClient::Pacing()
{
    return m_pacing;
}

std::optional<Kernel::PacingMode> GameClient::TakePacingRequest()
{
    const std::optional<Kernel::PacingMode> requested = std::exchange(m_pacing.requested, std::nullopt);
    if (!requested || *requested == m_pacing.mode)
    {
        return std::nullopt;
    }
    m_pacing.mode = *requested;
    m_pacing.time = Kernel::StepTime(Kernel::StepRateOf(m_pacing.mode));
    if (m_pacing.mode == Kernel::PacingMode::Smooth)
    {
        WarnThatSixtyFpsIsExperimental();
    }
    return m_pacing.mode;
}

void GameClient::WarnThatSixtyFpsIsExperimental()
{
    m_devices.log.Warning("60 FPS is experimental (ADR 0030): the original pace is the faithful one");
}

Scenes::ILoopClient& GameClient::Loop()
{
    return m_manager;
}

std::optional<Kernel::SceneId> GameClient::CurrentScene() const
{
    return m_manager.Current();
}

bool GameClient::WantsTextInput() const
{
    return m_manager.WantsTextInput();
}

std::optional<Core::PixelPoint> GameClient::TakeCursorWarp()
{
    return m_manager.TakeCursorWarp();
}

std::optional<GameExit> GameClient::Exit() const
{
    const Session::ServerSession* session = Session();
    return GameExitOf(m_world.FatalDataMessage(), m_manager.Failure(), m_selection.Failure(),
                      session != nullptr && session->State() == FrontEnd::SessionState::QuitOrdered,
                      m_manager.WantsToQuit());
}

Kernel::WorldState& GameClient::World()
{
    return m_world;
}

const Kernel::WorldState& GameClient::World() const
{
    return m_world;
}

Session::ModuleStates& GameClient::States()
{
    return m_states;
}

std::uint32_t GameClient::RandomState() const
{
    return m_cloth.random.State();
}

const Session::ServerSession* GameClient::Session() const
{
    return m_online ? &m_online->session : nullptr;
}

Session::ServerSession* GameClient::MutableSession()
{
    return m_online ? &m_online->session : nullptr;
}

std::unique_ptr<Scenes::IScene> GameClient::MakeScene(Kernel::SceneId id)
{
    Session::ServerSession* session = MutableSession();
    switch (id)
    {
    case Kernel::SceneId::Loading:
        return std::make_unique<Scenes::LoadingScene>(m_context, &m_models);
    case Kernel::SceneId::Login:
        return std::make_unique<Scenes::LoginScene>(m_context, m_data, m_models, session, m_options.version,
                                                    m_options.loginSeed ? m_options.loginSeed() : 0,
                                                    &m_models.TextureSlots());
    case Kernel::SceneId::CharacterSelect:
        return std::make_unique<Scenes::CharacterSelectScene>(m_context, m_data, m_models, session);
    case Kernel::SceneId::WorldLoading:
        return std::make_unique<Scenes::WorldLoadingScene>(m_context);
    case Kernel::SceneId::Game:
        return std::make_unique<Scenes::GameScene>(
            m_context, session, &m_models, m_data.items ? &m_data.items->table : nullptr, &m_models.TextureSlots(),
            m_data.gates ? &*m_data.gates : nullptr, m_data.skills ? &*m_data.skills : nullptr,
            m_data.text ? &*m_data.text : nullptr,
            Scenes::GameChatTables{.filter = m_data.filter,
                                   .filterName = m_data.filterName,
                                   .setOptions = m_data.itemSets ? &m_data.itemSets->options : nullptr,
                                   .itemSetTables = m_data.itemSets ? &*m_data.itemSets : nullptr});
    }
    return nullptr;
}

Core::Expected<void, std::string> GameClient::PollNetwork()
{
    if (!m_online)
    {
        return {};
    }
    // 0x4bee60 reads the own character's speeds ([0x7681eb0]: +0x3c, +0x4c and +0x58) each time it builds a keepalive.
    const Kernel::OwnCharacterRecord& own = m_world.OwnCharacter();
    m_online->session.SetKeepaliveSpeeds(KeepaliveSpeeds{
        .attackSpeed = own.attackSpeed, .magicSpeed = own.magicSpeed, .characterFlags = own.speedAdjustBits});
    const auto polled = m_online->session.Poll();
    if (!polled.HasValue())
    {
        return polled;
    }
    if (m_online->autoLogin)
    {
        m_online->autoLogin->Poll();
    }
    FollowTheDestroy();
    return {};
}

// 0x4c363f: the scene F1 02 with 1 ordered, once.
std::optional<Kernel::SceneId> GameClient::TakeSceneOrder()
{
    return std::exchange(m_world.OrderedScene(), std::nullopt);
}

bool GameClient::Destroyed() const
{
    const Session::ServerSession* session = Session();
    return m_world.FatalDataMessage().has_value() ||
           (session != nullptr && session->State() == FrontEnd::SessionState::QuitOrdered);
}

void GameClient::FollowTheDestroy()
{
    if (Destroyed())
    {
        m_world.Music().SetBlocked(true);
    }
}

// Q-C85: the original runs no frame while it connects, because its connect blocks.
bool GameClient::Connecting() const
{
    const Session::ServerSession* session = Session();
    return session != nullptr && (session->State() == FrontEnd::SessionState::ConnectingConnectServer ||
                                  session->State() == FrontEnd::SessionState::ConnectingGameServer);
}

void GameClient::BeforeSceneFrame(Core::Duration now)
{
    if (m_itemFrameCarry.FramesAt(now, Scenes::OriginalFramePaceOf(m_pacing)) == 0)
    {
        return;
    }
    const float worldClock = static_cast<float>(std::chrono::duration<double, std::milli>(now).count());
    Actors::Drawing::UpdateGameItemGlowPulse(m_world.States().itemRender, worldClock);
}

void GameClient::AfterSceneFrame(Core::Duration now)
{
    // 0x6381ac: after WM_DESTROY the frame jumps over the ambience and the music (0x63942a).
    Scenes::FinishTheWinMainLoop(m_winMainLoop, m_world, m_cloth.random, now, Scenes::OriginalFramePaceOf(m_pacing),
                                 m_manager.Current() == Kernel::SceneId::Game && !Destroyed());
    // 0x6385aa..0x6385e1: a held frame with the screenshot requested is still cleared and read, without the swap.
    if (m_screenshots.WantsTheHeldFrame(Connecting()))
    {
        m_manager.RenderTheHeldFrame();
    }
    m_screenshots.FinishTheLoop();
}

void GameClient::BeforeSceneStep()
{
    m_pacing.time.Advance();
}

// 0x637cf3 and 0x637cf8: the message clocks, and 0x637cfd: Print Screen, after the step of every scene.
Core::Expected<void, std::string> GameClient::AfterSceneStep()
{
    FollowTheDestroy();
    if (Connecting())
    {
        return {};
    }
    if (auto clocks =
            Chat::StepTheMessageClocks(m_world, m_world.States().chat, m_devices.textMeasure, m_devices.screen());
        !clocks.HasValue())
    {
        return clocks;
    }
    return m_screenshots.StepTheKey(m_world.GameUi(), m_devices.input);
}

// 0x638303: Shift is GetAsyncKeyState(0x10).
Scenes::ScreenshotFrameContext GameClient::ScreenshotFrame()
{
    const Session::ServerSession* session = Session();
    return Scenes::ScreenshotFrameContext{.world = m_world,
                                          .measure = m_devices.textMeasure,
                                          .screen = m_devices.screen(),
                                          .shiftDown = m_devices.input.IsDown(Input::Key::Shift),
                                          .localTime = m_devices.localTime,
                                          .texts = m_data.text ? &*m_data.text : nullptr,
                                          .chosenServer = session != nullptr ? session->ChosenServer() : std::nullopt,
                                          .folder = m_options.screenshotFolder};
}

// 0x6381bb..0x63835a and 0x638586..0x6385da: the screenshot around the scene's draw, in every scene (0x637700), and
// 0x63835d..0x6384f5, the map's glClearColor for the frame's glClear.
Core::Expected<void, std::string> GameClient::BeforeSceneDraw()
{
    m_devices.frame.SetBackground(Maps::FrameBackgroundOf(m_world.CurrentMap()));
    return m_screenshots.BeforeTheDraw(ScreenshotFrame());
}

Core::Expected<void, std::string> GameClient::AfterSceneDraw(Render::Frame::SceneCanvas& canvas)
{
    m_pacing.time.Drawn();
    return m_screenshots.AfterTheDraw(ScreenshotFrame(), canvas, m_devices.screenReader);
}
} // namespace Client::App
