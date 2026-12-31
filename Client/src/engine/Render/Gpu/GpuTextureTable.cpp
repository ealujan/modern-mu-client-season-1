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

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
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

// 4 MiB: the largest texture the original loads (512 × 512 RGBA) is 1 MiB, so a staging buffer holds four of them.
constexpr std::uint32_t StagingSlotBytes = 4U * 1024U * 1024U;
// Direct3D 12 copies rows of 256 bytes and textures placed on 512 (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT and
// D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT); SDL's D3D12 backend copies any other pitch through a temporary buffer.
constexpr std::uint32_t RowAlignment = 256;
constexpr std::uint32_t PlacementAlignment = 512;
constexpr std::uint32_t RgbaBytes = 4;
// SDL asserts (in debug) on a 2D texture with a side outside 1..16384, SDL_gpu.c's own limit, before any driver
// answers; checked here so that a bad size is an error and not an assertion.
constexpr std::uint32_t MaxTextureSide = 16384;
constexpr std::uint8_t Opaque = 0xff;
// More than the levels of the largest texture.
constexpr float MostLevels = 16.0f;
constexpr float Anisotropy = 8.0f;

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

// The scene's sampler of a linear texture: between its levels, and with more samples along a slanted surface.
SDL_GPUSampler* CreateFilteredSampler(SDL_GPUDevice* device, Wrap wrap)
{
    const SDL_GPUSamplerAddressMode address =
        wrap == Wrap::Repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = SDL_GPU_FILTER_LINEAR;
    info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    info.address_mode_u = address;
    info.address_mode_v = address;
    info.address_mode_w = address;
    info.max_lod = MostLevels;
    info.enable_anisotropy = true;
    info.max_anisotropy = Anisotropy;
    return SDL_CreateGPUSampler(device, &info);
}

// Down to a side of one pixel.
std::uint32_t LevelsOf(std::uint32_t width, std::uint32_t height)
{
    return static_cast<std::uint32_t>(std::bit_width(std::max(width, height)));
}

// Writes `rows` rows of the texture, from `firstRow`, at `at` and `pitch` bytes apart, as RGBA.
void CopyRows(const Data::Textures::Texture& texture, std::uint32_t firstRow, std::uint32_t rows, std::uint8_t* at,
              std::uint32_t pitch)
{
    const auto width = static_cast<std::size_t>(texture.textureWidth);
    const std::size_t sourceBytes = Data::Textures::BytesPerPixel(texture.format);
    for (std::size_t row = 0; row < rows; ++row)
    {
        const std::uint8_t* source = texture.pixels.data() + (firstRow + row) * width * sourceBytes;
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
            target[column * RgbaBytes + 3] = Opaque;
        }
    }
}

// "no se pudo subir la textura del slot 0x7 (tamaño): ..."
std::string Failure(const std::string& what, const char* stage, const std::string& reason)
{
    return std::format("no se pudo subir la {} ({}): {}", what, stage, reason);
}

std::string SdlFailure(const std::string& what, const char* stage)
{
    return Failure(what, stage, SDL_GetError());
}

// Empty if the texture can go up: sides of 1 to MaxTextureSide and the whole buffer's pixels, as GlTexture asks.
std::string CheckTexture(const Data::Textures::Texture& texture)
{
    const int width = texture.textureWidth;
    const int height = texture.textureHeight;
    const auto limit = static_cast<int>(MaxTextureSide);
    if (width < 1 || height < 1 || width > limit || height > limit)
    {
        return std::format("una textura de {} × {} no cabe en 1 a {} por lado", width, height, MaxTextureSide);
    }
    const std::size_t expected = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
                                 Data::Textures::BytesPerPixel(texture.format);
    if (texture.pixels.size() != expected)
    {
        return std::format("el buffer de {} × {} mide {} bytes y la textura trae {}", width, height, expected,
                           texture.pixels.size());
    }
    return {};
}
} // namespace

GpuTexture::GpuTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, SDL_GPUSampler* sampler, std::uint32_t width,
                       std::uint32_t height, SDL_GPUSampler* filtered)
    : m_device(device), m_texture(texture), m_sampler(sampler), m_width(width), m_height(height), m_filtered(filtered)
{
}

GpuTexture::GpuTexture(GpuTexture&& other) noexcept
    : m_device(other.m_device), m_texture(std::exchange(other.m_texture, nullptr)), m_sampler(other.m_sampler),
      m_width(other.m_width), m_height(other.m_height), m_filtered(other.m_filtered)
{
}

