#include "Actors/Drawing/SkinnedMeshDraws.h"

#include "Data/Models/Model.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Pose.h"
#include "Models/Skinning.h"
#include "Render/ModelBatch.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/Skin/SkinnedCorners.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace Client::Actors::Drawing
{
Render::PaletteId PosePalette::In(Render::ModelBatch& batch)
{
    if (m_batch != &batch)
    {
        m_id = batch.AddPalette(m_bones);
        m_batch = &batch;
    }
    return m_id;
}

MeshSkin::MeshSkin(const Models::IModelLibrary& models, std::uint16_t model,
                   std::span<const Models::SkinnedMesh> meshes, PosePalette& palette, const Render::SkinRecipe& recipe)
    : m_serial(models.SerialOf(Models::ModelId{model})), m_model(models.Find(Models::ModelId{model})), m_meshes(meshes),
      m_palette(&palette), m_recipe(recipe)
{
    if (m_serial == 0 || m_model == nullptr)
        return;
    m_bonesExist.reserve(m_model->meshes.size());
    for (const Data::Models::Mesh& mesh : m_model->meshes)
        m_bonesExist.push_back(Render::BonesExist(mesh, palette.Bones().size()));
}

bool MeshSkin::Skins(std::size_t index, const Data::Models::Mesh& mesh, const Models::SkinnedMesh& skinned) const
{
    // The key keeps the mesh's index in 16 bits.
    constexpr std::size_t MeshesInAKey = std::numeric_limits<std::uint16_t>::max();
    return index < m_bonesExist.size() && index <= MeshesInAKey && m_bonesExist[index] &&
           &mesh == &m_model->meshes[index] && index < m_meshes.size() && &skinned == &m_meshes[index];
}

void MeshSkin::Draw(Render::ModelBatch& batch, std::size_t index, const Render::SkinnedLook& look) const
{
    batch.SkinnedTriangles(Render::MeshKey{.serial = m_serial, .mesh = static_cast<std::uint16_t>(index)},
                           m_model->meshes[index], m_palette->In(batch), m_recipe, look);
}

Render::SkinRecipe AroundBonesRecipe(const Models::ObjectTransform& transform, float boneScale)
{
    return Render::SkinRecipe{.formula = Render::SkinFormula::AroundBones,
                              .position = transform.position,
                              .scale = transform.scale,
                              .boneScale = boneScale};
}
} // namespace Client::Actors::Drawing
