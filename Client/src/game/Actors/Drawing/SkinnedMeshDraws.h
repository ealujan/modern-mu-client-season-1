#pragma once

#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Models/IModelLibrary.h"
#include "Models/Pose.h"
#include "Models/Skinning.h"
#include "Render/ModelBatch.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// The animated models the game records as skinned draws (Render::ModelBatch::SkinnedTriangles) and not as the
// triangles the CPU skins: a GPU backend skins them in its vertex shader, and the others expand them back into those
// very triangles (Render::ExpandSkinnedDraws).
namespace Client::Actors::Drawing
{
// The bones of one pose, which the batch copies (ModelBatch::AddPalette) once, at the first mesh drawn skinned on
// them, for every mesh drawn on that pose. The bones must not change while the pose is drawn.
class PosePalette
{
public:
    explicit PosePalette(std::span<const Math::BoneTransform> bones) : m_bones(bones) {}

    [[nodiscard]] std::span<const Math::BoneTransform> Bones() const
    {
        return m_bones;
    }
    // The palette in `batch`, which adds it the first time.
    [[nodiscard]] Render::PaletteId In(Render::ModelBatch& batch);

private:
    std::span<const Math::BoneTransform> m_bones;
    Render::ModelBatch* m_batch = nullptr;
    Render::PaletteId m_id{};
};

// A model's meshes drawn as skinned draws on a pose, with the recipe of the CPU skin the passes walk (`meshes`, which
// stays as it was). A mesh goes skinned only if its library gives the model a serial, the mesh is the library's own and
// not a copy written over it (a cloth's, a wave's) nor `meshes` another skin (a flattened or rescaled one), and every
// bone it names is in the pose. Whoever makes one decides, before the model's first pass of the frame, that every pass
// of its meshes can go so: the glow passes are drawn on the depth the base pass wrote, which a skinned pass and a CPU
// one on the same mesh do not share to the last bit.
class MeshSkin
{
public:
    MeshSkin(const Models::IModelLibrary& models, std::uint16_t model, std::span<const Models::SkinnedMesh> meshes,
             PosePalette& palette, const Render::SkinRecipe& recipe);

    // Whether the pass of mesh `index` (`mesh`, which the CPU skinned into `skinned`) goes as a skinned draw.
    [[nodiscard]] bool Skins(std::size_t index, const Data::Models::Mesh& mesh,
                             const Models::SkinnedMesh& skinned) const;
    // Mesh `index` as a skinned draw with `look`, in the batch's current state; only after Skins says so.
    void Draw(Render::ModelBatch& batch, std::size_t index, const Render::SkinnedLook& look) const;

private:
    std::uint64_t m_serial = 0;
    const Data::Models::Model* m_model = nullptr;
    std::span<const Models::SkinnedMesh> m_meshes;
    PosePalette* m_palette = nullptr;
    Render::SkinRecipe m_recipe;
    // One per mesh of the model: every bone it names is in the pose.
    std::vector<bool> m_bonesExist;
};

// The recipe of SkinObjectMeshes and SkinObjectMeshesInto (Models::SkinMeshAroundBones) at `transform`.
[[nodiscard]] Render::SkinRecipe AroundBonesRecipe(const Models::ObjectTransform& transform, float boneScale);
} // namespace Client::Actors::Drawing
