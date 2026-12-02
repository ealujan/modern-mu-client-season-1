#include "Models/Cloth.h"

#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// The mesh cloth (vtable 0x6b8d04: 0x455ea0, 0x4564c0, 0x4565f0 and 0x4568f0), with literal vectors from the ASM of
// c32bbd5f, without running the original (08 P-C330).
namespace
{
using Client::Crt::CrtRandom;
using Client::Math::BoneTransform;
using Client::Models::Cloth;
using Client::Models::ClothBody;
using Client::Models::ClothSpring;
using Client::Models::ClothWorld;

constexpr std::int32_t Bone = 0x12;
constexpr std::uint32_t StrongGravity = 0x400;

// A square of two triangles: vertices 1 and 2 on the cloth's bone, 0 and 3 on another.
Client::Data::Models::Mesh Square()
{
    Client::Data::Models::Mesh mesh;
    mesh.vertices = {{1, {}}, {Bone, {}}, {Bone, {}}, {1, {}}};
    mesh.triangles = {{3, {1, 2, 3, 0}, {}, {}}, {3, {1, 3, 0, 0}, {}, {}}};
    return mesh;
}

const std::vector<glm::vec3> SquareVertices{
    {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 10.0f}, {12.0f, 0.0f, 10.0f}, {12.0f, 0.0f, 0.0f}};

void ExpectSpring(const ClothSpring& spring, std::int16_t a, std::int16_t b, float rest, std::uint8_t flags)
{
    EXPECT_EQ(spring.a, a);
    EXPECT_EQ(spring.b, b);
    EXPECT_FLOAT_EQ(spring.rest, rest);
    EXPECT_FLOAT_EQ(spring.shortest, static_cast<float>(static_cast<double>(rest) * 0.5));
    EXPECT_EQ(spring.flags, flags);
}

// 0x455ea0: one particle per vertex, the one on bone 0x12 anchored, and the springs in edge order.
TEST(MeshClothTest, TheBuildTakesOneParticlePerVertexAndTheSidesInOrder)
{
    Cloth cloth;
    cloth.BuildOnTheMesh(Square(), 2, Bone, StrongGravity, SquareVertices);

    EXPECT_EQ(cloth.Mesh(), 2);
    EXPECT_EQ(cloth.Flags(), StrongGravity);
    EXPECT_EQ(cloth.Columns(), 0);
    const auto particles = cloth.Particles();
    ASSERT_EQ(particles.size(), 4u);
    EXPECT_FALSE(particles[0].anchored);
    EXPECT_TRUE(particles[1].anchored);
    EXPECT_TRUE(particles[2].anchored);
    EXPECT_FALSE(particles[3].anchored);
    EXPECT_EQ(particles[2].position, glm::vec3(12.0f, 0.0f, 10.0f));
    // The first triangle: (1, 2) with |Δx| = 12 > 10 (3), (2, 3) with 0 (6) and (3, 1); its neighbour across (1, 3) is
    // vertex 0, which 0x456101 (JLE) does not link (Q-C861). The second: (1, 3) and its neighbour across (3, 1) in the
    // first, 2, which gives (0, 2) with the edge's flags; (3, 0) and (0, 1).
    const float diagonal = std::sqrt(244.0f);
    const auto springs = cloth.Springs();
    ASSERT_EQ(springs.size(), 7u);
    ExpectSpring(springs[0], 1, 2, 12.0f, 3);
    ExpectSpring(springs[1], 2, 3, 10.0f, 6);
    ExpectSpring(springs[2], 3, 1, diagonal, 3);
    ExpectSpring(springs[3], 1, 3, diagonal, 3);
    ExpectSpring(springs[4], 0, 2, diagonal, 3);
    ExpectSpring(springs[5], 3, 0, 12.0f, 3);
    ExpectSpring(springs[6], 0, 1, 10.0f, 6);
}

// 0x456470 only looks at (c, d): a neighbour that already has its spring in that direction is not repeated; and one
// beyond L · 1.2f (0x6b8bb0) is not linked.
TEST(MeshClothTest, ANeighbourIsLinkedOnceAndOnlyWhenClose)
{
    Client::Data::Models::Mesh mesh = Square();
    mesh.triangles.push_back(mesh.triangles[1]);
    Cloth repeated;
    repeated.BuildOnTheMesh(mesh, 2, Bone, StrongGravity, SquareVertices);
    // The third triangle repeats the second's edges, but (0, 2) is already there.
    EXPECT_EQ(repeated.Springs().size(), 10u);

    std::vector<glm::vec3> stretched = SquareVertices;
    stretched[0] = {-30.0f, 0.0f, 0.0f};
    Cloth far;
    far.BuildOnTheMesh(Square(), 2, Bone, StrongGravity, stretched);
    EXPECT_EQ(far.Springs().size(), 6u);
}

// Q-C861: without vertex 0, the two triangles link each other as neighbours, and 0x456470 does not see (2, 4) when
// looking for (4, 2).
TEST(MeshClothTest, TheReverseNeighbourIsLinkedAgain)
{
    Client::Data::Models::Mesh mesh;
    mesh.vertices = {{1, {}}, {Bone, {}}, {Bone, {}}, {1, {}}, {1, {}}};
    mesh.triangles = {{3, {1, 2, 3, 0}, {}, {}}, {3, {1, 3, 4, 0}, {}, {}}};
    std::vector<glm::vec3> vertices{{50.0f, 50.0f, 50.0f}};
    vertices.insert(vertices.end(), SquareVertices.begin(), SquareVertices.end());
    Cloth cloth;
    cloth.BuildOnTheMesh(mesh, 2, Bone, StrongGravity, vertices);

    const float diagonal = std::sqrt(244.0f);
    const auto springs = cloth.Springs();
    ASSERT_EQ(springs.size(), 8u);
    ExpectSpring(springs[2], 3, 1, diagonal, 3);
    ExpectSpring(springs[3], 2, 4, diagonal, 3);
    ExpectSpring(springs[4], 1, 3, diagonal, 3);
    ExpectSpring(springs[5], 4, 2, diagonal, 3);
}

// One step: the 4 of the counter protection (0x4565f0), the same force for all loose particles with |c % 10| (V = 30,
// N = 4: c = 303 % 4 = 3, weight 4), the strong gravity (· 180) and the anchoring to 0x5786f9c.
TEST(MeshClothTest, AStepPushesEveryParticleAlikeAndAnchorsToTheMesh)
{
    Cloth cloth;
    cloth.BuildOnTheMesh(Square(), 2, Bone, StrongGravity, SquareVertices);
    ClothWorld world;
    world.windBase = 0.5f;
    world.logicSteps = 30;
    std::vector<glm::vec3> moved = SquareVertices;
    moved[1] += glm::vec3(1.0f, 2.0f, 3.0f);
    moved[2] += glm::vec3(1.0f, 2.0f, 3.0f);
    const std::vector<BoneTransform> bones(Bone + 1, BoneTransform(1.0f));
    const ClothBody body{.bones = bones, .angles = {0.0f, 0.0f, 90.0f}, .meshVertices = moved};

    ASSERT_TRUE(cloth.Step(0.005f, body, world, Client::Models::ClothWindSource::Base));

    CrtRandom expected(1);
    for (int i = 0; i < 4; ++i)
        static_cast<void>(expected.Next());
    EXPECT_EQ(world.random.State(), expected.State());
    const auto particles = cloth.Particles();
    EXPECT_EQ(particles[1].position, moved[1]);
    EXPECT_EQ(particles[2].position, moved[2]);
    // With angle 90 the wind is all in x (−0.5). 400 · (4 · wind) · 0.005 = 8 · wind, on both loose ones alike.
    EXPECT_FLOAT_EQ(world.wind.x, -0.5f);
    EXPECT_NEAR(particles[0].velocity.x, 8.0f * world.wind.x, 1e-5f);
    EXPECT_FLOAT_EQ(particles[0].velocity.x, particles[3].velocity.x);
    EXPECT_FLOAT_EQ(particles[0].velocity.y, particles[3].velocity.y);
    const double gravity = static_cast<double>(0.0025f) * static_cast<double>(9.8f) * 180.0;
    EXPECT_FLOAT_EQ(particles[0].velocity.z, static_cast<float>(400.0 * -gravity * 0.005));
}

// 0x4568f0: each particle to its vertex; with fewer vertices, nothing.
TEST(MeshClothTest, TheDrawWritesTheParticlesOverTheMesh)
{
    Cloth cloth;
    cloth.BuildOnTheMesh(Square(), 2, Bone, StrongGravity, SquareVertices);
    std::vector<glm::vec3> vertices(4, glm::vec3(-1.0f));
    cloth.WriteTheMesh(vertices);
    EXPECT_EQ(vertices, SquareVertices);
    std::vector<glm::vec3> shorter(3, glm::vec3(-1.0f));
    cloth.WriteTheMesh(shorter);
    EXPECT_EQ(shorter[0], glm::vec3(-1.0f));
}

TEST(MeshClothTest, TheGridClothIsNotOnAMesh)
{
    const Cloth cloth;
    EXPECT_EQ(cloth.Mesh(), -1);
}

// The grid of the pants 0x1424 (0x60d27d): bone 0x11, from (0, 9, 7), 5 · 8, 45 · 85, flags 0x1406 (narrower at the
// top, flat), on mesh 2 of t_PantMale19.bmd's size: 40 vertices, 18 normals, 40 texture coordinates, 56 triangles.
constexpr std::int32_t GridBone = 0x11;
const Client::Models::ClothShape PantsGrid{.bone = GridBone,
                                           .anchor = {0.0f, 9.0f, 7.0f},
                                           .columns = 5,
                                           .rows = 8,
                                           .width = 45.0f,
                                           .height = 85.0f,
                                           .flags = 0x1406};

Client::Data::Models::Mesh PantsMesh()
{
    Client::Data::Models::Mesh mesh;
    mesh.vertices.resize(40);
    mesh.normals.resize(18);
    mesh.texCoords.resize(40);
    mesh.triangles.resize(56);
    return mesh;
}

// 0x4561d0: 0x454a50 with 0x10000000, whose +0x10 (0x456580) writes each particle's provisional place as (z, −y, x) on
// the cloth's bone; then each triangle is half of a square of the grid, with its corners' texture coordinates and the
// normal (18 · i / 5 + 18 · j / 8) / 3.
TEST(MeshClothTest, TheGridOnTheMeshWritesItsVerticesTrianglesAndTextureCoordinates)
{
    const std::vector<BoneTransform> bones(GridBone + 1, BoneTransform(1.0f));
    const ClothBody body{.bones = bones};
    Client::Data::Models::Mesh mesh = PantsMesh();
    Cloth cloth;
    cloth.BuildTheGridOnTheMesh(PantsGrid, 2, body, mesh);

    EXPECT_EQ(cloth.Mesh(), 2);
    EXPECT_EQ(cloth.Flags(), Client::Models::GridOnTheMesh | 0x1406u);
    EXPECT_EQ(cloth.Columns(), 5);
    EXPECT_EQ(cloth.Rows(), 8);
    const auto particles = cloth.Particles();
    ASSERT_EQ(particles.size(), 40u);
    for (std::size_t vertex = 0; vertex < mesh.vertices.size(); ++vertex)
        EXPECT_EQ(mesh.vertices[vertex].bone, GridBone) << vertex;
    // Row 0 was anchored again after the build; from row 1, the particle is still at its provisional place.
    for (std::size_t vertex = 5; vertex < mesh.vertices.size(); ++vertex)
    {
        const glm::vec3 place = particles[vertex].position;
        EXPECT_EQ(mesh.vertices[vertex].position, (std::array{place.z, -place.y, place.x})) << vertex;
    }
    // Square 0: (0, 1, 5) and (1, 6, 5); the last, square 27 (column 3, row 6): (33, 34, 38) and (34, 39, 38).
    const auto& first = mesh.triangles[0];
    EXPECT_EQ(first.vertices, (std::array<std::int16_t, 4>{0, 1, 5, 0}));
    EXPECT_EQ(first.normals, (std::array<std::int16_t, 4>{0, 1, 0, 0}));
    EXPECT_EQ(first.texCoords, (std::array<std::int16_t, 4>{0, 1, 5, 0}));
    EXPECT_EQ(mesh.triangles[1].vertices, (std::array<std::int16_t, 4>{1, 6, 5, 0}));
    EXPECT_EQ(mesh.triangles[1].normals, (std::array<std::int16_t, 4>{1, 1, 0, 0}));
    EXPECT_EQ(mesh.triangles[54].vertices, (std::array<std::int16_t, 4>{33, 34, 38, 0}));
    EXPECT_EQ(mesh.triangles[55].vertices, (std::array<std::int16_t, 4>{34, 39, 38, 0}));
    EXPECT_EQ(mesh.triangles[55].normals, (std::array<std::int16_t, 4>{9, 9, 8, 0}));
    EXPECT_EQ(mesh.texCoords[6].u, 0.25f);
    EXPECT_EQ(mesh.texCoords[6].v, static_cast<float>(1.0 / 7.0));
    EXPECT_EQ(mesh.texCoords[39].u, 1.0f);
    EXPECT_EQ(mesh.texCoords[39].v, 1.0f);
}

// 0x4564c0 and 0x4565f0 with 0x10000000 go to the grid's 0x455020 and 0x4552a0: it steps as the grid of the same
// shape, with the same rand(), and 0x4568f0 writes its particles over the mesh.
TEST(MeshClothTest, TheGridOnTheMeshStepsAsTheGrid)
{
    const std::vector<BoneTransform> bones(GridBone + 1, BoneTransform(1.0f));
    const ClothBody body{.bones = bones, .angles = {0.0f, 0.0f, 45.0f}};
    Client::Data::Models::Mesh mesh = PantsMesh();
    Cloth onTheMesh;
    onTheMesh.BuildTheGridOnTheMesh(PantsGrid, 2, body, mesh);
    Cloth grid;
    grid.Build(PantsGrid, body);
    ClothWorld meshWorld{.random = CrtRandom(7)};
    ClothWorld gridWorld{.random = CrtRandom(7)};

    ASSERT_TRUE(onTheMesh.Simulate(0.005f, 5, body, meshWorld, Client::Models::ClothWindSource::Base));
    ASSERT_TRUE(grid.Simulate(0.005f, 5, body, gridWorld, Client::Models::ClothWindSource::Base));

    EXPECT_EQ(meshWorld.random.State(), gridWorld.random.State());
    ASSERT_EQ(onTheMesh.Particles().size(), grid.Particles().size());
    for (std::size_t k = 0; k < grid.Particles().size(); ++k)
    {
        EXPECT_EQ(onTheMesh.Particles()[k].position, grid.Particles()[k].position) << k;
        EXPECT_EQ(onTheMesh.Particles()[k].anchored, grid.Particles()[k].anchored) << k;
    }
    std::vector<glm::vec3> vertices(40);
    onTheMesh.WriteTheMesh(vertices);
    EXPECT_EQ(vertices[39], grid.Particles()[39].position);
}
} // namespace
