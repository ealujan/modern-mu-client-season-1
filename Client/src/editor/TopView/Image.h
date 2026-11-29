#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace Client::Document
{
struct World;
}

namespace Client::TopView
{
struct Rgb
{
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    friend bool operator==(const Rgb&, const Rgb&) = default;
};

struct RgbaImage
{
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

enum class ViewMode : std::uint8_t
{
    Heights,
    Tiles,
    Attributes,
    ServerAttributes,
};

[[nodiscard]] RgbaImage WorldImage(const Document::World& world, ViewMode mode, const std::array<Rgb, 256>& tileColors);
} // namespace Client::TopView