GpuTexture& GpuTexture::operator=(GpuTexture&& other) noexcept
{
    if (this != &other)
    {
        if (m_texture != nullptr)
        {
            SDL_ReleaseGPUTexture(m_device, m_texture);
        }
        m_device = other.m_device;
        m_texture = std::exchange(other.m_texture, nullptr);
        m_sampler = other.m_sampler;
        m_width = other.m_width;
        m_height = other.m_height;
        m_filtered = other.m_filtered;
    }
    return *this;
}

GpuTexture::~GpuTexture()
{
    if (m_texture != nullptr)
    {
        SDL_ReleaseGPUTexture(m_device, m_texture);
    }
}

SDL_GPUTextureSamplerBinding GpuTexture::Binding() const
{
    return SDL_GPUTextureSamplerBinding{.texture = m_texture, .sampler = m_sampler};
}

SDL_GPUTextureSamplerBinding GpuTexture::FilteredBinding() const
{
    return SDL_GPUTextureSamplerBinding{.texture = m_texture, .sampler = HasLevels() ? m_filtered : m_sampler};
}

bool GpuTexture::HasLevels() const
{
    return m_filtered != nullptr;
}

std::uint32_t GpuTexture::Width() const
{
    return m_width;
}

std::uint32_t GpuTexture::Height() const
{
    return m_height;
}

GpuTextureTable::GpuTextureTable(GpuDevice& device) : m_device(device), m_textures(TextureSlotCount) {}

Core::Expected<void, std::string> GpuTextureTable::CreateSamplers()
{
    for (const Filter filter : {Filter::Nearest, Filter::Linear})
    {
        for (const Wrap wrap : {Wrap::Clamp, Wrap::Repeat})
        {
            const Sampling sampling{.filter = filter, .wrap = wrap};
            SDL_GPUSampler*& sampler = m_samplers[SamplerIndex(sampling)];
            sampler = CreateSampler(m_device.Device(), sampling);
            if (sampler == nullptr)
            {
                return Core::Unexpected(std::string("no se pudo crear un sampler de SDL GPU: ") + SDL_GetError());
            }
        }
    }
    for (const Wrap wrap : {Wrap::Clamp, Wrap::Repeat})
    {
        SDL_GPUSampler*& sampler = m_filteredSamplers[wrap == Wrap::Repeat ? 1 : 0];
        sampler = CreateFilteredSampler(m_device.Device(), wrap);
        if (sampler == nullptr)
            return Core::Unexpected(std::string("no se pudo crear el sampler de la escena de SDL GPU: ") +
                                    SDL_GetError());
    }
    return {};
}

Core::Expected<void, std::string> GpuTextureTable::CreateStagingBuffers()
{
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = StagingSlotBytes;
    for (std::size_t index = 0; index < m_staging.size(); ++index)
    {
        m_staging[index].buffer = SDL_CreateGPUTransferBuffer(m_device.Device(), &info);
        if (m_staging[index].buffer == nullptr)
        {
            return Core::Unexpected(
                std::format("no se pudo crear el buffer de subida {} de las texturas: {}", index, SDL_GetError()));
        }
    }
    return {};
}

Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> GpuTextureTable::Create(GpuDevice& device)
{
    // A failure below leaves some handles null: the destructor releases only what exists.
    std::unique_ptr<GpuTextureTable> table(new GpuTextureTable(device));
    if (auto samplers = table->CreateSamplers(); !samplers.HasValue())
    {
        return Core::Unexpected(samplers.Error());
    }
    if (auto buffers = table->CreateStagingBuffers(); !buffers.HasValue())
    {
        return Core::Unexpected(buffers.Error());
    }
    const Data::Textures::Texture white{.width = 1,
                                        .height = 1,
                                        .textureWidth = 1,
                                        .textureHeight = 1,
                                        .format = PixelFormat::Rgba,
                                        .pixels = {Opaque, Opaque, Opaque, Opaque}};
    const std::string what = "textura blanca";
    auto uploaded = table->Upload(what, white, Sampling{});
    if (!uploaded.HasValue())
    {
        return Core::Unexpected(uploaded.Error());
    }
    table->m_white = std::move(uploaded).Value();
    if (auto sent = table->Flush(what); !sent.HasValue())
    {
        return Core::Unexpected(sent.Error());
    }
    return table;
}

