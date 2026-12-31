#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Assets/FaunaModels.h"
#include "Assets/WorldModels.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Effects/ModelEffects.h"
#include "Joints/EffectSpawner.h"
#include "Kernel/ActorState.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/ItemState.h"
#include "Kernel/PoseBuffer.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Math/HalfLifeMath.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Models/Skinning.h"
#include "Models/SkinningBuffers.h"
#include "Monsters/MonstersState.h"
#include "Particles/Sprites.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/TextureSlot.h"
#include "Session/CharacterDrawHooks.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"

#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

// The game's animated models recorded as skinned draws (Render::ModelBatch::SkinnedTriangles) when every pass of their
// meshes can be drawn so, and as triangles otherwise. A skinned draw expands into the very triangles the CPU writes.
namespace
{
using Client::Actors::Drawing::ItemPart;
using Client::Actors::Drawing::WornParts;
using Client::Kernel::ActorState;
using Client::Math::BoneTransform;
using Client::Render::ModelBatch;

constexpr std::uint64_t SomeSerial = 7;
constexpr std::uint64_t NoSerial = 0;
constexpr std::uint16_t Spider = 0x15b; // Monster10.bmd, type 3 (Lorencia)
constexpr std::uint16_t PlainMonster = 3;
constexpr std::uint16_t ShiningMonster = 0x26; // MonsterShines: a chrome pass over the body
// 0x60235e: its tail chromes mesh 3 after the body, with the texture of mesh 6.
constexpr std::uint16_t ChromedTailMonster = 0x177;
constexpr std::size_t MeshesOfTheChromedTail = 7;
// 0x60152e: RenderBody(4) with its own texture, and then the common body.
constexpr std::uint16_t TexturedFirstMonster = 0x187;
// Level 7 of a part (the level is in the bits 3 to 6 of its byte): its chrome pass follows the body.
constexpr std::uint8_t GlowingLevel = 7 << 3;
constexpr std::size_t SkeletonBones = 48;
constexpr std::int16_t MissingBone = 99;
constexpr std::uint16_t Armor = 0x1213;
// 0x60d27d: the pants that hang a grid of 5 · 8 from bone 0x11 on their mesh 2, worn in the pants' record.
constexpr std::uint16_t GridPants = 0x1424;
// The plate helm with +0x78 at 0x102 goes through 0x609640's armor case: three passes of mesh 0, none of them the
// default's RenderBody.
constexpr std::uint16_t PlateHelm = Client::Tables::Word(Client::Tables::ItemModels::PlateHelm);
constexpr std::uint32_t SpecialArmorFlags = 0x102;
// One of the models 0x60b3d0 draws before its glow (DrawEarlyItemGlow): one additive pass of every mesh.
constexpr std::uint16_t InvisibilityCloak = Client::Tables::Word(Client::Tables::ItemModels::InvisibilityCloak);
constexpr std::size_t PantsSlot = 3;
constexpr std::size_t BodyBones = 0x14;
constexpr auto Clock = std::chrono::milliseconds(1571);

// A one-triangle mesh on `bone`, at x = `x`.
Client::Data::Models::Mesh Triangle(std::int16_t bone, float x)
{
    Client::Data::Models::Mesh mesh;
    mesh.vertices = {{bone, {x, 0, 0}}, {bone, {x + 1, 0, 0}}, {bone, {x, 1, 0}}};
    mesh.normals = {{bone, {0.3f, -0.5f, 0.8f}, 0}};
    mesh.texCoords = {{0.25f, 0.5f}};
    mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
    mesh.textureName = "monster.jpg";
    return mesh;
}

// The same model for every id but the pants of a grid, and a skeleton of 48 bones at (0, 0, k), with the serial they
// are given (0: none).
class SerialModels final : public Client::Models::IModelLibrary
{
public:
    explicit SerialModels(std::uint64_t serial) : m_serial(serial)
    {
        using namespace Client::Models;
        SkeletonBone bone;
        bone.parent = -1;
        bone.actions = {{BoneKey{}}};
        bone.actions[0][0].rotation = Client::Math::AngleQuaternion({0.0f, 0.0f, 0.0f});
        m_skeleton.bones.assign(SkeletonBones, bone);
        for (std::size_t index = 0; index < m_skeleton.bones.size(); ++index)
            m_skeleton.bones[index].actions[0][0].position = {0.0f, 0.0f, static_cast<float>(index)};
        m_skeleton.actions = {ActionInfo{.repeats = true, .speed = 0.0f, .keyCount = 1, .lockPositions = false}};
        m_model.meshes = {Triangle(0, 0.0f)};
        Client::Data::Models::Mesh grid = Triangle(0, 0.0f);
        grid.vertices.resize(40);
        grid.texCoords.resize(40);
        grid.normals.resize(18);
        grid.triangles.resize(56, grid.triangles.front());
        m_pants.meshes = {Triangle(0, 1.0f), Triangle(0, 2.0f), grid};
    }

