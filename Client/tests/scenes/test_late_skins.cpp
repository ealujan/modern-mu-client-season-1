#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/LateSkins.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Kernel/ObjectPass.h"
#include "Kernel/PoseBuffer.h"
#include "Math/HalfLifeMath.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/TextureSlot.h"
#include "Terrain/TerrainCulling.h"
#include "WorldObjects/WorldObjects.h"
#include "WorldObjects/WorldObjectsDrawing.h"

#include "support/CheckedWorldObjectProjection.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The CPU skins of a pass's poses, made only for who reads them (Actors::Drawing::LateSkins), and the world's objects
// drawn skinned with them.
namespace
{
using Client::Actors::Drawing::DrawnObject;
using Client::Actors::Drawing::LateSkins;
using Client::Data::Models::Mesh;
using Client::Data::Models::Model;
using Client::Kernel::PoseBuffer;
using Client::Render::ModelBatch;

constexpr std::uint16_t Small = 1;
constexpr std::uint16_t Wide = 2;   // two meshes, the first as big as Small's
constexpr std::uint16_t Tall = 5;   // one mesh with more vertices than any other's
constexpr std::uint16_t Broken = 6; // its second mesh names a bone it does not have
constexpr std::uint8_t Lorencia = 0;
constexpr std::uint8_t LostTower = 4;
constexpr std::int16_t LostTowerChromed = 3;

// `count` triangles on `bone`, each with its own vertices and normals.
Mesh Triangles(std::size_t count, std::int16_t bone)
{
    Mesh mesh;
    mesh.texCoords = {{0.25f, 0.5f}};
    mesh.textureName = "object.jpg";
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto x = static_cast<float>(index);
        const auto first = static_cast<std::int16_t>(mesh.vertices.size());
        const auto normal = static_cast<std::int16_t>(mesh.normals.size());
        mesh.vertices.insert(mesh.vertices.end(), {{bone, {x, 0, 0}}, {bone, {x + 1, 0, 0}}, {bone, {x, 1, 0.5f}}});
        mesh.normals.push_back({bone, {0.3f, -0.5f, 0.8f}, 0});
        mesh.triangles.push_back(
            {3,
             {first, static_cast<std::int16_t>(first + 1), static_cast<std::int16_t>(first + 2), 0},
             {normal, normal, normal, 0},
             {0, 0, 0, 0}});
    }
    return mesh;
}

// The four models on a skeleton of two bones, with the serial they are given (0: none).
class ObjectModels final : public Client::Models::IModelLibrary
{
public:
    explicit ObjectModels(std::uint64_t serial) : m_serial(serial)
    {
        constexpr std::int16_t MissingBone = 99;
        m_models[Small].meshes = {Triangles(1, 0)};
        m_models[Wide].meshes = {Triangles(1, 1), Triangles(2, 0)};
        m_models[Tall].meshes = {Triangles(4, 0)};
        m_models[Broken].meshes = {Triangles(1, 0), Triangles(1, MissingBone)};
        m_models[LostTowerChromed].meshes = {Triangles(1, 0)};
        Client::Models::SkeletonBone bone;
        bone.parent = -1;
        bone.actions = {{Client::Models::BoneKey{}}};
        bone.actions[0][0].rotation = Client::Math::AngleQuaternion({0.0f, 0.0f, 0.0f});
        m_skeleton.bones = {bone, bone};
        m_skeleton.bones[1].actions[0][0].position = {0.0f, 0.0f, 10.0f};
        m_skeleton.actions = {
            Client::Models::ActionInfo{.repeats = true, .speed = 0.0f, .keyCount = 1, .lockPositions = false}};
    }

    [[nodiscard]] const Model* Find(Client::Models::ModelId model) const override
    {
        const auto found = m_models.find(model.Value());
        return found != m_models.end() ? &found->second : nullptr;
    }
    [[nodiscard]] const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return &m_skeleton;
    }
    [[nodiscard]] std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return m_textures;
    }
    [[nodiscard]] std::uint64_t SerialOf(Client::Models::ModelId) const override
    {
        return m_serial;
    }