GpuTextureTable::~GpuTextureTable()
{
    SDL_GPUDevice* gpu = m_device.Device();
    for (StagingSlot& slot : m_staging)
    {
        FreeFence(slot);
    }
    m_textures.clear();
    m_white.reset();
    for (StagingSlot& slot : m_staging)
    {
        if (slot.mapped != nullptr)
        {
            SDL_UnmapGPUTransferBuffer(gpu, slot.buffer);
        }
        if (slot.buffer != nullptr)
        {
            SDL_ReleaseGPUTransferBuffer(gpu, slot.buffer);
        }
    }
    for (SDL_GPUSampler* sampler : m_samplers)
    {
        if (sampler != nullptr)
        {
            SDL_ReleaseGPUSampler(gpu, sampler);
        }
    }
    for (SDL_GPUSampler* sampler : m_filteredSamplers)
        if (sampler != nullptr)
            SDL_ReleaseGPUSampler(gpu, sampler);
}

void GpuTextureTable::FreeFence(StagingSlot& slot)
{
    if (slot.fence == nullptr)
    {
        return;
    }
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_WaitForGPUFences(gpu, true, &slot.fence, 1);
    SDL_ReleaseGPUFence(gpu, slot.fence);
    slot.fence = nullptr;
}

Core::Expected<void, std::string> GpuTextureTable::Load(std::span<const Data::Textures::LoadedTexture> textures)
{
    MU_PROFILE_ZONE("GpuTextureTable::Load");
    Core::Expected<void, std::string> result;
    for (const Data::Textures::LoadedTexture& texture : textures)
    {
        if (texture.slot >= m_textures.size())
        {
            result = Core::Unexpected(
                std::format("el slot {:#x} no está en la tabla, que tiene {}", texture.slot, TextureSlotCount));
            break;
        }
        const std::string what = std::format("textura del slot {:#x}", texture.slot);
        auto uploaded = Upload(what, texture.texture, texture.sampling);
        if (!uploaded.HasValue())
        {
            result = Core::Unexpected(uploaded.Error());
            break;
        }
        m_textures[texture.slot] = std::move(uploaded).Value();
    }
    // The ones before a failure stay, as ITextureStore says: they go up with the next SendPending even then.
    return result;
}

Core::Expected<void, std::string> GpuTextureTable::SendPending()
{
    return Flush("tanda de texturas");
}

std::uint64_t GpuTextureTable::Submissions() const
{
    return m_submissions;
}

void GpuTextureTable::Release(TextureSlot slot)
{
    if (slot.value < m_textures.size())
    {
        m_textures[slot.value].reset();
    }
}

std::shared_ptr<const GpuTexture> GpuTextureTable::Find(TextureSlot slot) const
{
    return slot.value < m_textures.size() ? m_textures[slot.value] : nullptr;
}

const std::shared_ptr<const GpuTexture>& GpuTextureTable::White() const
{
    return m_white;
}

Core::Expected<std::shared_ptr<const GpuTexture>, std::string>
GpuTextureTable::CreateTexture(const std::string& what, const Data::Textures::Texture& texture, Sampling sampling)
{
    if (std::string problem = CheckTexture(texture); !problem.empty())
    {
        return Core::Unexpected(Failure(what, "tamaño", problem));
    }
    const auto width = static_cast<std::uint32_t>(texture.textureWidth);
    const auto height = static_cast<std::uint32_t>(texture.textureHeight);
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    // SDL draws each level from the one before it, so the texture is a target too.
    const std::uint32_t levels = sampling.filter == Filter::Linear ? LevelsOf(width, height) : 1;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (levels > 1 ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0U);
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = levels;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUDevice* gpu = m_device.Device();
    SDL_GPUTexture* created = SDL_CreateGPUTexture(gpu, &info);
    if (created == nullptr)
    {
        return Core::Unexpected(SdlFailure(what, "crear la textura"));
    }
    SDL_GPUSampler* filtered = levels > 1 ? m_filteredSamplers[sampling.wrap == Wrap::Repeat ? 1 : 0] : nullptr;
    return std::make_shared<const GpuTexture>(gpu, created, m_samplers[SamplerIndex(sampling)], width, height,
                                              filtered);
}

Core::Expected<std::shared_ptr<const GpuTexture>, std::string>
GpuTextureTable::Upload(const std::string& what, const Data::Textures::Texture& texture, Sampling sampling)
{
    auto created = CreateTexture(what, texture, sampling);
    if (!created.HasValue())
    {
        return created;
    }
    const std::shared_ptr<const GpuTexture> owned = std::move(created).Value();
    const std::uint32_t pitch = AlignUp(owned->Width() * RgbaBytes, RowAlignment);
    // The widest texture (16384 pixels) has a pitch of 64 KiB: a band always has at least 64 rows.
    const std::uint32_t rowsPerBand = StagingSlotBytes / pitch;
    for (std::uint32_t firstRow = 0; firstRow < owned->Height(); firstRow += rowsPerBand)
    {
        const std::uint32_t rows = std::min(rowsPerBand, owned->Height() - firstRow);
        auto reserved = Reserve(what, pitch * rows);
        if (!reserved.HasValue())
        {
            return Core::Unexpected(reserved.Error());
        }
        StagingSlot& slot = *reserved.Value();
        const std::uint32_t offset = AlignUp(slot.used, PlacementAlignment);
        CopyRows(texture, firstRow, rows, slot.mapped + offset, pitch);
        slot.used = offset + pitch * rows;
        slot.pending.push_back(PendingCopy{
            .texture = owned, .offset = offset, .pixelsPerRow = pitch / RgbaBytes, .firstRow = firstRow, .rows = rows});
    }
    return owned;
}

