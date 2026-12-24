#include "Render/ModelBatch.h"

#include "Core/PixelSize.h"
#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureEnvMode.h"
#include "Render/TextureSlot.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <vector>

// Skinned draws in the model batch, and their expansion into the triangles a backend without skinning draws.
namespace
{
using Client::Core::PixelSize;
using Client::Data::Models::Mesh;
using Client::Math::AngleMatrix;
using Client::Math::BoneTransform;
using Client::Render::Camera3D;
using Client::Render::Color;
using Client::Render::ExpandSkinned;
using Client::Render::ExpandSkinnedDraws;
using Client::Render::MakePass3D;
using Client::Render::MeshKey;
using Client::Render::ModelBatch;
using Client::Render::ModelBlend;
using Client::Render::ModelDrawCommand;
using Client::Render::ModelDrawState;
using Client::Render::ModelFog;
using Client::Render::ModelStateOperation;
using Client::Render::ModelVertex;
using Client::Render::PaletteId;
using Client::Render::SkinnedLook;
using Client::Render::SkinRecipe;
using Client::Render::TextureEnvMode;
using Client::Render::TextureSlot;
using Client::Render::ViewportRect;

constexpr TextureSlot SomeSlot{0x6f8};
constexpr std::size_t Corners = 3;

ModelDrawState TexturedState(ModelBlend blend = ModelBlend::Opaque)
{
    ModelDrawState state;
    state.texture = SomeSlot;
    state.blend = blend;
    return state;
}

Client::Render::Pass3D SomePass()
{
    return MakePass3D(PixelSize{1024, 768}, ViewportRect{0, 25, 640, 430}, Camera3D{});
}

std::vector<BoneTransform> TwoBones()
{
    std::vector<BoneTransform> bones{AngleMatrix({17, 33, 71}), AngleMatrix({-23, 5, 130})};
    bones[0][3] = {1.5f, -2.25f, 3.125f};
    bones[1][3] = {10.7f, 0.3f, -4.9f};
    return bones;
}

Mesh TwoTriangleMesh()
{
    Mesh mesh;
    mesh.vertices = {{0, {1.1f, 2.3f, 3.7f}}, {1, {-4.2f, 0.6f, 5.9f}}, {1, {7.7f, -8.1f, 0.4f}}};
    mesh.normals = {{0, {0.3f, 0.5f, 0.81f}, 0}, {1, {-0.6f, 0.7f, 0.39f}, 1}, {1, {0.9f, -0.2f, 0.4f}, 1}};
    mesh.texCoords = {{0.1f, 0.2f}, {0.35f, 0.45f}, {0.8f, 0.9f}};
    mesh.triangles.resize(2);
    mesh.triangles[0].vertices = {0, 1, 2, 0};
    mesh.triangles[0].normals = {0, 1, 2, 0};
    mesh.triangles[0].texCoords = {0, 1, 2, 0};
    mesh.triangles[1].vertices = {2, 1, 0, 0};
    mesh.triangles[1].normals = {2, 1, 0, 0};
    mesh.triangles[1].texCoords = {2, 1, 0, 0};
    return mesh;
}

SkinRecipe SomeRecipe()
{
    return SkinRecipe{.position = {100.5f, -20.25f, 7.75f}, .scale = 1.3f};
}

SkinnedLook SomeLook()
{
    return SkinnedLook{.color = Color{0.9f, 0.8f, 0.7f, 1.0f}, .lit = true, .uvShift = {0.05f, -0.1f}};
}

std::array<ModelVertex, 3> TriangleAt(float x)
{
    return {ModelVertex{{x, 0, 0}, {0, 0}, {}}, ModelVertex{{x, 1, 0}, {1, 0}, {}}, ModelVertex{{x, 0, 1}, {0, 1}, {}}};
}

std::vector<ModelVertex> Expanded(const Mesh& mesh, const std::vector<BoneTransform>& bones)
{
    std::vector<ModelVertex> out(mesh.triangles.size() * Corners);
    EXPECT_TRUE(ExpandSkinned(mesh, bones, SomeRecipe(), SomeLook(), out));
    return out;
}

void ExpectSameVertices(std::span<const ModelVertex> got, std::span<const ModelVertex> want)
{
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t index = 0; index < got.size(); ++index)
    {
        EXPECT_EQ(got[index].position, want[index].position) << "vertex " << index;
        EXPECT_EQ(got[index].uv, want[index].uv) << "vertex " << index;
        EXPECT_EQ(got[index].color, want[index].color) << "vertex " << index;
    }
}

