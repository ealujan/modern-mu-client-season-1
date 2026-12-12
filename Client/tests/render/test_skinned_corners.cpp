#include "Render/Skin/SkinnedCorners.h"

#include "Data/Models/Model.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <optional>
#include <vector>

namespace
{
using Client::Data::Models::Mesh;
using Client::Render::BonesExist;
using Client::Render::BonesNeeded;
using Client::Render::BuildSkinnedCorners;
using Client::Render::SkinnedCorner;

constexpr float SecondVertexBone = 2.0f;
constexpr float SecondNormalBone = 1.0f;

// Two triangles that share vertices and normals but not their texture coordinates.
Mesh TwoTriangles()
{
    Mesh mesh;
    mesh.vertices = {{0, {1, 2, 3}}, {2, {4, 5, 6}}, {1, {7, 8, 9}}};
    mesh.normals = {{1, {0, 0, 1}, 0}, {0, {1, 0, 0}, 1}};
    mesh.texCoords = {{0.1f, 0.2f}, {0.3f, 0.4f}, {0.5f, 0.6f}};
    mesh.triangles.resize(2);
    mesh.triangles[0].vertices = {0, 1, 2, 0};
    mesh.triangles[0].normals = {0, 0, 1, 0};
    mesh.triangles[0].texCoords = {0, 1, 2, 0};
    mesh.triangles[1].vertices = {2, 1, 0, 0};
    mesh.triangles[1].normals = {1, 1, 0, 0};
    mesh.triangles[1].texCoords = {2, 2, 1, 0};
    return mesh;
}

TEST(SkinnedCornersTest, CornersFollowTheTriangles)
{
    const std::vector<SkinnedCorner> corners = BuildSkinnedCorners(TwoTriangles());

    ASSERT_EQ(corners.size(), 6u);
    EXPECT_EQ(corners[1].position, glm::vec3(4, 5, 6));
    EXPECT_EQ(corners[1].positionBone, SecondVertexBone);
    EXPECT_EQ(corners[1].normal, glm::vec3(0, 0, 1));
    EXPECT_EQ(corners[1].normalBone, SecondNormalBone);
    EXPECT_EQ(corners[1].uv, glm::vec2(0.3f, 0.4f));
    EXPECT_EQ(corners[3].position, glm::vec3(7, 8, 9));
    EXPECT_EQ(corners[3].normal, glm::vec3(1, 0, 0));
    EXPECT_EQ(corners[3].normalBone, 0.0f);
    EXPECT_EQ(corners[3].uv, glm::vec2(0.5f, 0.6f));
    EXPECT_EQ(corners[5].position, glm::vec3(1, 2, 3));
    EXPECT_EQ(corners[5].uv, glm::vec2(0.3f, 0.4f));
}

// The highest bone of TwoTriangles is a vertex's 2.
TEST(SkinnedCornersTest, NeedsOneBonePastTheHighest)
{
    const Mesh mesh = TwoTriangles();

    EXPECT_EQ(BonesNeeded(mesh), 3u);
    EXPECT_TRUE(BonesExist(mesh, 3));
    EXPECT_FALSE(BonesExist(mesh, 2));
}

TEST(SkinnedCornersTest, ANegativeBoneIsInNoPalette)
{
    Mesh mesh = TwoTriangles();
    mesh.normals[1].bone = -1;

    EXPECT_EQ(BonesNeeded(mesh), std::nullopt);
    EXPECT_FALSE(BonesExist(mesh, 3));
}

TEST(SkinnedCornersTest, ACornerIsFortyBytes)
{
    EXPECT_EQ(sizeof(SkinnedCorner), 40u);
}
} // namespace