    // Another mesh, on `bone`.
    void AddMesh(std::int16_t bone)
    {
        m_model.meshes.push_back(Triangle(bone, static_cast<float>(m_model.meshes.size())));
        m_textures.push_back(Client::Render::TextureSlot{0x301});
    }

    [[nodiscard]] const Client::Data::Models::Model* Find(Client::Models::ModelId model) const override
    {
        if (model.Value() == GridPants)
            return &m_pants;
        // 0x20a, the player's skeleton, is not a monster's.
        return model.Value() == 0x20a ? nullptr : &m_model;
    }
    [[nodiscard]] const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return &m_skeleton;
    }
    [[nodiscard]] std::span<const Client::Render::TextureSlot>
    MeshTextures(Client::Models::ModelId model) const override
    {
        return model.Value() == GridPants ? std::span<const Client::Render::TextureSlot>(m_pantsTextures)
                                          : std::span<const Client::Render::TextureSlot>(m_textures);
    }
    [[nodiscard]] std::uint64_t SerialOf(Client::Models::ModelId model) const override
    {
        return Find(model) != nullptr ? m_serial : NoSerial;
    }

private:
    std::uint64_t m_serial;
    Client::Models::Skeleton m_skeleton;
    Client::Data::Models::Model m_model;
    Client::Data::Models::Model m_pants;
    std::vector<Client::Render::TextureSlot> m_textures{Client::Render::TextureSlot{0x300}};
    std::vector<Client::Render::TextureSlot> m_pantsTextures{
        Client::Render::TextureSlot{0x400}, Client::Render::TextureSlot{0x400}, Client::Render::TextureSlot{0x401}};
};

// A world with one monster in Lorencia, drawn as DrawGameCharacters draws it (the fixture of test_monster_drawing).
class MonsterScene
{
public:
    explicit MonsterScene(SerialModels& models) : m_models(models)
    {
        m_faunaModels.Bind(&m_models);
        m_world->CurrentMap() = Client::Maps::MapId{0};
        m_world->SetHero(42);
        m_terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
        m_terrain.attributes->cells.fill(0);
        m_light->cells.fill({0.2f, 0.4f, 0.6f});
        m_joints.resize(16);
        m_batch.Begin(Client::Render::Pass3D{});
    }
    MonsterScene(const MonsterScene&) = delete;
    MonsterScene& operator=(const MonsterScene&) = delete;
    MonsterScene(MonsterScene&&) = delete;
    MonsterScene& operator=(MonsterScene&&) = delete;
    ~MonsterScene()
    {
        m_faunaModels.Bind(nullptr);
    }

