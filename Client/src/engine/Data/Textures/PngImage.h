#pragma once

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"
#include "EngineApi.h"

#include <cstddef>
#include <span>
#include <string>

// A skin's own art. Unlike the original's OZJ and OZT, a skin's PNG has no original to match: it is decoded by
// stb_image (ADR 0038) and its size is its own.
namespace Client::Data::Textures
{
// The longest side a skin's PNG may have.
inline constexpr int PngMaxSide = 4096;

// The PNG as RGBA from the top row, whatever kind it is (gray, palette, 16-bit, interlaced): `width` and `height` are
// the image's, and so are `textureWidth` and `textureHeight`, with no power-of-2 buffer around it. The colors are as
// the file has them, not multiplied by their alpha. An error with the reason if the bytes are not a PNG stb_image
// reads, or a side is over PngMaxSide.
[[nodiscard]] ENGINE_API Core::Expected<Texture, std::string> DecodePng(std::span<const std::byte> bytes);
} // namespace Client::Data::Textures
