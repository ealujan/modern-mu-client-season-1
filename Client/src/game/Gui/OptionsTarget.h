#pragma once

#include "Ui/BarDragons.h"

namespace Client::FrontEnd
{
struct OptionsEvent;
} // namespace Client::FrontEnd

// Where the options panel's changes reach the running game at once. The scenes implement it over what the old options
// windows changed; the resolution, the display mode and the interface size are not here, since they wait for a restart.
namespace Client::GameGui
{
class OptionsTarget
{
public:
    virtual ~OptionsTarget() = default;
    // The old windows' function: auto attack, the notice sound, the help bar (the banners), the volume, which also goes
    // to the sound card (0x632d80), and the items' glow.
    virtual void ApplyOption(const FrontEnd::OptionsEvent& event) = 0;
    virtual void SetBarDragons(Ui::BarDragons dragons) = 0;
    virtual void SetSounds(bool on) = 0;
    virtual void SetMusic(bool on) = 0;
    virtual void SetVSync(bool on) = 0;
    // 0 (no cap), or Kernel::MinFpsLimit to MaxFpsLimit.
    virtual void SetFpsLimit(int fps) = 0;
    virtual void SetRenderScale(int percent) = 0;
    virtual void SetSharpness(int percent) = 0;
};
} // namespace Client::GameGui
