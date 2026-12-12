#include "Render/Gl/GlSkinnedMeshes.h"

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlErrors.h"
#include "Render/Gl/GlName.h"
#include "Render/Gl/Shaders.h"
#include "Render/ModelBatch.h"
#include "Render/Skin/SkinnedCorners.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Client::Render::Gl
{
namespace
{
// What a mesh naming a negative bone needs: more bones than any palette holds.
constexpr std::size_t NoPaletteHasThem = std::numeric_limits<std::size_t>::max();
// The VBO is the corners as they are in memory, and each bone follows its vector: the shader reads a vec4 of the
// position and its bone, another of the normal and its bone, and the UV, as SDL GPU's corner layout does.
static_assert(std::is_standard_layout_v<SkinnedCorner>);
static_assert(offsetof(SkinnedCorner, positionBone) == offsetof(SkinnedCorner, position) + sizeof(glm::vec3));
static_assert(offsetof(SkinnedCorner, normalBone) == offsetof(SkinnedCorner, normal) + sizeof(glm::vec3));
constexpr GLint VectorAndBoneFloats = 4;
constexpr GLint UvFloats = 2;

// glVertexAttribPointer takes the offset inside the VBO as a pointer.
const void* BufferOffset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

void DescribeCorners(const Platform::Sdl::GlFunctions& gl)
{
    constexpr auto stride = static_cast<GLsizei>(sizeof(SkinnedCorner));
    gl.vertexAttribPointer(SkinnedPositionLocation, VectorAndBoneFloats, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(SkinnedCorner, position)));
    gl.enableVertexAttribArray(SkinnedPositionLocation);
    gl.vertexAttribPointer(SkinnedNormalLocation, VectorAndBoneFloats, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(SkinnedCorner, normal)));
    gl.enableVertexAttribArray(SkinnedNormalLocation);
    gl.vertexAttribPointer(SkinnedUvLocation, UvFloats, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(SkinnedCorner, uv)));
    gl.enableVertexAttribArray(SkinnedUvLocation);
}
} // namespace

GlSkinnedMeshes::GlSkinnedMeshes(const Platform::Sdl::GlFunctions& gl) : m_gl(&gl) {}

GlSkinnedMeshes::~GlSkinnedMeshes() = default;

Core::Expected<void, std::string> GlSkinnedMeshes::Prepare(const ModelBatch& batch, std::uint64_t frame)
{
    std::vector<MeshKey> added;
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
        Core::Expected<MeshBuffer, std::string> uploaded = Upload(draw.key, *draw.mesh, frame);
        if (!uploaded.HasValue())
        {
            for (const MeshKey& key : added)
                m_meshes.erase(key);
            return Core::Unexpected(uploaded.Error());
        }
        m_meshes.emplace(draw.key, std::move(uploaded).Value());
        added.push_back(draw.key);
        ++m_uploads;
    }
    return {};
}

Core::Expected<GlSkinnedMeshes::MeshBuffer, std::string>
GlSkinnedMeshes::Upload(MeshKey key, const Data::Models::Mesh& mesh, std::uint64_t frame) const
{
    if (const GLenum previous = TakeGlErrors(*m_gl); previous != GL_NO_ERROR)
        return Core::Unexpected(
            std::format("antes de subir las esquinas del modelo {} (malla {}), GL ya tenía un error "
                        "pendiente de otra llamada: {}",
                        key.serial, key.mesh, GlErrorText(previous)));
    const std::vector<SkinnedCorner> corners = BuildSkinnedCorners(mesh);
    const std::size_t bytes = corners.size() * sizeof(SkinnedCorner);
    MeshBuffer buffer{.corners = GenBuffer(*m_gl),
                      .vertexArray = GenVertexArray(*m_gl),
                      .bonesNeeded = Render::BonesNeeded(mesh).value_or(NoPaletteHasThem),
                      .lastUse = frame};
    m_gl->bindVertexArray(buffer.vertexArray.Get());
    m_gl->bindBuffer(GL_ARRAY_BUFFER, buffer.corners.Get());
    m_gl->bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), corners.data(), GL_STATIC_DRAW);
    DescribeCorners(*m_gl);
    m_gl->bindVertexArray(0);
    // The names are deleted on the way out, and GL unbinds what is deleted.
    if (const GLenum error = TakeGlErrors(*m_gl); error != GL_NO_ERROR)
        return Core::Unexpected(std::format("GL no aceptó las esquinas del modelo {} (malla {}, {} bytes): {}",
                                            key.serial, key.mesh, bytes, GlErrorText(error)));
    return buffer;
}

void GlSkinnedMeshes::DropUnused(std::uint64_t frame)
{
    std::erase_if(m_meshes, [frame](const auto& mesh) { return frame - mesh.second.lastUse > UnusedMeshFrames; });
}

GLuint GlSkinnedMeshes::VertexArray(MeshKey key) const
{
    const auto found = m_meshes.find(key);
    return found != m_meshes.end() ? found->second.vertexArray.Get() : 0;
}

std::optional<std::size_t> GlSkinnedMeshes::BonesNeeded(MeshKey key) const
{
    const auto found = m_meshes.find(key);
    if (found == m_meshes.end())
        return std::nullopt;
    return found->second.bonesNeeded;
}

std::size_t GlSkinnedMeshes::Count() const
{
    return m_meshes.size();
}

std::uint64_t GlSkinnedMeshes::Uploads() const
{
    return m_uploads;
}
} // namespace Client::Render::Gl
