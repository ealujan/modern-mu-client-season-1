#pragma once

#include "Core/Expected.h"

#include <SDL3/SDL_gpu.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// Passes of one triangle over a whole target (Shaders/Fullscreen.vert.hlsl): FSR's and the scene effects'.
namespace Client::Render::Gpu
{
// How a full-screen pass meets what its target holds.
enum class FullscreenBlend : std::uint8_t
{
    Replace,
    Add,
};

// Null, with SDL's error set, when SDL cannot make it.
[[nodiscard]] SDL_GPUGraphicsPipeline* CreateFullscreenPipeline(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                                                                SDL_GPUShader* vertex, SDL_GPUShader* fragment,
                                                                FullscreenBlend blend = FullscreenBlend::Replace);
[[nodiscard]] SDL_GPUSampler* CreateClampedSampler(SDL_GPUDevice* device, SDL_GPUFilter filter);

struct FullscreenPass
{
    std::string_view name;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    // The fragment program's textures, from its first slot.
    std::span<const SDL_GPUTextureSamplerBinding> images;
    // Its uniform block; empty for a program without one.
    std::span<const std::byte> constants;
    FullscreenBlend blend = FullscreenBlend::Replace;
};

// The error names the pass and SDL's reason.
Core::Expected<void, std::string> DrawFullscreen(SDL_GPUCommandBuffer* commands, const FullscreenPass& pass,
                                                 SDL_GPUTexture* target);
} // namespace Client::Render::Gpu