    // A monster as 0x511290 leaves it, in slot 7.
    void AddMonster(std::uint16_t type, std::uint16_t monster)
    {
        ActorState& actor = Monster();
        actor.alive = true;
        actor.seen = true;
        actor.type = type;
        actor.word376 = monster;
        actor.head = 0xffff;
        actor.word1f2 = 0xffff;
        actor.scale = 1.0f;
        actor.alpha = 1.0f;
        actor.kind = 2;
        actor.byte92 = 1;
        actor.float94 = 1.2f;
        actor.dword58 = -1;
        actor.dword64 = -1;
        actor.blendMeshLight = 1.0f;
        actor.position = {150.0f, 150.0f, 10.0f};
        actor.light = {0.1f, 0.2f, 0.3f};
        actor.wings.model = 0xffff;
        actor.pet.model = 0xffff;
        for (auto& part : actor.body)
            part.model = 0xffff;
        for (auto& part : actor.hands)
            part.model = 0xffff;
    }

    Client::Core::Expected<void, std::string> Draw()
    {
        const Client::Actors::Drawing::GameCharacterPass pass{.dynamicLighting = m_light.get(),
                                                              .clothWorld = &m_clothWorld,
                                                              .frameClock = Client::Core::Duration{},
                                                              .sprites = &m_sprites,
                                                              .poseCarry = &m_carry,
                                                              .joints = m_joints,
                                                              .effects = m_effects.get(),
                                                              .terrain = &m_terrain,
                                                              .faunaModels = &m_faunaModels,
                                                              .drawBuffers = &m_buffers,
                                                              .hooks = &m_drawHooks,
                                                              .effectSpawner = &m_effectSpawner};
        return Client::Actors::Drawing::DrawGameCharacters(m_batch, m_models, *m_world, pass);
    }

    [[nodiscard]] const ModelBatch& Batch() const
    {
        return m_batch;
    }

    // The monster of AddMonster.
    [[nodiscard]] ActorState& Monster()
    {
        return m_world->Actors()[7];
    }

    // What the draw skins into, kept from one draw to the next.
    [[nodiscard]] Client::Models::SkinningBuffers& Buffers()
    {
        return m_buffers;
    }

    // The model effects (0x518cf0) the draws create from now on.
    [[nodiscard]] const Client::Effects::ModelEffects& KeepTheEffects()
    {
        m_effects = std::make_unique<Client::Effects::ModelEffects>();
        return *m_effects;
    }

private:
    SerialModels& m_models;
    Client::Assets::FaunaModels m_faunaModels;
    std::unique_ptr<Client::Kernel::WorldState> m_world = std::make_unique<Client::Kernel::WorldState>();
    Client::Terrain::WorldTerrain m_terrain;
    Client::Monsters::MonstersState m_monsters;
    Client::Session::CharacterDrawHooks m_drawHooks{&m_monsters};
    Client::Joints::EffectSpawner m_effectSpawner;
    std::unique_ptr<Client::Terrain::TerrainLighting> m_light = std::make_unique<Client::Terrain::TerrainLighting>();
    Client::Models::ClothWorld m_clothWorld;
    Client::Particles::FrameSprites m_sprites;
    Client::Kernel::PoseBuffer m_carry;
    std::vector<Client::Kernel::JointState> m_joints;
    std::unique_ptr<Client::Effects::ModelEffects> m_effects;
    Client::Models::SkinningBuffers m_buffers;
    ModelBatch m_batch;
};

// The batch `models` records for a monster of `type` and +0x376 `monster`.
std::unique_ptr<MonsterScene> DrawnMonster(SerialModels& models, std::uint16_t type, std::uint16_t monster)
{
    auto scene = std::make_unique<MonsterScene>(models);
    scene->AddMonster(type, monster);
    const auto drawn = scene->Draw();
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    return scene;
}

// The parts of a character on a body of BodyBones bones, with its cloths (the fixture of test_item_drawing).
class PartScene
{
public:
    explicit PartScene(SerialModels& models) : m_models(models)
    {
        m_batch.Begin(Client::Render::Pass3D{});
        m_owner.bones = m_body;
        m_owner.blendMeshLight = &m_light;
        m_owner.cloths = &m_cloths;
        m_owner.clothWorld = &m_clothWorld;
        m_special.worldClock = 0.0f;
        m_context.special = &m_special;
    }

