#include "Render/Gpu/GpuTextureTable.h"

#include "Core/Expected.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Diagnostics/Profiler.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/TextureSlot.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
using Data::Textures::Filter;
using Data::Textures::PixelFormat;
using Data::Textures::Sampling;
using Data::Textures::Wrap;

// 16 MiB: the largest texture (512 × 512 RGBA) is 1 MiB, so a staging buffer holds at least 16 before it is sent.
constexpr std::uint32_t StagingBytes = 16U * 1024U * 1024U;
// Direct3D 12 copies rows of 256 bytes and textures placed on 512 (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT and
// D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT); SDL's D3D12 backend copies any other pitch through a temporary buffer.
constexpr std::uint32_t RowAlignment = 256;
constexpr std::uint32_t PlacementAlignment = 512;
constexpr std::uint32_t RgbaBytes = 4;

constexpr std::uint32_t AlignUp(std::uint32_t value, std::uint32_t alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}

std::size_t SamplerIndex(Sampling sampling)
{
    return (sampling.filter == Filter::Linear ? 2U : 0U) + (sampling.wrap == Wrap::Repeat ? 1U : 0U);
}

SDL_GPUSampler* CreateSampler(SDL_GPUDevice* device, Sampling sampling)
{
    const SDL_GPUFilter filter = sampling.filter == Filter::Linear ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
    const SDL_GPUSamplerAddressMode address =
        sampling.wrap == Wrap::Repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = filter;
    info.mag_filter = filter;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = address;
    info.address_mode_v = address;
    info.address_mode_w = address;
    info.min_lod = 0.0f;
    info.max_lod = 0.0f;
    return SDL_CreateGPUSampler(device, &info);
}

// Writes the texture's rows at `at`, `pitch` bytes apart, as RGBA.
void CopyRows(const Data::Textures::Texture& texture, std::uint8_t* at, std::uint32_t pitch)
{
    const auto width = static_cast<std::size_t>(texture.textureWidth);
    const auto height = static_cast<std::size_t>(texture.textureHeight);
    const std::size_t sourceBytes = Data::Textures::BytesPerPixel(texture.format);
    for (std::size_t row = 0; row < height; ++row)
    {
        const std::uint8_t* source = texture.pixels.data() + row * width * sourceBytes;
        std::uint8_t* target = at + row * pitch;
        if (texture.format == PixelFormat::Rgba)
        {
            std::memcpy(target, source, width * RgbaBytes);
            continue;
        }
        for (std::size_t column = 0; column < width; ++column)
        {
            target[column * RgbaBytes] = source[column * sourceBytes];
            target[column * RgbaBytes + 1] = source[column * sourceBytes + 1];
            target[column * RgbaBytes + 2] = source[column * sourceBytes + 2];
            target[column * RgbaBytes + 3] = 0xff;
        }
    }
}
} // namespace

GpuTexture::GpuTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, SDL_GPUSampler* sampler)
    : m_device(device), m_texture(texture), m_sampler(sampler)
{
}

GpuTexture::GpuTexture(GpuTexture&& other) noexcept
    : m_device(other.m_device), m_texture(std::exchange(other.m_texture, nullptr)), m_sampler(other.m_sampler)
{
}

GpuTexture& GpuTexture::operator=(GpuTexture&& other) noexcept
{
    if (this != &other)
    {
        if (m_texture != nullptr)
            SDL_ReleaseGPUTexture(m_device, m_texture);
        m_device = other.m_device;
        m_texture = std::exchange(other.m_texture, nullptr);
        m_sampler = other.m_sampler;
    }
    return *this;
}

GpuTexture::~GpuTexture()
{
    if (m_texture != nullptr)
        SDL_ReleaseGPUTexture(m_device, m_texture);
}

SDL_GPUTextureSamplerBinding GpuTexture::Binding() const
{
    return SDL_GPUTextureSamplerBinding{.texture = m_texture, .sampler = m_sampler};
}

GpuTextureTable::GpuTextureTable(GpuDevice& device, std::array<SDL_GPUSampler*, 4> samplers,
                                 SDL_GPUTransferBuffer* staging)
    : m_device(device), m_samplers(samplers), m_staging(staging), m_slots(TextureSlotCount)
{
}

Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> GpuTextureTable::Create(GpuDevice& device)
{
    SDL_GPUDevice* gpu = device.Device();
    std::array<SDL_GPUSampler*, 4> samplers{};
    for (const Filter filter : {Filter::Nearest, Filter::Linear})
    {
        for (const Wrap wrap : {Wrap::Clamp, Wrap::Repeat})
        {
            const Sampling sampling{.filter = filter, .wrap = wrap};
            samplers[SamplerIndex(sampling)] = CreateSampler(gpu, sampling);
            if (samplers[SamplerIndex(sampling)] == nullptr)
                return Core::Unexpected(std::string("no se pudo crear un sampler de SDL GPU: ") + SDL_GetError());
        }
    }
    SDL_GPUTransferBufferCreateInfo stagingInfo{};
    stagingInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    stagingInfo.size = StagingBytes;
    SDL_GPUTransferBuffer* staging = SDL_CreateGPUTransferBuffer(gpu, &stagingInfo);
    if (staging == nullptr)
        return Core::Unexpected(std::string("no se pudo crear el buffer de subida de texturas: ") + SDL_GetError());
    std::unique_ptr<GpuTextureTable> table(new GpuTextureTable(device, samplers, staging));
    Data::Textures::Texture white{.width = 1,
                                  .height = 1,
                                  .textureWidth = 1,
                                  .textureHeight = 1,
                                  .format = PixelFormat::Rgba,
                                  .pixels = {0xff, 0xff, 0xff, 0xff}};
    auto uploaded = table->Upload(white, Sampling{});
    if (!uploaded.HasValue())
        return Core::Unexpected(uploaded.Error());
    table->m_white.emplace(std::move(uploaded).Value());
    if (auto sent = table->Submit(); !sent.HasValue())
        return Core::Unexpected(sent.Error());
    return table;
}

