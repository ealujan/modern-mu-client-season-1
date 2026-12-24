#include "Render/Gpu/GpuSkinnedMeshes.h"

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "Render/ModelBatch.h"
#include "Render/Skin/SkinnedCorners.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
// What a mesh naming a negative bone needs: more bones than any palette holds.
constexpr std::size_t NoPaletteHasThem = std::numeric_limits<std::size_t>::max();
// The pending copies write buffers no command buffer has used yet.
constexpr bool NoCycle = false;
// The corners go up as they are in memory.
static_assert(std::is_trivially_copyable_v<SkinnedCorner>);

std::string SdlFailure(const char* step, MeshKey key, std::size_t bytes)
{
    return std::format("no se pudo {} de las esquinas del modelo {} (malla {}, {} bytes) en SDL GPU: {}", step,
                       key.serial, key.mesh, bytes, SDL_GetError());
}
} // namespace

GpuSkinnedMeshes::GpuSkinnedMeshes(SDL_GPUDevice* device) : m_device(device) {}

GpuSkinnedMeshes::~GpuSkinnedMeshes()
{
    for (SDL_GPUTransferBuffer* transfer : m_transfers)
        SDL_ReleaseGPUTransferBuffer(m_device, transfer);
    for (const auto& [key, mesh] : m_meshes)
        SDL_ReleaseGPUBuffer(m_device, mesh.corners);
}

Core::Expected<void, std::string> GpuSkinnedMeshes::Prepare(const ModelBatch& batch, std::uint64_t frame)
{
    const std::size_t firstCopy = m_pending.size();
    std::vector<std::byte> staged;
    for (const ModelDrawCommand& command : batch.Commands())
    {
        if (!command.skinned.has_value())
            continue;
        const SkinnedDraw& draw = *command.skinned;
        if (const auto found = m_meshes.find(draw.key); found != m_meshes.end())
        {
            found->second.lastUse = frame;
            continue;
        }
        if (auto added = Add(draw.key, *draw.mesh, frame, staged); !added.HasValue())
        {
            DropFrom(firstCopy);
            return added;
        }
    }
    if (staged.empty())
        return {};
    if (auto sent = Stage(staged, firstCopy); !sent.HasValue())
    {
        DropFrom(firstCopy);
        return sent;
    }
    return {};
}

Core::Expected<void, std::string> GpuSkinnedMeshes::Add(MeshKey key, const Data::Models::Mesh& mesh,
                                                        std::uint64_t frame, std::vector<std::byte>& staged)
{
    const std::vector<SkinnedCorner> corners = BuildSkinnedCorners(mesh);
    const std::size_t bytes = corners.size() * sizeof(SkinnedCorner);
    if (staged.size() + bytes > std::numeric_limits<std::uint32_t>::max())
        return Core::Unexpected(std::format(
            "las esquinas del modelo {} (malla {}, {} bytes) no entran con las de su lote en una subida de SDL GPU",
            key.serial, key.mesh, bytes));
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = static_cast<std::uint32_t>(bytes);
    SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(m_device, &info);
    if (buffer == nullptr)
        return Core::Unexpected(SdlFailure("crear el buffer", key, bytes));
    m_meshes.emplace(key, MeshBuffer{.corners = buffer,
                                     .bonesNeeded = Render::BonesNeeded(mesh).value_or(NoPaletteHasThem),
                                     .lastUse = frame});
    m_pending.push_back(PendingCopy{.key = key,
                                    .corners = buffer,
                                    .offset = static_cast<std::uint32_t>(staged.size()),
                                    .bytes = static_cast<std::uint32_t>(bytes)});
    const std::span<const std::byte> cornerBytes = std::as_bytes(std::span(corners));
    staged.insert(staged.end(), cornerBytes.begin(), cornerBytes.end());
    return {};
}

Core::Expected<void, std::string> GpuSkinnedMeshes::Stage(std::span<const std::byte> staged, std::size_t firstCopy)
{
    const MeshKey key = m_pending[firstCopy].key;
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = static_cast<std::uint32_t>(staged.size());
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &info);
    if (transfer == nullptr)
        return Core::Unexpected(SdlFailure("crear el buffer de subida", key, staged.size()));
    void* mapped = SDL_MapGPUTransferBuffer(m_device, transfer, NoCycle);
    if (mapped == nullptr)
    {
        std::string failure = SdlFailure("mapear el buffer de subida", key, staged.size());
        SDL_ReleaseGPUTransferBuffer(m_device, transfer);
        return Core::Unexpected(std::move(failure));
    }
    std::memcpy(mapped, staged.data(), staged.size());
    SDL_UnmapGPUTransferBuffer(m_device, transfer);
    for (std::size_t copy = firstCopy; copy < m_pending.size(); ++copy)
        m_pending[copy].transfer = transfer;
    m_transfers.push_back(transfer);
    return {};
}

void GpuSkinnedMeshes::DropFrom(std::size_t firstCopy)
{
    for (std::size_t copy = firstCopy; copy < m_pending.size(); ++copy)
    {
        SDL_ReleaseGPUBuffer(m_device, m_pending[copy].corners);
        m_meshes.erase(m_pending[copy].key);
    }
    m_pending.resize(firstCopy);
}

void GpuSkinnedMeshes::Upload(SDL_GPUCopyPass* pass)
{
    for (const PendingCopy& copy : m_pending)
    {
        const SDL_GPUTransferBufferLocation source{.transfer_buffer = copy.transfer, .offset = copy.offset};
        const SDL_GPUBufferRegion target{.buffer = copy.corners, .offset = 0, .size = copy.bytes};
        SDL_UploadToGPUBuffer(pass, &source, &target, NoCycle);
        ++m_uploads;
    }
    m_pending.clear();
    // SDL frees them once the copies just recorded have run.
    for (SDL_GPUTransferBuffer* transfer : m_transfers)
        SDL_ReleaseGPUTransferBuffer(m_device, transfer);
    m_transfers.clear();
}

void GpuSkinnedMeshes::DropUnused(std::uint64_t frame)
{
    for (auto mesh = m_meshes.begin(); mesh != m_meshes.end();)
    {
        if (frame - mesh->second.lastUse <= UnusedMeshFrames)
        {
            ++mesh;
            continue;
        }
        Release(mesh->first, mesh->second);
        mesh = m_meshes.erase(mesh);
    }
}

void GpuSkinnedMeshes::Release(MeshKey key, const MeshBuffer& mesh)
{
    std::erase_if(m_pending, [key](const PendingCopy& copy) { return copy.key == key; });
    SDL_ReleaseGPUBuffer(m_device, mesh.corners);
}

SDL_GPUBuffer* GpuSkinnedMeshes::Corners(MeshKey key) const
{
    const auto found = m_meshes.find(key);
    return found != m_meshes.end() ? found->second.corners : nullptr;
}

std::optional<std::size_t> GpuSkinnedMeshes::BonesNeeded(MeshKey key) const
{
    const auto found = m_meshes.find(key);
    if (found == m_meshes.end())
        return std::nullopt;
    return found->second.bonesNeeded;
}

std::size_t GpuSkinnedMeshes::Count() const
{
    return m_meshes.size();
}

std::uint64_t GpuSkinnedMeshes::Uploads() const
{
    return m_uploads;
}
} // namespace Client::Render::Gpu
