#include "App/ClientSettings.h"

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "App/GameLoop.h"
#include "Audio/IAudioSwitches.h"
#include "Core/Log.h"
#include "Gui/OptionsPanel.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Render/IRenderBackend.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

namespace Client::App
{
namespace
{
// The client's settings of `config`, in a view whose resolution indexes `sizes`.
GameGui::OptionsView ClientViewOf(const ClientConfig& config, std::span<const Platform::Resolution> sizes)
{
    GameGui::OptionsView view;
    const auto size = std::ranges::find(sizes, Platform::Resolution{config.width, config.height});
    view.resolution = static_cast<int>(std::distance(sizes.begin(), size));
    view.displayMode = static_cast<int>(config.displayMode);
    view.interfaceSize = config.interfaceScale;
    view.vsync = config.vsync != Platform::VSyncMode::Off;
    view.fpsLimit = config.maxFps;
    view.renderScale = config.renderScale;
    view.sharpness = config.sharpness;
    view.sounds = config.soundOnOff;
    view.music = config.musicOnOff;
    return view;
}

// The config's size among the sizes, which a size above the window's maximum (Platform::CappedResolution) is not.
std::vector<Platform::Resolution> WithTheConfigSize(std::vector<Platform::Resolution> sizes, const ClientConfig& config)
{
    const Platform::Resolution size{config.width, config.height};
    if (std::ranges::find(sizes, size) == sizes.end())
    {
        sizes.insert(std::ranges::upper_bound(sizes, size), size);
    }
    return sizes;
}
} // namespace

std::vector<ConfigChange> ConfigChangesOf(std::span<const GameGui::SettingChange> changes)
{
    std::vector<ConfigChange> written;
    written.reserve(changes.size());
    for (const GameGui::SettingChange& change : changes)
    {
        written.push_back({.section = change.section, .key = change.key, .value = change.value});
    }
    return written;
}

LiveVideo LiveVideoOf(Render::IRenderBackend& backend, GameLoop& loop, Core::Log& log)
{
    const auto vsync = [&backend, &log](Platform::VSyncMode wanted)
    {
        backend.SetVSync(wanted);
        if (!backend.VSyncNote().empty())
        {
            log.Warning("{}", backend.VSyncNote());
        }
        return backend.VSync();
    };
    return LiveVideo{.vsync = vsync,
                     .maxFps = [&loop](int maxFps) { loop.SetMaxFps(maxFps); },
                     .sceneScale = [&backend](int renderScale, int sharpness)
                     { backend.SetSceneScale(renderScale, sharpness); },
                     .current = backend.VSync()};
}

ClientSettings::ClientSettings(const ClientConfig& config, std::filesystem::path file,
                               std::vector<Platform::Resolution> sizes, Core::Log& log)
    : m_file(std::move(file)), m_sizes(WithTheConfigSize(std::move(sizes), config)), m_log(log),
      m_saved(ClientViewOf(config, m_sizes))
{
    m_live.current = config.vsync.value_or(Platform::VSyncMode::On);
}

void ClientSettings::Drive(LiveVideo live)
{
    m_live = std::move(live);
}

std::vector<Platform::Resolution> ClientSettings::Sizes() const
{
    return m_sizes;
}

void ClientSettings::Fill(GameGui::OptionsView& view) const
{
    view.resolution = m_saved.resolution;
    view.displayMode = m_saved.displayMode;
    view.interfaceSize = m_saved.interfaceSize;
    view.vsync = m_saved.vsync;
    view.fpsLimit = m_saved.fpsLimit;
    view.renderScale = m_saved.renderScale;
    view.sharpness = m_saved.sharpness;
    view.sounds = m_saved.sounds;
    view.music = m_saved.music;
}

void ClientSettings::SetVSync(bool on)
{
    m_saved.vsync = on;
    if (m_live.vsync)
    {
        m_live.current = m_live.vsync(on ? Platform::VSyncMode::On : Platform::VSyncMode::Off);
    }
    if (m_live.maxFps)
    {
        m_live.maxFps(EffectiveMaxFps(m_saved.fpsLimit, m_live.current));
    }
}

void ClientSettings::SetFpsLimit(int fps)
{
    m_saved.fpsLimit = fps;
    if (m_live.maxFps)
    {
        m_live.maxFps(EffectiveMaxFps(fps, m_live.current));
    }
}

void ClientSettings::SetSceneScale(int renderScale, int sharpness)
{
    m_saved.renderScale = renderScale;
    m_saved.sharpness = sharpness;
    if (m_live.sceneScale)
    {
        m_live.sceneScale(renderScale, sharpness);
    }
}

void ClientSettings::DriveAudio(Audio::IAudioSwitches* audio)
{
    m_audio = audio;
}

bool ClientSettings::SetSounds(bool on)
{
    m_saved.sounds = on;
    return m_audio != nullptr ? m_audio->SetEffectsOn(on) : !on;
}

bool ClientSettings::SetMusic(bool on)
{
    m_saved.music = on;
    return m_audio != nullptr ? m_audio->SetMusicOn(on) : !on;
}

bool ClientSettings::TakesSoundsNow(bool on) const
{
    return m_audio != nullptr ? m_audio->TakesEffectsNow(on) : !on;
}

bool ClientSettings::TakesMusicNow(bool on) const
{
    return m_audio != nullptr ? m_audio->TakesMusicNow(on) : !on;
}

// The window and the interface size stay as the game started until the next start, which reads what the panel saved.
bool ClientSettings::SetScreen(Platform::Resolution /*size*/, int /*displayMode*/)
{
    return false;
}

bool ClientSettings::SetInterfaceSize(int /*percent*/)
{
    return false;
}

void ClientSettings::Save(const GameGui::OptionsView& view, std::span<const GameGui::SettingChange> changes)
{
    m_saved = view;
    if (const auto written = WriteConfigChanges(m_file, ConfigChangesOf(changes)); !written.HasValue())
    {
        m_log.Warning("las opciones no se guardaron en la config: {}", written.Error());
    }
}
} // namespace Client::App