void ExpectSameCommands(std::span<const ModelDrawCommand> got, std::span<const ModelDrawCommand> want)
{
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t index = 0; index < got.size(); ++index)
    {
        EXPECT_EQ(got[index].state, want[index].state) << "command " << index;
        EXPECT_EQ(got[index].firstVertex, want[index].firstVertex) << "command " << index;
        EXPECT_EQ(got[index].vertexCount, want[index].vertexCount) << "command " << index;
        EXPECT_EQ(got[index].operation, want[index].operation) << "command " << index;
        EXPECT_EQ(got[index].fog, want[index].fog) << "command " << index;
        EXPECT_EQ(got[index].textureEnv, want[index].textureEnv) << "command " << index;
        EXPECT_FALSE(got[index].skinned.has_value()) << "command " << index;
    }
}

TEST(ModelBatchSkinned, RecordsASkinnedDrawWithItsPalette)
{
    ModelBatch batch;
    batch.Begin(SomePass());
    batch.SetState(TexturedState(ModelBlend::Alpha));
    const std::vector<BoneTransform> bones = TwoBones();
    const Mesh mesh = TwoTriangleMesh();
    const PaletteId palette = batch.AddPalette(bones);
    batch.SkinnedTriangles(MeshKey{7, 2}, mesh, palette, SomeRecipe(), SomeLook());

    ASSERT_EQ(batch.Commands().size(), 1u);
    const ModelDrawCommand& command = batch.Commands()[0];
    ASSERT_TRUE(command.skinned.has_value());
    EXPECT_EQ(command.vertexCount, 2 * Corners);
    EXPECT_EQ(command.state.texture, SomeSlot);
    EXPECT_EQ(command.state.blend, ModelBlend::Alpha);
    EXPECT_EQ(command.skinned->key, (MeshKey{7, 2}));
    EXPECT_EQ(command.skinned->mesh, &mesh);
    EXPECT_EQ(command.skinned->palette, palette);
    EXPECT_TRUE(command.skinned->look.lit);
    EXPECT_TRUE(batch.Vertices().empty());
    EXPECT_EQ(batch.SkinnedDrawCount(), 1u);
    ASSERT_EQ(batch.Palette(palette).size(), bones.size());
    EXPECT_EQ(batch.Palette(palette)[1], bones[1]);
    EXPECT_EQ(batch.PaletteBones().size(), bones.size());

    batch.Begin(SomePass());
    EXPECT_TRUE(batch.PaletteBones().empty());
    EXPECT_EQ(batch.SkinnedDrawCount(), 0u);
}

TEST(ModelBatchSkinned, ASkinnedDrawMergesWithNothing)
{
    ModelBatch batch;
    batch.Begin(SomePass());
    const std::vector<BoneTransform> bones = TwoBones();
    const Mesh mesh = TwoTriangleMesh();
    const PaletteId palette = batch.AddPalette(bones);
    batch.SkinnedTriangles(MeshKey{1, 0}, mesh, palette, SomeRecipe(), SomeLook());
    batch.SkinnedTriangles(MeshKey{1, 0}, mesh, palette, SomeRecipe(), SomeLook());
    batch.Triangle(TriangleAt(1));

    ASSERT_EQ(batch.Commands().size(), 3u);
    EXPECT_FALSE(batch.Commands()[2].skinned.has_value());
    EXPECT_EQ(batch.Commands()[2].vertexCount, Corners);
}

