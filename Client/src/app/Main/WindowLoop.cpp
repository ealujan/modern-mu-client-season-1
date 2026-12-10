#include "Main/WindowLoop.h"

#include "App/CommandLine.h"
#include "App/FrameRateMeter.h"
#include "App/GameLoop.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Input/InputState.h"
#include "Kernel/LoopTiming.h"
#include "Platform/Sdl/GlLoader.h"
#include "Platform/Sdl/Window.h"
#include "Platform/Sdl/WindowEvents.h"
#include "Platform/WindowState.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>

namespace Client::Main
{
namespace
{
void SetViewport(const Platform::Sdl::GlFunctions& gl, Core::PixelSize size)
{
    // A window without OpenGL (the SDL GPU spike) has no viewport to set: SDL GPU sets its own per render pass.
    if (gl.viewport != nullptr)
    {
        gl.viewport(0, 0, size.width, size.height);
    }
}

// The drawing area changes with PixelSizeChanged.
void FollowPixelSize(const Platform::Sdl::GlFunctions& gl, Core::PixelSize size, Core::PixelSize& viewport)
{
    if (size.width != viewport.width || size.height != viewport.height)
    {
        viewport = size;
        SetViewport(gl, viewport);
    }
}

// With the CL3.4 warning if it was clamped (over MaxFrameTime).
void RunFrame(App::GameLoop& loop, const Platform::WindowState& state, Input::InputState& input, Core::Log& log)
{
    const std::uint64_t clampedBefore = loop.Stats().clampedFrames;
    loop.RunFrame(state, input);
    if (loop.Stats().clampedFrames != clampedBefore)
    {
        log.Warning("un frame pasó de {} ms: se corrieron solo los pasos del tope, y el resto se perdió",
                    std::chrono::duration_cast<std::chrono::milliseconds>(Kernel::MaxFrameTime).count());
    }
}

// Whether it printed a line.
bool PrintStats(App::FrameRateMeter& meter, Core::Duration now, const App::FrameStats& stats)
{
    const auto rates = meter.Update(now, stats);
    if (!rates)
    {
        return false;
    }
    std::printf("FPS: %.2f, pasos por segundo: %.2f\n", rates->framesPerSecond, rates->stepsPerSecond);
    std::fflush(stdout);
    return true;
}
} // namespace

App::FrameStats RunWindowLoop(Platform::Sdl::Window& window, Core::IClock& clock, App::GameLoop& loop,
                              Input::InputState& input, const App::CommandLine& commandLine, Core::Log& log,
                              const std::function<bool()>& stop, const std::function<void()>& afterFrame,
                              const std::function<void(const App::FrameStats&)>& afterStats)
{
    Platform::WindowState state;
    state.pixelSize = window.PixelSize();
    Core::PixelSize viewport = state.pixelSize;
    SetViewport(window.Gl(), viewport);
    std::optional<App::FrameRateMeter> meter;
    if (commandLine.stats)
    {
        meter.emplace(clock.Now());
    }
    while (!commandLine.maxFrames || loop.Stats().frames < *commandLine.maxFrames)
    {
        // The mouse in framebuffer pixels (CL5.5): the login UI uses them.
        Platform::Sdl::PumpEvents(state, input, window.Id(), window.PixelDensity());
        if (!state.running)
        {
            break;
        }
        FollowPixelSize(window.Gl(), state.pixelSize, viewport);
        RunFrame(loop, state, input, log);
        if (afterFrame)
        {
            afterFrame();
        }
        if (stop && stop())
        {
            break;
        }
        if (meter && PrintStats(*meter, clock.Now(), loop.Stats()) && afterStats)
        {
            afterStats(loop.Stats());
        }
    }
    return loop.Stats();
}

void PrintFrames(const App::FrameStats& stats)
{
    std::printf("frames: %llu, pasos: %llu\n", static_cast<unsigned long long>(stats.frames),
                static_cast<unsigned long long>(stats.steps));
}
} // namespace Client::Main
