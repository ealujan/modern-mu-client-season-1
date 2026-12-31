#include "Models/MeshTraits.h"

#include "Data/Models/Model.h"
#include "Data/Models/ModelTextures.h"
#include "Render/Skin/SkinnedCorners.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Client::Models
{
bool IndicesInRange(const Data::Models::Mesh& mesh)
{
    std::int32_t lowest = 0;
    std::int32_t vertex = -1;
    std::int32_t normal = -1;
    std::int32_t texCoord = -1;
    for (const Data::Models::Triangle& triangle : mesh.triangles)
    {
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
            lowest = std::min({lowest, std::int32_t{triangle.vertices[corner]}, std::int32_t{triangle.normals[corner]},
                               std::int32_t{triangle.texCoords[corner]}});
            vertex = std::max(vertex, std::int32_t{triangle.vertices[corner]});
            normal = std::max(normal, std::int32_t{triangle.normals[corner]});
            texCoord = std::max(texCoord, std::int32_t{triangle.texCoords[corner]});
        }
    }
    const auto below = [](std::int32_t index, std::size_t count) { return std::cmp_less(index, count); };
    return lowest >= 0 && below(vertex, mesh.vertices.size()) && below(normal, mesh.normals.size()) &&
           below(texCoord, mesh.texCoords.size());
}

std::vector<MeshTraits> ReadMeshTraits(const Data::Models::Model& model)
{
    std::vector<MeshTraits> traits;
    traits.reserve(model.meshes.size());
    for (const Data::Models::Mesh& mesh : model.meshes)
    {
        MeshTraits read;
        if (const std::optional<Data::Models::TextureScript> script = Data::Models::TextureScriptOf(mesh.textureName))
        {
            read.hidden = script->hidden;
            read.blendScript = script->blendMesh;
            read.scrollScript = script->scrollUv;
            read.shines = !script->withoutShine;
        }
        read.indicesInRange = IndicesInRange(mesh);
        read.bonesNeeded = Render::BonesNeeded(mesh).value_or(Render::NoPaletteHasThem);
        traits.push_back(read);
    }
    return traits;
}
} // namespace Client::Models
