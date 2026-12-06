#include "Actors/Drawing/PartCloth.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"

#include "Actors/Drawing/CharacterCloth.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Models/Cloth.h"
#include "Models/Skinning.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The cloth of the pants 0x1424, 0x1425 and 0x1428 on a worn part (0x60d18b..0x60d425 of 0x60cf70), with the
// constants of the ASM of c32bbd5f, without running the original (08 P-C22 f).
namespace
{
using Client::Actors::Drawing::CharacterCloth;
using Client::Actors::Drawing::PartCloth;
using Client::Actors::Drawing::PartClothFrame;
using Client::Crt::CrtRandom;
using Client::Math::BoneTransform;
using Client::Models::ClothBody;
using Client::Models::ClothWorld;
using Client::Models::SkinnedMesh;
using Client::Render::TextureSlot;

constexpr std::uint16_t GridPants = 0x1424;
constexpr std::uint16_t MeshPants = 0x1425;
constexpr std::uint16_t WideGridPants = 0x1428;
constexpr std::uint16_t PlainPants = 0x1413;
constexpr std::size_t PantsSlot = 3;

// A mesh of `vertices` vertices on bone `bone`, as many texture coordinates, 18 normals and `triangles` triangles.
Client::Data::Models::Mesh MeshOf(std::size_t vertices, std::size_t triangles, std::int16_t bone)
{
    Client::Data::Models::Mesh mesh;
    mesh.vertices.assign(vertices, Client::Data::Models::Vertex{.bone = bone});
    mesh.normals.resize(18);
    mesh.texCoords.resize(vertices);
    mesh.triangles.resize(triangles);
    for (auto& triangle : mesh.triangles)
        triangle.vertices = {0, 1, 2, 0};
    return mesh;
}

// The pants' record: a mesh, the hidden one, the grid's (5 · 8, t_PantMale19.bmd, or 7 · 5, PantMale23.bmd) and, on
// 0x1425, mesh 3 with its first two vertices on bone 2, where the cloth hangs.
Client::Data::Models::Model PantsRecord(std::uint16_t model)
{
    Client::Data::Models::Model record;
    record.meshes = {MeshOf(3, 1, 0), MeshOf(3, 1, 0)};
    if (model == WideGridPants)
        record.meshes.push_back(MeshOf(35, 48, 48));
    else
        record.meshes.push_back(MeshOf(40, 56, 48));
    if (model == MeshPants)
    {
        Client::Data::Models::Mesh cloth = MeshOf(4, 2, 45);
        cloth.vertices[1].bone = 2;
        cloth.vertices[2].bone = 2;
        cloth.triangles = {{3, {1, 2, 3, 0}, {}, {}}, {3, {1, 3, 0, 0}, {}, {}}};
        record.meshes.push_back(cloth);
    }
    return record;
}

// What 0x4ebc80 left of `record`: each vertex somewhere of its own.
std::vector<SkinnedMesh> SkinnedOf(const Client::Data::Models::Model& record)
{
    std::vector<SkinnedMesh> meshes;
    for (const auto& mesh : record.meshes)
    {
        SkinnedMesh skinned;
        for (std::size_t vertex = 0; vertex < mesh.vertices.size(); ++vertex)
            skinned.positions.emplace_back(static_cast<float>(vertex) * 12.0f, 0.0f, static_cast<float>(vertex));
        skinned.normals.assign(mesh.normals.size(), glm::vec3(0.0f, 0.0f, 1.0f));
        meshes.push_back(skinned);
    }
    return meshes;
}

class PartClothTest : public testing::Test
{
protected:
    PartClothFrame Frame(PartCloth& cloth, std::uint16_t model, std::vector<SkinnedMesh>& meshes)
    {
        const Client::Data::Models::Model record = PantsRecord(model);
        const auto frame = cloth.Frame(model, record, Texture, meshes, Body(), m_world, 0);
        EXPECT_TRUE(frame.HasValue()) << frame.Error();
        return frame.HasValue() ? frame.Value() : PartClothFrame::None;
    }

    [[nodiscard]] ClothBody Body() const
    {
        return ClothBody{.bones = m_bones, .angles = {0.0f, 0.0f, 30.0f}, .position = {100.0f, 200.0f, 0.0f}};
    }

