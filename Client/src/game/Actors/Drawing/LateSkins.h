#pragma once

#include "Core/IClock.h"
#include "GameApi.h"
#include "Math/HalfLifeMath.h"
#include "Models/Pose.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Data::Models
{
struct Model;
} // namespace Client::Data::Models

namespace Client::Kernel
{
struct PoseBuffer;
} // namespace Client::Kernel

namespace Client::Models
{
class IModelLibrary;
struct SkinnedMesh;
} // namespace Client::Models

namespace Client::Render
{
class ModelBatch;
} // namespace Client::Render

namespace Client::Actors::Drawing
{
struct DrawnObject;

// A model posed on bones: in the world already, or in the model with `transform` still to apply.
struct PosedModel
{
    const Data::Models::Model* model = nullptr;
    std::span<const Math::BoneTransform> bones;
    Models::ObjectTransform transform;
    bool world = false;
};

// 0x4ebc80 on the scratch (0x5786f9c and 0x68c53bc): without `world`, by the scale and plus the object's origin
// (Translate at 1), the normals without the scale; with it (Translate at 0), the normals with the scale the bones
// carry.
void SkinTheScratch(Kernel::PoseBuffer& buffer, const PosedModel& posed);

// The CPU skins of a pass that draws its poses as skinned draws (MeshSkin). While it lives, a pose published in
// `buffer` waits here instead of being skinned: the pass reads the buffer's meshes with Read, which skins them first,
// and the destructor does so too: the meshes end the pass as if each pose had been skinned in its turn. A pose that a
// later one covers is never skinned.
class GAME_API LateSkins
{
public:
    // Without a buffer it keeps nothing and Read gives no mesh.
    explicit LateSkins(Kernel::PoseBuffer* buffer);
    ~LateSkins();
    LateSkins(const LateSkins&) = delete;
    LateSkins& operator=(const LateSkins&) = delete;
    LateSkins(LateSkins&&) = delete;
    LateSkins& operator=(LateSkins&&) = delete;

    void Keep(const PosedModel& posed);
    std::span<const Models::SkinnedMesh> Read();

    // DrawObject of `object` as skinned draws on the last pose kept: false, and nothing drawn, if that pose is not of
    // its model or a mesh of it cannot go so.
    [[nodiscard]] bool Draw(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                            Core::Duration frameClock);

private:
    // A pose kept, its bones among m_bones.
    struct Kept
    {
        const Data::Models::Model* model = nullptr;
        Models::ObjectTransform transform;
        bool world = false;
        std::size_t firstBone = 0;
        std::size_t boneCount = 0;
    };

    [[nodiscard]] PosedModel PosedOf(const Kept& kept) const;
    void SkinThem();

    Kernel::PoseBuffer* m_buffer;
    std::vector<Kept> m_kept;
    std::vector<Math::BoneTransform> m_bones;
};
} // namespace Client::Actors::Drawing