GpuTextureTable::~GpuTextureTable()
{
    m_slots.clear();
    m_white.reset();
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_ReleaseGPUTransferBuffer(gpu, m_staging);
    for (SDL_GPUSampler* sampler : m_samplers)
        SDL_ReleaseGPUSampler(gpu, sampler);
}

Core::Expected<void, std::string> GpuTextureTable::Load(std::span<const Data::Textures::LoadedTexture> textures)
{
    MU_PROFILE_ZONE("GpuTextureTable::Load");
    for (const Data::Textures::LoadedTexture& texture : textures)
    {
        if (texture.slot >= m_slots.size())
            return Core::Unexpected(
                std::format("el slot {:#x} no está en la tabla, que tiene {}", texture.slot, TextureSlotCount));
        auto uploaded = Upload(texture.texture, texture.sampling);
        if (!uploaded.HasValue())
            return Core::Unexpected(
                std::format("no se subió la textura del slot {:#x}: {}", texture.slot, uploaded.Error()));
        Retire(m_slots[texture.slot]);
        m_slots[texture.slot].emplace(std::move(uploaded).Value());
    }
    return Submit();
}

void GpuTextureTable::Release(TextureSlot slot)
{
    if (slot.value < m_slots.size())
        Retire(m_slots[slot.value]);
}

void GpuTextureTable::Retire(std::optional<GpuTexture>& slot)
{
    if (slot.has_value() && m_mapped != nullptr)
        m_retired.push_back(std::move(*slot));
    slot.reset();
}

const GpuTexture* GpuTextureTable::Find(TextureSlot slot) const
{
    if (slot.value >= m_slots.size() || !m_slots[slot.value].has_value())
        return nullptr;
    return &*m_slots[slot.value];
}

const GpuTexture& GpuTextureTable::White() const
{
    return *m_white;
}

SDL_GPUSampler* GpuTextureTable::SamplerFor(Sampling sampling) const
{
    return m_samplers[SamplerIndex(sampling)];
}

Core::Expected<GpuTexture, std::string> GpuTextureTable::Upload(const Data::Textures::Texture& texture,
                                                                Sampling sampling)
{
    const auto width = static_cast<std::uint32_t>(texture.textureWidth);
    const auto height = static_cast<std::uint32_t>(texture.textureHeight);
    const std::size_t expected =
        static_cast<std::size_t>(width) * height * Data::Textures::BytesPerPixel(texture.format);
    if (width == 0 || height == 0 || texture.pixels.size() < expected)
        return Core::Unexpected(
            std::format("una textura de {} × {} con {} bytes no se puede subir", width, height, texture.pixels.size()));
    const std::uint32_t pitch = AlignUp(width * RgbaBytes, RowAlignment);
    const std::uint32_t bytes = pitch * height;
    if (AlignUp(m_stagingUsed, PlacementAlignment) + bytes > StagingBytes)
    {
        if (auto sent = Submit(); !sent.HasValue())
            return Core::Unexpected(sent.Error());
    }
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* created = SDL_CreateGPUTexture(gpu, &info);
    if (created == nullptr)
        return Core::Unexpected(std::string("SDL GPU no creó la textura: ") + SDL_GetError());
    GpuTexture owned(gpu, created, SamplerFor(sampling));
    if (m_mapped == nullptr)
    {
        // A new batch: cycling gives a fresh buffer if the last batch's copy is still in flight.
        m_mapped = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(gpu, m_staging, true));
        m_stagingUsed = 0;
        if (m_mapped == nullptr)
            return Core::Unexpected(std::string("no se pudo mapear el buffer de subida: ") + SDL_GetError());
    }
    const std::uint32_t offset = AlignUp(m_stagingUsed, PlacementAlignment);
    CopyRows(texture, m_mapped + offset, pitch);
    m_stagingUsed = offset + bytes;
    m_pending.push_back(PendingUpload{
        .texture = created, .offset = offset, .pixelsPerRow = pitch / RgbaBytes, .width = width, .height = height});
    return owned;
}

Core::Expected<void, std::string> GpuTextureTable::Submit()
{
    if (m_mapped == nullptr)
        return {};
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_UnmapGPUTransferBuffer(gpu, m_staging);
    m_mapped = nullptr;
    const std::vector<PendingUpload> pending = std::exchange(m_pending, {});
    // Released only after the copies are recorded: the command buffer then keeps them alive until the GPU is done.
    const std::vector<GpuTexture> retired = std::exchange(m_retired, {});
    if (pending.empty())
        return {};
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(gpu);
    if (commands == nullptr)
        return Core::Unexpected(std::string("SDL GPU no dio un command buffer para las texturas: ") + SDL_GetError());
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    for (const PendingUpload& upload : pending)
    {
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = m_staging;
        source.offset = upload.offset;
        source.pixels_per_row = upload.pixelsPerRow;
        source.rows_per_layer = upload.height;
        SDL_GPUTextureRegion target{};
        target.texture = upload.texture;
        target.w = upload.width;
        target.h = upload.height;
        target.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &target, false);
    }
    SDL_EndGPUCopyPass(copy);
    if (!SDL_SubmitGPUCommandBuffer(commands))
        return Core::Unexpected(std::string("SDL GPU no mandó las texturas: ") + SDL_GetError());
    return {};
}
} // namespace Client::Render::Gpu
