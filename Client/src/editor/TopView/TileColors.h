#pragma once

#include "Data/Textures/Texture.h"
#include "TopView/Image.h"

#include <array>
#include <optional>
#include <span>

namespace Client::TopView
{
[[nodiscard]] std::array<Rgb, 256> TileColors(std::span<const std::optional<Data::Textures::Texture>> textures);
} // namespace Client::TopView
