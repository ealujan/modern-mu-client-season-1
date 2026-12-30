#include "Models/IModelLibrary.h"
#include "Effects/GameModelEffectDrawing.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Models/ObjectState.h"
#include "Effects/ModelEffects.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Kernel/PoseBuffer.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Math/HalfLifeMath.h"
#include "Models/Skinning.h"
#include <vector>
#include "Data/Models/Model.h"
#include "Data/Models/ModelTextures.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Render/ModelBatch.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "Terrain/TerrainLighting.h"
#include "Particles/Sprites.h"
#include "Terrain/ITerrainAttributeQuerySource.h"
#include "Data/Terrain/TerrainAttributes.h"

#include "support/FakeModelLibraries.h"
#include <memory>
#include <gtest/gtest.h>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace
{
using Client::Tests::NoModels;
using Client::Tests::TriangleModels;
class AttributeSource final : public Client::Terrain::ITerrainAttributeQuerySource
{
public:
    float ReadScale() override
    {
        ++reads;
        return -0.01f;
    }
    const Client::Data::Terrain::TerrainAttributes& Attributes() override
    {
        return *table;
    }
    std::unique_ptr<Client::Data::Terrain::TerrainAttributes> table =
        std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    int reads = 0;
};

// A triangle of bone 0 with vertices that round and `bones` bones without rotation: the root at `root` and the
// others, children of the root, at their origin. With the effect's angles at 0, the pose of 0x4eb860 without
// translating gives the identity with that translation, without the effect's scale or origin.
class PosedItemModels final : public Client::Models::IModelLibrary
{
public:
    PosedItemModels(std::size_t bones, const glm::vec3& root)
    {
        Client::Data::Models::Mesh mesh;
        mesh.vertices = {{0, {0.1f, 0.2f, 0.3f}}, {0, {1.7f, -3.3f, 2.9f}}, {0, {-0.45f, 5.55f, -1.15f}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "plain.jpg";
        model.meshes = {mesh};
        for (std::size_t bone = 0; bone < bones; ++bone)
        {
            Client::Models::SkeletonBone posed;
            posed.parent = bone == 0 ? std::int16_t{-1} : std::int16_t{0};
            posed.actions = {{Client::Models::BoneKey{.position = bone == 0 ? root : glm::vec3(0)}}};
            skeleton.bones.push_back(posed);
        }
        skeleton.actions = {Client::Models::ActionInfo{.keyCount = 1}};
    }
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return &model;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return &skeleton;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return textures;
    }
    Client::Data::Models::Model model;
    Client::Models::Skeleton skeleton;
    std::array<Client::Render::TextureSlot, 1> textures{Client::Render::TextureSlot{0x400}};
};

glm::vec3 Bits(std::uint32_t x, std::uint32_t y, std::uint32_t z)
{
    return {std::bit_cast<float>(x), std::bit_cast<float>(y), std::bit_cast<float>(z)};
}

Client::Effects::ModelEffect ItemEffect(std::int16_t type, const std::int16_t& itemType, const std::uint8_t& itemLevel)
{
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = type;
    effect.life = 11;
    effect.itemType = &itemType;
    effect.itemLevel = &itemLevel;
    effect.transform.position = {1000, 1000, 300};
    effect.transform.scale = 3;
    effect.light = {0.7f, 0.8f, 0.9f};
    effect.alpha = 0.4f;
    effect.vertexLight = false;
    effect.animation = {3, 4.5f, 2, 7};
    effect.speed = 9;
    effect.turnPending = -3;
    effect.turnDirection = -1;
    effect.objectState = {4, 0.2f, {0.4f, 0.6f}, 5};
    return effect;
}

void ExpectItemInitialization(const Client::Effects::ModelEffect& effect, float scale, float turnDirection)
{
    EXPECT_EQ(effect.light, glm::vec3(0.3f));
    EXPECT_TRUE(effect.vertexLight);
    EXPECT_FLOAT_EQ(effect.speed, 0);
    EXPECT_FLOAT_EQ(effect.turnPending, 50);
    EXPECT_FLOAT_EQ(effect.turnDirection, turnDirection);
    EXPECT_FLOAT_EQ(effect.alpha, 1);
    EXPECT_FLOAT_EQ(effect.transform.scale, scale);
    EXPECT_EQ(effect.animation.action, 0);
    EXPECT_FLOAT_EQ(effect.animation.frame, 0);
    EXPECT_EQ(effect.animation.previousAction, 0);
    EXPECT_EQ(effect.animation.previousKey, 0);
}

void ExpectItemPose(const Client::Actors::Drawing::DrawnObject& object, float scale)
{
    EXPECT_TRUE(object.vertexLight);
    EXPECT_FLOAT_EQ(object.alpha, 1);
    EXPECT_FLOAT_EQ(object.transform.scale, scale);
    EXPECT_EQ(object.animation.action, 0);
    EXPECT_FLOAT_EQ(object.animation.frame, 0);
    EXPECT_EQ(object.animation.previousAction, 0);
    EXPECT_EQ(object.animation.previousKey, 0);
}

} // namespace
TEST(GameSpecialModelEffectsTest, MissingSpritesPreservesTheFirstSubtypeOneRotationAndWhiteLight)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    std::array<Client::Effects::ModelEffect, 2> effects{};
    auto& effect = effects[0];
    effect.alive = true;
    effect.type = 0x5e8;
    effect.subtype = 1;
    effect.transform.angles.z = 10;
    effect.light = {0.1f, 0.2f, 0.3f};
    effects[1].alive = true;
    effects[1].type = 0x5ea;
    const auto result = Client::Effects::DrawGameModelEffects(batch, models, effects, {}, nullptr, {});
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x52d99e"), std::string::npos);
    EXPECT_FLOAT_EQ(effect.transform.angles.z, 9.9f);
    EXPECT_EQ(effect.light, glm::vec3(1));
    EXPECT_TRUE(effect.seen);
    EXPECT_FALSE(effects[1].seen);
}

