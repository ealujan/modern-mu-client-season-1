#include "Render/Gpu/GpuVertexRing.h"

#include "Core/Expected.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <string>

namespace Client::Render::Gpu
{
namespace
{
// SDL's cycle: while a submitted command buffer still uses the buffer, the write goes to a fresh one behind the handle.
constexpr bool CycleWhileInFlight = true;
} // namespace

GpuVertexRing::GpuVertexRing(SDL_GPUDevice* device, const GpuRingOptions& options)
    : m_device(device), m_options(options)
{
}

GpuVertexRing::~GpuVertexRing()
{
    for (const TransferBuffer& transfer : m_transfers)
    {
        if (transfer.buffer != nullptr)
        {
            SDL_ReleaseGPUTransferBuffer(m_device, transfer.buffer);
        }
    }
    if (m_vertices != nullptr)
    {
        SDL_ReleaseGPUBuffer(m_device, m_vertices);
    }
}

Core::Expected<void, std::string> GpuVertexRing::FitTransferBuffer(TransferBuffer& transfer, std::uint32_t bytes)
{
    if (transfer.buffer != nullptr && transfer.bytes >= bytes)
    {
        return {};
    }
    if (transfer.buffer != nullptr)
    {
        SDL_ReleaseGPUTransferBuffer(m_device, transfer.buffer);
    }
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = std::bit_ceil(bytes);
    transfer.buffer = SDL_CreateGPUTransferBuffer(m_device, &info);
    transfer.bytes = transfer.buffer != nullptr ? info.size : 0;
    if (transfer.buffer == nullptr)
    {
        return Core::Unexpected(Failure("crear el buffer de subida", info.size));
    }
    return {};
}

Core::Expected<void, std::string> GpuVertexRing::FitVertexBuffer(std::uint32_t bytes)
{
    if (m_vertices != nullptr && m_vertexBytes >= bytes)
    {
        return {};
    }
    if (m_vertices != nullptr)
    {
        SDL_ReleaseGPUBuffer(m_device, m_vertices);
    }
    SDL_GPUBufferCreateInfo info{};
    info.usage = m_options.usage;
    info.size = std::bit_ceil(bytes);
    m_vertices = SDL_CreateGPUBuffer(m_device, &info);
    m_vertexBytes = m_vertices != nullptr ? info.size : 0;
    if (m_vertices == nullptr)
    {
        return Core::Unexpected(Failure("crear el buffer", info.size));
    }
    return {};
}

std::string GpuVertexRing::Failure(const char* step, std::uint32_t bytes) const
{
    return std::format("no se pudo {} de {} ({} bytes): {}", step, m_options.contents, bytes, SDL_GetError());
}

Core::Expected<void, std::string> GpuVertexRing::Reserve(std::size_t bytes)
{
    const std::size_t largest = std::min(m_options.largestBytes, LargestRingBytes);
    if (bytes > largest)
    {
        return Core::Unexpected(std::format("{} bytes de {} no entran en un buffer de SDL GPU de hasta {} bytes", bytes,
                                            m_options.contents, largest));
    }
    if (bytes == 0)
    {
        return {};
    }
    const auto size = static_cast<std::uint32_t>(bytes);
    if (auto fitted = FitTransferBuffer(m_transfers[m_next], size); !fitted.HasValue())
    {
        return Core::Unexpected(fitted.Error());
    }
    return FitVertexBuffer(size);
}

Core::Expected<SDL_GPUBufferBinding, std::string> GpuVertexRing::Upload(SDL_GPUCopyPass* pass,
                                                                        std::span<const std::byte> bytes)
{
    if (bytes.empty())
    {
        return SDL_GPUBufferBinding{};
    }
    if (auto reserved = Reserve(bytes.size()); !reserved.HasValue())
    {
        return Core::Unexpected(reserved.Error());
    }
    const auto size = static_cast<std::uint32_t>(bytes.size());
    TransferBuffer& transfer = m_transfers[m_next];
    m_next = (m_next + 1) % m_transfers.size();
    void* mapped = SDL_MapGPUTransferBuffer(m_device, transfer.buffer, CycleWhileInFlight);
    if (mapped == nullptr)
    {
        return Core::Unexpected(Failure("mapear el buffer de subida", size));
    }
    std::memcpy(mapped, bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(m_device, transfer.buffer);
    const SDL_GPUTransferBufferLocation source{.transfer_buffer = transfer.buffer, .offset = 0};
    const SDL_GPUBufferRegion target{.buffer = m_vertices, .offset = 0, .size = size};
    SDL_UploadToGPUBuffer(pass, &source, &target, CycleWhileInFlight);
    return SDL_GPUBufferBinding{.buffer = m_vertices, .offset = 0};
}
} // namespace Client::Render::Gpu