    Client::Core::Expected<void, std::string> Wear(const WornParts& parts)
    {
        return Client::Actors::Drawing::DrawWornParts(m_batch, m_models, m_owner, parts, 0, Clock, m_context, {});
    }

    [[nodiscard]] const ModelBatch& Batch() const
    {
        return m_batch;
    }

    // The +0x78 of the object 0x609640 reads.
    void SetObjectFlags(std::uint32_t flags)
    {
        m_special.objectFlags = flags;
    }

private:
    SerialModels& m_models;
    ModelBatch m_batch;
    std::vector<BoneTransform> m_body = std::vector<BoneTransform>(BodyBones, BoneTransform(1.0f));
    Client::Actors::Drawing::CharacterCloth m_cloths;
    Client::Models::ClothWorld m_clothWorld{.random = Client::Crt::CrtRandom(5)};
    float m_light = 1.0f;
    Client::Actors::Drawing::ItemSpecialDrawContext m_special;
    Client::Actors::Drawing::ItemDrawContext m_context;
    Client::Actors::Drawing::ItemPartOwner m_owner;
};

std::size_t SkinnedShadows(const ModelBatch& batch)
{
    return static_cast<std::size_t>(
        std::ranges::count_if(batch.Commands(), [](const Client::Render::ModelDrawCommand& command)
                              { return command.skinned && command.skinned->recipe.ground.has_value(); }));
}

std::size_t SkinnedBodies(const ModelBatch& batch)
{
    return batch.SkinnedDrawCount() - SkinnedShadows(batch);
}

// `skinned`, its skinned draws expanded, has the commands and the vertices of `triangles`, bit for bit.
void ExpectTheSameTriangles(const ModelBatch& skinned, const ModelBatch& triangles)
{
    ModelBatch expanded;
    Client::Render::ExpandSkinnedDraws(skinned, expanded);
    ASSERT_EQ(expanded.Commands().size(), triangles.Commands().size());
    for (std::size_t index = 0; index < triangles.Commands().size(); ++index)
    {
        EXPECT_EQ(expanded.Commands()[index].state, triangles.Commands()[index].state) << "command " << index;
        EXPECT_EQ(expanded.Commands()[index].vertexCount, triangles.Commands()[index].vertexCount)
            << "command " << index;
    }
    ASSERT_EQ(expanded.Vertices().size(), triangles.Vertices().size());
    for (std::size_t index = 0; index < triangles.Vertices().size(); ++index)
    {
        const Client::Render::ModelVertex& got = expanded.Vertices()[index];
        const Client::Render::ModelVertex& want = triangles.Vertices()[index];
        EXPECT_EQ(got.position, want.position) << "vertex " << index;
        EXPECT_EQ(got.uv, want.uv) << "vertex " << index;
        EXPECT_EQ(got.color, want.color) << "vertex " << index;
    }
}

TEST(SkinnedMeshDraws, APlainMonsterBodyIsDrawnSkinned)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);

    const auto skinned = DrawnMonster(serials, Spider, PlainMonster);
    const auto triangles = DrawnMonster(none, Spider, PlainMonster);

    // The body and its shadow, flattened on the floor.
    ASSERT_EQ(SkinnedBodies(skinned->Batch()), 1u);
    EXPECT_EQ(SkinnedShadows(skinned->Batch()), 1u);
    const auto& body = skinned->Batch().Commands().front().skinned;
    ASSERT_TRUE(body.has_value());
    EXPECT_EQ(body->key.serial, SomeSerial);
    EXPECT_EQ(body->key.mesh, 0u);
    ExpectTheSameTriangles(skinned->Batch(), triangles->Batch());
}