TEST(GameSpecialModelEffectsTest, TwentySpriteSamplesAccumulateRealDynamicLightWithoutModels)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto light = std::make_unique<Client::Terrain::TerrainLighting>();
    Client::Particles::FrameSprites sprites;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0x5e9;
    effect.transform.position = {1000, 1000, 40};
    effect.transform.scale = 2;
    effect.light = {0.5f, 0.2f, 0.1f};
    effect.velocity = {100, 0, 0};
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.sprites = &sprites;
    resources.dynamicLighting = light.get();
    ASSERT_TRUE(Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources)
                    .HasValue());
    for (std::size_t i = 0; i < 20; ++i)
    {
        EXPECT_TRUE(sprites.Sprites()[i].alive);
        EXPECT_EQ(sprites.Sprites()[i].texture, 0x5c6);
        EXPECT_FLOAT_EQ(sprites.Sprites()[i].position.x, static_cast<float>(1000 + 100 * i));
        EXPECT_FLOAT_EQ(sprites.Sprites()[i].scale, 2);
    }
    EXPECT_FALSE(sprites.Sprites()[20].alive);
    EXPECT_GT(light->cells[10 * 256 + 11][0], 0);
    EXPECT_TRUE(batch.Vertices().empty());
}

TEST(GameSpecialModelEffectsTest, SubtypeOneMutatesTwentyTimesEvenWhenSpritesAreFull)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto light = std::make_unique<Client::Terrain::TerrainLighting>();
    Client::Particles::FrameSprites sprites;
    for (auto& sprite : sprites.Sprites())
        sprite.alive = true;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0x5ea;
    effect.subtype = 1;
    effect.transform.position = {1000, 1000, 0};
    effect.transform.angles.z = 10;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.sprites = &sprites;
    resources.dynamicLighting = light.get();
    ASSERT_TRUE(Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources)
                    .HasValue());
    EXPECT_NEAR(effect.transform.angles.z, 8, 0.00001f);
    EXPECT_EQ(effect.light, (glm::vec3{0.2f, 0, 0}));
    EXPECT_FALSE(batch.Vertices().empty());
    EXPECT_EQ(batch.State().blend, Client::Render::ModelBlend::Opaque);
}

TEST(GameSpecialModelEffectsTest, SiegeBarrierReturnsTheEntirePassAfterItsFirstSprite)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto light = std::make_unique<Client::Terrain::TerrainLighting>();
    Client::Particles::FrameSprites sprites;
    AttributeSource attributes;
    attributes.table->cells[10 * 256 + 11] = 0x100;
    std::array<Client::Effects::ModelEffect, 2> effects{};
    effects[0].alive = true;
    effects[0].type = 0x5e8;
    effects[0].transform.position = {1050, 1050, 0};
    effects[0].velocity = {100, 0, 0};
    effects[0].light = glm::vec3(1);
    effects[1].alive = true;
    effects[1].type = 0x5ea;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.sprites = &sprites;
    resources.dynamicLighting = light.get();
    resources.attributes = &attributes;
    resources.siegeActive = true;
    ASSERT_TRUE(Client::Effects::DrawGameModelEffects(batch, models, effects, {}, nullptr, {}, resources).HasValue());
    EXPECT_TRUE(sprites.Sprites()[0].alive);
    EXPECT_FALSE(sprites.Sprites()[1].alive);
    EXPECT_EQ(attributes.reads, 2);
    EXPECT_FALSE(effects[1].seen);
    EXPECT_FLOAT_EQ(light->cells[10 * 256 + 11][0], 0);
}

