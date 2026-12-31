#include "App/ClientSettings.h"

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "App/GameLoop.h"
#include "App/IScreen.h"
#include "App/ScreenChange.h"
#include "Audio/IAudioSwitches.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/Languages.h"
#include "Gui/ModernGraphics.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Render/IRenderBackend.h"
#include "Render/InterfaceScale.h"
#include "Render/SceneEffects.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::App
{
namespace
{
int IndexOf(std::span<const Platform::Resolution> sizes, Platform::Resolution size)
{
    return static_cast<int>(std::distance(sizes.begin(), std::ranges::find(sizes, size)));
}

// The client's settings of `config`, in a view whose resolution indexes `sizes`.
GameGui::OptionsView ClientViewOf(const ClientConfig& config, std::span<const Platform::Resolution> sizes)
{
    GameGui::OptionsView view;
    view.resolution = IndexOf(sizes, {config.width, config.height});
    view.displayMode = static_cast<int>(config.displayMode);
    view.interfaceSize = config.interfaceScale;
    view.vsync = config.vsync != Platform::VSyncMode::Off;
    view.fpsLimit = config.maxFps;
    view.renderScale = config.renderScale;
    view.sharpness = config.sharpness;
    view.sounds = config.soundOnOff;
    view.music = config.musicOnOff;
    view.language = GameGui::LanguageIndex(config.language);
    GameGui::ShowModernGraphics(config.modernGraphics, view);
    return view;
}

// The size among the sizes, in their order. The config's may be above the window's maximum
// (Platform::CappedResolution), and a fullscreen mode the window got may be none of them.
std::vector<Platform::Resolution> WithTheSize(std::vector<Platform::Resolution> sizes, Platform::Resolution size)
{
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
    LiveVideo live{.vsync = vsync,
                   .maxFps = [&loop](int maxFps) { loop.SetMaxFps(maxFps); },
                   .sceneScale = [&backend](int renderScale, int sharpness)
                   { backend.SetSceneScale(renderScale, sharpness); },
                   .current = backend.VSync()};
    if (backend.DrawsSceneEffects())
        live.sceneEffects = [&backend](const Render::SceneEffects& effects) { backend.SetSceneEffects(effects); };
    return live;
}

ClientSettings::ClientSettings(const ClientConfig& config, std::filesystem::path file,
                               std::vector<Platform::Resolution> sizes, Core::Log& log)
    : m_file(std::move(file)), m_sizes(WithTheSize(std::move(sizes), {config.width, config.height})), m_log(log),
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
    view.language = m_saved.language;
    GameGui::ShowModernGraphics(GameGui::ModernGraphicsOf(m_saved), view);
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

bool ClientSettings::SetModernGraphics(const GameGui::ModernGraphics& graphics)
{
    GameGui::ShowModernGraphics(graphics, m_saved);
    if (m_live.sceneEffects)
    {
        m_live.sceneEffects(graphics.Drawn());
    }
    return TakesModernGraphicsNow(graphics.on);
}

bool ClientSettings::TakesModernGraphicsNow(bool on) const
{
    return !on || m_live.sceneEffects != nullptr;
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

// A game that started in fullscreen shows the mode its window got, as a change to the same screen does (ShowTheScreen).
void ClientSettings::DriveScreen(IScreen* screen)
{
    m_screen = screen;
    if (m_screen != nullptr && m_saved.displayMode == static_cast<int>(Platform::DisplayMode::Fullscreen))
        ShowTheSize(WindowSize());
}

GameGui::ScreenAnswer ClientSettings::SetScreen(Platform::Resolution size, int displayMode)
{
    const auto mode = static_cast<Platform::DisplayMode>(displayMode);
    const auto refused = [&](std::string_view why)
    {
        m_log.Warning("[Video] la ventana no pasa a {} × {} {}: {}; queda como estaba", size.width, size.height,
                      Platform::DisplayModeName(mode), why);
        return GameGui::ScreenAnswer::Refused;
    };
    if (m_screen == nullptr)
        return refused("no hay ventana");
    const Core::PixelSize sizeBefore = m_screen->PixelSize();
    const int modeBefore = m_saved.displayMode;
    const auto plan = ChangeTheScreen(*m_screen, size, mode);
    if (!plan.HasValue())
        return refused(plan.Error());
    ShowTheScreen(size, plan.Value().mode);
    const bool unchanged = m_screen->PixelSize() == sizeBefore && m_saved.displayMode == modeBefore;
    return unchanged ? GameGui::ScreenAnswer::Unchanged : GameGui::ScreenAnswer::Changed;
}

// Fullscreen may get a mode larger than the size asked (the display's closest), which the panel shows: the size it
// saves is then one the next start opens. Borderless covers the desktop whatever the size, so it shows the one chosen,
// as windowed does.
void ClientSettings::ShowTheScreen(Platform::Resolution chosen, Platform::DisplayMode mode)
{
    ShowTheSize(mode == Platform::DisplayMode::Fullscreen ? WindowSize() : chosen);
    m_saved.displayMode = static_cast<int>(mode);
}

void ClientSettings::ShowTheSize(Platform::Resolution size)
{
    m_sizes = WithTheSize(std::move(m_sizes), size);
    m_saved.resolution = IndexOf(m_sizes, size);
}

Platform::Resolution ClientSettings::WindowSize() const
{
    const Core::PixelSize size = m_screen->PixelSize();
    return {size.width, size.height};
}

void ClientSettings::SetInterfaceSize(int percent)
{
    m_saved.interfaceSize = percent;
    Render::SetInterfaceScalePercent(percent);
}

void ClientSettings::DriveLanguage(std::function<void(std::string_view)> change)
{
    m_changeLanguage = std::move(change);
}

void ClientSettings::SetLanguage(int language)
{
    m_saved.language = language;
    if (m_changeLanguage)
        m_changeLanguage(GameGui::Languages[static_cast<std::size_t>(language)].code);
}

// The screen is what SetScreen showed: a view saved while the player has not kept a new one yet holds the screen
// before.
void ClientSettings::Save(const GameGui::OptionsView& view, std::span<const GameGui::SettingChange> changes)
{
    const int resolution = m_saved.resolution;
    const int displayMode = m_saved.displayMode;
    m_saved = view;
    m_saved.resolution = resolution;
    m_saved.displayMode = displayMode;
    if (const auto written = WriteConfigChanges(m_file, ConfigChangesOf(changes)); !written.HasValue())
    {
        m_log.Warning("las opciones no se guardaron en la config: {}", written.Error());
    }
}
} // namespace Client::App
