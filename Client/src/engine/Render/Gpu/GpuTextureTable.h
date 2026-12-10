#pragma once

#include "Core/Expected.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "GpuApi.h"
#include "Render/ITextureStore.h"
#include "Render/TextureSlot.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Client::Render::Gpu
{
class GpuDevice;

// A texture on the GPU and the shared sampler its Sampling picks. Owns the texture: SDL frees it once no command buffer
// in flight uses it.
class GPU_API GpuTexture
{
public:
    GpuTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, SDL_GPUSampler* sampler);
    GpuTexture(const GpuTexture&) = delete;
    GpuTexture& operator=(const GpuTexture&) = delete;
    GpuTexture(GpuTexture&& other) noexcept;
    GpuTexture& operator=(GpuTexture&& other) noexcept;
    ~GpuTexture();

    [[nodiscard]] SDL_GPUTextureSamplerBinding Binding() const;

private:
    SDL_GPUDevice* m_device;
    SDL_GPUTexture* m_texture;
    SDL_GPUSampler* m_sampler;
};

// Render/Gl/TextureTable's slots for SDL GPU. Each Load uploads its textures through one staging buffer, many at a time
// in one copy pass, with rows of 256 bytes (Direct3D 12's pitch); an OZJ's RGB goes up as RGBA, since SDL GPU has no
// three-byte format. Four samplers (nearest or linear, clamped or repeated) are shared by every texture.
class GPU_API GpuTextureTable final : public Render::ITextureStore
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> Create(GpuDevice& device);

    GpuTextureTable(const GpuTextureTable&) = delete;
    GpuTextureTable& operator=(const GpuTextureTable&) = delete;
    GpuTextureTable(GpuTextureTable&&) = delete;
    GpuTextureTable& operator=(GpuTextureTable&&) = delete;
    ~GpuTextureTable() override;

    [[nodiscard]] Core::Expected<void, std::string>
    Load(std::span<const Data::Textures::LoadedTexture> textures) override;
    void Release(TextureSlot slot) override;
    [[nodiscard]] const GpuTexture* Find(TextureSlot slot) const;
    // A white pixel: what an untextured draw binds, since the shaders always declare their sampler.
    [[nodiscard]] const GpuTexture& White() const;

private:
    struct PendingUpload
    {
        SDL_GPUTexture* texture = nullptr;
        std::uint32_t offset = 0;
        std::uint32_t pixelsPerRow = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
    };

    GpuTextureTable(GpuDevice& device, std::array<SDL_GPUSampler*, 4> samplers, SDL_GPUTransferBuffer* staging);
    [[nodiscard]] Core::Expected<GpuTexture, std::string> Upload(const Data::Textures::Texture& texture,
                                                                 Data::Textures::Sampling sampling);
    [[nodiscard]] Core::Expected<void, std::string> Submit();
    [[nodiscard]] SDL_GPUSampler* SamplerFor(Data::Textures::Sampling sampling) const;
    // Empties a slot. SDL frees a texture's handle at once, so one whose copy is still waiting in the batch waits too.
    void Retire(std::optional<GpuTexture>& slot);

    GpuDevice& m_device;
    std::array<SDL_GPUSampler*, 4> m_samplers;
    SDL_GPUTransferBuffer* m_staging;
    std::uint8_t* m_mapped = nullptr;
    std::uint32_t m_stagingUsed = 0;
    std::vector<PendingUpload> m_pending;
    std::vector<GpuTexture> m_retired;
    std::vector<std::optional<GpuTexture>> m_slots;
    std::optional<GpuTexture> m_white;
};
} // namespace Client::Render::Gpu
