#include "TopView/TileColors.h"

#include "Data/Textures/Texture.h"
#include "TopView/Image.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Client::TopView
{
namespace
{
using Data::Textures::Texture;

Rgb Fallback(std::size_t value)
{
    return {static_cast<std::uint8_t>(37 * value), static_cast<std::uint8_t>(91 * value),
            static_cast<std::uint8_t>(53 * value)};
}

std::optional<Rgb> Average(const Texture& texture)
{
    if (texture.width <= 0 || texture.height <= 0 || texture.textureWidth < texture.width ||
        texture.textureHeight < texture.height || texture.textureWidth > Data::Textures::TextureMaxSide ||
        texture.textureHeight > Data::Textures::TextureMaxSide)
    {
        return std::nullopt;
    }

    const auto width = static_cast<std::size_t>(texture.width);
    const auto height = static_cast<std::size_t>(texture.height);
    const std::size_t channels = Data::Textures::BytesPerPixel(texture.format);
    const std::size_t stride = static_cast<std::size_t>(texture.textureWidth) * channels;
    if ((height - 1) * stride + width * channels > texture.pixels.size())
    {
        return std::nullopt;
    }

    std::size_t red = 0;
    std::size_t green = 0;
    std::size_t blue = 0;
    for (std::size_t row = 0; row < height; ++row)
    {
        for (std::size_t column = 0; column < width; ++column)
        {
            const std::size_t offset = row * stride + column * channels;
            red += texture.pixels[offset];
            green += texture.pixels[offset + 1];
            blue += texture.pixels[offset + 2];
        }
    }
    const std::size_t count = width * height;
    return Rgb{static_cast<std::uint8_t>(red / count), static_cast<std::uint8_t>(green / count),
               static_cast<std::uint8_t>(blue / count)};
}
} // namespace

std::array<Rgb, 256> TileColors(std::span<const std::optional<Texture>> textures)
{
    std::array<Rgb, 256> colors{};
    for (std::size_t value = 0; value < colors.size(); ++value)
    {
        const std::optional<Rgb> average =
            value < textures.size() && textures[value] ? Average(*textures[value]) : std::nullopt;
        colors[value] = average.value_or(Fallback(value));
    }
    return colors;
}
} // namespace Client::TopView
