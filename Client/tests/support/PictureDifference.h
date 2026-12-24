#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <ostream>
#include <span>

// Two pictures compared pixel by pixel: the parity tests' measure (ParityPictures.h) and the SDL GPU skinning tests'.
namespace Client::Tests
{
// How far apart two pictures are: how many pixels differ in some channel, and by how much the worst channel does.
struct PictureDifference
{
    std::size_t differingPixels = 0;
    int largestChannelDifference = 0;

    friend bool operator==(const PictureDifference&, const PictureDifference&) = default;
};

// For GoogleTest's messages.
void PrintTo(const PictureDifference& difference, std::ostream* out);

// Two pictures as IScreenReader gives them, three bytes a pixel. A pixel that only the longer one has differs by the
// whole channel range.
[[nodiscard]] PictureDifference ComparePictures(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b);

// Whether `difference` is no larger than `tolerance` in both fields: the pixels that differ and the worst channel.
[[nodiscard]] bool IsWithin(const PictureDifference& difference, const PictureDifference& tolerance);

// How far apart OpenGL and SDL GPU may draw: any number of pixels, each channel by at most one level. With OpenGL on
// Vulkan's conventions (Render/Gl/GlConventions.h), Mesa (llvmpipe's OpenGL against lavapipe's Vulkan) measures one
// cause, not in Render/Gpu: llvmpipe's GL fuses the interpolated fog distance into fogEnd - distance (0x416FFFFF
// against SDL GPU's 0x41700000), 99 px by 1 level in FogAndTextureAdd. A backend bug (blend, texture, viewport, depth)
// shows far above one level. ADR 0034 has the measurements.
inline constexpr PictureDifference ParityTolerance{.differingPixels = std::numeric_limits<std::size_t>::max(),
                                                   .largestChannelDifference = 1};
} // namespace Client::Tests
