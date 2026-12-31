#pragma once

#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"

#include <span>
#include <vector>

// The client's own settings, which the original kept in the registry and MuRet keeps in the config file the game
// started with: the window, the interface size, the language, the frame rate, the 3D's scale, the experimental graphics
// and the sound devices. The options panel shows them and saves them here; app/ implements it, and the scenes get it in
// their context.
namespace Client::GameGui
{
struct ModernGraphics;

class IClientSettings
{
public:
    virtual ~IClientSettings() = default;
    // The resolutions the panel offers, smallest first.
    [[nodiscard]] virtual std::vector<Platform::Resolution> Sizes() const = 0;
    // Writes the client's settings, as last saved, into `view` (its resolution indexes Sizes()); the game's own fields
    // stay as they are.
    virtual void Fill(OptionsView& view) const = 0;
    // VSync, the FPS cap, the render scale and the sharpness change while the game runs.
    virtual void SetVSync(bool on) = 0;
    // 0 (no cap), or Kernel::MinFpsLimit to MaxFpsLimit.
    virtual void SetFpsLimit(int fps) = 0;
    // In percent (Render::RenderScale.h).
    virtual void SetSceneScale(int renderScale, int sharpness) = 0;
    // From the next frame on: false when they wait for the next start (the renderer cannot draw them, and they are
    // asked on).
    [[nodiscard]] virtual bool SetModernGraphics(const ModernGraphics& graphics) = 0;
    // The sound effects and the music, muted or heard again at once when the audio started with them: false when the
    // change waits for the next start (they started off, or there is no audio, and they are asked on).
    [[nodiscard]] virtual bool SetSounds(bool on) = 0;
    [[nodiscard]] virtual bool SetMusic(bool on) = 0;
    // What SetModernGraphics, SetSounds and SetMusic would answer, changing nothing.
    [[nodiscard]] virtual bool TakesModernGraphicsNow(bool on) const = 0;
    [[nodiscard]] virtual bool TakesSoundsNow(bool on) const = 0;
    [[nodiscard]] virtual bool TakesMusicNow(bool on) const = 0;
    // The window's size and display mode (Platform::DisplayMode as an int) while the game runs. One the window refused
    // leaves it as it was, and the log says why; Unchanged when it kept its size and its mode (borderless at another
    // size).
    [[nodiscard]] virtual ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) = 0;
    // The interface size in percent, while the game runs.
    virtual void SetInterfaceSize(int percent) = 0;
    // The language of the interface and of the game's texts, an index of GameGui::Languages, while the game runs.
    virtual void SetLanguage(int language) = 0;
    // Writes `changes` to the config file and keeps `view`'s client settings for the next Fill, but for the screen: the
    // next Fill shows the one the window has from SetScreen, at the size chosen, or in fullscreen at the size of the
    // mode the window got. A file that cannot be written is logged and the game goes on.
    virtual void Save(const OptionsView& view, std::span<const SettingChange> changes) = 0;
};
} // namespace Client::GameGui
