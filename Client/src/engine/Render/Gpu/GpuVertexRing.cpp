#include "Render/Gpu/GpuVertexRing.h"

#include "Core/Expected.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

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
// The largest upload whose power of two still fits SDL's 32-bit buffer sizes.
constexpr std::size_t LargestUpload = std::size_t{1} << 31;
// SDL's cycle: while a submitted command buffer still uses the buffer, the write goes to a fresh one behind the handle.
constexpr bool CycleWhileInFlight = true;

std::string SdlFailure(const char* step, std::uint32_t bytes)
{
    return std::format("no se pudo {} de vértices ({} bytes): {}", step, bytes, SDL_GetError());
}
} // namespace

GpuVertexRing::GpuVertexRing(SDL_GPUDevice* device) : m_device(device) {}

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
        return Core::Unexpected(SdlFailure("crear el buffer de subida", info.size));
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
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = std::bit_ceil(bytes);
    m_vertices = SDL_CreateGPUBuffer(m_device, &info);
    m_vertexBytes = m_vertices != nullptr ? info.size : 0;
    if (m_vertices == nullptr)
    {
        return Core::Unexpected(SdlFailure("crear el buffer", info.size));
    }
    return {};
}

Core::Expected<SDL_GPUBufferBinding, std::string> GpuVertexRing::Upload(SDL_GPUCopyPass* pass,
                                                                        std::span<const std::byte> bytes)
{
    if (bytes.empty())
    {
        return SDL_GPUBufferBinding{};
    }
    if (bytes.size() > LargestUpload)
    {
        return Core::Unexpected(std::format("{} bytes de vértices no entran en un buffer de SDL GPU", bytes.size()));
    }
    const auto size = static_cast<std::uint32_t>(bytes.size());
    TransferBuffer& transfer = m_transfers[m_next];
    m_next = (m_next + 1) % m_transfers.size();
    if (auto fitted = FitTransferBuffer(transfer, size); !fitted.HasValue())
    {
        return Core::Unexpected(fitted.Error());
    }
    if (auto fitted = FitVertexBuffer(size); !fitted.HasValue())
    {
        return Core::Unexpected(fitted.Error());
    }
    void* mapped = SDL_MapGPUTransferBuffer(m_device, transfer.buffer, CycleWhileInFlight);
    if (mapped == nullptr)
    {
        return Core::Unexpected(SdlFailure("mapear el buffer de subida", size));
    }
    std::memcpy(mapped, bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(m_device, transfer.buffer);
    const SDL_GPUTransferBufferLocation source{.transfer_buffer = transfer.buffer, .offset = 0};
    const SDL_GPUBufferRegion target{.buffer = m_vertices, .offset = 0, .size = size};
    SDL_UploadToGPUBuffer(pass, &source, &target, CycleWhileInFlight);
    return SDL_GPUBufferBinding{.buffer = m_vertices, .offset = 0};
}
} // namespace Client::Render::Gpu