// The original reads what lies before the table; for MuRet there is no barrier outside the map (07 Q-C1837).
TEST(GameSpecialModelEffectsTest, TheSiegeHasNoBarrierOutsideTheMap)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto light = std::make_unique<Client::Terrain::TerrainLighting>();
    Client::Particles::FrameSprites sprites;
    AttributeSource attributes;
    attributes.table->cells.fill(0x100);
    std::array<Client::Effects::ModelEffect, 2> effects{};
    effects[0].alive = true;
    effects[0].type = 0x5e8;
    effects[0].transform.position = {1050, -1050, 0};
    effects[0].velocity = {0, -100, 0};
    effects[0].light = glm::vec3(1);
    effects[1].alive = true;
    effects[1].type = 0x5ea;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.sprites = &sprites;
    resources.dynamicLighting = light.get();
    resources.attributes = &attributes;
    resources.siegeActive = true;
    ASSERT_TRUE(Client::Effects::DrawGameModelEffects(batch, models, effects, {}, nullptr, {}, resources).HasValue());
    EXPECT_TRUE(effects[1].seen);
}

TEST(GameSpecialModelEffectsTest, MissingDynamicLightPreservesTheSpriteAndStopsBeforeTheSecondEffect)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Particles::FrameSprites sprites;
    std::array<Client::Effects::ModelEffect, 2> effects{};
    for (auto& effect : effects)
    {
        effect.alive = true;
        effect.type = 0x5e8;
    }
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.sprites = &sprites;
    const auto result = Client::Effects::DrawGameModelEffects(batch, models, effects, {}, nullptr, {}, resources);
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x52da6a"), std::string::npos);
    EXPECT_TRUE(sprites.Sprites()[0].alive);
    EXPECT_FALSE(sprites.Sprites()[1].alive);
    EXPECT_FALSE(effects[1].seen);
}

TEST(GameSpecialModelEffectsTest, FallenItemGuardDoesNotRequireItsOwnerOrResources)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xfa;
    effect.life = 10;
    ASSERT_TRUE(
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}).HasValue());
    EXPECT_TRUE(batch.Vertices().empty());
    effect.life = 11;
    effect.state = 1;
    ASSERT_TRUE(
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}).HasValue());
}

TEST(GameSpecialModelEffectsTest, TheTrailWithoutAMeshContinuesTheSecondKalimaPass)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    Client::Effects::ModelEffect trail;
    trail.alive = true;
    trail.type = 0x104;
    trail.life = 6;
    trail.objectState.blendMesh = -2;
    constexpr std::uint8_t SecondKalimaPass = 1;
    const auto drawn =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&trail, 1), {}, nullptr, {}, SecondKalimaPass);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_TRUE(trail.seen);
    EXPECT_EQ(trail.life, 6);
    EXPECT_TRUE(batch.Vertices().empty());
}

TEST(GameSpecialModelEffectsTest, SpinningItemRequiresItsOwnerBeforeStoringAngularVelocity)
{
    NoModels models;
    Client::Render::ModelBatch batch;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xf4;
    effect.velocity.z = 60;
    const auto result = Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {});
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x52d294"), std::string::npos);
    EXPECT_FLOAT_EQ(effect.velocity.z, 60);
}

TEST(GameSpecialModelEffectsTest, SpinningItemPublishesItsTemporaryPoseAndRestoresOnlyTypeAndTransform)
{
    TriangleModels models;
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Crt::CrtRandom random(3);
    Client::Crt::CrtRandom expected(3);
    std::int16_t itemType = 0;
    std::uint8_t itemLevel = 0;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xf4;
    effect.transform.position = {100, 200, 300};
    effect.transform.angles = {10, 20, 30};
    effect.velocity.z = 60;
    effect.itemType = &itemType;
    effect.itemLevel = &itemLevel;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.random = &random;
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        EXPECT_EQ(object.model, 0x212);
        EXPECT_EQ(object.transform.position, (glm::vec3{100, 200, 400}));
        EXPECT_EQ(object.transform.angles, (glm::vec3{10, 90, 60}));
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    ASSERT_TRUE(Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources)
                    .HasValue());
    EXPECT_EQ(batch.Vertices().size(), 3u);
    EXPECT_EQ(effect.type, 0xf4);
    EXPECT_EQ(effect.transform.position, (glm::vec3{100, 200, 300}));
    EXPECT_EQ(effect.transform.angles, (glm::vec3{10, 20, 30}));
    EXPECT_FLOAT_EQ(effect.velocity.z, 30);
    EXPECT_EQ(random.State(), expected.State());
}

