#include "Main/SceneRuns.h"

#include "App/Config.h"
#include "App/ExitCode.h"
#include "App/FrameStats.h"
#include "App/GameClient.h"
#include "App/GameLoop.h"
#include "App/GameVersion.h"
#include "App/MakeObfuscation.h"
#include "App/SceneStartup.h"
#include "App/Startup.h"
#include "Audio/Sdl/SdlAudio.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelPoint.h"
#include "Input/InputState.h"
#include "Kernel/PacingMode.h"
#include "Kernel/SceneId.h"
#include "Main/AudioDevice.h"
#include "Main/HostDevices.h"
#include "Main/TextInputFollower.h"
#include "Main/Window.h"
#include "Main/WindowLoop.h"
#include "Network/IObfuscation.h"
#include "Platform/Sdl/Clipboard.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/LocalTime.h"
#include "Platform/Sdl/SwapInterval.h"
#include "Platform/Sdl/Window.h"
#include "Render/Gl/GlFrameTarget.h"
#include "Render/Gl/GlScreenReader.h"
#include "Render/Gl/TextureTable.h"
#include "Scenes/StageProfile.h"
#include "Scenes/TestScene.h"
#include "Spike/RmlSpike.h"
#include "Ui/SpikeSwitch.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <random>
#include <ranges>
#include <ratio>
#include <string>
#include <utility>
#include <vector>

namespace Client::Main
{
namespace
{
App::GameClientOptions OptionsOf(const App::ClientConfig& config)
{
    return App::GameClientOptions{.dataRoot = *config.dataPath,
                                  .version = App::LoginVersionOf(App::MainExeFileVersion),
                                  .savedAccount = config.savedAccount,
                                  .pacing = config.pacing,
                                  .barDragons = config.barDragons,
                                  .music = config.musicOnOff,
                                  .crtSeed = static_cast<std::uint32_t>(std::time(nullptr)),
                                  .loginSeed = [] { return static_cast<std::uint32_t>(std::random_device{}()); },
                                  .screenshotFolder = {}};
}

// The Options' 60 FPS row (ADR 0030): the window's VSync and the loop's pace and cap, from the next frame.
void SwitchThePace(Kernel::PacingMode pace, const App::ClientConfig& config, Platform::Sdl::Window& window,
                   App::GameLoop& loop, Core::Log& log)
{
    const App::PaceVideo video = App::VideoOfThePace(config, pace);
    window.SetVSync(video.vsync);
    if (window.VSync() != video.vsync)
    {
        log.Warning("VSync: {} was asked for and {} stuck: {}", Platform::Sdl::VSyncModeName(video.vsync),
                    Platform::Sdl::VSyncModeName(window.VSync()), window.VSyncError());
    }
    loop.SetMode(pace, App::EffectiveMaxFps(video.maxFps, window.VSync()));
}

// The game's second --stats line: per presented frame, the draw (Render, with the swap) and the swap's share, and what
// the frame target sent to GL.
class DrawCostMeter
{
public:
    void AddSwap(Core::Duration time)
    {
        m_swap += time;
    }

    [[nodiscard]] Scenes::StageProfile& Stages()
    {
        return m_stages;
    }

