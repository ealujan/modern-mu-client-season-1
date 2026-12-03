#pragma once

#include "Data/Models/Model.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Render/TextureSlot.h"

#include <span>
#include <vector>

// The model libraries that many tests share: the empty one and the one with a single triangle.
namespace Client::Tests
{
// No model, skeleton or texture for any id.
class NoModels final : public Models::IModelLibrary
{
public:
    [[nodiscard]] const Data::Models::Model* Find(Models::ModelId /*model*/) const override
    {
        return nullptr;
    }
    [[nodiscard]] const Models::Skeleton* SkeletonOf(Models::ModelId /*model*/) const override
    {
        return nullptr;
    }
    [[nodiscard]] std::span<const Render::TextureSlot> MeshTextures(Models::ModelId /*model*/) const override
    {
        return {};
    }
};

// The same model for every id: one mesh of one triangle (plain.jpg) and a skeleton of one bone with one action of
// one key. Its mesh's texture is `textures`.
class TriangleModels final : public Models::IModelLibrary
{
public:
    TriangleModels()
    {
        Data::Models::Mesh mesh;
        mesh.vertices = {{0, {0, 0, 0}}, {0, {1, 0, 0}}, {0, {0, 1, 0}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "plain.jpg";
        model.meshes = {mesh};
        Models::SkeletonBone bone;
        bone.actions = {{Models::BoneKey{}}};
        skeleton.bones = {bone};
        skeleton.actions = {Models::ActionInfo{.keyCount = 1}};
    }
    [[nodiscard]] const Data::Models::Model* Find(Models::ModelId /*model*/) const override
    {
        return &model;
    }
    [[nodiscard]] const Models::Skeleton* SkeletonOf(Models::ModelId /*model*/) const override
    {
        return &skeleton;
    }
    [[nodiscard]] std::span<const Render::TextureSlot> MeshTextures(Models::ModelId /*model*/) const override
    {
        return textures;
    }

    Data::Models::Model model;
    Models::Skeleton skeleton;
    std::vector<Render::TextureSlot> textures{Render::TextureSlot{0x400}};
};
} // namespace Client::Tests