// ADR 0030: the 0xf4 item's draw takes 30 from its spin in every draw (0x52d279); at 60 it takes that frame's share
// (16/45 of it), so the item spins as fast in the same time as at the original's 21.33 draws a second.
TEST(GameSpecialModelEffectsTest, AtSixtyTheSpinningItemSpinsAsFastInTheSameTime)
{
    TriangleModels models;
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Crt::CrtRandom random(3);
    std::int16_t itemType = 0;
    std::uint8_t itemLevel = 0;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xf4;
    effect.velocity.z = 60;
    effect.itemType = &itemType;
    effect.itemLevel = &itemLevel;
    const Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.random = &random;
    resources.time = &sixty;
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    { return Client::Actors::Drawing::PublishPose(carry, models, object, false); };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };

    ASSERT_TRUE(Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources)
                    .HasValue());

    constexpr double DrawsPerOriginalFrame = 45.0 / 16.0;
    EXPECT_FLOAT_EQ(effect.velocity.z, static_cast<float>(60.0 - 30.0 / DrawsPerOriginalFrame));
}

TEST(GameSpecialModelEffectsTest, BloodCastleBodyUsesThePublishedPoseAndAdditiveFlagFortyTwo)
{
    TriangleModels models;
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0x10f;
    effect.life = 10;
    effect.light = {0.5f, 0.6f, 0.7f};
    effect.vertexLight = false;
    effect.alpha = 0;
    effect.objectState.light = 0.3f;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        EXPECT_FLOAT_EQ(effect.objectState.light, 0.3f);
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(batch.Vertices().size(), 3u);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.red, 0.25f);
    EXPECT_EQ(batch.State().blend, Client::Render::ModelBlend::Additive);
    EXPECT_FLOAT_EQ(effect.objectState.light, 1);
}

TEST(GameSpecialModelEffectsTest, SpinningItemSamplesTerrainAfterPublishingItsPose)
{
    TriangleModels models;
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto light = std::make_unique<Client::Terrain::TerrainLighting>();
    std::int16_t itemType = 0;
    std::uint8_t itemLevel = 0;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xf4;
    models.model.meshes[0].normals[0].normal = {};
    effect.transform.position = {1000, 1000, 0};
    effect.itemType = &itemType;
    effect.itemLevel = &itemLevel;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        light->cells.fill({1, 1, 1});
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    ASSERT_TRUE(
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, light.get(), {}, resources)
            .HasValue());
    ASSERT_EQ(batch.Vertices().size(), 3u);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.red, 1.3f * 0.4f);
}

TEST(GameSpecialModelEffectsTest, FallenItemSamplesTerrainBeforePublishingItsInitializedPose)
{
    TriangleModels models;
    models.model.meshes[0].normals[0].normal = {};
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    auto light = std::make_unique<Client::Terrain::TerrainLighting>();
    std::int16_t itemType = 0;
    std::uint8_t itemLevel = 0;
    auto effect = ItemEffect(0xfa, itemType, itemLevel);
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        ExpectItemInitialization(effect, 0.8f, -1);
        ExpectItemPose(object, 0.8f);
        EXPECT_EQ(object.color, glm::vec3(0.3f));
        light->cells.fill({1, 1, 1});
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, light.get(), {}, resources);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(batch.Vertices().size(), 3u);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.red, 0.3f * 0.4f);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.green, 0.3f * 0.4f);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.blue, 0.3f * 0.4f);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.alpha, 0.4f);
    ExpectItemInitialization(effect, 0.8f, -1);
    EXPECT_EQ(effect.type, 0xfa);
}

// 0x60b573: with the options' glow detail (0x6c9dcc) at 1, a level 13 falling item draws as a level 7 one: its mesh
// and the 0x44 pass.
TEST(GameSpecialModelEffectsTest, TheGlowDetailOfTheOptionsTrimsTheLevelOfAnEffectItem)
{
    for (const std::uint8_t detail : {std::uint8_t{4}, std::uint8_t{1}})
    {
        SCOPED_TRACE(static_cast<int>(detail));
        TriangleModels models;
        Client::Kernel::PoseBuffer carry;
        Client::Render::ModelBatch batch;
        auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
        std::int16_t itemType = 0;
        std::uint8_t itemLevel = 13;
        auto effect = ItemEffect(0xfa, itemType, itemLevel);
        Client::Actors::Drawing::ItemDrawContext items;
        items.glowDetail = detail;
        Client::Effects::ModelEffectDrawResources resources{*heights};
        resources.itemContext = &items;
        resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
        { return Client::Actors::Drawing::PublishPose(carry, models, object, false); };
        resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };

        const auto result =
            Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);

        ASSERT_TRUE(result.HasValue()) << result.Error();
        EXPECT_EQ(batch.Vertices().size(), detail == 4 ? 12u : 6u);
    }
}