private:
    std::uint64_t m_serial;
    std::map<std::uint32_t, Model> m_models;
    Client::Models::Skeleton m_skeleton;
    std::array<Client::Render::TextureSlot, 2> m_textures{Client::Render::TextureSlot{0x300},
                                                          Client::Render::TextureSlot{0x301}};
};

constexpr std::uint64_t SomeSerial = 7;

DrawnObject ObjectOf(std::uint16_t model, float x)
{
    DrawnObject object;
    object.model = model;
    object.transform.position = {x, 2.0f * x, 30.0f};
    object.transform.scale = 1.5f;
    return object;
}

void Publish(PoseBuffer& buffer, const ObjectModels& models, const DrawnObject& object)
{
    ASSERT_TRUE(Client::Actors::Drawing::PublishPose(buffer, models, object, true).HasValue());
}

void ExpectTheSameMeshes(const PoseBuffer& got, const PoseBuffer& want)
{
    ASSERT_EQ(got.meshes.size(), want.meshes.size());
    for (std::size_t index = 0; index < want.meshes.size(); ++index)
    {
        EXPECT_EQ(got.meshes[index].positions, want.meshes[index].positions) << "mesh " << index;
        EXPECT_EQ(got.meshes[index].normals, want.meshes[index].normals) << "mesh " << index;
    }
}

// `skinned` holds skinned draws only, and they expand into the triangles of `triangles`.
void ExpectTheSameTriangles(const ModelBatch& skinned, const ModelBatch& triangles)
{
    EXPECT_TRUE(skinned.Vertices().empty());
    ModelBatch expanded;
    Client::Render::ExpandSkinnedDraws(skinned, expanded);
    EXPECT_FALSE(triangles.Vertices().empty());
    EXPECT_TRUE(
        std::ranges::equal(expanded.Vertices(), triangles.Vertices(), [](const auto& got, const auto& want)
                           { return got.position == want.position && got.uv == want.uv && got.color == want.color; }));
}

// A pose that a bigger one covers, one that a smaller one leaves showing past it, and one that empties a mesh.
TEST(LateSkins, TheMeshesEndAsIfEachPoseHadBeenSkinnedInItsTurn)
{
    const ObjectModels models(SomeSerial);
    const std::vector<std::vector<std::uint16_t>> passes{{Small, Small},      {Small, Wide},         {Wide, Small},
                                                         {Tall, Wide, Small}, {Wide, Broken, Small}, {Broken, Tall}};
    for (const std::vector<std::uint16_t>& pass : passes)
    {
        SCOPED_TRACE(::testing::PrintToString(pass));
        PoseBuffer late;
        PoseBuffer atOnce;
        {
            LateSkins skins(&late);
            float x = 10.0f;
            for (const std::uint16_t model : pass)
            {
                Publish(late, models, ObjectOf(model, x));
                Publish(atOnce, models, ObjectOf(model, x));
                x += 7.0f;
            }
        }
        ExpectTheSameMeshes(late, atOnce);
        EXPECT_EQ(late.bones, atOnce.bones);
    }
}

TEST(LateSkins, AReaderInTheMiddleOfThePassFindsTheMeshesOfThePosesSoFar)
{
    const ObjectModels models(SomeSerial);
    PoseBuffer late;
    PoseBuffer atOnce;
    LateSkins skins(&late);
    Publish(late, models, ObjectOf(Wide, 10.0f));
    Publish(atOnce, models, ObjectOf(Wide, 10.0f));
    EXPECT_EQ(skins.Read().size(), 2u);
    ExpectTheSameMeshes(late, atOnce);
    Publish(late, models, ObjectOf(Small, 20.0f));
    Publish(atOnce, models, ObjectOf(Small, 20.0f));
    static_cast<void>(skins.Read());
    ExpectTheSameMeshes(late, atOnce);
}

TEST(LateSkins, WithoutABufferThereIsNothingToRead)
{
    LateSkins skins(nullptr);
    EXPECT_TRUE(skins.Read().empty());
}