TEST(ModelBatchSkinned, RecordsNothingForAnEmptyMesh)
{
    ModelBatch batch;
    batch.Begin(SomePass());
    const PaletteId palette = batch.AddPalette(TwoBones());
    batch.SkinnedTriangles(MeshKey{1, 0}, Mesh{}, palette, SomeRecipe(), SomeLook());
    EXPECT_TRUE(batch.Commands().empty());
    EXPECT_EQ(batch.SkinnedDrawCount(), 0u);
}

TEST(ModelBatchSkinned, ExpandingABatchWithoutSkinnedDrawsChangesNothing)
{
    ModelBatch batch;
    batch.Begin(SomePass());
    batch.SetState(TexturedState());
    batch.Triangle(TriangleAt(1));
    batch.SetFog(ModelFog{});
    batch.ApplyState(TexturedState(ModelBlend::Additive));
    batch.Triangle(TriangleAt(2));
    batch.SetTextureEnv(TextureEnvMode::Add);
    batch.ApplyOperation(TexturedState(ModelBlend::Alpha), ModelStateOperation::Blend);
    batch.Triangle(TriangleAt(3));

    ModelBatch expanded;
    ExpandSkinnedDraws(batch, expanded);
    ExpectSameVertices(expanded.Vertices(), batch.Vertices());
    ExpectSameCommands(expanded.Commands(), batch.Commands());
}

TEST(ModelBatchSkinned, ExpandingGivesWhatTrianglesWrite)
{
    const std::vector<BoneTransform> bones = TwoBones();
    const Mesh mesh = TwoTriangleMesh();
    const std::vector<ModelVertex> skinned = Expanded(mesh, bones);

    ModelBatch recorded;
    recorded.Begin(SomePass());
    recorded.SetState(TexturedState());
    recorded.Triangle(TriangleAt(1));
    const PaletteId palette = recorded.AddPalette(bones);
    recorded.SkinnedTriangles(MeshKey{3, 1}, mesh, palette, SomeRecipe(), SomeLook());
    recorded.Triangle(TriangleAt(2));
    recorded.SetState(TexturedState(ModelBlend::Additive));
    recorded.SkinnedTriangles(MeshKey{3, 1}, mesh, palette, SomeRecipe(), SomeLook());

    ModelBatch today;
    today.Begin(SomePass());
    today.SetState(TexturedState());
    today.Triangle(TriangleAt(1));
    std::ranges::copy(skinned, today.Triangles(2).begin());
    today.Triangle(TriangleAt(2));
    today.SetState(TexturedState(ModelBlend::Additive));
    std::ranges::copy(skinned, today.Triangles(2).begin());

    ModelBatch expanded;
    ExpandSkinnedDraws(recorded, expanded);
    ASSERT_EQ(today.Commands().size(), 2u);
    ExpectSameVertices(expanded.Vertices(), today.Vertices());
    ExpectSameCommands(expanded.Commands(), today.Commands());
}

TEST(ModelBatchSkinned, ADrawWithAMissingBoneIsLeftOut)
{
    const Mesh mesh = TwoTriangleMesh();
    ModelBatch recorded;
    recorded.Begin(SomePass());
    recorded.Triangle(TriangleAt(1));
    const std::vector<BoneTransform> bones = TwoBones();
    const PaletteId tooSmall = recorded.AddPalette(std::span(bones).first(1));
    recorded.SkinnedTriangles(MeshKey{3, 1}, mesh, tooSmall, SomeRecipe(), SomeLook());
    recorded.Triangle(TriangleAt(2));

    ModelBatch expanded;
    ExpandSkinnedDraws(recorded, expanded);
    ASSERT_EQ(expanded.Commands().size(), 1u);
    EXPECT_EQ(expanded.Vertices().size(), 2 * Corners);
}
} // namespace