// 0x52d3c1, 0x52d55c and 0x52d580: the spinning (0xf4) and falling (0xfa) items and the Blood Castle body (0x10f)
// call 0x60cf70 with +0x99 at 1, so 0x4ecc30 leaves out their skin (0x12e) and hair (0x137) meshes.
TEST(GameSpecialModelEffectsTest, TheEffectItemsGoWithoutTheirSkinAndHairMeshes)
{
    for (const std::int16_t type : std::array<std::int16_t, 3>{0xf4, 0xfa, 0x10f})
    {
        SCOPED_TRACE(type);
        std::vector<std::size_t> drawn;
        for (const bool withSkin : {false, true})
        {
            TriangleModels models;
            if (withSkin)
            {
                const Client::Data::Models::Mesh mesh = models.model.meshes.front();
                models.model.meshes = {mesh, mesh, mesh};
                models.textures = {Client::Render::TextureSlot{0x400},
                                   Client::Render::TextureSlot{Client::Data::Models::SkinTextureSlot},
                                   Client::Render::TextureSlot{Client::Data::Models::HairTextureSlot}};
            }
            Client::Kernel::PoseBuffer carry;
            Client::Render::ModelBatch batch;
            auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
            std::int16_t itemType = 0;
            std::uint8_t itemLevel = 0;
            auto effect = ItemEffect(type, itemType, itemLevel);
            Client::Effects::ModelEffectDrawResources resources{*heights};
            resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
            { return Client::Actors::Drawing::PublishPose(carry, models, object, false); };
            resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };

            const auto result =
                Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);

            ASSERT_TRUE(result.HasValue()) << result.Error();
            drawn.push_back(batch.Vertices().size());
        }
        EXPECT_EQ(drawn[0], 3u);
        EXPECT_EQ(drawn[1], drawn[0]);
    }
}

TEST(GameSpecialModelEffectsTest, ItemInitializationIsDurableAndCapturedAlphaControlsDrawing)
{
    for (const std::int16_t type : std::array<std::int16_t, 2>{0xf4, 0xfa})
    {
        for (const float alpha : {0.4f, 0.0f})
        {
            SCOPED_TRACE(type);
            SCOPED_TRACE(alpha);
            TriangleModels models;
            models.model.meshes[0].normals[0].normal = {};
            Client::Kernel::PoseBuffer carry;
            Client::Render::ModelBatch batch;
            auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
            std::int16_t itemType = 0;
            std::uint8_t itemLevel = 0;
            auto effect = ItemEffect(type, itemType, itemLevel);
            effect.alpha = alpha;
            const float direction = type == 0xfa ? -1.0f : 0.0f;
            int poses = 0;
            Client::Effects::ModelEffectDrawResources resources{*heights};
            resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
            {
                ++poses;
                ExpectItemInitialization(effect, 0.8f, direction);
                ExpectItemPose(object, 0.8f);
                EXPECT_EQ(object.state, Client::Models::ObjectState{});
                return Client::Actors::Drawing::PublishPose(carry, models, object, false);
            };
            resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
            const auto result =
                Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);
            ASSERT_TRUE(result.HasValue()) << result.Error();
            EXPECT_EQ(poses, 1);
            ExpectItemInitialization(effect, 0.8f, direction);
            EXPECT_EQ(effect.type, type);
            EXPECT_EQ(effect.transform.position, (glm::vec3{1000, 1000, 300}));
            EXPECT_EQ(effect.transform.angles, glm::vec3(0));
            EXPECT_FLOAT_EQ(effect.velocity.z, type == 0xf4 ? -30.0f : 0.0f);
            if (alpha == 0)
            {
                EXPECT_TRUE(batch.Vertices().empty());
                continue;
            }
            ASSERT_EQ(batch.Vertices().size(), 3u);
            EXPECT_FLOAT_EQ(batch.Vertices()[0].color.red, 0.3f * 0.4f);
            EXPECT_FLOAT_EQ(batch.Vertices()[0].color.green, 0.3f * 0.4f);
            EXPECT_FLOAT_EQ(batch.Vertices()[0].color.blue, 0.3f * 0.4f);
            EXPECT_FLOAT_EQ(batch.Vertices()[0].color.alpha, alpha);
        }
    }
}

