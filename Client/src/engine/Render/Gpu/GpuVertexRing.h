#pragma once

#include "Core/Expected.h"
#include "GpuApi.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::Render::Gpu
{
// The largest upload whose power of two still fits SDL's 32-bit buffer sizes.
inline constexpr std::size_t LargestRingBytes = std::size_t{1} << 31;

// What a GpuVertexRing carries: its buffer's usage (vertices, or rows a vertex shader reads as a storage buffer), what
// its errors call the bytes, and the most bytes an upload may have (never more than LargestRingBytes).
struct GpuRingOptions
{
    SDL_GPUBufferUsageFlags usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    std::string_view contents = "vértices";
    std::size_t largestBytes = LargestRingBytes;
};

// One kind of a frame's vertices (or another array a draw reads) on their way to the GPU: each Upload writes them into
// the next of three transfer buffers, in turn, and copies them to the start of one buffer. A buffer too small for an
// upload is made again at the next power of two, so each ends up sized to the largest frame seen; none shrinks.
// What keeps a buffer from being overwritten while a submitted command buffer still reads it: the transfer buffer is
// mapped with SDL's cycle on and the copy into the vertex buffer cycles too, so SDL puts a fresh buffer behind the same
// handle whenever the old one is still in flight (the three in turn make that rare for the transfer buffers). A buffer
// made again releases the old one, which SDL frees only once no command buffer uses it.
class GPU_API GpuVertexRing
{
public:
    // The device outlives it.
    explicit GpuVertexRing(SDL_GPUDevice* device, const GpuRingOptions& options = {});
    GpuVertexRing(const GpuVertexRing&) = delete;
    GpuVertexRing& operator=(const GpuVertexRing&) = delete;
    GpuVertexRing(GpuVertexRing&&) = delete;
    GpuVertexRing& operator=(GpuVertexRing&&) = delete;
    ~GpuVertexRing();

    // Records the copy of `bytes` in `pass`: the draws recorded after the pass, in the same command buffer, read them
    // through the binding. No bytes record nothing and give a binding without a buffer. The error names the step that
    // failed and SDL's reason.
    Core::Expected<SDL_GPUBufferBinding, std::string> Upload(SDL_GPUCopyPass* pass, std::span<const std::byte> bytes);
    // Grows, ahead of it, what the next Upload of `bytes` bytes writes to, so that its failure is known before the
    // upload: more bytes than the options allow, or a buffer SDL does not make.
    Core::Expected<void, std::string> Reserve(std::size_t bytes);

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
    [[nodiscard]] std::string Failure(const char* step, std::uint32_t bytes) const;

    SDL_GPUDevice* m_device;
    GpuRingOptions m_options;
    std::array<TransferBuffer, TransferBufferCount> m_transfers;
    std::size_t m_next = 0;
    SDL_GPUBuffer* m_vertices = nullptr;
    std::uint32_t m_vertexBytes = 0;
};
} // namespace Client::Render::Gpu
