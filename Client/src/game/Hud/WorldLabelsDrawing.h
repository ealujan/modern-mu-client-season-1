#pragma once

#include "GameApi.h"
#include "Hud/WorldLabelsView.h"

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render
namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

namespace Client::Hud
{
// The ported drawing of the labels, from their views, until season1's documents draw them: each view is drawn when it
// is shown, on the batch's canvas (the monster's name on its top variant), and the batch's color and blend are left as
// the fill left them. `sprites` and `text` must outlive the ports.
[[nodiscard]] GAME_API WorldLabelPorts PortedWorldLabels(Render::SpriteBatch& sprites,
                                                         Render::Frame::ITextDrawer& text);
} // namespace Client::Hud