TEST(GameSpecialModelEffectsTest, PoseFailureRetainsInitializationAndCallerSpecificDirectionAndTransform)
{
    constexpr std::array<std::uint16_t, 9> Models{0x212, 0x811, 0x812, 0xe11, 0xe12, 0x1a15, 0x1e13, 0x1e27, 0x2012};
    constexpr std::array<float, Models.size()> Scales{0.8f, 0.8f, 0.7f, 0.7f, 0.8f, 0.5f, 1, 0.5f, 0.7f};
    for (const std::int16_t type : std::array<std::int16_t, 2>{0xf4, 0xfa})
    {
        for (std::size_t index = 0; index < Models.size(); ++index)
        {
            SCOPED_TRACE(type);
            SCOPED_TRACE(Models[index]);
            TriangleModels models;
            Client::Render::ModelBatch batch;
            auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
            std::int16_t itemType = static_cast<std::int16_t>(Models[index] - 0x212);
            std::uint8_t itemLevel = 0;
            auto effect = ItemEffect(type, itemType, itemLevel);
            const float direction = type == 0xfa ? -1.0f : 0.0f;
            Client::Effects::ModelEffectDrawResources resources{*heights};
            resources.onUntranslatedPose =
                [&](const Client::Actors::Drawing::DrawnObject& object) -> Client::Core::Expected<void, std::string>
            {
                ExpectItemInitialization(effect, Scales[index], direction);
                ExpectItemPose(object, Scales[index]);
                EXPECT_EQ(effect.type, Models[index]);
                return Client::Core::Unexpected(std::string("pose detenida"));
            };
            const auto result =
                Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);
            ASSERT_FALSE(result.HasValue());
            EXPECT_EQ(result.Error(), "pose detenida");
            ExpectItemInitialization(effect, Scales[index], direction);
            EXPECT_EQ(effect.type, Models[index]);
            EXPECT_FLOAT_EQ(effect.transform.position.z, type == 0xf4 ? 400.0f : 300.0f);
            EXPECT_FLOAT_EQ(effect.transform.angles.y, type == 0xf4 ? 90.0f : 0.0f);
            EXPECT_FLOAT_EQ(effect.velocity.z, type == 0xf4 ? -30.0f : 0.0f);
            EXPECT_TRUE(batch.Vertices().empty());
        }
    }
}

TEST(GameSpecialModelEffectsTest, MissingCrtRetainsTheCommonInitializationAndPreRandomBlendStore)
{
    for (const std::int16_t type : std::array<std::int16_t, 2>{0xf4, 0xfa})
    {
        for (const std::uint16_t model : std::array<std::uint16_t, 4>{0x220, 0xc19, 0xc17, 0xe20})
        {
            SCOPED_TRACE(type);
            SCOPED_TRACE(model);
            TriangleModels models;
            Client::Render::ModelBatch batch;
            std::int16_t itemType = static_cast<std::int16_t>(model - 0x212);
            std::uint8_t itemLevel = 0;
            auto effect = ItemEffect(type, itemType, itemLevel);
            const auto result =
                Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {});
            ASSERT_FALSE(result.HasValue());
            EXPECT_NE(result.Error().find("0x607b60"), std::string::npos);
            ExpectItemInitialization(effect, model >= 0x812 && model < 0xe12 ? 0.7f : 0.8f, 0);
            EXPECT_EQ(effect.type, model);
            EXPECT_EQ(effect.objectState.blendMesh, model == 0xc17 ? 2 : 1);
            EXPECT_EQ(effect.objectState.hiddenMesh, Client::Models::NoHiddenMesh);
            EXPECT_FLOAT_EQ(effect.objectState.light, 1);
            EXPECT_EQ(effect.objectState.uv, glm::vec2(0));
            EXPECT_FLOAT_EQ(effect.transform.position.z, type == 0xf4 ? 400.0f : 300.0f);
            EXPECT_TRUE(batch.Vertices().empty());
        }
    }
}

TEST(GameSpecialModelEffectsTest, FallenGlowStoresItsNativeAlphaWhileDrawingWithTheCapturedAlpha)
{
    TriangleModels models;
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    std::int16_t itemType = 0x1e23 - 0x212;
    std::uint8_t itemLevel = 0;
    auto effect = ItemEffect(0xfa, itemType, itemLevel);
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        ExpectItemInitialization(effect, 0.8f, -1);
        ExpectItemPose(object, 0.8f);
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(batch.Vertices().size(), 3u);
    EXPECT_FLOAT_EQ(batch.Vertices()[0].color.alpha, 0.4f);
    EXPECT_FLOAT_EQ(effect.alpha, 2);
    EXPECT_EQ(effect.objectState.blendMesh, 1);
    EXPECT_FLOAT_EQ(effect.objectState.light, 15.65f);
    EXPECT_EQ(effect.type, 0xfa);
}

