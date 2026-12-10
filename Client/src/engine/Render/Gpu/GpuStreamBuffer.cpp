#include "Render/Gpu/GpuStreamBuffer.h"

#include "Core/Expected.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>

namespace Client::Render::Gpu
{
namespace
{
constexpr std::uint32_t FirstCapacity = 4U * 1024U * 1024U;
constexpr std::uint32_t UploadAlignment = 256;

constexpr std::uint32_t AlignUp(std::uint32_t value, std::uint32_t alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}
} // namespace

GpuStreamBuffer::GpuStreamBuffer(SDL_GPUDevice* device) : m_device(device) {}

GpuStreamBuffer::~GpuStreamBuffer()
{
    if (m_buffer != nullptr)
        SDL_ReleaseGPUBuffer(m_device, m_buffer);
    if (m_staging != nullptr)
        SDL_ReleaseGPUTransferBuffer(m_device, m_staging);
}

void GpuStreamBuffer::StartFrame()
{
    m_used = 0;
    m_cycle = true;
}

Core::Expected<void, std::string> GpuStreamBuffer::Grow(std::uint32_t needed)
{
    const std::uint32_t capacity = std::max({FirstCapacity, m_capacity * 2, needed});
    if (m_buffer != nullptr)
        SDL_ReleaseGPUBuffer(m_device, m_buffer);
    if (m_staging != nullptr)
        SDL_ReleaseGPUTransferBuffer(m_device, m_staging);
    SDL_GPUBufferCreateInfo bufferInfo{};
    bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bufferInfo.size = capacity;
    m_buffer = SDL_CreateGPUBuffer(m_device, &bufferInfo);
    SDL_GPUTransferBufferCreateInfo stagingInfo{};
    stagingInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    stagingInfo.size = capacity;
    m_staging = SDL_CreateGPUTransferBuffer(m_device, &stagingInfo);
    if (m_buffer == nullptr || m_staging == nullptr)
    {
        m_capacity = 0;
        return Core::Unexpected(std::string("no se pudo crear el buffer de vértices: ") + SDL_GetError());
    }
    m_capacity = capacity;
    m_used = 0;
    m_cycle = true;
    return {};
}

Core::Expected<SDL_GPUBufferBinding, std::string> GpuStreamBuffer::Upload(SDL_GPUCommandBuffer* commands,
                                                                          std::span<const std::byte> bytes)
{
    const auto size = static_cast<std::uint32_t>(bytes.size());
    if (m_buffer == nullptr || m_used + size > m_capacity)
    {
        if (auto grown = Grow(m_used + size); !grown.HasValue())
            return Core::Unexpected(grown.Error());
    }
    void* mapped = SDL_MapGPUTransferBuffer(m_device, m_staging, m_cycle);
    if (mapped == nullptr)
        return Core::Unexpected(std::string("no se pudo mapear el buffer de vértices: ") + SDL_GetError());
    std::memcpy(static_cast<std::byte*>(mapped) + m_used, bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(m_device, m_staging);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTransferBufferLocation source{.transfer_buffer = m_staging, .offset = m_used};
    const SDL_GPUBufferRegion target{.buffer = m_buffer, .offset = m_used, .size = size};
    SDL_UploadToGPUBuffer(copy, &source, &target, m_cycle);
    SDL_EndGPUCopyPass(copy);
    m_cycle = false;
    const SDL_GPUBufferBinding binding{.buffer = m_buffer, .offset = m_used};
    m_used = AlignUp(m_used + size, UploadAlignment);
    return binding;
}
} // namespace Client::Render::Gpu
