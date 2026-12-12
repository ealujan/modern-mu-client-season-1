#include "Render/Gpu/GpuFrameTextures.h"

#include "Core/PixelSize.h"
#include "Render/Gpu/GpuDevice.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_properties.h>
#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <format>
#include <string>

namespace Client::Render::Gpu
{
namespace
{
// D3D12 warns (and clears slower) when a render target clears to a value other than the one it was created with, and
// SDL gives every target an optimized clear value of 0. The properties are ignored on the other backends.
SDL_GPUTexture* CreateTarget(SDL_GPUDevice* device, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage,
                             Core::PixelSize area, SDL_PropertiesID clearValues)
{
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<std::uint32_t>(area.width);
    info.height = static_cast<std::uint32_t>(area.height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    info.props = clearValues;
    return SDL_CreateGPUTexture(device, &info);
}
} // namespace

SDL_GPUTextureFormat DepthFormatOf(const GpuDevice& device)
{
    const bool d24 = SDL_GPUTextureSupportsFormat(device.Device(), SDL_GPU_TEXTUREFORMAT_D24_UNORM,
                                                  SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    return d24 ? SDL_GPU_TEXTUREFORMAT_D24_UNORM : SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
}

SDL_GPUTexture* CreateColorTarget(SDL_GPUDevice* device, Core::PixelSize area, const glm::vec3& background)
{
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_R_FLOAT, background.x);
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_G_FLOAT, background.y);
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_B_FLOAT, background.z);
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_A_FLOAT, OpaqueAlpha);
    // The color is the blit's source too, which samples it.
    SDL_GPUTexture* texture = CreateTarget(
        device, ColorFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, area, props);
    SDL_DestroyProperties(props);
    return texture;
}

SDL_GPUTexture* CreateDepthTarget(SDL_GPUDevice* device, Core::PixelSize area, SDL_GPUTextureFormat format)
{
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetFloatProperty(props, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_DEPTH_FLOAT, FarDepth);
    SDL_GPUTexture* texture = CreateTarget(device, format, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, area, props);
    SDL_DestroyProperties(props);
    return texture;
}

std::string SdlFailure(const char* step)
{
    return std::format("no se pudo {} en SDL GPU: {}", step, SDL_GetError());
}
} // namespace Client::Render::Gpu
