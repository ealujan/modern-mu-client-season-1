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
#include "Diagnostics/CrashReporter.h"
#include "Input/InputState.h"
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
#include "Platform/VSyncMode.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Gl/GlFrameTarget.h"
#include "Render/Gl/GlScreenReader.h"
#include "Render/Gl/TextureTable.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFrameTarget.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/ITextureStore.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Scenes/StageProfile.h"
#include "Scenes/TestScene.h"

#include <SDL3/SDL_gpu.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <format>
#include <functional>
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
App::GameClientOptions OptionsOf(const App::ClientConfig& config, Diagnostics::ICrashReporter* crashReporter)
{
    return App::GameClientOptions{.dataRoot = *config.dataPath,
                                  .version = App::LoginVersionOf(App::MainExeFileVersion),
                                  .savedAccount = config.savedAccount,
                                  .barDragons = config.barDragons,
                                  .music = config.musicOnOff,
                                  .crtSeed = static_cast<std::uint32_t>(std::time(nullptr)),
                                  .loginSeed = [] { return static_cast<std::uint32_t>(std::random_device{}()); },
                                  .screenshotFolder = {},
                                  .crashReporter = crashReporter};
}

// The game's second --stats line: per presented frame, the draw (Render, with the swap) and the swap's share, and what
// the frame target sent to GL.
// GlFrameCounts or GpuFrameCounts, for --stats.
struct DrawCounts
{
    std::uint64_t frames = 0;
    std::uint64_t modelFlushes = 0;
    std::uint64_t modelVertices = 0;
    std::uint64_t modelDraws = 0;
    std::uint64_t spriteFlushes = 0;
    std::uint64_t spriteVertices = 0;
    std::uint64_t spriteDraws = 0;
    Core::Duration gpuTime{};
    std::uint64_t gpuTimedFrames = 0;
    std::uint64_t renderPasses = 0;
    Core::Duration submitTime{};
};

DrawCounts CountsOf(const Render::Gl::GlFrameCounts& counts)
{
    return DrawCounts{.frames = counts.frames,
                      .modelFlushes = counts.modelFlushes,
                      .modelVertices = counts.modelVertices,
                      .modelDraws = counts.modelDraws,
                      .spriteFlushes = counts.spriteFlushes,
                      .spriteVertices = counts.spriteVertices,
                      .spriteDraws = counts.spriteDraws,
                      .gpuTime = counts.gpuTime,
                      .gpuTimedFrames = counts.gpuTimedFrames};
}

DrawCounts CountsOf(const Render::Gpu::GpuFrameCounts& counts)
{
    return DrawCounts{.frames = counts.frames,
                      .modelFlushes = counts.modelFlushes,
                      .modelVertices = counts.modelVertices,
                      .modelDraws = counts.modelDraws,
                      .spriteFlushes = counts.spriteFlushes,
                      .spriteVertices = counts.spriteVertices,
                      .spriteDraws = counts.spriteDraws,
                      .renderPasses = counts.renderPasses,
                      .submitTime = counts.submitTime};
}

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

    void Print(const App::FrameStats& stats, const DrawCounts& counts)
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
        if (counts.gpuTimedFrames > 0)
        {
            std::printf("GPU: %.1f ms por frame\n", std::chrono::duration<double, std::milli>(counts.gpuTime).count() /
                                                        static_cast<double>(counts.gpuTimedFrames));
        }
        if (counts.renderPasses > 0)
        {
            std::printf("SDL GPU: %.1f pases de render por frame, %.1f ms por frame en el submit\n",
                        perFrame(counts.renderPasses),
                        std::chrono::duration<double, std::milli>(counts.submitTime).count() /
                            static_cast<double>(presented));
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
    Core::Duration m_swap{};
};

