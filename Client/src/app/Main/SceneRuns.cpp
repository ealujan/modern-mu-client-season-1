#include "App/AuditFrameTarget.h"
#include "App/CommandLine.h"
#include "Render/Frame/IFrameTarget.h"
#include "Main/SceneRuns.h"

#include "App/ClientSettings.h"
#include "App/Config.h"
#include "App/ExitCode.h"
#include "App/FrameStats.h"
#include "App/GameClient.h"
#include "App/GameLoop.h"
#include "App/GameVersion.h"
#include "App/Languages.h"
#include "App/MakeObfuscation.h"
#include "App/SceneStartup.h"
#include "App/Startup.h"
#include "Audio/Miniaudio/MiniaudioAudio.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Diagnostics/CrashReporter.h"
#include "Gui/GuiHost.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Main/AudioDevice.h"
#include "Main/HostDevices.h"
#include "Main/InterfaceHost.h"
#include "Main/TextInputFollower.h"
#include "Main/Window.h"
#include "Main/WindowLoop.h"
#include "Network/IObfuscation.h"
#include "Platform/Sdl/Clipboard.h"
#include "Platform/Sdl/LocalTime.h"
#include "Platform/Sdl/Window.h"
#include "Platform/Sdl/WindowEvents.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/IRenderBackend.h"
#include "Scenes/StageProfile.h"
#include "Scenes/TestScene.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <format>
#include <memory>
#include <optional>
#include <random>
#include <ranges>
#include <ratio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Main
{
namespace
{
App::GameClientOptions OptionsOf(const App::ClientConfig& config, bool autoEnter,
                                 Diagnostics::ICrashReporter* crashReporter)
{
    return App::GameClientOptions{.dataRoot = *config.dataPath,
                                  .version = App::LoginVersionOf(App::MainExeFileVersion),
                                  .savedAccount = config.savedAccount,
                                  .autoEnter = autoEnter,
                                  .barDragons = config.barDragons,
                                  .volume = config.volume,
                                  .itemGlow = static_cast<std::uint8_t>(config.itemGlow),
                                  .music = config.musicOnOff,
                                  .encodings = {.server = config.serverText, .data = config.dataText},
                                  .crtSeed = static_cast<std::uint32_t>(std::time(nullptr)),
                                  .loginSeed = [] { return static_cast<std::uint32_t>(std::random_device{}()); },
                                  .screenshotFolder = {},
                                  .crashReporter = crashReporter};
}

// The game's second --stats line: per presented frame, the draw (Render, with the swap) and the swap's share, and what
// the frame target sent to the backend.
class DrawCostMeter
{
public:
    [[nodiscard]] Scenes::StageProfile& Stages()
    {
        return m_stages;
    }

    void Print(const App::FrameStats& stats, const Render::Frame::FrameCounts& counts)
    {
        const std::uint64_t draws = stats.draws - std::exchange(m_draws, stats.draws);
        const Core::Duration drawTime = stats.drawTime - std::exchange(m_drawTime, stats.drawTime);
        const Core::Duration swap = counts.presentTime;
        const std::uint64_t presented = counts.frames;
        if (draws == 0 || presented == 0)
        {
            return;
        }
        const auto perDraw = [draws](Core::Duration time)
        { return std::chrono::duration<double, std::milli>(time).count() / static_cast<double>(draws); };
        const auto perFrame = [presented](std::uint64_t total)
        { return static_cast<double>(total) / static_cast<double>(presented); };
        std::printf("dibujo: %.1f ms por frame (%.1f ms en el swap); 3D: %.0f vértices y %.0f dibujos en %.1f tandas; "
                    "2D: %.0f vértices y %.0f dibujos en %.1f tandas; "
                    "skinning: %.0f dibujos y %.0f bytes de paletas\n",
                    perDraw(drawTime), perDraw(swap), perFrame(counts.modelVertices), perFrame(counts.modelDraws),
                    perFrame(counts.modelFlushes), perFrame(counts.spriteVertices), perFrame(counts.spriteDraws),
                    perFrame(counts.spriteFlushes), perFrame(counts.skinnedDraws), perFrame(counts.paletteBytes));
        if (counts.gpuTimedFrames > 0)
        {
            std::printf("GPU: %.1f ms por frame\n", std::chrono::duration<double, std::milli>(counts.gpuTime).count() /
                                                        static_cast<double>(counts.gpuTimedFrames));
        }
        PrintTheStages(perDraw);
        std::fflush(stdout);
    }

private:
    // The stages that took the most, per drawn frame (the steps' stages too, though they run per step).
    template <class PerDraw> void PrintTheStages(const PerDraw& perDraw)
    {
        constexpr std::size_t Shown = 8;
        std::string line = "etapas (ms por frame):";
        const std::vector<std::pair<Scenes::StageProfile::Stage, Core::Duration>> stages = m_stages.Take();
        for (const auto& [stage, time] : stages | std::views::take(Shown))
        {
            if (stage.address != 0)
                line += std::format(" {} ({:#x}) {:.1f};", stage.name, stage.address, perDraw(time));
            else
                line += std::format(" {} {:.1f};", stage.name, perDraw(time));
        }
        std::printf("%s\n", line.c_str());
    }

    Scenes::StageProfile m_stages;
    std::uint64_t m_draws = 0;
    Core::Duration m_drawTime{};
};

// A backend that can no longer draw: why, logged and shown, and a failed exit.
int StopOnTheFailure(const std::string& failure, Platform::Sdl::Window& window, Core::Log& log)
{
    log.Error("{}", failure);
    if (const auto shown = window.ShowErrorMessage(failure); !shown.HasValue())
    {
        log.Error("{}", shown.Error());
    }
    return EXIT_FAILURE;
}

// The game draws the cursor: the system one is hidden over the window (0x4ba238). If SDL cannot hide it, both show.
void HideTheSystemCursor(Platform::Sdl::Window& window, Core::Log& log)
{
    if (const auto hidden = window.HideSystemCursor(); !hidden.HasValue())
    {
        log.Warning("{}", hidden.Error());
    }
}

// What the loop runs: the client, the input it reads, the settings its options panel changes, the language it changes
// between two frames, the interface host that sees the input first (nullptr: none) and what --stats prints.
struct ClientRun
{
    App::GameClient& client;
    Input::InputState& input;
    App::ClientSettings& settings;
    App::LanguageChange& language;
    Gui::GuiHost* gui;
    DrawCostMeter& cost;
};

// The host's devices open only when there is a server, which they outlive.
std::optional<App::GameClientServer> ServerOfTheStartup(const App::Startup& startup, std::optional<HostDevices>& host,
                                                        const Network::IObfuscation& obfuscation)
{
    if (!startup.server)
    {
        return std::nullopt;
    }
    host.emplace();
    return ServerOf(*startup.server, *host, obfuscation);
}

// What the options panel changes besides the loop's video, which RunTheClient drives.
void DriveTheSettings(App::ClientSettings& settings, Audio::Miniaudio::MiniaudioAudio* audio, GameWindow& gameWindow,
                      App::LanguageChange& language)
{
    settings.DriveAudio(audio);
    settings.DriveScreen(&gameWindow);
    settings.DriveLanguage([&language](std::string_view code) { language.Ask(code); });
}

// Starts the client, then the loop with text input while the scene asks for it, and the exit code of what stopped it:
// a start that failed, the client's exit, or the backend's failure.
int RunTheClient(const ClientRun& run, const App::Startup& startup, Platform::Sdl::Window& window,
                 Render::IRenderBackend& backend, Core::IClock& clock, Core::Log& log)
{
    App::GameClient& client = run.client;
    if (!client.Start().HasValue())
    {
        return EXIT_FAILURE;
    }
    App::GameLoop loop{clock, client.Loop(), LoopMaxFps(startup.config, backend.VSync(), log), &log};
    loop.SetDisplayInterval(window.RefreshInterval());
    run.settings.Drive(App::LiveVideoOf(backend, loop, log));
    TextInputFollower textInput(window, log);
    const auto afterFrame = [&textInput, &client, &run]
    {
        textInput.Follow(client.WantsTextInput());
        if (run.language.Apply())
            client.TextsChanged();
    };
    const auto offer = [&run](const Input::InputEvent& event)
    { return run.gui != nullptr && run.gui->Offer(event, run.input); };
    const App::FrameStats stats = RunWindowLoop(
        window, backend, clock, loop, run.input, startup.commandLine, log,
        [&client, &backend] { return client.Exit().has_value() || backend.Failure().has_value(); }, afterFrame,
        [&backend, &run](const App::FrameStats& drawn) { run.cost.Print(drawn, backend.TakeCounts()); }, offer);
    run.settings.Drive({});
    // Off on every exit from the loop: the window, --frames, the failing scene, the OK or the GameServer's order.
    textInput.Follow(false);
    PrintFrames(stats);
    if (const std::optional<std::string> failure = backend.Failure())
    {
        return StopOnTheFailure(*failure, window, log);
    }
    return App::ExitCodeOf(
        client.Exit(), [&window](const std::string& message) { return window.ShowErrorMessage(message); }, log);
}

// The frame target the client draws on: the run's, or with --audit-gui the audit's in front of it.
class ClientFrames
{
public:
    ClientFrames(Render::Frame::IFrameTarget& target, const App::CommandLine& commandLine, Core::Log& log)
        : m_target(target)
    {
        if (commandLine.auditGui)
            m_audit.emplace(target, log);
    }

    [[nodiscard]] Render::Frame::IFrameTarget& Target()
    {
        if (m_audit)
            return *m_audit;
        return m_target;
    }

private:
    Render::Frame::IFrameTarget& m_target;
    std::optional<App::AuditFrameTarget> m_audit;
};
} // namespace

int RunScenes(const App::Startup& startup, App::SceneStartup& scenes, GameWindow& gameWindow,
              Render::IRenderBackend& backend, Core::IClock& clock, Core::Log& log,
              Diagnostics::ICrashReporter* crashReporter)
{
    Platform::Sdl::Window& window = gameWindow.Window();
    DrawCostMeter cost;
    auto frames = backend.OpenFrames(App::FontFactory(startup.config, scenes.fonts));
    if (!frames.HasValue())
    {
        log.Error("{}", frames.Error());
        return EXIT_FAILURE;
    }
    // After the frames, whose GUI draw list outlives it, and before the client, whose scenes close their windows.
    const std::optional<InterfaceHost> gui =
        OpenInterfaceHost(startup, scenes, backend.Textures(), clock, log, window.PixelSize());
    if (!gui)
    {
        return EXIT_FAILURE;
    }
    Input::InputState input;
    const std::unique_ptr<Audio::Miniaudio::MiniaudioAudio> audio = OpenAudio(startup.config, log);
    Platform::Sdl::Clipboard clipboard;
    // The server's packet shape is chosen when building (MU_XOR_REMAP); it outlives the connection.
    const std::unique_ptr<const Network::IObfuscation> obfuscation = App::MakeObfuscation();
    std::optional<HostDevices> host;
    std::optional<App::GameClientServer> server = ServerOfTheStartup(startup, host, *obfuscation);
    // Main's GameWindow outlives the settings, and they outlive the client: a scene that goes while the keep question
    // counts down (OptionsPanelWindow::Close) sends the screen back through both.
    App::ClientSettings settings(startup.config, App::ConfigPathOf(startup.folder, startup.commandLine),
                                 gameWindow.Resolutions(), log);
    App::LanguageChange language(scenes.data, *gui->skins, *gui->host, log);
    DriveTheSettings(settings, audio.get(), gameWindow, language);
    ClientFrames clientFrames(frames.Value().frame, startup.commandLine, log);
    App::GameClient client(scenes.data,
                           App::GameClientDevices{.frame = clientFrames.Target(),
                                                  .textures = backend.Textures(),
                                                  .textMeasure = frames.Value().textMeasure,
                                                  .screenReader = backend.ScreenReader(),
                                                  .clock = clock,
                                                  .log = log,
                                                  .input = input,
                                                  .screen = [&window] { return window.PixelSize(); },
                                                  .localTime = Platform::Sdl::ReadLocalTime,
                                                  .playback = audio.get(),
                                                  .music = audio.get(),
                                                  .clipboard = &clipboard,
                                                  .stageProfile = startup.commandLine.stats ? &cost.Stages() : nullptr,
                                                  .gui = gui->host.get(),
                                                  .guiTools = gui->tools.get(),
                                                  .settings = &settings},
                           OptionsOf(startup.config, startup.commandLine.autoEnter, crashReporter), std::move(server));
    HideTheSystemCursor(window, log);
    return RunTheClient(ClientRun{.client = client,
                                  .input = input,
                                  .settings = settings,
                                  .language = language,
                                  .gui = gui->host.get(),
                                  .cost = cost},
                        startup, window, backend, clock, log);
}

int RunTheTestScene(const App::Startup& startup, Platform::Sdl::Window& window, Render::IRenderBackend& backend,
                    Core::IClock& clock, Core::Log& log)
{
    Scenes::TestScene scene{[&backend](const Scenes::TestScene::Color& color)
                            { backend.PresentColor({color.red, color.green, color.blue}); }};
    App::GameLoop loop{clock, scene, LoopMaxFps(startup.config, backend.VSync(), log)};
    Input::InputState input;
    PrintFrames(RunWindowLoop(window, backend, clock, loop, input, startup.commandLine, log));
    return EXIT_SUCCESS;
}
} // namespace Client::Main
