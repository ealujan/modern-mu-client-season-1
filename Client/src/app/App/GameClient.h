#pragma once

#include "Joints/EffectSpawner.h"
#include "Session/CharacterDrawHooks.h"
#include "Session/CharacterStepHooks.h"
#include "FrontEnd/Credentials.h"
#include "Scenes/ILoopClient.h"
#include "Scenes/ISceneFrameHooks.h"
#include "Session/ServerSession.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/LocalTime.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Input/InputState.h"
#include "Models/Cloth.h"
#include "Network/Connection.h"
#include "Network/IObfuscation.h"
#include "Network/ISocket.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ITextureStore.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Assets/GameModels.h"
#include "Chat/GameMessages.h"
#include "Pets/HelperTable.h"
#include "Scenes/IScene.h"
#include "Scenes/SceneContext.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/SceneId.h"
#include "Kernel/StepTime.h"
#include "Kernel/TextEncodings.h"
#include "Scenes/SceneManager.h"
#include "Scenes/Screenshots.h"
#include "FrontEnd/SelectionState.h"
#include "Session/GamePanelSet.h"
#include "Scenes/WinMainLoop.h"
#include "Session/ModuleStates.h"
#include "Ui/BarDragons.h"
#include "Ui/GameUiState.h"
#include "Kernel/WorldEntryResources.h"
#include "Sound/SoundRequests.h"
#include "Kernel/WorldState.h"
#include "Camera/GameCamera.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace Client::Diagnostics
{
class ICrashReporter;
} // namespace Client::Diagnostics

namespace Client::Audio
{
class IMusicStream;
class IPlayback;
} // namespace Client::Audio

namespace Client::Platform
{
class IClipboard;
} // namespace Client::Platform

namespace Client::GameGui
{
class IClientSettings;
} // namespace Client::GameGui

namespace Client::Tables
{
struct GameData;
} // namespace Client::Tables

namespace Client::Scenes
{
class StageProfile;
} // namespace Client::Scenes

namespace Client::Gui
{
class GuiDevTools;
class GuiHost;
} // namespace Client::Gui

// The composition root: the pieces of the game, built and destroyed in WinMain's order. main.cpp gives it SDL, GL and
// Winsock; the behavior golden gives it doubles.
namespace Client::App
{
// Everything here outlives the client.
struct GameClientDevices
{
    Render::Frame::IFrameTarget& frame;
    Render::ITextureStore& textures;
    const Render::Text::ITextMeasure& textMeasure;
    Render::Frame::IScreenReader& screenReader;
    Core::IClock& clock;
    Core::Log& log;
    const Input::InputState& input;
    std::function<Core::PixelSize()> screen{};
    std::function<Core::Expected<Core::LocalTime, std::string>()> localTime{};
    Audio::IPlayback* playback = nullptr;
    Audio::IMusicStream* music = nullptr;
    Platform::IClipboard* clipboard = nullptr;
    // --stats: the time of each stage of the scenes. nullptr: not timed.
    Scenes::StageProfile* stageProfile = nullptr;
    // The interface's host, which the scenes open their windows in. nullptr: no interface.
    Gui::GuiHost* gui = nullptr;
    // The skin tools of a development build (MU_SKIN_FOLDER): F12, Ctrl+R and the reload on save. nullptr: none.
    Gui::GuiDevTools* guiTools = nullptr;
    // The settings the options panel reads and saves (App::ClientSettings). nullptr: they are not saved.
    GameGui::IClientSettings* settings = nullptr;
};

// Only with a host. The socket and the obfuscation outlive the client.
struct GameClientServer
{
    Network::ISocket& socket;
    const Network::IObfuscation& obfuscation;
    Network::ConnectionKeys keys;
    Session::SessionSettings settings{};
    std::optional<FrontEnd::Credentials> autoLogin{};
    std::uint32_t paddingSeed = 0;
    std::optional<Session::ChatRoomSockets> chatRooms{};
};

struct GameClientOptions
{
    std::filesystem::path dataRoot{};
    std::string version{};
    // The login's saved account (SceneContext::savedAccount).
    std::string savedAccount{};
    // --auto-enter (SceneContext::autoEnter).
    bool autoEnter = false;
    // The logic steps per second: 60, or Original for the tests that compare with the VM traces.
    Kernel::StepRate stepRate = Kernel::StepRate::Sixty;
    // [Video] BarDragons, which the game's UI starts with.
    Ui::BarDragons barDragons = Ui::BarDragons::Auto;
    // [Audio] Volume and [Video] ItemGlow, which the game's UI starts with (0x7d3a118 and 0x6c9dcc).
    int volume = Ui::GameUiState{}.volume;
    std::uint8_t itemGlow = Ui::GameUiState{}.glowDetail;
    bool music = true;
    // [Server] TextEncoding and [Data] TextEncoding.
    Kernel::TextEncodings encodings{};
    // 0x4bad9a: srand(time(NULL)).
    std::uint32_t crtSeed = 0;
    // Called once per login scene.
    std::function<std::uint32_t()> loginSeed{};
    // Empty: the working directory, as the bare file name of 0x63b150's fopen.
    std::filesystem::path screenshotFolder{};
    // Told, each time a scene is made, whether a crash may be uploaded: not in the login, where the password is typed.
    // nullptr: no crash reports. It outlives the client.
    Diagnostics::ICrashReporter* crashReporter = nullptr;
};

enum class GameExitKind : std::uint8_t
{
    DataError,
    SceneFailure,
    SelectionFailure,
    ServerOrder,
    PlayerQuit,
};

struct GameExit
{
    GameExitKind kind;
    std::string message;
};

// The first reason that holds, in this order.
[[nodiscard]] std::optional<GameExit> GameExitOf(const std::optional<std::string>& fatalDataMessage,
                                                 const std::optional<std::string>& sceneFailure,
                                                 const std::optional<std::string>& selectionFailure,
                                                 bool serverOrderedTheQuit, bool sceneWantsToQuit);

class GameClient final : private Scenes::ISceneFrameHooks
{
public:
    GameClient(const Tables::GameData& data, const GameClientDevices& devices, GameClientOptions options,
               std::optional<GameClientServer> server);
    ~GameClient() override;
    GameClient(const GameClient&) = delete;
    GameClient& operator=(const GameClient&) = delete;