// After Start: the loop with text input while the scene asks for it, and the exit code of what stopped it.
int RunTheClient(App::GameClient& client, const App::Startup& startup, Platform::Sdl::Window& window,
                 Core::IClock& clock, Input::InputState& input, Core::Log& log,
                 const std::function<DrawCounts()>& takeCounts, DrawCostMeter& cost)
{
    App::GameLoop loop{clock, client.Loop(), LoopMaxFps(startup.config, window, log), &log};
    loop.SetDisplayInterval(window.RefreshInterval());
    TextInputFollower textInput(window, log);
    const auto afterFrame = [&textInput, &client] { textInput.Follow(client.WantsTextInput()); };
    const App::FrameStats stats = RunWindowLoop(
        window, clock, loop, input, startup.commandLine, log, [&client] { return client.Exit().has_value(); },
        afterFrame, [&takeCounts, &cost](const App::FrameStats& drawn) { cost.Print(drawn, takeCounts()); });
    // Off on every exit from the loop: the window, --frames, the failing scene, the OK or the GameServer's order.
    textInput.Follow(false);
    PrintFrames(stats);
    return App::ExitCodeOf(
        client.Exit(), [&window](const std::string& message) { return window.ShowErrorMessage(message); }, log);
}

void Present(Platform::Sdl::Window& window, const Scenes::TestScene::Color& color)
{
    if (!window.HasGl())
    {
        return;
    }
    const Platform::Sdl::GlFunctions& gl = window.Gl();
    gl.clearColor(color.red, color.green, color.blue, 1.0f);
    gl.clear(GL_COLOR_BUFFER_BIT);
    window.Swap();
}

// What a renderer gives the client: the backend's frame target, textures, text measure and screen reader.
struct DrawDevices
{
    Render::Frame::IFrameTarget& frame;
    Render::ITextureStore& textures;
    const Render::Text::ITextMeasure& textMeasure;
    Render::Frame::IScreenReader& screenReader;
    std::function<DrawCounts()> takeCounts;
};

int RunTheGame(const App::Startup& startup, const App::SceneStartup& scenes, Platform::Sdl::Window& window,
               Core::IClock& clock, Core::Log& log, Diagnostics::ICrashReporter* crashReporter,
               const DrawDevices& devices, DrawCostMeter& cost)
{
    Input::InputState input;
    const std::unique_ptr<Audio::Sdl::SdlAudio> audio = OpenAudio(startup.config, log);
    Platform::Sdl::Clipboard clipboard;
    const std::unique_ptr<const Network::IObfuscation> obfuscation = App::MakeObfuscation();
    std::optional<HostDevices> host;
    std::optional<App::GameClientServer> server;
    if (startup.server)
    {
        host.emplace();
        server.emplace(ServerOf(*startup.server, *host, *obfuscation));
    }
    App::GameClient client(scenes.data,
                           App::GameClientDevices{.frame = devices.frame,
                                                  .textures = devices.textures,
                                                  .textMeasure = devices.textMeasure,
                                                  .screenReader = devices.screenReader,
                                                  .clock = clock,
                                                  .log = log,
                                                  .input = input,
                                                  .screen = [&window] { return window.PixelSize(); },
                                                  .localTime = Platform::Sdl::ReadLocalTime,
                                                  .playback = audio.get(),
                                                  .music = audio.get(),
                                                  .clipboard = &clipboard,
                                                  .stageProfile = startup.commandLine.stats ? &cost.Stages() : nullptr},
                           OptionsOf(startup.config, crashReporter), std::move(server));
    if (const auto hidden = window.HideSystemCursor(); !hidden.HasValue())
    {
        log.Warning("{}", hidden.Error());
    }
    if (!client.Start().HasValue())
    {
        return EXIT_FAILURE;
    }
    return RunTheClient(client, startup, window, clock, input, log, devices.takeCounts, cost);
}

// The SDL GPU spike: MURET_GPU_DRIVER picks SDL's driver (vulkan, direct3d12) and MURET_GPU_DEBUG=1 turns on SDL GPU's
// validation.
Render::Gpu::GpuDeviceOptions SpikeGpuOptions(const App::ClientConfig& config)
{
    const char* driver = std::getenv("MURET_GPU_DRIVER");
    const char* debug = std::getenv("MURET_GPU_DEBUG");
    return Render::Gpu::GpuDeviceOptions{.driver = driver != nullptr ? driver : "",
                                         .debug = debug != nullptr && std::string_view(debug) == "1",
                                         .vsync = config.vsync.value_or(Platform::VSyncMode::On)};
}

