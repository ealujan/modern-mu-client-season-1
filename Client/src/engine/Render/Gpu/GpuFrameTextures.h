#pragma once

#include "Core/PixelSize.h"

#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>

#include <string>

// The textures a frame draws into, as GpuFrameTarget and its parts make them, and how their errors read.
namespace Client::Render::Gpu
{
class GpuDevice;

// The frame's color, and FSR's targets: what the blit and the screen reader read.
inline constexpr SDL_GPUTextureFormat ColorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
// glClear's depth: GL's default glClearDepth.
inline constexpr float FarDepth = 1.0f;
inline constexpr float OpaqueAlpha = 1.0f;

// OpenGL's window asks for 24 bits of depth (Platform::Sdl::GlDepthBits), and nearly coplanar surfaces resolve alike
// only at the same precision (the parity test pins it). So the frame takes 24 bits where the device can use them as a
// depth target, else 32-bit float.
[[nodiscard]] SDL_GPUTextureFormat DepthFormatOf(const GpuDevice& device);

// The color texture, made to clear to `background` at alpha 1: what a pass clears it to. Null when SDL cannot make it.
[[nodiscard]] SDL_GPUTexture* CreateColorTarget(SDL_GPUDevice* device, Core::PixelSize area,
                                                const glm::vec3& background);
// The depth texture, made to clear to the far plane: what a pass clears it to. Null when SDL cannot make it.
[[nodiscard]] SDL_GPUTexture* CreateDepthTarget(SDL_GPUDevice* device, Core::PixelSize area,
                                                SDL_GPUTextureFormat format);

// "no se pudo <step> en SDL GPU: <SDL's error>".
[[nodiscard]] std::string SdlFailure(const char* step);
} // namespace Client::Render::Gpu
