#pragma once

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "Core/Log.h"
#include "Gui/ClientSettings.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"

#include <filesystem>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

namespace Client::Audio
{
class IAudioSwitches;
} // namespace Client::Audio

namespace Client::GameGui
{
struct ModernGraphics;
} // namespace Client::GameGui

namespace Client::Render
{
class IRenderBackend;
struct SceneEffects;
} // namespace Client::Render

// The options panel's side in app/: the client's settings as the config file the game started with keeps them.
namespace Client::App
{
class GameLoop;
class IScreen;

[[nodiscard]] std::vector<ConfigChange> ConfigChangesOf(std::span<const GameGui::SettingChange> changes);

// Where VSync, the FPS cap, the scene's scale and its effects change while the game runs: the backend and the loop.
struct LiveVideo
{
    // Asks the backend for a VSync and gives what it got.
    std::function<Platform::VSyncMode(Platform::VSyncMode)> vsync;
    // The loop's FPS cap; 0 is none.
    std::function<void(int)> maxFps;
    // The backend's render scale and sharpness, in percent.
    std::function<void(int, int)> sceneScale;
    // The backend's effects over the scene; empty when it draws none.
    std::function<void(const Render::SceneEffects&)> sceneEffects = {};
    // The VSync the backend has now.
    Platform::VSyncMode current = Platform::VSyncMode::On;
};

// `backend`'s VSync, scene scale and effects and `loop`'s FPS cap, which all outlive it. A VSync whose request left a
// note (IRenderBackend::VSyncNote) logs it as a warning.
[[nodiscard]] LiveVideo LiveVideoOf(Render::IRenderBackend& backend, GameLoop& loop, Core::Log& log);

class ClientSettings final : public GameGui::IClientSettings
{
public:
    // `config` as the game started with it, `file` the config it came from (ConfigPathOf) and `sizes` the resolutions
    // the window may take (Platform::ValidResolutions). `log` outlives it.
    ClientSettings(const ClientConfig& config, std::filesystem::path file, std::vector<Platform::Resolution> sizes,
                   Core::Log& log);

    // Until called, and after a call with an empty LiveVideo, VSync, the FPS cap, the scene's scale and its effects
    // wait in the config for the next start.
    void Drive(LiveVideo live);
    // The audio device the sounds and the music are muted on, which outlives it; nullptr (none, or no device) leaves
    // them silent, and turned on they wait for the next start.
    void DriveAudio(Audio::IAudioSwitches* audio);
    // The window the screen changes on while the game runs (ChangeTheScreen), which outlives it: a scene that goes
    // during the keep question sends the screen back through it. nullptr (none) refuses every screen. A config in
    // fullscreen then shows the size of the mode the window got.
    void DriveScreen(IScreen* screen);

    // Who changes the language while the game runs (App::LanguageChange), by its code. Until called, and after a call
    // with none, the language chosen waits in the config for the next start.
    void DriveLanguage(std::function<void(std::string_view)> change);

    [[nodiscard]] std::vector<Platform::Resolution> Sizes() const override;
    void Fill(GameGui::OptionsView& view) const override;
    void SetVSync(bool on) override;
    void SetFpsLimit(int fps) override;
    void SetSceneScale(int renderScale, int sharpness) override;
    [[nodiscard]] bool SetModernGraphics(const GameGui::ModernGraphics& graphics) override;
    [[nodiscard]] bool SetSounds(bool on) override;
    [[nodiscard]] bool SetMusic(bool on) override;
    [[nodiscard]] bool TakesModernGraphicsNow(bool on) const override;
    [[nodiscard]] bool TakesSoundsNow(bool on) const override;
    [[nodiscard]] bool TakesMusicNow(bool on) const override;
    // The next Fill shows the size chosen, or in fullscreen the mode the window got, and the window's display mode;
    // the config gets the screen chosen, from the panel's Save.
    [[nodiscard]] GameGui::ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override;
    void SetInterfaceSize(int percent) override;
    void SetLanguage(int language) override;
    void Save(const GameGui::OptionsView& view, std::span<const GameGui::SettingChange> changes) override;

private:
    // What the panel shows of a screen the window took: `chosen` is the size the player chose.
    void ShowTheScreen(Platform::Resolution chosen, Platform::DisplayMode mode);
    void ShowTheSize(Platform::Resolution size);
    [[nodiscard]] Platform::Resolution WindowSize() const;

    std::filesystem::path m_file;
    std::vector<Platform::Resolution> m_sizes;
    Core::Log& m_log;
    GameGui::OptionsView m_saved;
    LiveVideo m_live;
    Audio::IAudioSwitches* m_audio = nullptr;
    IScreen* m_screen = nullptr;
    std::function<void(std::string_view)> m_changeLanguage;
};
} // namespace Client::App
