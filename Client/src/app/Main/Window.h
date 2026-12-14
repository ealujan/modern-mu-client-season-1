#pragma once

#include "App/Config.h"
#include "App/IScreen.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Resolution.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/SdlLog.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Platform/WindowPlan.h"

#include <memory>
#include <optional>
#include <vector>

// WinMain's window (0x4b90a0, 0x4b8ff0, 0x4b8e10): the options, the video mode, the window and its GL context.
namespace Client::Main
{
// SDL, its log sent to ours and the window, owned in the order they close: the window, then the SdlLog, since SDL_Quit
// does not restore SDL's default output (Platform/Sdl/SdlLog.h), then SDL_Quit. App::ChangeTheScreen changes its screen
// while the game runs.
class GameWindow final : public App::IScreen
{
public:
    // [Video] Width and Height must be one of the original's five or a monitor mode (Platform/Resolution.h); if SDL
    // gives no modes, the five are valid and it warns. Then the window with the config's size and VSync and the
    // graphics its backend needs (OpenGraphics warns if the driver refuses the VSync). nullptr on an error, which goes
    // to the log. `log` outlives it.
    [[nodiscard]] static std::unique_ptr<GameWindow> Open(const App::ClientConfig& config,
                                                          Platform::Sdl::WindowGraphics graphics, Core::Log& log);

    // Without the window yet: Open opens it.
    GameWindow(std::unique_ptr<Platform::Sdl::SdlContext> sdl, Core::Log& log);

    GameWindow(const GameWindow&) = delete;
    GameWindow& operator=(const GameWindow&) = delete;
    GameWindow(GameWindow&&) = delete;
    GameWindow& operator=(GameWindow&&) = delete;
    ~GameWindow() override = default;

    [[nodiscard]] Platform::Sdl::Window& Window();
    // What [Video] Width and Height may be (Platform::ValidResolutions of the monitor's modes): the options offer them.
    [[nodiscard]] std::vector<Platform::Resolution> Resolutions() const;
    // As Open reads it, without its warning when SDL gives no monitor modes: Open already gave it.
    [[nodiscard]] App::DisplayOffer ReadDisplay() const override;
    // Logs the screen the window got, as Open does.
    [[nodiscard]] Core::Status ChangeScreen(const Platform::WindowPlan& plan) override;
    [[nodiscard]] Core::PixelSize PixelSize() const override;

private:
    std::unique_ptr<Platform::Sdl::SdlContext> m_sdl;
    Core::Log& m_log;
    Platform::Sdl::SdlLog m_sdlLog;
    std::optional<Platform::Sdl::Window> m_window;
};

// The FPS cap applies only when the VSync ended up off, as in MuMain (App::EffectiveMaxFps).
[[nodiscard]] int LoopMaxFps(const App::ClientConfig& config, Platform::VSyncMode vsync, Core::Log& log);
} // namespace Client::Main
