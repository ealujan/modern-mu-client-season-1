#pragma once

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlName.h"
#include "Render/ModelBatch.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

namespace Client::Render::Gl
{
// The skinned meshes' rest corners (Render::BuildSkinnedCorners) in OpenGL, one VBO per MeshKey with a VAO that hands
// them to SkinnedModelVertexShader (Shaders.h). The first time a flush draws a mesh its corners go up, and from then on
// a flush sends only its palettes. A mesh that no frame drew for UnusedMeshFrames frames leaves: its names are deleted,
// which GL defers while a draw still reads them. Needs a live context.
class OPENGL_API GlSkinnedMeshes
{
public:
    // The GL table outlives it.
    explicit GlSkinnedMeshes(const Platform::Sdl::GlFunctions& gl);
    GlSkinnedMeshes(const GlSkinnedMeshes&) = delete;
    GlSkinnedMeshes& operator=(const GlSkinnedMeshes&) = delete;
    GlSkinnedMeshes(GlSkinnedMeshes&&) = delete;
    GlSkinnedMeshes& operator=(GlSkinnedMeshes&&) = delete;
    ~GlSkinnedMeshes();

    // Every mesh the batch's skinned draws name, in its VBO and used in `frame`. The error names the mesh GL did not
    // take and GL's error (one already pending is another call's, and fails the call too); the meshes this call added
    // are dropped then, and those before it stay. Leaves VAO 0 bound.
    Core::Expected<void, std::string> Prepare(const ModelBatch& batch, std::uint64_t frame);
    // Drops the meshes last used more than UnusedMeshFrames frames before `frame`.
    void DropUnused(std::uint64_t frame);

    // The VAO of the mesh's corners, or 0 when the mesh is not here.
    [[nodiscard]] GLuint VertexArray(MeshKey key) const;
    // How many bones a palette must hold to draw the mesh (Render::BonesNeeded, and more than any palette has when the
    // mesh names a negative bone), or std::nullopt when the mesh is not here.
    [[nodiscard]] std::optional<std::size_t> BonesNeeded(MeshKey key) const;
    // The meshes here.
    [[nodiscard]] std::size_t Count() const;
    // The meshes sent up so far.
    [[nodiscard]] std::uint64_t Uploads() const;

private:
    struct MeshBuffer
    {
        GlName corners;
        GlName vertexArray;
        std::size_t bonesNeeded = 0;
        std::uint64_t lastUse = 0;
    };

    // The mesh's corners in a new VBO and VAO, or GL's error.
    Core::Expected<MeshBuffer, std::string> Upload(MeshKey key, const Data::Models::Mesh& mesh,
                                                   std::uint64_t frame) const;

    const Platform::Sdl::GlFunctions* m_gl;
    std::unordered_map<MeshKey, MeshBuffer> m_meshes;
    std::uint64_t m_uploads = 0;
};
} // namespace Client::Render::Gl