TEST(SkinnedMeshDraws, AMeshWithAShinePassStaysOnTheCpu)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);

    const auto shining = DrawnMonster(serials, Spider, ShiningMonster);
    const auto triangles = DrawnMonster(none, Spider, ShiningMonster);

    // The body and the chrome pass over it: both of them triangles, unlike the shadow, which has no pass over it.
    EXPECT_EQ(SkinnedBodies(shining->Batch()), 0u);
    EXPECT_EQ(SkinnedShadows(shining->Batch()), 1u);
    EXPECT_EQ(shining->Batch().Vertices().size(), 6u);
    ExpectTheSameTriangles(shining->Batch(), triangles->Batch());
}

TEST(SkinnedMeshDraws, AMeshWithAMissingBoneIsNotDrawn)
{
    SerialModels serials(SomeSerial);
    serials.AddMesh(MissingBone);
    SerialModels none(NoSerial);
    none.AddMesh(MissingBone);

    const auto skinned = DrawnMonster(serials, Spider, PlainMonster);
    const auto triangles = DrawnMonster(none, Spider, PlainMonster);

    ASSERT_EQ(SkinnedBodies(skinned->Batch()), 1u);
    EXPECT_EQ(SkinnedShadows(skinned->Batch()), 1u);
    EXPECT_EQ(skinned->Batch().Commands().front().skinned->key.mesh, 0u);
    ExpectTheSameTriangles(skinned->Batch(), triangles->Batch());
}

TEST(SkinnedMeshDraws, ALibraryWithoutSerialsDrawsTriangles)
{
    SerialModels none(NoSerial);

    const auto triangles = DrawnMonster(none, Spider, PlainMonster);

    EXPECT_EQ(triangles->Batch().SkinnedDrawCount(), 0u);
    EXPECT_EQ(triangles->Batch().Vertices().size(), 6u);
}

TEST(SkinnedMeshDraws, AClothWrittenCopyDrawsTriangles)
{
    SerialModels serials(SomeSerial);
    PartScene scene(serials);
    WornParts parts{};
    parts[PantsSlot] = ItemPart{.model = GridPants};

    ASSERT_TRUE(scene.Wear(parts).HasValue());

    // Meshes 0 and 1 and the grid the cloth wrote, all from the written copy of the pants.
    EXPECT_EQ(scene.Batch().SkinnedDrawCount(), 0u);
    EXPECT_EQ(scene.Batch().Vertices().size(), 58u * 3u);
}

TEST(SkinnedMeshDraws, APlainWornPartIsDrawnSkinned)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    PartScene skinned(serials);
    PartScene triangles(none);
    WornParts parts{};
    parts[2] = ItemPart{.model = Armor};

    ASSERT_TRUE(skinned.Wear(parts).HasValue());
    ASSERT_TRUE(triangles.Wear(parts).HasValue());

    EXPECT_EQ(skinned.Batch().SkinnedDrawCount(), 1u);
    ExpectTheSameTriangles(skinned.Batch(), triangles.Batch());
}

TEST(SkinnedMeshDraws, AGlowingWornPartStaysOnTheCpu)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    PartScene glowing(serials);
    PartScene triangles(none);
    WornParts parts{};
    parts[2] = ItemPart{.model = Armor, .level = GlowingLevel};

    ASSERT_TRUE(glowing.Wear(parts).HasValue());
    ASSERT_TRUE(triangles.Wear(parts).HasValue());

    // The body and its chrome pass, both triangles: the chrome is drawn on the very depth of the body.
    EXPECT_EQ(glowing.Batch().SkinnedDrawCount(), 0u);
    EXPECT_GT(glowing.Batch().Commands().size(), 1u);
    ExpectTheSameTriangles(glowing.Batch(), triangles.Batch());
}

