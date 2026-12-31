#pragma once

#include "Render/OriginalQuad.h"
#include "Render/TextureSlot.h"

#include <cstdint>

namespace Client::Scenes
{
// Half of the login's or the selection's background: 0x621b60(slot, x, 25, 320, 320, 0, 0, 1, 1, 1, 1, 0), scaled from
// 640 × 480.
[[nodiscard]] inline Render::OriginalQuad FrontEndBackground(std::uint16_t slot, float x)
{
    return Render::ScaledQuad(Render::TextureSlot{slot}, x, 25.0f, 320.0f, 320.0f);
}
} // namespace Client::Scenes
