#include "Models/MeshTraits.h"

#include "Data/Models/Model.h"
#include "Render/Skin/SkinnedCorners.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <vector>

// What the load reads once of each mesh: its texture script and whether its triangles name only what it has.
namespace
{
using Client::Data::Models::Mesh;
using Client::Data::Models::Model;
using Client::Data::Models::Triangle;
using Client::Models::IndicesInRange;
using Client::Models::MeshTraits;
using Client::Models::ReadMeshTraits;

// Three vertices, normals and UVs, and one triangle over each of them.
Mesh ThreeCornerMesh()
{
    Mesh mesh;
    mesh.vertices.resize(3);
    mesh.normals.resize(3);
    mesh.texCoords.resize(3);
    mesh.triangles = {Triangle{.vertices = {0, 1, 2, 0}, .normals = {2, 1, 0, 0}, .texCoords = {1, 2, 0, 0}}};
    return mesh;
}

TEST(MeshTraitsTest, TrianglesOnTheMeshAreInRange)
{
    EXPECT_TRUE(IndicesInRange(ThreeCornerMesh()));
    EXPECT_TRUE(IndicesInRange(Mesh{}));
}

TEST(MeshTraitsTest, AVertexANormalOrAUvPastTheMeshIsNot)
{
    Mesh vertex = ThreeCornerMesh();
    vertex.triangles[0].vertices[2] = 3;
    Mesh normal = ThreeCornerMesh();
    normal.triangles[0].normals[1] = 3;
    Mesh texCoord = ThreeCornerMesh();
    texCoord.triangles[0].texCoords[0] = 3;
    EXPECT_FALSE(IndicesInRange(vertex));
    EXPECT_FALSE(IndicesInRange(normal));
    EXPECT_FALSE(IndicesInRange(texCoord));
}

TEST(MeshTraitsTest, ANegativeIndexIsNot)
{
    Mesh mesh = ThreeCornerMesh();
    mesh.triangles[0].normals[0] = -1;
    EXPECT_FALSE(IndicesInRange(mesh));
}

// Only the three corners count: the fourth index is read only with polygon 4, which no lab mesh has.
TEST(MeshTraitsTest, TheFourthIndexDoesNotCount)
{
    Mesh mesh = ThreeCornerMesh();
    mesh.triangles[0].vertices[3] = 9;
    EXPECT_TRUE(IndicesInRange(mesh));
}

TEST(MeshTraitsTest, TheLoadChecksEachMeshOnce)
{
    Model model;
    model.meshes = {ThreeCornerMesh(), ThreeCornerMesh()};
    model.meshes[0].textureName = "Monster_H.jpg";
    model.meshes[1].triangles[0].texCoords[2] = 7;
    model.meshes[0].normals[1].bone = 4;
    model.meshes[1].vertices[0].bone = -1;

    const std::vector<MeshTraits> traits = ReadMeshTraits(model);

    ASSERT_EQ(traits.size(), 2u);
    EXPECT_TRUE(traits[0].hidden);
    EXPECT_EQ(traits[0].indicesInRange, std::optional<bool>{true});
    EXPECT_EQ(traits[1].indicesInRange, std::optional<bool>{false});
    EXPECT_FALSE(MeshTraits{}.indicesInRange.has_value());
    EXPECT_EQ(traits[0].bonesNeeded, std::optional<std::size_t>{5});
    EXPECT_EQ(traits[1].bonesNeeded, std::optional<std::size_t>{Client::Render::NoPaletteHasThem});
    EXPECT_FALSE(MeshTraits{}.bonesNeeded.has_value());
}
} // namespace
