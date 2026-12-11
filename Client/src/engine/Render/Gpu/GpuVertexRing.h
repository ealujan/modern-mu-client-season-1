#pragma once

#include "Core/Expected.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace Client::Render::Gpu
{
// One kind of a frame's vertices on their way to the GPU: each Upload writes them into the next of three transfer
// buffers, in turn, and copies them to the start of one vertex buffer. A buffer too small for an upload is made again
// at the next power of two, so each ends up sized to the largest frame seen; none shrinks.
// What keeps a buffer from being overwritten while a submitted command buffer still reads it: the transfer buffer is
// mapped with SDL's cycle on and the copy into the vertex buffer cycles too, so SDL puts a fresh buffer behind the same
// handle whenever the old one is still in flight (the three in turn make that rare for the transfer buffers). A buffer
// made again releases the old one, which SDL frees only once no command buffer uses it.
class GpuVertexRing
{
public:
    // The device outlives it.
    explicit GpuVertexRing(SDL_GPUDevice* device);
    GpuVertexRing(const GpuVertexRing&) = delete;
    GpuVertexRing& operator=(const GpuVertexRing&) = delete;
    GpuVertexRing(GpuVertexRing&&) = delete;
    GpuVertexRing& operator=(GpuVertexRing&&) = delete;
    ~GpuVertexRing();

    // Records the copy of `bytes` in `pass`: the draws recorded after the pass, in the same command buffer, read them
    // through the binding. No bytes record nothing and give a binding without a buffer. The error names the step that
    // failed and SDL's reason.
    Core::Expected<SDL_GPUBufferBinding, std::string> Upload(SDL_GPUCopyPass* pass, std::span<const std::byte> bytes);

private:
    // A buffer's turn comes back three uploads later, by when the GPU has usually finished the frame that read it.
    static constexpr std::size_t TransferBufferCount = 3;

    struct TransferBuffer
    {
        SDL_GPUTransferBuffer* buffer = nullptr;
        std::uint32_t bytes = 0;
    };

    Core::Expected<void, std::string> FitTransferBuffer(TransferBuffer& transfer, std::uint32_t bytes);
    Core::Expected<void, std::string> FitVertexBuffer(std::uint32_t bytes);

    SDL_GPUDevice* m_device;
    std::array<TransferBuffer, TransferBufferCount> m_transfers;
    std::size_t m_next = 0;
    SDL_GPUBuffer* m_vertices = nullptr;
    std::uint32_t m_vertexBytes = 0;
};
} // namespace Client::Render::Gpu