TEST(GameSpecialModelEffectsTest, FallenGlowRetainsItsNativeAlphaWhenTheSecondMeshHasNoTexture)
{
    TriangleModels models;
    models.model.meshes.push_back(models.model.meshes[0]);
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    std::int16_t itemType = 0x1e23 - 0x212;
    std::uint8_t itemLevel = 0;
    auto effect = ItemEffect(0xfa, itemType, itemLevel);
    effect.alpha = 0.3f;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        ExpectItemInitialization(effect, 0.8f, -1);
        ExpectItemPose(object, 0.8f);
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&]
    {
        EXPECT_FLOAT_EQ(effect.alpha, 1);
        EXPECT_EQ(effect.light, glm::vec3(0.3f));
        return std::span<const Client::Models::SkinnedMesh>(carry.meshes);
    };
    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("4ecc30: falta la textura"), std::string::npos);
    EXPECT_FLOAT_EQ(effect.alpha, 2);
    EXPECT_EQ(effect.objectState.blendMesh, 1);
    EXPECT_FLOAT_EQ(effect.objectState.light, 15.65f);
    EXPECT_EQ(effect.light, glm::vec3(15.65f * 0.2f));
    EXPECT_EQ(effect.type, 0x1e23);
    ASSERT_EQ(batch.Vertices().size(), 3u);
    for (const auto& vertex : batch.Vertices())
        EXPECT_FLOAT_EQ(vertex.color.alpha, 0.3f);
}

TEST(GameSpecialModelEffectsTest, FallenWingPublishesItsRenderItemLightBackToTheEffect)
{
    TriangleModels models;
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    std::int16_t itemType = 0x1a16 - 0x212;
    std::uint8_t itemLevel = 0;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xfa;
    effect.life = 11;
    effect.itemType = &itemType;
    effect.itemLevel = &itemLevel;
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    { return Client::Actors::Drawing::PublishPose(carry, models, object, false); };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_FLOAT_EQ(effect.objectState.light, 1.1f);
    EXPECT_EQ(effect.type, 0xfa);
}

// Q-C411: 0x52d52b poses the 0xfa's item in the global buffer with Translate at 0 (`push 0` at 0x52d4f1 and
// 0x52d4ff): the bone stays without the scale (0.8, 0x607beb) or the effect's origin. 0x60cf70 puts them on the
// model and 0x4ebc80 translates each vertex (Translate at 1, 0x52d53a): the bone to float, times the scale to float
// and plus the origin to float (0x4ebdf8..0x4ebf02). The 0x2246 drops its 0x5c6 from 0x4ec110 untranslated at
// (0, 0, 15) of bone 0 plus the effect's position, to float (0x60be27..0x60be93). The bits come from a separate
// Python computation with the ASM's PC53 rounding.
TEST(GameSpecialModelEffectsTest, FallenItemPublishesItsBonesUntranslatedAndItsReadersTranslateThem)
{
    const glm::vec3 root{12.3f, -7.7f, 3.1f};
    PosedItemModels models(1, root);
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Particles::FrameSprites sprites;
    std::int16_t itemType = 0x2246 - 0x212;
    std::uint8_t itemLevel = 0;
    auto effect = ItemEffect(0xfa, itemType, itemLevel);
    effect.transform.position = {1000.3f, 2000.7f, 300.1f};
    Client::Actors::Drawing::ItemSpecialDrawContext special;
    special.sprites = &sprites;
    Client::Actors::Drawing::ItemDrawContext item;
    item.special = &special;
    item.poseBones = [&] { return std::span<const Client::Math::BoneTransform>(carry.bones); };
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    { return Client::Actors::Drawing::PublishPose(carry, models, object, false); };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    resources.itemContext = &item;

    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);

    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(carry.bones.size(), 1u);
    Client::Math::BoneTransform untranslated(1.0f);
    untranslated[3] = root;
    EXPECT_EQ(carry.bones[0], untranslated);
    ASSERT_GE(batch.Vertices().size(), 3u);
    EXPECT_EQ(batch.Vertices()[0].position, Bits(0x447c8e14u, 0x44f95666u, 0x439768f6u));
    EXPECT_EQ(batch.Vertices()[1].position, Bits(0x447ce000u, 0x44f8fcccu, 0x43987333u));
    EXPECT_EQ(batch.Vertices()[2].position, Bits(0x447c71ebu, 0x44f9df5cu, 0x4396d47bu));
    const auto glow = std::ranges::find_if(sprites.Sprites(), [](const Client::Particles::Sprite& sprite)
                                           { return sprite.alive && sprite.texture == 0x5c6; });
    ASSERT_NE(glow, sprites.Sprites().end());
    EXPECT_EQ(glow->position, Bits(0x447d2666u, 0x44f92000u, 0x439f199au));
}

