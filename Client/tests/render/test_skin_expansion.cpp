#include "Render/Skin/SkinExpansion.h"

#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Models/Pose.h"
#include "Models/Skinning.h"
#include "Render/ModelVertex.h"
#include "Render/Skin/SkinMath.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/SpriteVertex.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <vector>

// ExpandSkinned against today's path: the Models skinning and the corner walk of CharacterDrawing's TrianglesAt.
namespace
{
using Client::Data::Models::Mesh;
using Client::Math::AngleMatrix;
using Client::Math::BoneTransform;
using Client::Models::ObjectTransform;
using Client::Models::SkinnedMesh;
using Client::Render::Color;
using Client::Render::ExpandSkinned;
using Client::Render::ModelVertex;
using Client::Render::SkinFormula;
using Client::Render::SkinnedLook;
using Client::Render::SkinRecipe;

constexpr float ObjectScale = 1.3f;
constexpr float BoneScale = 1.2f;
constexpr std::size_t Corners = 3;

std::vector<BoneTransform> ThreeBones()
{
    std::vector<BoneTransform> bones{AngleMatrix({17, 33, 71}), AngleMatrix({-23, 5, 130}), AngleMatrix({61, -47, 9})};
    bones[0][3] = {1.5f, -2.25f, 3.125f};
    bones[1][3] = {10.7f, 0.3f, -4.9f};
    bones[2][3] = {-6.1f, 8.2f, 0.7f};
    return bones;
}

Mesh SmallMesh()
{
    Mesh mesh;
    mesh.vertices = {
        {0, {1.1f, 2.3f, 3.7f}}, {1, {-4.2f, 0.6f, 5.9f}}, {2, {7.7f, -8.1f, 0.4f}}, {1, {2.2f, 9.3f, -6.6f}}};
    mesh.normals = {{0, {0.3f, 0.5f, 0.81f}, 0}, {1, {-0.6f, 0.7f, 0.39f}, 1}, {2, {0.9f, -0.2f, 0.4f}, 2}};
    mesh.texCoords = {{0.1f, 0.2f}, {0.35f, 0.45f}, {0.8f, 0.9f}};
    mesh.triangles.resize(3);
    mesh.triangles[0].vertices = {0, 1, 2, 0};
    mesh.triangles[0].normals = {0, 1, 2, 0};
    mesh.triangles[0].texCoords = {0, 1, 2, 0};
    mesh.triangles[1].vertices = {3, 2, 1, 0};
    mesh.triangles[1].normals = {2, 1, 0, 0};
    mesh.triangles[1].texCoords = {2, 2, 1, 0};
    mesh.triangles[2].vertices = {1, 3, 0, 0};
    mesh.triangles[2].normals = {1, 1, 2, 0};
    mesh.triangles[2].texCoords = {1, 0, 0, 0};
    return mesh;
}

ObjectTransform Object()
{
    ObjectTransform object;
    object.position = {100.5f, -20.25f, 7.75f};
    object.scale = ObjectScale;
    return object;
}

// What TrianglesAt writes for each corner, from the skinned mesh.
std::vector<ModelVertex> Today(const Mesh& mesh, const SkinnedMesh& skinned, const SkinnedLook& look)
{
    std::vector<ModelVertex> vertices;
    for (const auto& triangle : mesh.triangles)
    {
        for (std::size_t corner = 0; corner < Corners; ++corner)
        {
            const auto vertex = static_cast<std::size_t>(triangle.vertices[corner]);
            const auto normal = static_cast<std::size_t>(triangle.normals[corner]);
            Color shaded = look.color;
            if (look.lit)
            {
                const float light = Client::Models::NormalLight(skinned.normals[normal]);
                shaded =
                    Color{look.color.red * light, look.color.green * light, look.color.blue * light, look.color.alpha};
            }
            const auto& texCoord = mesh.texCoords[static_cast<std::size_t>(triangle.texCoords[corner])];
            vertices.push_back(
                ModelVertex{skinned.positions[vertex], glm::vec2{texCoord.u, texCoord.v} + look.uvShift, shaded});
        }
    }
    return vertices;
}

void ExpectSame(const std::vector<ModelVertex>& actual, const std::vector<ModelVertex>& expected)
{
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
    {
        EXPECT_TRUE(actual[i].position == expected[i].position) << "position " << i;
        EXPECT_TRUE(actual[i].uv == expected[i].uv) << "uv " << i;
        EXPECT_TRUE(actual[i].color == expected[i].color) << "color " << i;
    }
}

SkinnedLook Look(bool lit, bool shifted)
{
    SkinnedLook look;
    look.color = Color{0.9f, 0.7f, 0.55f, 0.8f};
    look.lit = lit;
    if (shifted)
        look.uvShift = {0.013f, -0.071f};
    return look;
}

SkinnedMesh SkinnedBy(SkinFormula formula, const Mesh& mesh, const std::vector<BoneTransform>& bones)
{
    SkinnedMesh skinned;
    bool skinnedOk = false;
    switch (formula)
    {
    case SkinFormula::Object:
        skinnedOk = Client::Models::SkinMesh(mesh, bones, Object(), skinned);
        break;
    case SkinFormula::World:
        skinnedOk = Client::Models::SkinMeshInWorld(mesh, bones, skinned);
        break;
    case SkinFormula::AroundBones:
        skinnedOk = Client::Models::SkinMeshAroundBones(mesh, bones, Object(), BoneScale, skinned);
        break;
    }
    EXPECT_TRUE(skinnedOk);
    return skinned;
}

SkinRecipe RecipeFor(SkinFormula formula)
{
    return SkinRecipe{formula, Object().position, ObjectScale, BoneScale};
}

void ExpectExpansionMatches(SkinFormula formula, bool lit, bool shifted)
{
    const Mesh mesh = SmallMesh();
    const std::vector<BoneTransform> bones = ThreeBones();
    const SkinnedLook look = Look(lit, shifted);
    std::vector<ModelVertex> out(mesh.triangles.size() * Corners);

    ASSERT_TRUE(ExpandSkinned(mesh, bones, RecipeFor(formula), look, out));

    ExpectSame(out, Today(mesh, SkinnedBy(formula, mesh, bones), look));
}

TEST(SkinExpansionTest, ObjectUnlit)
{
    ExpectExpansionMatches(SkinFormula::Object, false, false);
}

TEST(SkinExpansionTest, ObjectLitAndShifted)
{
    ExpectExpansionMatches(SkinFormula::Object, true, true);
}

TEST(SkinExpansionTest, ObjectLit)
{
    ExpectExpansionMatches(SkinFormula::Object, true, false);
}

TEST(SkinExpansionTest, ObjectShifted)
{
    ExpectExpansionMatches(SkinFormula::Object, false, true);
}

TEST(SkinExpansionTest, WorldUnlit)
{
    ExpectExpansionMatches(SkinFormula::World, false, false);
}

TEST(SkinExpansionTest, WorldLitAndShifted)
{
    ExpectExpansionMatches(SkinFormula::World, true, true);
}

TEST(SkinExpansionTest, AroundBonesUnlit)
{
    ExpectExpansionMatches(SkinFormula::AroundBones, false, false);
}

TEST(SkinExpansionTest, AroundBonesLitAndShifted)
{
    ExpectExpansionMatches(SkinFormula::AroundBones, true, true);
}

TEST(SkinExpansionTest, AroundBonesWithBoneScaleOneIsTheObjectOne)
{
    const Mesh mesh = SmallMesh();
    const std::vector<BoneTransform> bones = ThreeBones();
    SkinRecipe recipe = RecipeFor(SkinFormula::AroundBones);
    recipe.boneScale = 1.0f;
    std::vector<ModelVertex> out(mesh.triangles.size() * Corners);

    ASSERT_TRUE(ExpandSkinned(mesh, bones, recipe, Look(true, false), out));

    ExpectSame(out, Today(mesh, SkinnedBy(SkinFormula::Object, mesh, bones), Look(true, false)));
}

TEST(SkinExpansionTest, AGroundTakesTheSkinnedVerticesToTheFloor)
{
    const Mesh mesh = SmallMesh();
    const std::vector<BoneTransform> bones = ThreeBones();
    constexpr float Spread = 2500.0f;
    SkinRecipe recipe = RecipeFor(SkinFormula::Object);
    recipe.ground = Client::Render::GroundProjection{.origin = Object().position, .spread = Spread};
    std::vector<ModelVertex> out(mesh.triangles.size() * Corners);

    ASSERT_TRUE(ExpandSkinned(mesh, bones, recipe, Look(false, false), out));

    SkinnedMesh flat = SkinnedBy(SkinFormula::Object, mesh, bones);
    for (glm::vec3& position : flat.positions)
        position = Client::Render::FlattenOnTheGround(position, *recipe.ground);
    ExpectSame(out, Today(mesh, flat, Look(false, false)));
}

TEST(SkinExpansionTest, ExpandSkinnedRefusesAMissingBone)
{
    Mesh mesh = SmallMesh();
    mesh.vertices[1].bone = 3;
    const std::vector<BoneTransform> bones = ThreeBones();
    const ModelVertex untouched{{1, 2, 3}, {4, 5}, Color{0.1f, 0.2f, 0.3f, 0.4f}};
    std::vector<ModelVertex> out(mesh.triangles.size() * Corners, untouched);

    EXPECT_FALSE(ExpandSkinned(mesh, bones, RecipeFor(SkinFormula::Object), Look(true, false), out));

    for (const ModelVertex& vertex : out)
    {
        EXPECT_TRUE(vertex.position == untouched.position);
        EXPECT_TRUE(vertex.color == untouched.color);
    }
}

TEST(SkinExpansionTest, ExpandSkinnedRefusesAnOutputOfTheWrongSize)
{
    const Mesh mesh = SmallMesh();
    const std::vector<BoneTransform> bones = ThreeBones();
    const ModelVertex untouched{{1, 2, 3}, {4, 5}, Color{0.1f, 0.2f, 0.3f, 0.4f}};
    const std::size_t exact = mesh.triangles.size() * Corners;

    for (const std::size_t size : {exact - 1, exact + 1})
    {
        std::vector<ModelVertex> out(size, untouched);

        EXPECT_FALSE(ExpandSkinned(mesh, bones, RecipeFor(SkinFormula::Object), Look(true, false), out));

        for (const ModelVertex& vertex : out)
        {
            EXPECT_TRUE(vertex.position == untouched.position);
            EXPECT_TRUE(vertex.color == untouched.color);
        }
    }
}

TEST(SkinExpansionTest, ExpandSkinnedRefusesAMissingNormalBone)
{
    Mesh mesh = SmallMesh();
    mesh.normals[2].bone = 3;
    const std::vector<BoneTransform> bones = ThreeBones();
    std::vector<ModelVertex> out(mesh.triangles.size() * Corners);

    EXPECT_FALSE(ExpandSkinned(mesh, bones, RecipeFor(SkinFormula::World), Look(false, false), out));
}
} // namespace
