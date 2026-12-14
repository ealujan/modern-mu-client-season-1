#include "Data/Textures/PngImage.h"

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <vector>

#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace Client::Data::Textures
{
namespace
{
constexpr int Channels = 4;

struct StbiFree
{
    void operator()(stbi_uc* pixels) const
    {
        stbi_image_free(pixels);
    }
};

std::string Failure(const char* reason)
{
    return std::format("not a PNG that can be read: {}", reason == nullptr ? "unknown reason" : reason);
}
} // namespace

Core::Expected<Texture, std::string> DecodePng(std::span<const std::byte> bytes)
{
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return Core::Unexpected(std::string("not a PNG that can be read: the file is empty or too large"));
    }
    const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
    const int length = static_cast<int>(bytes.size());
    int width = 0;
    int height = 0;
    int channels = 0;
    // The header alone first, so a huge image is refused before its pixels are allocated.
    if (stbi_info_from_memory(data, length, &width, &height, &channels) == 0)
    {
        return Core::Unexpected(Failure(stbi_failure_reason()));
    }
    if (width > PngMaxSide || height > PngMaxSide)
    {
        return Core::Unexpected(std::format("the PNG is {} x {}: a side may be at most {}", width, height, PngMaxSide));
    }
    const std::unique_ptr<stbi_uc, StbiFree> pixels(
        stbi_load_from_memory(data, length, &width, &height, &channels, Channels));
    if (pixels == nullptr)
    {
        return Core::Unexpected(Failure(stbi_failure_reason()));
    }
    const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * Channels;
    return Texture{.width = width,
                   .height = height,
                   .textureWidth = width,
                   .textureHeight = height,
                   .format = PixelFormat::Rgba,
                   .pixels = std::vector<std::uint8_t>(pixels.get(), pixels.get() + size)};
}
} // namespace Client::Data::Textures