TEST(LateSkins, ABodyOnTheLastPoseIsDrawnSkinned)
{
    const ObjectModels models(SomeSerial);
    PoseBuffer buffer;
    LateSkins skins(&buffer);
    DrawnObject object = ObjectOf(Wide, 10.0f);
    object.vertexLight = true;
    Publish(buffer, models, object);
    ModelBatch skinned;
    skinned.Begin(Client::Render::Pass3D{});
    EXPECT_FALSE(skins.Draw(skinned, models, ObjectOf(Small, 10.0f), {}));
    EXPECT_EQ(skinned.SkinnedDrawCount(), 0u);
    EXPECT_TRUE(skins.Draw(skinned, models, object, {}));
    EXPECT_EQ(skinned.SkinnedDrawCount(), 2u);

    ModelBatch triangles;
    triangles.Begin(Client::Render::Pass3D{});
    object.retainedMeshes = skins.Read();
    Client::Actors::Drawing::DrawObject(triangles, models, object, {});
    ExpectTheSameTriangles(skinned, triangles);
}

TEST(LateSkins, ABodyThatCannotGoSkinnedIsNotDrawn)
{
    for (const auto& [serial, model] : {std::pair{std::uint64_t{0}, Small}, std::pair{SomeSerial, Broken}})
    {
        const ObjectModels models(serial);
        PoseBuffer buffer;
        LateSkins skins(&buffer);
        const DrawnObject object = ObjectOf(model, 10.0f);
        Publish(buffer, models, object);
        ModelBatch batch;
        batch.Begin(Client::Render::Pass3D{});
        EXPECT_FALSE(skins.Draw(batch, models, object, {}));
        EXPECT_TRUE(batch.Commands().empty());
    }
}

// The world's objects of `type` at two places of `map`, drawn into `batch`.
void DrawTwoObjects(ModelBatch& batch, const ObjectModels& models, std::uint8_t map, std::int16_t type)
{
    std::array<Client::Data::Terrain::TerrainObject, 2> records;
    for (std::size_t index = 0; index < records.size(); ++index)
    {
        records[index].type = type;
        records[index].position = {100.0f + 50.0f * static_cast<float>(index), 100.0f, 0.0f};
        records[index].scale = 1.0f;
    }
    auto objects =
        Client::Tests::CheckedWorldObjectProjection(std::span(records), map, Client::WorldObjects::ObjectScene::Other);
    PoseBuffer buffer;
    Client::Crt::CrtRandom random(7);
    Client::Kernel::GameObjectPass pass{
        .map = map,
        .random = &random,
        .onPose = [&](const DrawnObject& object) -> Client::Core::Expected<void, std::string>
        { return Client::Actors::Drawing::PublishPose(buffer, models, object, true); },
        .retainedPose = &buffer};
    batch.Begin(Client::Render::Pass3D{});
    ASSERT_TRUE(Client::WorldObjects::DrawGameWorldObjects(
                    batch, models, objects, Client::Terrain::TerrainPolygon{.everything = true}, nullptr, {}, pass)
                    .HasValue());
    ASSERT_FALSE(buffer.meshes.empty());
    EXPECT_FALSE(buffer.meshes.front().positions.empty());
}

TEST(LateSkins, TheWorldsObjectsAreDrawnSkinned)
{
    const auto onTheGpu = ObjectModels(SomeSerial);
    ModelBatch skinned;
    DrawTwoObjects(skinned, onTheGpu, Lorencia, static_cast<std::int16_t>(Tall));
    EXPECT_EQ(skinned.SkinnedDrawCount(), 2u);
    const auto onTheCpu = ObjectModels(0);
    ModelBatch triangles;
    DrawTwoObjects(triangles, onTheCpu, Lorencia, static_cast<std::int16_t>(Tall));
    EXPECT_EQ(triangles.SkinnedDrawCount(), 0u);
    ExpectTheSameTriangles(skinned, triangles);
}

// Its chrome goes over the same meshes from the CPU, and both must write the same depth.
TEST(LateSkins, AnObjectWithAnotherPassStaysOnTheCpu)
{
    ModelBatch batch;
    DrawTwoObjects(batch, ObjectModels(SomeSerial), LostTower, LostTowerChromed);
    EXPECT_EQ(batch.SkinnedDrawCount(), 0u);
    EXPECT_FALSE(batch.Vertices().empty());
}
} // namespace
