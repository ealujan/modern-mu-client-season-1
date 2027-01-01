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
#include <optional>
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

// A model's meshes drawn as skinned draws on a pose, with the recipe of the CPU skin the passes walk (`meshes`). A mesh
// goes skinned only if its library gives the model a serial, the mesh is the library's own and not a copy written over
// it (a cloth's, a wave's) nor `meshes` another skin (a flattened or rescaled one), and every bone it names is in the
// pose. Whoever makes one decides, before the model's first pass of the frame, that every pass of its meshes can go so:
// the glow passes are drawn on the depth the base pass wrote, which a skinned pass and a CPU one on the same mesh do
// not share to the last bit.
//
// The CPU need not skin a mesh the skin takes until something reads it there: the skin can leave it unskinned in
// `meshes` (LeaveUnskinned), and whoever reads the meshes on the CPU, a pass that draws them as triangles or any other
// reader, asks it first (SkinOnTheCpu).
class MeshSkin
{
public:
    MeshSkin(const Models::IModelLibrary& models, std::uint16_t model, std::span<Models::SkinnedMesh> meshes,
             PosePalette& palette, const Render::SkinRecipe& recipe);

    // Whether every pass of mesh `index` that holds the skin, on the mesh's own UVs, draws it skinned: the model has a
    // serial, every bone the mesh names is in the pose and a key holds the index.
    [[nodiscard]] bool Takes(std::size_t index) const;
    // Whether the pass of mesh `index` (`mesh`, which the CPU skinned into `skinned` or left there) goes as a skinned
    // draw.
    [[nodiscard]] bool Skins(std::size_t index, const Data::Models::Mesh& mesh,
                             const Models::SkinnedMesh& skinned) const;
    // Mesh `index` as a skinned draw with `look`, in the batch's current state, taken to `ground` if there is one; only
    // after Skins says so.
    void Draw(Render::ModelBatch& batch, std::size_t index, const Render::SkinnedLook& look,
              const std::optional<Render::GroundProjection>& ground = std::nullopt) const;

    // Leaves mesh `index`, one it takes, unskinned on the CPU: empty in `meshes` until SkinOnTheCpu.
    void LeaveUnskinned(std::size_t index);
    // Whether `skinned` is mesh `index` of `meshes` and the CPU left it unskinned.
    [[nodiscard]] bool LeftUnskinned(std::size_t index, const Models::SkinnedMesh& skinned) const;
    [[nodiscard]] bool LeftAnyUnskinned() const;
    // Skins on the CPU every mesh it left, with the pose and the recipe of its draws, which are those of the CPU skin:
    // `meshes` then hold what the CPU skin gives them. What `meshes` hold is the CPU skin computed when asked, so a
    // const skin fills it too.
    void SkinOnTheCpu() const;

private:
    // What the skin knows of each mesh of the model.
    struct MeshState
    {
        // Every bone it names is in the pose.
        bool bonesExist = false;
        bool unskinned = false;
    };

    std::uint64_t m_serial = 0;
    const Data::Models::Model* m_model = nullptr;
    std::span<Models::SkinnedMesh> m_meshes;
    PosePalette* m_palette = nullptr;
    Render::SkinRecipe m_recipe;
    // One per mesh of the model.
    mutable std::vector<MeshState> m_states;
};

// Takes `skin` from the passes that follow, which read its meshes on the CPU: those it left are skinned there first.
void DropTheSkin(const MeshSkin*& skin);

// The recipe of SkinObjectMeshes and SkinObjectMeshesInto (Models::SkinMeshAroundBones) at `transform`.
[[nodiscard]] Render::SkinRecipe AroundBonesRecipe(const Models::ObjectTransform& transform, float boneScale);
} // namespace Client::Actors::Drawing