    static constexpr TextureSlot Texture{0x3a1};
    std::vector<BoneTransform> m_bones = std::vector<BoneTransform>(0x14, BoneTransform(1.0f));
    ClothWorld m_world{.random = CrtRandom(5)};
};

// 0x60d198..0x60d1b0
TEST_F(PartClothTest, OnlyThreePantsPutAClothOnThePart)
{
    EXPECT_TRUE(Client::Actors::Drawing::PutsAClothOnThePart(GridPants));
    EXPECT_TRUE(Client::Actors::Drawing::PutsAClothOnThePart(MeshPants));
    EXPECT_TRUE(Client::Actors::Drawing::PutsAClothOnThePart(WideGridPants));
    EXPECT_FALSE(Client::Actors::Drawing::PutsAClothOnThePart(PlainPants));
    EXPECT_FALSE(Client::Actors::Drawing::PutsAClothOnThePart(0x1429));
}

// 0x60d27d..0x60d29b: the +0x20 (0x4561d0) on mesh 2 with (bone 0x11, (0, 9, 7), 5, 8, 45, 85, 0x62a, 0x62a, 0x1406),
// the sphere (0, −15, −20) of radius 30 on bone 2; then the five steps and the +0x18 over mesh 2.
TEST_F(PartClothTest, The1424HangsAGridOfFiveByEightFromBone17)
{
    PartCloth cloth;
    const Client::Data::Models::Model record = PantsRecord(GridPants);
    std::vector<SkinnedMesh> meshes = SkinnedOf(record);

    EXPECT_EQ(Frame(cloth, GridPants, meshes), PartClothFrame::Written);

    ASSERT_TRUE(cloth.Cloth().has_value());
    const Client::Models::Cloth& built = *cloth.Cloth();
    EXPECT_EQ(built.Mesh(), 2);
    EXPECT_EQ(built.Bone(), 0x11);
    EXPECT_EQ(built.Columns(), 5);
    EXPECT_EQ(built.Rows(), 8);
    EXPECT_EQ(built.Flags(), Client::Models::GridOnTheMesh | 0x1406u);
    EXPECT_EQ(built.Front(), TextureSlot{0x62a});
    EXPECT_EQ(built.Back(), TextureSlot{0x62a});
    ASSERT_EQ(built.Spheres().size(), 1u);
    EXPECT_EQ(built.Spheres()[0].local, glm::vec3(0.0f, -15.0f, -20.0f));
    EXPECT_EQ(built.Spheres()[0].radius, 30.0f);
    EXPECT_EQ(built.Spheres()[0].bone, 2);
    for (std::size_t vertex = 0; vertex < meshes[2].positions.size(); ++vertex)
        EXPECT_EQ(meshes[2].positions[vertex], built.Particles()[vertex].position) << vertex;
    // The record it wrote, mesh 2 a grid; the others as they were.
    const Client::Data::Models::Model* written = cloth.ModelOf(GridPants);
    ASSERT_NE(written, nullptr);
    EXPECT_EQ(written->meshes[2].triangles[1].vertices, (std::array<std::int16_t, 4>{1, 6, 5, 0}));
    EXPECT_EQ(written->meshes[2].vertices[7].bone, 0x11);
    EXPECT_EQ(written->meshes[0].triangles[0].vertices, record.meshes[0].triangles[0].vertices);
    EXPECT_EQ(cloth.ModelOf(WideGridPants), nullptr);
}

// 0x60d31c..0x60d348: 7 · 5, 50 · 100, with the texture the record gives mesh 2.
TEST_F(PartClothTest, The1428HangsAGridOfSevenByFiveWithItsOwnTexture)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(WideGridPants));

    EXPECT_EQ(Frame(cloth, WideGridPants, meshes), PartClothFrame::Written);

    ASSERT_TRUE(cloth.Cloth().has_value());
    EXPECT_EQ(cloth.Cloth()->Columns(), 7);
    EXPECT_EQ(cloth.Cloth()->Rows(), 5);
    EXPECT_EQ(cloth.Cloth()->Front(), Texture);
    EXPECT_EQ(cloth.Cloth()->Back(), Texture);
    EXPECT_EQ(cloth.Cloth()->Spheres().size(), 1u);
    EXPECT_NE(cloth.ModelOf(WideGridPants), nullptr);
}

// 0x60d2bc..0x60d2fd: the +0x24 (0x455ea0) on mesh 3, bone 2, flags 0x20000400, and five spheres down bone 2.
TEST_F(PartClothTest, The1425PutsTheClothOnMeshThreeWithFiveSpheres)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(MeshPants));

    EXPECT_EQ(Frame(cloth, MeshPants, meshes), PartClothFrame::Written);

    ASSERT_TRUE(cloth.Cloth().has_value());
    const Client::Models::Cloth& built = *cloth.Cloth();
    EXPECT_EQ(built.Mesh(), 3);
    EXPECT_EQ(built.Bone(), 2);
    EXPECT_EQ(built.Flags(), 0x20000400u);
    ASSERT_EQ(built.Spheres().size(), 5u);
    EXPECT_EQ(built.Spheres()[0].local, glm::vec3(0.0f, 0.0f, -15.0f));
    EXPECT_EQ(built.Spheres()[0].radius, 22.0f);
    EXPECT_EQ(built.Spheres()[4].local, glm::vec3(0.0f, 0.0f, -69.0f));
    EXPECT_EQ(built.Spheres()[4].radius, 26.0f);
    // The vertices of bone 2 stay where 0x4ebc80 put them.
    EXPECT_EQ(meshes[3].positions[1], glm::vec3(12.0f, 0.0f, 1.0f));
    EXPECT_EQ(cloth.ModelOf(MeshPants), nullptr);
}