TEST(SkinnedMeshDraws, AWornPartAnArmorCaseReadsIsStillSkinned)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    PartScene skinned(serials);
    PartScene triangles(none);
    skinned.SetObjectFlags(SpecialArmorFlags);
    triangles.SetObjectFlags(SpecialArmorFlags);
    WornParts parts{};
    parts[0] = ItemPart{.model = PlateHelm};

    ASSERT_TRUE(skinned.Wear(parts).HasValue());
    ASSERT_TRUE(triangles.Wear(parts).HasValue());

    // The case's passes read the part's meshes on the CPU: the very triangles of the library without serials.
    EXPECT_EQ(skinned.Batch().SkinnedDrawCount(), 0u);
    EXPECT_GT(skinned.Batch().Commands().size(), 1u);
    ExpectTheSameTriangles(skinned.Batch(), triangles.Batch());
}

TEST(SkinnedMeshDraws, AWornPartAnEarlyCaseReadsIsStillSkinned)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    PartScene skinned(serials);
    PartScene triangles(none);
    WornParts parts{};
    parts[2] = ItemPart{.model = InvisibilityCloak};

    ASSERT_TRUE(skinned.Wear(parts).HasValue());
    ASSERT_TRUE(triangles.Wear(parts).HasValue());

    EXPECT_EQ(skinned.Batch().SkinnedDrawCount(), 0u);
    EXPECT_FALSE(skinned.Batch().Commands().empty());
    ExpectTheSameTriangles(skinned.Batch(), triangles.Batch());
}

TEST(SkinnedMeshDraws, AnExcellentWornPartStaysOnTheCpu)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    PartScene excellent(serials);
    PartScene triangles(none);
    WornParts parts{};
    parts[2] = ItemPart{.model = Armor, .excellent = Client::Kernel::ExcellentBits};

    ASSERT_TRUE(excellent.Wear(parts).HasValue());
    ASSERT_TRUE(triangles.Wear(parts).HasValue());

    EXPECT_EQ(excellent.Batch().SkinnedDrawCount(), 0u);
    EXPECT_GT(excellent.Batch().Commands().size(), 1u);
    ExpectTheSameTriangles(excellent.Batch(), triangles.Batch());
}

TEST(SkinnedMeshDraws, AMonsterWithAChromedTailStaysOnTheCpu)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    for (std::size_t mesh = 1; mesh < MeshesOfTheChromedTail; ++mesh)
    {
        serials.AddMesh(0);
        none.AddMesh(0);
    }

    const auto chromed = DrawnMonster(serials, ChromedTailMonster, PlainMonster);
    const auto triangles = DrawnMonster(none, ChromedTailMonster, PlainMonster);

    // Its tail chromes mesh 3 on the depth of the body: the body goes with it.
    EXPECT_EQ(SkinnedBodies(chromed->Batch()), 0u);
    EXPECT_EQ(SkinnedShadows(chromed->Batch()), MeshesOfTheChromedTail);
    EXPECT_GT(chromed->Batch().Commands().size(), 1u);
    ExpectTheSameTriangles(chromed->Batch(), triangles->Batch());
}

TEST(SkinnedMeshDraws, ABodyAfterAnotherPassStaysOnTheCpu)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);

    const auto after = DrawnMonster(serials, TexturedFirstMonster, PlainMonster);
    const auto triangles = DrawnMonster(none, TexturedFirstMonster, PlainMonster);

    // The case drew its own pass first as triangles, so the common body that follows does too.
    EXPECT_EQ(SkinnedBodies(after->Batch()), 0u);
    EXPECT_GT(after->Batch().Commands().size(), 2u);
    ExpectTheSameTriangles(after->Batch(), triangles->Batch());
}

TEST(SkinnedMeshDraws, APoseAddsItsPaletteOnce)
{
    SerialModels serials(SomeSerial);
    serials.AddMesh(1);

    const auto skinned = DrawnMonster(serials, Spider, PlainMonster);

    const ModelBatch& batch = skinned->Batch();
    // The two meshes and their shadows, on the one pose.
    ASSERT_EQ(batch.SkinnedDrawCount(), 4u);
    EXPECT_EQ(batch.PaletteBones().size(), SkeletonBones);
    for (const Client::Render::ModelDrawCommand& command : batch.Commands())
        EXPECT_EQ(command.skinned->palette, batch.Commands()[0].skinned->palette);
}