    // 0x63945d: the first loop turn, then the first scene.
    [[nodiscard]] Core::Expected<void, std::string> Start();
    [[nodiscard]] Scenes::ILoopClient& Loop();
    [[nodiscard]] std::optional<Kernel::SceneId> CurrentScene() const;
    [[nodiscard]] bool WantsTextInput() const;
    // After a change of language (LanguageChange::Apply), between two frames.
    void TextsChanged();
    [[nodiscard]] std::optional<GameExit> Exit() const;

    [[nodiscard]] Kernel::WorldState& World();
    [[nodiscard]] const Kernel::WorldState& World() const;
    // The modules' states: the models a creation loads and their texture table.
    [[nodiscard]] Session::ModuleStates& States();
    // The CRT rand() state.
    [[nodiscard]] std::uint32_t RandomState() const;
    // nullptr without a host.
    [[nodiscard]] const Session::ServerSession* Session() const;
    // The time base of the steps, which the world borrows (LendStepTime).
    [[nodiscard]] Kernel::StepTime& Time();

private:
    struct Online;

    [[nodiscard]] Session::ServerSession* MutableSession();
    void AttachTheAudio();
    void KeepTheTables(const Tables::GameData& data);
    [[nodiscard]] std::unique_ptr<Scenes::IScene> MakeScene(Kernel::SceneId id);
    [[nodiscard]] Core::Expected<void, std::string> PollNetwork() override;
    [[nodiscard]] std::optional<Kernel::SceneId> TakeSceneOrder() override;
    [[nodiscard]] bool Connecting() const;
    // 0x4b32be: WM_DESTROY, sent in the middle of a frame by the F1 02 with 0 (0x4c391b, Q-C106) or by a map the
    // original does not survive (0x5f91bb, Q-C180), blocks the music for good (0x4acfd3).
    [[nodiscard]] bool Destroyed() const;
    void FollowTheDestroy();
    void BeforeSceneFrame(Core::Duration now) override;
    // The interface's host on the window's layout, if it changed: its size or the interface size.
    void FollowTheScreenLayout();
    // Once a frame, before the scene draws: the host's layout, its update and, in a development build, the skin files.
    void StepTheInterface();
    // A development build's skin keys, before the scene's: F12 shows or hides RmlUi's debugger and Ctrl+R reads every
    // open window again.
    void StepTheSkinKeys();
    void AfterSceneFrame(Core::Duration now) override;
    void BeforeSceneStep() override;
    [[nodiscard]] Core::Expected<void, std::string> AfterSceneStep() override;
    [[nodiscard]] Scenes::ScreenshotFrameContext ScreenshotFrame();
    [[nodiscard]] Core::Expected<void, std::string> BeforeSceneDraw() override;
    [[nodiscard]] Core::Expected<void, std::string> AfterSceneDraw(Render::Frame::SceneCanvas& canvas) override;

    const Tables::GameData& m_data;
    GameClientDevices m_devices;
    Sound::SoundRequests m_sounds;
    GameClientOptions m_options;
    Kernel::StepTime m_time{m_options.stepRate};
    Models::ClothWorld m_cloth;
    Camera::GameCamera m_camera;
    // 0x4bafa6..0x4bafc2: WinMain zeroes the pool of 401 characters and the own record; 0x4bafad..0x4bafdf: the hero
    // is character 0.
    Kernel::WorldState m_world;
    Session::ModuleStates m_states;
    Camera::GameCameraInput m_cameraInput;
    FrontEnd::SelectionState m_selection;
    // 0x61ccb0: the loading scene reads them.
    Assets::GameModels m_models;
    Session::CharacterStepHooks m_characterStepHooks{&m_states.monsters};
    Session::CharacterDrawHooks m_characterDrawHooks{&m_states.monsters};
    Joints::EffectSpawner m_effectSpawner;
    Pets::TableHelpers m_helperHooks{m_world, &m_cloth.random};
    Chat::ChatMessages m_onScreenMessages;
    Kernel::WorldEntryResources m_worldEntry;
    std::unique_ptr<Online> m_online;
    // [0x576352c]'s owners, with the session's wires.
    Session::GamePanelSet m_panels;
    Scenes::SceneContext m_context;
    Scenes::WinMainLoopState m_winMainLoop;
    Scenes::Screenshots m_screenshots;
    Scenes::SceneManager m_manager;
    // The layout the interface's host was last given: before it, a 0 × 0 screen's, the same at every interface size.
    Render::ScreenLayout m_guiLayout = Render::ScreenLayout::For(Core::PixelSize{});
};
} // namespace Client::App
