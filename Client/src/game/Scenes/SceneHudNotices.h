#pragma once

#include "Ui/GameHudContext.h"
#include "Hud/HeroNoticesView.h"
#include "Ui/SlidesView.h"

namespace Client::GameGui
{
class HeroNoticeWindows;
} // namespace Client::GameGui

namespace Client::Render::Frame
{
struct SceneCanvas;
} // namespace Client::Render::Frame

// The HUD's notices' and the slide banner's documents in the game scene's draw (interface step 6, family 5): their
// ports show and draw them on the canvas the batch is on, in the batch's colour, after the 2D before them and before
// what follows.
namespace Client::Scenes
{
struct HudNoticePorts
{
    Hud::HeroNoticesPorts notices;
    Ui::SlidesPorts slides;
};

// Without windows (no GUI host), ports that draw nothing. `canvas` outlives the ports.
[[nodiscard]] HudNoticePorts HudNoticePortsOf(GameGui::HeroNoticeWindows* windows, Render::Frame::SceneCanvas& canvas,
                                              const Ui::GameHudContext& hud);
} // namespace Client::Scenes
