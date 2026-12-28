#pragma once

#include "Render/BlendMode.h"
#include "Render/SpriteVertex.h"

namespace Client::Ui
{
// glColor4f's color and the blend (0x7d366dc) that the last piece of the HUD left. A few pieces set neither and draw
// with what they find: the hero's notices, the shops' signs, the siege weapon's window, Crywolf's contract and the
// event time. Each piece that one of them can follow says here what the original's left.
struct FramePaint
{
    Render::Color color{};
    Render::BlendMode blend = Render::BlendMode::Opaque;
};
} // namespace Client::Ui
