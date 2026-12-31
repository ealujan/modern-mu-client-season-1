#include "Actors/Drawing/LateSkins.h"

#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/SkinnedMeshDraws.h"
#include "Core/IClock.h"
#include "Data/Models/Model.h"
#include "Kernel/PoseBuffer.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skinning.h"
#include "Render/ModelBatch.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/Skin/SkinnedCorners.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Client::Actors::Drawing
{
namespace
{
// Whether skinning `later` writes over all that skinning `earlier` wrote, both with every bone their meshes name.
bool Covers(const Data::Models::Model& later, const Data::Models::Model& earlier)
{
    if (later.meshes.size() < earlier.meshes.size())
        return false;
    return std::ranges::equal(earlier.meshes, std::span(later.meshes).first(earlier.meshes.size()),
                              [](const Data::Models::Mesh& under, const Data::Models::Mesh& over) {
                                  return over.vertices.size() >= under.vertices.size() &&
                                         over.normals.size() >= under.normals.size();
                              });
}

bool HasItsBones(const PosedModel& posed)
{
    return std::ranges::all_of(posed.model->meshes, [&posed](const Data::Models::Mesh& mesh)
                               { return Render::BonesExist(mesh, posed.bones.size()); });
}

Render::SkinRecipe RecipeOf(const PosedModel& posed)
{
    return Render::SkinRecipe{.formula = posed.world ? Render::SkinFormula::World : Render::SkinFormula::Object,
                              .position = posed.transform.position,
                              .scale = posed.transform.scale};
}

// The first values of `whole` are `part`; what `whole` had past them stays.
template <typename Value> void WriteOver(std::vector<Value>& whole, const std::vector<Value>& part)
{
    if (whole.size() < part.size())
        whole.resize(part.size());
    std::ranges::copy(part, whole.begin());
}
} // namespace

void SkinTheScratch(Kernel::PoseBuffer& buffer, const PosedModel& posed)
{
    const std::span<const Data::Models::Mesh> meshes = posed.model->meshes;
    if (buffer.meshes.size() < meshes.size())
        buffer.meshes.resize(meshes.size());
    for (std::size_t index = 0; index < meshes.size(); ++index)
    {
        Models::SkinnedMesh& mesh = buffer.skinned;
        Models::SkinnedMesh& output = buffer.meshes[index];
        if (!Models::SkinMeshWith(meshes[index], posed.bones, RecipeOf(posed), mesh))
        {
            // Q-C347: a vertex or a normal on a bone the mesh does not have (mesh 1 of Crywolf's Object36.bmd names
            // −8888) makes 0x4ebc80 read outside the matrices. As MeshDrawsOf does with broken meshes, that one is not
            // posed and not drawn.
            output.positions.clear();
            output.normals.clear();
            continue;
        }
        WriteOver(output.positions, mesh.positions);
        WriteOver(output.normals, mesh.normals);
    }
}

LateSkins::LateSkins(Kernel::PoseBuffer* buffer) : m_buffer(buffer)
{
    if (m_buffer != nullptr)
        m_buffer->late = this;
}

LateSkins::~LateSkins()
{
    if (m_buffer == nullptr)
        return;
    SkinThem();
    m_buffer->late = nullptr;
}

void LateSkins::Keep(const PosedModel& posed)
{
    if (!HasItsBones(posed))
    {
        SkinThem();
        SkinTheScratch(*m_buffer, posed);
        return;
    }
    std::erase_if(m_kept, [&posed](const Kept& kept) { return Covers(*posed.model, *kept.model); });
    if (m_kept.empty())
        m_bones.clear();
    m_kept.push_back({.model = posed.model,
                      .transform = posed.transform,
                      .world = posed.world,
                      .firstBone = m_bones.size(),
                      .boneCount = posed.bones.size()});
    m_bones.insert(m_bones.end(), posed.bones.begin(), posed.bones.end());
    if (m_buffer->meshes.size() < posed.model->meshes.size())
        m_buffer->meshes.resize(posed.model->meshes.size());
}

std::span<const Models::SkinnedMesh> LateSkins::Read()
{
    if (m_buffer == nullptr)
        return {};
    SkinThem();
    return m_buffer->meshes;
}

void LateSkins::SkinThem()
{
    for (const Kept& kept : m_kept)
        SkinTheScratch(*m_buffer, PosedOf(kept));
    m_kept.clear();
    m_bones.clear();
}

bool LateSkins::Draw(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                     Core::Duration frameClock)
{
    const Data::Models::Model* model = models.Find(Models::ModelId{object.model});
    if (model == nullptr || m_kept.empty() || m_kept.back().model != model)
        return false;
    const PosedModel posed = PosedOf(m_kept.back());
    PosePalette palette(posed.bones);
    MeshSkin skin(models, object.model, m_buffer->meshes, palette, RecipeOf(posed));
    for (std::size_t index = 0; index < model->meshes.size(); ++index)
    {
        if (!skin.Takes(index))
            return false;
        skin.LeaveUnskinned(index);
    }
    DrawObjectFromMeshes(batch, models, object, frameClock, m_buffer->meshes, std::nullopt, &skin);
    return true;
}

PosedModel LateSkins::PosedOf(const Kept& kept) const
{
    return {.model = kept.model,
            .bones = std::span(m_bones).subspan(kept.firstBone, kept.boneCount),
            .transform = kept.transform,
            .world = kept.world};
}
} // namespace Client::Actors::Drawing