    void Print(const App::FrameStats& stats, const Render::Gl::GlFrameCounts& counts)
    {
        const std::uint64_t draws = stats.draws - std::exchange(m_draws, stats.draws);
        const Core::Duration drawTime = stats.drawTime - std::exchange(m_drawTime, stats.drawTime);
        const Core::Duration swap = std::exchange(m_swap, Core::Duration::zero());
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
                    "2D: %.0f vértices y %.0f dibujos en %.1f tandas\n",
                    perDraw(drawTime), perDraw(swap), perFrame(counts.modelVertices), perFrame(counts.modelDraws),
                    perFrame(counts.modelFlushes), perFrame(counts.spriteVertices), perFrame(counts.spriteDraws),
                    perFrame(counts.spriteFlushes));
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
    Core::Duration m_swap{};
};

// After Start: the loop with text input while the scene asks for it, and the exit code of what stopped it.
int RunTheClient(App::GameClient& client, const App::Startup& startup, Platform::Sdl::Window& window,
                 Core::IClock& clock, Input::InputState& input, Core::Log& log, Render::Gl::GlFrameTarget& frame,
                 DrawCostMeter& cost)
{
    App::GameLoop loop{clock, client.Loop(), startup.config.pacing, LoopMaxFps(startup.config, window, log), &log};
    loop.SetDisplayInterval(window.RefreshInterval());
    TextInputFollower textInput(window, log);
    // The SetCursorPos of the frame's steps (0x6b84f4: the 30, the 37 and SendMove), after the frame.
    const auto afterFrame = [&textInput, &client, &window, &loop, &startup, &log]
    {
        textInput.Follow(client.WantsTextInput());
        if (const std::optional<Core::PixelPoint> warp = client.TakeCursorWarp())
            window.WarpMouse(*warp);
        if (const std::optional<Kernel::PacingMode> pace = client.TakePacingRequest())
            SwitchThePace(*pace, startup.config, window, loop, log);
    };
    const App::FrameStats stats = RunWindowLoop(
        window, clock, loop, input, startup.commandLine, log, [&client] { return client.Exit().has_value(); },
        afterFrame, [&frame, &cost](const App::FrameStats& drawn) { cost.Print(drawn, frame.TakeCounts()); });
    // Off on every exit from the loop: the window, --frames, the failing scene, the OK or the GameServer's order.
    textInput.Follow(false);
    PrintFrames(stats);
    return App::ExitCodeOf(
        client.Exit(), [&window](const std::string& message) { return window.ShowErrorMessage(message); }, log);
}

// Spike (never merged): what the spike shows over the frame just drawn. The login's windows say they were open by
// setting a flag when their ported Draw returned early (Ui/SpikeSwitch.h); the flags are read and cleared here.
App::Spike::Screen SpikeScreenOf(const App::GameClient& client)
{
    Ui::SpikeSeen& seen = Ui::SpikeSeenNow();
    const Ui::SpikeSeen was = seen;
    seen = Ui::SpikeSeen{};
    const std::optional<Kernel::SceneId> scene = client.CurrentScene();
    if (!scene)
        return App::Spike::Screen::None;
    switch (*scene)
    {
    case Kernel::SceneId::Login:
        if (was.account)
            return App::Spike::Screen::Account;
        return was.serverList ? App::Spike::Screen::ServerList : App::Spike::Screen::None;
    case Kernel::SceneId::CharacterSelect:
        return was.selectionBar ? App::Spike::Screen::Selection : App::Spike::Screen::None;
    case Kernel::SceneId::Game:
        return App::Spike::Screen::Game;
    case Kernel::SceneId::Loading:
    case Kernel::SceneId::WorldLoading:
        break;
    }
    return App::Spike::Screen::None;
}

void Present(Platform::Sdl::Window& window, const Scenes::TestScene::Color& color)
{
    const Platform::Sdl::GlFunctions& gl = window.Gl();
    gl.clearColor(color.red, color.green, color.blue, 1.0f);
    gl.clear(GL_COLOR_BUFFER_BIT);
    window.Swap();
}
} // namespace

int RunScenes(const App::Startup& startup, const App::SceneStartup& scenes, Platform::Sdl::Window& window,
              Core::IClock& clock, Core::Log& log)
{
    Render::Gl::TextureTable textures(window.Gl());
    DrawCostMeter cost;
    // Spike (never merged): RmlUi documents over the game scene only, right before the swap. nullptr unless
    // MURET_SPIKE_RMLUI is set. The folder is MURET_SPIKE_DIR or Spike/ beside the data folder.
    std::filesystem::path spikeAssets =
        startup.config.dataPath ? startup.config.dataPath->parent_path() / "Spike" : "Spike";
    if (const char* folder = std::getenv("MURET_SPIKE_DIR"))
        spikeAssets = folder;
    const std::unique_ptr<App::Spike::RmlSpike> spike = App::Spike::RmlSpike::FromEnvironment(window, spikeAssets, log);
    const App::GameClient* spiked = nullptr;
    const auto swap = [&window, &clock, &cost, &spike, &spiked]
    {
        if (spike && spiked != nullptr)
            spike->Draw(SpikeScreenOf(*spiked));
        const Core::Duration start = clock.Now();
        window.Swap();
        cost.AddSwap(clock.Now() - start);
    };
    auto frame = Render::Gl::GlFrameTarget::Create(
        window.Gl(), textures, App::FontFactory(startup.config, scenes.fonts), [&window] { return window.PixelSize(); },
        swap, log);
    if (!frame.HasValue())
    {
        log.Error("{}", frame.Error());
        return EXIT_FAILURE;
    }
    Input::InputState input;
    const std::unique_ptr<Audio::Sdl::SdlAudio> audio = OpenAudio(startup.config, log);
    Platform::Sdl::Clipboard clipboard;
    Render::Gl::GlScreenReader screenReader(window.Gl());
    // The server's packet shape is chosen when building (MU_XOR_REMAP); it outlives the connection.
    const std::unique_ptr<const Network::IObfuscation> obfuscation = App::MakeObfuscation();
    std::optional<HostDevices> host;
    std::optional<App::GameClientServer> server;
    if (startup.server)
    {
        host.emplace();
        server.emplace(ServerOf(*startup.server, *host, *obfuscation));
    }
    App::GameClient client(scenes.data,
                           App::GameClientDevices{.frame = *frame.Value(),
                                                  .textures = textures,
                                                  .textMeasure = frame.Value()->TextMeasure(),
                                                  .screenReader = screenReader,
                                                  .clock = clock,
                                                  .log = log,
                                                  .input = input,
                                                  .screen = [&window] { return window.PixelSize(); },
                                                  .localTime = Platform::Sdl::ReadLocalTime,
                                                  .playback = audio.get(),
                                                  .music = audio.get(),
                                                  .clipboard = &clipboard,
                                                  .stageProfile = startup.commandLine.stats ? &cost.Stages() : nullptr},
                           OptionsOf(startup.config), std::move(server));
    spiked = &client;
    // The game draws the cursor: the system one is hidden over the window (0x4ba238). If SDL cannot hide it, both show.
    if (const auto hidden = window.HideSystemCursor(); !hidden.HasValue())
    {
        log.Warning("{}", hidden.Error());
    }
    if (!client.Start().HasValue())
    {
        return EXIT_FAILURE;
    }
    return RunTheClient(client, startup, window, clock, input, log, *frame.Value(), cost);
}

int RunTheTestScene(const App::Startup& startup, Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log)
{
    Scenes::TestScene scene{[&window](const Scenes::TestScene::Color& color) { Present(window, color); }};
    App::GameLoop loop{clock, scene, startup.config.pacing, LoopMaxFps(startup.config, window, log)};
    Input::InputState input;
    PrintFrames(RunWindowLoop(window, clock, loop, input, startup.commandLine, log));
    return EXIT_SUCCESS;
}
} // namespace Client::Main
