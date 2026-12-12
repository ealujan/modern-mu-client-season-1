#pragma once

#include "Ui/BarDragons.h"

namespace Client::GameGui
{
struct OptionsEvent;
} // namespace Client::GameGui

// Where the options panel's changes reach the running game at once. The scenes implement it over what the old options
// windows changed (WorldOptions.h); what is not here waits for a restart: the resolution, the display mode, the
// interface size and the sound devices.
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
};
} // namespace Client::GameGui