// 0x455f06: 0x455ea0 without mesh 3 builds nothing.
TEST_F(PartClothTest, WithoutMeshThreeThe1425Cuts)
{
    PartCloth cloth;
    const Client::Data::Models::Model record = PantsRecord(GridPants);
    std::vector<SkinnedMesh> meshes = SkinnedOf(record);

    const auto frame = cloth.Frame(MeshPants, record, Texture, meshes, Body(), m_world, 0);

    ASSERT_FALSE(frame.HasValue());
    EXPECT_NE(frame.Error().find("0x455f06"), std::string::npos);
    EXPECT_FALSE(cloth.Cloth().has_value());
}

// 0x60d3e4: five steps of 0x4552a0, each with the 4 rand() of the counter's access, on any map but the login's.
TEST_F(PartClothTest, AFrameDrawsTwentyRandOfTheWorld)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(GridPants));

    (void)Frame(cloth, GridPants, meshes);

    CrtRandom expected(5);
    expected.Discard(20);
    EXPECT_EQ(m_world.random.State(), expected.State());
}

// ADR 0030: at 60 each frame runs the same two shorter steps of the five (0x60d3d7): 45 frames draw 18 frames' rand().
TEST_F(PartClothTest, AtSixtyEachFrameRunsTheSameSteps)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(GridPants));
    const Client::Data::Models::Model record = PantsRecord(GridPants);
    Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    for (int frame = 0; frame < 45; ++frame)
    {
        sixty.Advance();
        ASSERT_TRUE(cloth.Frame(GridPants, record, Texture, meshes, Body(), m_world, 0, sixty).HasValue());
    }
    CrtRandom expected(5);
    expected.Discard(18 * 20);
    EXPECT_EQ(m_world.random.State(), expected.State());
}

// 0x60d3c8: with a model that puts none, 0x4fb1a0(0, object, part). The record stays written.
TEST_F(PartClothTest, APartThatNoLongerPutsAClothReleasesIt)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(GridPants));
    (void)Frame(cloth, GridPants, meshes);
    std::vector<SkinnedMesh> plain = SkinnedOf(PantsRecord(GridPants));
    const std::vector<SkinnedMesh> skinned = plain;

    EXPECT_EQ(Frame(cloth, PlainPants, plain), PartClothFrame::Released);

    EXPECT_FALSE(cloth.Cloth().has_value());
    EXPECT_EQ(plain[2].positions, skinned[2].positions);
    EXPECT_NE(cloth.ModelOf(GridPants), nullptr);
}

// Between original frames: the particles as they were left, without a step or a rand().
TEST_F(PartClothTest, BetweenFramesTheClothIsWrittenWithoutAStep)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(GridPants));
    (void)Frame(cloth, GridPants, meshes);
    const std::uint32_t state = m_world.random.State();
    std::vector<SkinnedMesh> again = SkinnedOf(PantsRecord(GridPants));

    EXPECT_EQ(cloth.DrawCurrent(again, Body()), PartClothFrame::Written);

    EXPECT_EQ(again[2].positions, meshes[2].positions);
    EXPECT_EQ(m_world.random.State(), state);
    PartCloth none;
    EXPECT_EQ(none.DrawCurrent(again, Body()), PartClothFrame::None);
}

// A copy (the projected draw of the letter portrait) holds a cloth of its own: releasing it leaves the original's.
TEST_F(PartClothTest, ACopyHoldsAClothOfItsOwn)
{
    PartCloth cloth;
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(GridPants));
    (void)Frame(cloth, GridPants, meshes);

    PartCloth copy = cloth;
    copy.Release();

    EXPECT_TRUE(cloth.Cloth().has_value());
    EXPECT_FALSE(copy.Cloth().has_value());
    EXPECT_NE(copy.ModelOf(GridPants), cloth.ModelOf(GridPants));
}

// 0x4fb1a0(0, object, part) releases the object's cloths (+0x190) and that part's; 0x4fb1a0(character, object, 0),
// every part's as well.
TEST_F(PartClothTest, ReleasingAPartReleasesTheObjectsClothsAndOnlyThatPart)
{
    CharacterCloth character;
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Render::Pass3D{});
    character.FrameTheMonsterCloth(batch, 0x4a, Body(), m_world, 0, 0.0f);
    ASSERT_EQ(character.Cloths().size(), 1u);
    std::vector<SkinnedMesh> meshes = SkinnedOf(PantsRecord(GridPants));
    std::vector<SkinnedMesh> other = SkinnedOf(PantsRecord(GridPants));
    (void)Frame(character.PartAt(PantsSlot), GridPants, meshes);
    (void)Frame(character.PartAt(0), GridPants, other);

    character.ReleaseForThePart(PantsSlot);

    EXPECT_TRUE(character.Cloths().empty());
    EXPECT_FALSE(character.PartAt(PantsSlot).Cloth().has_value());
    EXPECT_TRUE(character.PartAt(0).Cloth().has_value());
    character.ReleaseResources();
    EXPECT_FALSE(character.PartAt(0).Cloth().has_value());
}
} // namespace