Core::Expected<GpuTextureTable::StagingSlot*, std::string> GpuTextureTable::Reserve(const std::string& what,
                                                                                    std::uint32_t bytes)
{
    StagingSlot& current = m_staging[m_current];
    const bool room = current.pending.size() < MaxCopiesPerBatch &&
                      AlignUp(current.used, PlacementAlignment) + bytes <= StagingSlotBytes;
    if (current.mapped != nullptr && room)
    {
        return &current;
    }
    if (current.mapped != nullptr)
    {
        if (auto sent = Flush(what); !sent.HasValue())
        {
            return Core::Unexpected(sent.Error());
        }
    }
    StagingSlot& next = m_staging[m_current];
    if (auto opened = Open(what, next); !opened.HasValue())
    {
        return Core::Unexpected(opened.Error());
    }
    return &next;
}

Core::Expected<void, std::string> GpuTextureTable::WaitFor(const std::string& what, StagingSlot& slot)
{
    if (slot.fence == nullptr)
    {
        return {};
    }
    SDL_GPUDevice* gpu = m_device.Device();
    const bool waited = SDL_WaitForGPUFences(gpu, true, &slot.fence, 1);
    // Released either way: a fence that cannot be waited on is of no use again.
    SDL_ReleaseGPUFence(gpu, slot.fence);
    slot.fence = nullptr;
    if (!waited)
    {
        return Core::Unexpected(SdlFailure(what, "esperar el buffer de subida"));
    }
    return {};
}

Core::Expected<void, std::string> GpuTextureTable::Open(const std::string& what, StagingSlot& slot)
{
    if (auto waited = WaitFor(what, slot); !waited.HasValue())
    {
        return waited;
    }
    slot.mapped = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(m_device.Device(), slot.buffer, false));
    if (slot.mapped == nullptr)
    {
        return Core::Unexpected(SdlFailure(what, "mapear el buffer de subida"));
    }
    slot.used = 0;
    return {};
}

Core::Expected<void, std::string> GpuTextureTable::Flush(const std::string& what)
{
    StagingSlot& slot = m_staging[m_current];
    if (slot.mapped == nullptr)
    {
        return {};
    }
    SDL_UnmapGPUTransferBuffer(m_device.Device(), slot.buffer);
    slot.mapped = nullptr;
    m_current = (m_current + 1) % m_staging.size();
    // The copies are dropped on a failure too: nothing will send them, and a retry would only repeat the error.
    auto recorded = slot.pending.empty() ? Core::Expected<void, std::string>() : Record(what, slot);
    slot.pending.clear();
    slot.used = 0;
    return recorded;
}

Core::Expected<void, std::string> GpuTextureTable::Record(const std::string& what, StagingSlot& slot)
{
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(m_device.Device());
    if (commands == nullptr)
    {
        return Core::Unexpected(SdlFailure(what, "pedir un command buffer"));
    }
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    for (const PendingCopy& pending : slot.pending)
    {
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = slot.buffer;
        source.offset = pending.offset;
        source.pixels_per_row = pending.pixelsPerRow;
        source.rows_per_layer = pending.rows;
        SDL_GPUTextureRegion target{};
        target.texture = pending.texture->Binding().texture;
        target.y = pending.firstRow;
        target.w = pending.texture->Width();
        target.h = pending.rows;
        target.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &target, false);
    }
    SDL_EndGPUCopyPass(copy);
    for (const PendingCopy& pending : slot.pending)
        if (pending.texture->HasLevels() && pending.firstRow + pending.rows == pending.texture->Height())
            SDL_GenerateMipmapsForGPUTexture(commands, pending.texture->Binding().texture);
    // The command buffer keeps the textures alive until the GPU is done, so the pending list may drop them after.
    slot.fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (slot.fence == nullptr)
    {
        return Core::Unexpected(SdlFailure(what, "mandar la subida"));
    }
    ++m_submissions;
    return {};
}
} // namespace Client::Render::Gpu