// Q-C411: 0x52d35b poses the 0xf4's item untranslated (`push 0` at 0x52d33f and 0x52d341), with the root rotated by
// (0, 90, 30): no bone carries the origin (100, 200, 400) or the 0.8 scale. The 0x1e24 drops the two 0x5c6 of
// 0x4ec110 untranslated at the (0, 0, 0) of bones 1 and 2 (0x60c09e and 0x60c12c), which the pose leaves at the
// model's origin, plus the effect's position with the 100 that 0x52d2cf adds to z: both at (100, 200, 400).
TEST(GameSpecialModelEffectsTest, SpinningItemPublishesItsBonesUntranslatedAndItsGlowAddsThePosition)
{
    PosedItemModels models(3, glm::vec3(0));
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Particles::FrameSprites sprites;
    std::int16_t itemType = 0x1e24 - 0x212;
    std::uint8_t itemLevel = 0;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0xf4;
    effect.transform.position = {100, 200, 300};
    effect.velocity.z = 60;
    effect.itemType = &itemType;
    effect.itemLevel = &itemLevel;
    Client::Actors::Drawing::ItemSpecialDrawContext special;
    special.sprites = &sprites;
    Client::Actors::Drawing::ItemDrawContext item;
    item.special = &special;
    item.poseBones = [&] { return std::span<const Client::Math::BoneTransform>(carry.bones); };
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    {
        EXPECT_EQ(object.transform.angles, (glm::vec3{0, 90, 30}));
        return Client::Actors::Drawing::PublishPose(carry, models, object, false);
    };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };
    resources.itemContext = &item;

    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);

    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(carry.bones.size(), 3u);
    for (const auto& bone : carry.bones)
    {
        EXPECT_EQ(bone[3], glm::vec3(0));
        for (int column = 0; column < 3; ++column)
            EXPECT_NEAR(glm::length(bone[column]), 1.0f, 1e-6f);
    }
    std::vector<glm::vec3> glows;
    for (const auto& sprite : sprites.Sprites())
        if (sprite.alive && sprite.texture == 0x5c6)
            glows.push_back(sprite.position);
    EXPECT_EQ(glows, (std::vector<glm::vec3>{{100, 200, 400}, {100, 200, 400}}));
    EXPECT_EQ(effect.transform.position, (glm::vec3{100, 200, 300}));
}

// Q-C411: 0x52d7f8 poses Blood Castle's 0x10f untranslated (`push 0` at 0x52d7d2 and 0x52d7d7) and 0x60cf70 draws
// it with Translate at 1 (0x52d82f): the vertices, with the effect's scale (1.3) and its origin, to float at each
// step as in 0x4ebc80. 0x60b3d0 has no 0x10f case: it drops no sprites. The bits come from the same separate Python
// computation.
TEST(GameSpecialModelEffectsTest, BloodCastleItemPublishesItsBonesUntranslatedAndTranslatesItsVertices)
{
    const glm::vec3 root{12.3f, -7.7f, 3.1f};
    PosedItemModels models(1, root);
    Client::Kernel::PoseBuffer carry;
    Client::Render::ModelBatch batch;
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.type = 0x10f;
    effect.life = 10;
    effect.transform.position = {1000.3f, 2000.7f, 300.1f};
    effect.transform.scale = 1.3f;
    effect.light = {0.5f, 0.6f, 0.7f};
    Client::Effects::ModelEffectDrawResources resources{*heights};
    resources.onUntranslatedPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    { return Client::Actors::Drawing::PublishPose(carry, models, object, false); };
    resources.posedMeshes = [&] { return std::span<const Client::Models::SkinnedMesh>(carry.meshes); };

    const auto result =
        Client::Effects::DrawGameModelEffects(batch, models, std::span(&effect, 1), {}, nullptr, {}, resources);

    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(carry.bones.size(), 1u);
    Client::Math::BoneTransform untranslated(1.0f);
    untranslated[3] = root;
    EXPECT_EQ(carry.bones[0], untranslated);
    ASSERT_EQ(batch.Vertices().size(), 3u);
    EXPECT_EQ(batch.Vertices()[0].position, Bits(0x447e1ae1u, 0x44f8de66u, 0x43984290u));
    EXPECT_EQ(batch.Vertices()[1].position, Bits(0x447ea000u, 0x44f84cccu, 0x4399f333u));
    EXPECT_EQ(batch.Vertices()[2].position, Bits(0x447ded1fu, 0x44f9bcf5u, 0x43975148u));
}
