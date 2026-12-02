#pragma once

#include "Render/TextureSlot.h"

// The textures of Data/Effect that several modules draw with, by their slot in the original's table.
namespace Client::Assets
{
// Effect\flare01.jpg.
inline constexpr Render::TextureSlot Flare01Texture{0x5ac};
// Effect\Spark03.jpg.
inline constexpr Render::TextureSlot Spark03Texture{0x5c6};
} // namespace Client::Assets
