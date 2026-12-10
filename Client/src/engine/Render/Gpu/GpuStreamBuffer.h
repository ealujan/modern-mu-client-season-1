#pragma once

#include "Core/Expected.h"

#include <SDL3/SDL_gpu.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace Client::Render::Gpu
{
// The vertices of one kind of batch, uploaded at each flush to the next free part of one GPU buffer. The first upload
// of a frame cycles the buffer and its staging copy (SDL gives fresh ones while the last frame's are in flight); the
// rest of the frame writes past what it already wrote. A flush that does not fit grows both.
class GpuStreamBuffer
{
public:
    explicit GpuStreamBuffer(SDL_GPUDevice* device);
    GpuStreamBuffer(const GpuStreamBuffer&) = delete;
    GpuStreamBuffer& operator=(const GpuStreamBuffer&) = delete;
    GpuStreamBuffer(GpuStreamBuffer&&) = delete;
    GpuStreamBuffer& operator=(GpuStreamBuffer&&) = delete;
    ~GpuStreamBuffer();

    void StartFrame();
    // A copy pass of its own on `commands`, outside any render pass. Gives where the draws read the bytes.
    [[nodiscard]] Core::Expected<SDL_GPUBufferBinding, std::string> Upload(SDL_GPUCommandBuffer* commands,
                                                                           std::span<const std::byte> bytes);

private:
    [[nodiscard]] Core::Expected<void, std::string> Grow(std::uint32_t needed);

    SDL_GPUDevice* m_device;
    SDL_GPUBuffer* m_buffer = nullptr;
    SDL_GPUTransferBuffer* m_staging = nullptr;
    std::uint32_t m_capacity = 0;
    std::uint32_t m_used = 0;
    bool m_cycle = true;
};
} // namespace Client::Render::Gpu
