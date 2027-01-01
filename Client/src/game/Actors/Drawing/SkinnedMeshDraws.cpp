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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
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

MeshSkin::MeshSkin(const Models::IModelLibrary& models, std::uint16_t model, std::span<Models::SkinnedMesh> meshes,
                   PosePalette& palette, const Render::SkinRecipe& recipe)
    : m_serial(models.SerialOf(Models::ModelId{model})), m_model(models.Find(Models::ModelId{model})), m_meshes(meshes),
      m_palette(&palette), m_recipe(recipe)
{
    if (m_serial == 0 || m_model == nullptr)
        return;
    m_states.reserve(m_model->meshes.size());
    for (const Data::Models::Mesh& mesh : m_model->meshes)
        m_states.push_back({.bonesExist = Render::BonesExist(mesh, palette.Bones().size())});
}

bool MeshSkin::Takes(std::size_t index) const
{
    // The key keeps the mesh's index in 16 bits.
    constexpr std::size_t MeshesInAKey = std::numeric_limits<std::uint16_t>::max();
    return index < m_states.size() && index <= MeshesInAKey && m_states[index].bonesExist;
}

bool MeshSkin::Skins(std::size_t index, const Data::Models::Mesh& mesh, const Models::SkinnedMesh& skinned) const
{
    return Takes(index) && &mesh == &m_model->meshes[index] && index < m_meshes.size() && &skinned == &m_meshes[index];
}

void MeshSkin::Draw(Render::ModelBatch& batch, std::size_t index, const Render::SkinnedLook& look,
                    const std::optional<Render::GroundProjection>& ground) const
{
    Render::SkinRecipe recipe = m_recipe;
    recipe.ground = ground;
    batch.SkinnedTriangles(Render::MeshKey{.serial = m_serial, .mesh = static_cast<std::uint16_t>(index)},
                           m_model->meshes[index], m_palette->In(batch), recipe, look);
}

void MeshSkin::LeaveUnskinned(std::size_t index)
{
    if (Takes(index) && index < m_meshes.size())
        m_states[index].unskinned = true;
}

bool MeshSkin::LeftUnskinned(std::size_t index, const Models::SkinnedMesh& skinned) const
{
    return index < m_states.size() && m_states[index].unskinned && &skinned == &m_meshes[index];
}

bool MeshSkin::LeftAnyUnskinned() const
{
    return std::ranges::any_of(m_states, [](const MeshState& state) { return state.unskinned; });
}

void MeshSkin::SkinOnTheCpu() const
{
    for (std::size_t index = 0; index < m_states.size(); ++index)
    {
        if (!m_states[index].unskinned)
            continue;
        // Every bone the mesh names is in the pose: it is one the skin takes.
        static_cast<void>(Models::SkinMeshWith(m_model->meshes[index], m_palette->Bones(), m_recipe, m_meshes[index]));
        m_states[index].unskinned = false;
    }
}

void DropTheSkin(const MeshSkin*& skin)
{
    if (skin != nullptr)
        skin->SkinOnTheCpu();
    skin = nullptr;
}

Render::SkinRecipe AroundBonesRecipe(const Models::ObjectTransform& transform, float boneScale)
{
    return Render::SkinRecipe{.formula = Render::SkinFormula::AroundBones,
                              .position = transform.position,
                              .scale = transform.scale,
                              .boneScale = boneScale};
}
} // namespace Client::Actors::Drawing