int RunScenesOnGpu(const App::Startup& startup, const App::SceneStartup& scenes, Platform::Sdl::Window& window,
                   Core::IClock& clock, Core::Log& log, Diagnostics::ICrashReporter* crashReporter)
{
    auto device = Render::Gpu::GpuDevice::Create(window.Handle(), SpikeGpuOptions(startup.config));
    if (!device.HasValue())
    {
        log.Error("{}", device.Error());
        return EXIT_FAILURE;
    }
    Render::Gpu::GpuDevice& gpu = *device.Value();
    std::printf("SDL GPU: driver %.*s, shaders %s, VSync %s\n", static_cast<int>(gpu.Driver().size()),
                gpu.Driver().data(), gpu.ShaderFormat() == SDL_GPU_SHADERFORMAT_SPIRV ? "SPIR-V" : "DXIL",
                Platform::Sdl::VSyncModeName(gpu.VSync()));
    std::fflush(stdout);
    auto textures = Render::Gpu::GpuTextureTable::Create(gpu);
    if (!textures.HasValue())
    {
        log.Error("{}", textures.Error());
        return EXIT_FAILURE;
    }
    auto frame = Render::Gpu::GpuFrameTarget::Create(
        gpu, *textures.Value(), App::FontFactory(startup.config, scenes.fonts),
        [&window] { return window.PixelSize(); }, log);
    if (!frame.HasValue())
    {
        log.Error("{}", frame.Error());
        return EXIT_FAILURE;
    }
    DrawCostMeter cost;
    Render::Gpu::GpuFrameTarget& target = *frame.Value();
    Render::Gpu::GpuScreenReader screenReader;
    const DrawDevices devices{.frame = target,
                              .textures = *textures.Value(),
                              .textMeasure = target.TextMeasure(),
                              .screenReader = screenReader,
                              .takeCounts = [&target, &cost]
                              {
                                  const Render::Gpu::GpuFrameCounts counts = target.TakeCounts();
                                  cost.AddSwap(counts.acquireWait);
                                  return CountsOf(counts);
                              }};
    return RunTheGame(startup, scenes, window, clock, log, crashReporter, devices, cost);
}
} // namespace

int RunScenes(const App::Startup& startup, const App::SceneStartup& scenes, Platform::Sdl::Window& window,
              Core::IClock& clock, Core::Log& log, Diagnostics::ICrashReporter* crashReporter)
{
    if (!window.HasGl())
    {
        return RunScenesOnGpu(startup, scenes, window, clock, log, crashReporter);
    }
    Render::Gl::TextureTable textures(window.Gl());
    DrawCostMeter cost;
    const auto swap = [&window, &clock, &cost]
    {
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
    Render::Gl::GlFrameTarget& target = *frame.Value();
    Render::Gl::GlScreenReader screenReader(window.Gl());
    const DrawDevices devices{.frame = target,
                              .textures = textures,
                              .textMeasure = target.TextMeasure(),
                              .screenReader = screenReader,
                              .takeCounts = [&target] { return CountsOf(target.TakeCounts()); }};
    return RunTheGame(startup, scenes, window, clock, log, crashReporter, devices, cost);
}

int RunTheTestScene(const App::Startup& startup, Platform::Sdl::Window& window, Core::IClock& clock, Core::Log& log)
{
    Scenes::TestScene scene{[&window](const Scenes::TestScene::Color& color) { Present(window, color); }};
    App::GameLoop loop{clock, scene, LoopMaxFps(startup.config, window, log)};
    Input::InputState input;
    PrintFrames(RunWindowLoop(window, clock, loop, input, startup.commandLine, log));
    return EXIT_SUCCESS;
}
} // namespace Client::Main