TEST(SkinnedMeshDraws, AMonsterNobodyReadsIsNotSkinnedOnTheCpu)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    MonsterScene skinned(serials);
    MonsterScene triangles(none);
    for (MonsterScene* scene : {&skinned, &triangles})
    {
        scene->AddMonster(Spider, PlainMonster);
        // +0x92 at 0: no shadow (0x50beb6), which would read the body's vertices.
        scene->Monster().byte92 = 0;
    }
    // The body skins into these very meshes: Reset hands them out again while the count does not grow.
    const std::span<const Client::Models::SkinnedMesh> body = skinned.Buffers().meshes.Reset(1);

    const auto drawn = skinned.Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_TRUE(triangles.Draw().HasValue());

    ASSERT_EQ(skinned.Batch().SkinnedDrawCount(), 1u);
    EXPECT_TRUE(body[0].positions.empty());
    EXPECT_TRUE(body[0].normals.empty());
    ExpectTheSameTriangles(skinned.Batch(), triangles.Batch());
}

// The 0x18f dying, which leaves stones at each corner of its mesh 0 (0x601c21 → 0x4ee770): the effect reads the body's
// vertices on the CPU.
std::unique_ptr<MonsterScene> DyingGate(SerialModels& models, const Client::Effects::ModelEffects*& effects)
{
    constexpr std::uint16_t Gate = 0x18f;
    constexpr std::uint8_t DeathAction = 6;
    auto scene = std::make_unique<MonsterScene>(models);
    scene->AddMonster(Gate, PlainMonster);
    scene->Monster().animation.action = DeathAction;
    effects = &scene->KeepTheEffects();
    const auto drawn = scene->Draw();
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    return scene;
}

TEST(SkinnedMeshDraws, AMeshAnEffectReadsIsStillSkinned)
{
    SerialModels serials(SomeSerial);
    SerialModels none(NoSerial);
    const Client::Effects::ModelEffects* skinnedEffects = nullptr;
    const Client::Effects::ModelEffects* cpuEffects = nullptr;

    const auto skinned = DyingGate(serials, skinnedEffects);
    const auto triangles = DyingGate(none, cpuEffects);

    std::size_t made = 0;
    ASSERT_EQ(skinnedEffects->Effects().size(), cpuEffects->Effects().size());
    for (std::size_t slot = 0; slot < cpuEffects->Effects().size(); ++slot)
    {
        const auto& got = skinnedEffects->Effects()[slot];
        const auto& want = cpuEffects->Effects()[slot];
        ASSERT_EQ(got.alive, want.alive) << "slot " << slot;
        if (!want.alive)
            continue;
        ++made;
        EXPECT_EQ(got.type, want.type) << "slot " << slot;
        EXPECT_EQ(got.subtype, want.subtype) << "slot " << slot;
        EXPECT_EQ(got.transform.position, want.transform.position) << "slot " << slot;
    }
    EXPECT_GT(made, 0u);
    ExpectTheSameTriangles(skinned->Batch(), triangles->Batch());
}

using SkinnedModelSerials = Client::Tests::GoldenDataTest;

TEST_F(SkinnedModelSerials, AReloadedModelGetsANewSerial)
{
    constexpr std::uint8_t Lorencia = 0;
    constexpr Client::Models::ModelId Tree{5};
    Client::Tests::FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Warning);
    Client::Assets::WorldModels models;
    ASSERT_TRUE(models.Load(m_dataRoot, Lorencia, store, log, nullptr).HasValue());
    ASSERT_NE(models.Find(Tree), nullptr);
    const std::uint64_t first = models.SerialOf(Tree);

    models.Release();
    ASSERT_TRUE(models.Load(m_dataRoot, Lorencia, store, log, nullptr).HasValue());

    EXPECT_NE(first, NoSerial);
    EXPECT_NE(models.SerialOf(Tree), NoSerial);
    EXPECT_NE(models.SerialOf(Tree), first);
}
} // namespace
