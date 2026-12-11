#pragma once

#include "EngineApi.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelVertex.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/SpriteVertex.h"
#include "Data/Models/Model.h"

#include <glm/ext/vector_float2.hpp>

#include <span>

// The CPU expansion of a skinned mesh into drawable vertices: what the GPU skinning must reproduce bit for bit.
namespace Client::Render
{
// The color and UV of a skinned draw: the pass color, shaded by each corner's normal light when `lit`, and the UV
// shifted by `uvShift`.
struct SkinnedLook
{
    Color color{};
    bool lit = false;
    glm::vec2 uvShift{};
};

// The mesh's triangles as ModelBatch's corners, three per triangle in the mesh's order, each at its skinned position.
// Returns false, writing nothing, if a vertex or a normal of the mesh names a bone not in `bones`, or if `out.size()`
// is not three times the triangles.
[[nodiscard]] ENGINE_API bool ExpandSkinned(const Data::Models::Mesh& mesh, std::span<const Math::BoneTransform> bones,
                                            const SkinRecipe& recipe, const SkinnedLook& look,
                                            std::span<ModelVertex> out);
} // namespace Client::Render
