#pragma once

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "Core/Log.h"
#include "Gui/ClientSettings.h"
#include "Gui/OptionsPanel.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"

#include <filesystem>
#include <functional>
#include <span>
#include <vector>

// The options panel's side in app/: the client's settings as the config file the game started with keeps them.
namespace Client::App
{
[[nodiscard]] std::vector<ConfigChange> ConfigChangesOf(std::span<const GameGui::SettingChange> changes);

// Where VSync and the FPS cap change while the game runs: the backend and the loop.
struct LiveVideo
{
    // Asks the backend for a VSync and gives what it got.
    std::function<Platform::VSyncMode(Platform::VSyncMode)> vsync;
    // The loop's FPS cap; 0 is none.
    std::function<void(int)> maxFps;
    // The VSync the backend has now.
    Platform::VSyncMode current = Platform::VSyncMode::On;
};

class ClientSettings final : public GameGui::IClientSettings
{
public:
    // `config` as the game started with it, `file` the config it came from (ConfigPathOf) and `sizes` the resolutions
    // the window may take (Platform::ValidResolutions). `log` outlives it.
    ClientSettings(const ClientConfig& config, std::filesystem::path file, std::vector<Platform::Resolution> sizes,
                   Core::Log& log);

    // Until called, and after a call with an empty LiveVideo, VSync and the FPS cap wait in the config for the next
    // start.
    void Drive(LiveVideo live);

    [[nodiscard]] std::vector<Platform::Resolution> Sizes() const override;
    void Fill(GameGui::OptionsView& view) const override;
    void SetVSync(bool on) override;
    void SetFpsLimit(int fps) override;
    void Save(const GameGui::OptionsView& view, std::span<const GameGui::SettingChange> changes) override;

private:
    std::filesystem::path m_file;
    std::vector<Platform::Resolution> m_sizes;
    Core::Log& m_log;
    GameGui::OptionsView m_saved;
    LiveVideo m_live;
};
} // namespace Client::App
