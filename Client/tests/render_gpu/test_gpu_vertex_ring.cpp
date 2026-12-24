#include "Render/Gpu/GpuVertexRing.h"

#include "Core/Expected.h"
#include "Render/Gpu/GpuDevice.h"
#include "support/GpuTestContext.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

// GpuVertexRing on a real device: what an upload leaves in the buffer the draws read, as the ring grows.
namespace Client::Render::Gpu
{
namespace
{
constexpr std::size_t SmallUpload = 1000;
constexpr std::size_t ItsPowerOfTwo = 1024;
constexpr std::size_t LargeUpload = 5000;
constexpr std::size_t MiddleUpload = 3000;
constexpr std::size_t Most = 4096;

// `count` bytes that differ from one upload to the next (`seed`) and along the upload.
std::vector<std::byte> Pattern(std::size_t count, std::uint8_t seed)
{
    std::vector<std::byte> bytes(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        bytes[index] = static_cast<std::byte>((index * 7U + seed) & 0xffU);
    }
    return bytes;
}

class GpuVertexRingTest : public Tests::GpuWindowTest
{
protected:
    void SetUp() override
    {
        GpuWindowTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        GpuDeviceOptions options;
        options.validation = true;
        m_device = OpenDevice(options);
    }

    void TearDown() override
    {
        m_device.reset();
        GpuWindowTest::TearDown();
    }

    // Uploads `bytes` through `ring` and reads back what the binding's buffer holds, in one command buffer.
    std::vector<std::byte> UploadAndReadBack(GpuVertexRing& ring, std::span<const std::byte> bytes,
                                             SDL_GPUBufferBinding& binding)
    {
        SDL_GPUDevice* gpu = m_device->Device();
        const auto size = static_cast<std::uint32_t>(bytes.size());
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = size;
        SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(gpu, &info);
        EXPECT_NE(download, nullptr) << SDL_GetError();
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(gpu);
        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
        Core::Expected<SDL_GPUBufferBinding, std::string> uploaded = ring.Upload(pass, bytes);
        EXPECT_TRUE(uploaded.HasValue()) << (uploaded.HasValue() ? "" : uploaded.Error());
        if (uploaded.HasValue())
        {
            binding = uploaded.Value();
            const SDL_GPUBufferRegion source{.buffer = binding.buffer, .offset = 0, .size = size};
            const SDL_GPUTransferBufferLocation target{.transfer_buffer = download, .offset = 0};
            SDL_DownloadFromGPUBuffer(pass, &source, &target);
        }
        SDL_EndGPUCopyPass(pass);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        EXPECT_TRUE(SDL_WaitForGPUFences(gpu, true, &fence, 1)) << SDL_GetError();
        SDL_ReleaseGPUFence(gpu, fence);
        std::vector<std::byte> read(bytes.size());
        const void* mapped = SDL_MapGPUTransferBuffer(gpu, download, false);
        EXPECT_NE(mapped, nullptr) << SDL_GetError();
        if (mapped != nullptr)
        {
            std::memcpy(read.data(), mapped, read.size());
            SDL_UnmapGPUTransferBuffer(gpu, download);
        }
        SDL_ReleaseGPUTransferBuffer(gpu, download);
        return read;
    }

    std::unique_ptr<GpuDevice> m_device;
};
} // namespace

TEST_F(GpuVertexRingTest, NoBytesGiveNoBuffer)
{
    GpuVertexRing ring(m_device->Device());

    const Core::Expected<SDL_GPUBufferBinding, std::string> binding = ring.Upload(nullptr, {});

    ASSERT_TRUE(binding.HasValue()) << binding.Error();
    EXPECT_EQ(binding.Value().buffer, nullptr);
}

TEST_F(GpuVertexRingTest, RefusesMoreThanItsMost)
{
    GpuVertexRing ring(m_device->Device(), GpuRingOptions{.largestBytes = Most});

    const Core::Expected<void, std::string> reserved = ring.Reserve(Most + 1);

    ASSERT_FALSE(reserved.HasValue());
    EXPECT_EQ(reserved.Error(), "4097 bytes de vértices no entran en un buffer de SDL GPU de hasta 4096 bytes");
}

// Each upload reaches the buffer whole: the first, one that makes the buffer grow, and a smaller one after it.
TEST_F(GpuVertexRingTest, CarriesEachUploadAsItGrows)
{
    GpuVertexRing ring(m_device->Device());
    SDL_GPUBufferBinding binding{};

    for (const std::vector<std::byte>& bytes :
         {Pattern(SmallUpload, 1), Pattern(LargeUpload, 2), Pattern(MiddleUpload, 3)})
    {
        EXPECT_EQ(UploadAndReadBack(ring, bytes, binding), bytes) << bytes.size() << " bytes";
    }
}

// A buffer made for 1,000 bytes has 1,024: an upload of 1,024 keeps it.
TEST_F(GpuVertexRingTest, SizesItsBufferToThePowerOfTwo)
{
    GpuVertexRing ring(m_device->Device());
    SDL_GPUBufferBinding first{};
    SDL_GPUBufferBinding second{};

    (void)UploadAndReadBack(ring, Pattern(SmallUpload, 1), first);
    const std::vector<std::byte> bytes = Pattern(ItsPowerOfTwo, 2);
    EXPECT_EQ(UploadAndReadBack(ring, bytes, second), bytes);

    EXPECT_EQ(second.buffer, first.buffer);
}
} // namespace Client::Render::Gpu
