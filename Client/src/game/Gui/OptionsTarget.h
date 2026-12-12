#pragma once

#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"

namespace Client::GameGui
{
struct OptionsEvent;
} // namespace Client::GameGui

// Where the options panel's accepted changes reach the running game. The scenes implement it over what the old options
// windows changed (WorldOptions.h); a setter that answers false leaves its change for the next start.
namespace Client::GameGui
{
class OptionsTarget
{
public:
    virtual ~OptionsTarget() = default;
    // The old windows' function: auto attack, the notice sound, the help bar (the banners), the volume, which also goes
    // to the sound card (0x632d80), and the items' glow.
    virtual void ApplyOption(const OptionsEvent& event) = 0;
    virtual void SetBarDragons(Ui::BarDragons dragons) = 0;
    virtual void SetVSync(bool on) = 0;
    // 0 (no cap), or Kernel::MinFpsLimit to MaxFpsLimit.
    virtual void SetFpsLimit(int fps) = 0;
    // The 3D's render scale and FSR's sharpness, in percent (Render::RenderScale.h).
    virtual void SetSceneScale(int renderScale, int sharpness) = 0;
    // The sound effects and the music: whether they are as asked from now on, or wait for the next start
    // (IClientSettings).
    [[nodiscard]] virtual bool SetSounds(bool on) = 0;
    [[nodiscard]] virtual bool SetMusic(bool on) = 0;
    // What SetSounds and SetMusic would answer, changing nothing: the panel shows a wait for the next start before
    // Aceptar.
    [[nodiscard]] virtual bool TakesSoundsNow(bool on) const = 0;
    [[nodiscard]] virtual bool TakesMusicNow(bool on) const = 0;
    // The window's size and display mode (Platform::DisplayMode as an int), together: whether it has them from now on,
    // or they wait for the next start.
    [[nodiscard]] virtual bool SetScreen(Platform::Resolution size, int displayMode) = 0;
    // In percent (Render/InterfaceScale.h): whether the interface has that size from now on, or it waits for the next
    // start.
    [[nodiscard]] virtual bool SetInterfaceSize(int percent) = 0;
};
} // namespace Client::GameGui
