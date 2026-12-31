#pragma once

#include "Core/Expected.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "GpuApi.h"
#include "Render/ITextureStore.h"
#include "Render/TextureSlot.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Client::Render::Gpu
{
class GpuDevice;

// A texture on the GPU and the shared sampler its Sampling picks. Owns the texture: SDL frees it once no command buffer
// in flight uses it. The sampler belongs to the GpuTextureTable that made it and outlives every texture of the table.
// Null handles are allowed (a CPU-only test builds textures that way) and release nothing.
class GPU_API GpuTexture
{
public:
    // `filtered` is the scene's sampler, over every level; null when the texture has one.
    GpuTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, SDL_GPUSampler* sampler, std::uint32_t width,
               std::uint32_t height, SDL_GPUSampler* filtered = nullptr);
    GpuTexture(const GpuTexture&) = delete;
    GpuTexture& operator=(const GpuTexture&) = delete;
    GpuTexture(GpuTexture&& other) noexcept;
    GpuTexture& operator=(GpuTexture&& other) noexcept;
    ~GpuTexture();

    [[nodiscard]] SDL_GPUTextureSamplerBinding Binding() const;
    // The same with the smaller levels and anisotropy, for the 3D; Binding's when it has none.
    [[nodiscard]] SDL_GPUTextureSamplerBinding FilteredBinding() const;
    [[nodiscard]] bool HasLevels() const;
    [[nodiscard]] std::uint32_t Width() const;
    [[nodiscard]] std::uint32_t Height() const;

private:
    SDL_GPUDevice* m_device;
    SDL_GPUTexture* m_texture;
    SDL_GPUSampler* m_sampler;
    std::uint32_t m_width;
    std::uint32_t m_height;
    SDL_GPUSampler* m_filtered = nullptr;
};

// The most copies that wait in one staging buffer. SDL (3.4.8, Vulkan) gives every command buffer in flight a cache of
// descriptor sets, sends one command buffer for each texture made, and never shrinks a cache that a frame has filled:
// with no limit, the sets of a whole frame are kept once for each texture loaded in the busiest frame.
inline constexpr std::size_t MaxCopiesPerBatch = 8;

// Render/Gl/TextureTable's slots for SDL GPU. Textures go up through three persistent staging buffers of 4 MiB, used
// in turn: the Loads fill one, SendPending (or the Load that finds it full, of bytes or of copies) sends it with a
// fence and moves to the next; a buffer is reused only after its fence signalled. A texture larger than a buffer goes
// up in bands of whole rows. Rows are 256 bytes apart (Direct3D 12's pitch); an OZJ's RGB goes up as RGBA, since SDL
// GPU has no three-byte format. Four samplers (nearest or linear, clamped or repeated) are shared by every texture. A
// slot holds a shared_ptr, so a replaced texture lives while a queued draw still holds it.
class GPU_API GpuTextureTable final : public Render::ITextureStore
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> Create(GpuDevice& device);

    GpuTextureTable(const GpuTextureTable&) = delete;
    GpuTextureTable& operator=(const GpuTextureTable&) = delete;
    GpuTextureTable(GpuTextureTable&&) = delete;
    GpuTextureTable& operator=(GpuTextureTable&&) = delete;
    // Waits for the copies in flight, then frees the buffers and the samplers.
    ~GpuTextureTable() override;

    // Writes the textures' pixels into the staging buffer: they go up with the next SendPending (a staging buffer with
    // no room left, or with MaxCopiesPerBatch copies, goes up before the next one is filled).
    [[nodiscard]] Core::Expected<void, std::string>
    Load(std::span<const Data::Textures::LoadedTexture> textures) override;
    void Release(TextureSlot slot) override;
    // Null for an empty slot.
    [[nodiscard]] std::shared_ptr<const GpuTexture> Find(TextureSlot slot) const;
    // One white pixel: what an untextured draw binds, since the programs always declare their sampler. It went up when
    // the table was made.
    [[nodiscard]] const std::shared_ptr<const GpuTexture>& White() const;
    // The copies waiting in the current staging buffer go up in one command buffer, with one fence; nothing waiting
    // sends nothing. Before a command buffer that draws with the textures: SDL starts each submission's commands before
    // the next one's. The copies are dropped on a failure, which names what failed.
    [[nodiscard]] Core::Expected<void, std::string> SendPending();
    // The command buffers of copies sent so far.
    [[nodiscard]] std::uint64_t Submissions() const;

private:
    // A band of rows waiting in a staging buffer for its copy. Holds the texture, so that releasing its slot before the
    // copy is recorded does not free it.
    struct PendingCopy
    {
        std::shared_ptr<const GpuTexture> texture;
        std::uint32_t offset = 0;
        std::uint32_t pixelsPerRow = 0;
        std::uint32_t firstRow = 0;
        std::uint32_t rows = 0;
    };

    struct StagingSlot
    {
        SDL_GPUTransferBuffer* buffer = nullptr;
        // Of the last copy sent from this buffer; null when none is in flight.
        SDL_GPUFence* fence = nullptr;
        // Non-null while the buffer is being filled.
        std::uint8_t* mapped = nullptr;
        std::uint32_t used = 0;
        std::vector<PendingCopy> pending;
    };

    explicit GpuTextureTable(GpuDevice& device);
    [[nodiscard]] Core::Expected<void, std::string> CreateSamplers();
    [[nodiscard]] Core::Expected<void, std::string> CreateStagingBuffers();
    // Uploads the texture; `what` names it in the errors ("textura del slot 0x7").
    [[nodiscard]] Core::Expected<std::shared_ptr<const GpuTexture>, std::string>
    Upload(const std::string& what, const Data::Textures::Texture& texture, Data::Textures::Sampling sampling);
    [[nodiscard]] Core::Expected<std::shared_ptr<const GpuTexture>, std::string>
    CreateTexture(const std::string& what, const Data::Textures::Texture& texture, Data::Textures::Sampling sampling);
    // A staging slot with room for one more copy of `bytes`: the current one, or the next after sending the current
    // one.
    [[nodiscard]] Core::Expected<StagingSlot*, std::string> Reserve(const std::string& what, std::uint32_t bytes);
    [[nodiscard]] Core::Expected<void, std::string> Open(const std::string& what, StagingSlot& slot);
    // Sends the filled slot and moves to the next.
    [[nodiscard]] Core::Expected<void, std::string> Flush(const std::string& what);
    [[nodiscard]] Core::Expected<void, std::string> Record(const std::string& what, StagingSlot& slot);
    [[nodiscard]] Core::Expected<void, std::string> WaitFor(const std::string& what, StagingSlot& slot);
    void FreeFence(StagingSlot& slot);

    GpuDevice& m_device;
    std::array<SDL_GPUSampler*, 4> m_samplers{};
    // The linear ones over every level, clamped and repeated.
    std::array<SDL_GPUSampler*, 2> m_filteredSamplers{};
    std::array<StagingSlot, 3> m_staging;
    std::size_t m_current = 0;
    std::vector<std::shared_ptr<const GpuTexture>> m_textures;
    std::shared_ptr<const GpuTexture> m_white;
    std::uint64_t m_submissions = 0;
};
} // namespace Client::Render::Gpu
