#pragma once

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "GpuApi.h"
#include "Render/ModelBatch.h"

#include <SDL3/SDL_gpu.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace Client::Render::Gpu
{
// The skinned meshes' rest corners (Render::BuildSkinnedCorners) on the GPU, one vertex buffer per MeshKey. The first
// time a flush draws a mesh, its buffer is made and its corners are written to a transfer buffer; the next replay
// records their copy in its copy pass, before any draw reads them, and from then on a frame sends only palettes. A mesh
// that no frame drew for UnusedMeshFrames frames leaves: its buffer is released, and SDL frees it once no submitted
// command buffer reads it.
class GPU_API GpuSkinnedMeshes
{
public:
    // The device outlives it.
    explicit GpuSkinnedMeshes(SDL_GPUDevice* device);
    GpuSkinnedMeshes(const GpuSkinnedMeshes&) = delete;
    GpuSkinnedMeshes& operator=(const GpuSkinnedMeshes&) = delete;
    GpuSkinnedMeshes(GpuSkinnedMeshes&&) = delete;
    GpuSkinnedMeshes& operator=(GpuSkinnedMeshes&&) = delete;
    ~GpuSkinnedMeshes();

    // Every mesh the batch's skinned draws name, on the GPU and used in `frame`. The error names what SDL did not make
    // and why; the meshes this call added are dropped then, and those before it stay.
    Core::Expected<void, std::string> Prepare(const ModelBatch& batch, std::uint64_t frame);
    // Records in `pass` the copies of the corners prepared since the last call.
    void Upload(SDL_GPUCopyPass* pass);
    // Drops the meshes last used more than UnusedMeshFrames frames before `frame`.
    void DropUnused(std::uint64_t frame);

    // The mesh's corners, or null when the mesh is not on the GPU.
    [[nodiscard]] SDL_GPUBuffer* Corners(MeshKey key) const;
    // How many bones a palette must hold to draw the mesh (Render::BonesNeeded, and more than any palette has when the
    // mesh names a negative bone), or std::nullopt when the mesh is not on the GPU.
    [[nodiscard]] std::optional<std::size_t> BonesNeeded(MeshKey key) const;
    // The meshes on the GPU.
    [[nodiscard]] std::size_t Count() const;
    // The meshes sent up so far.
    [[nodiscard]] std::uint64_t Uploads() const;

private:
    struct MeshBuffer
    {
        SDL_GPUBuffer* corners = nullptr;
        std::size_t bonesNeeded = 0;
        std::uint64_t lastUse = 0;
    };

    // A mesh's corners waiting in a transfer buffer for the next copy pass.
    struct PendingCopy
    {
        MeshKey key;
        SDL_GPUBuffer* corners = nullptr;
        SDL_GPUTransferBuffer* transfer = nullptr;
        std::uint32_t offset = 0;
        std::uint32_t bytes = 0;
    };

    // Makes the mesh's buffer and appends its corners to `staged`, where its pending copy will read them.
    Core::Expected<void, std::string> Add(MeshKey key, const Data::Models::Mesh& mesh, std::uint64_t frame,
                                          std::vector<std::byte>& staged);
    // `staged` in a transfer buffer, for the pending copies from `firstCopy` on.
    Core::Expected<void, std::string> Stage(std::span<const std::byte> staged, std::size_t firstCopy);
    // Releases the meshes of the pending copies from `firstCopy` on, and the copies.
    void DropFrom(std::size_t firstCopy);
    // Releases the mesh's buffer and its pending copy, if any.
    void Release(MeshKey key, const MeshBuffer& mesh);

    SDL_GPUDevice* m_device;
    std::unordered_map<MeshKey, MeshBuffer> m_meshes;
    std::vector<PendingCopy> m_pending;
    // What the pending copies read, released once the copies are recorded.
    std::vector<SDL_GPUTransferBuffer*> m_transfers;
    std::uint64_t m_uploads = 0;
};
} // namespace Client::Render::Gpu
