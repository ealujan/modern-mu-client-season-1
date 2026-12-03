#include "Models/IModelLibrary.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Kernel/PoseBuffer.h"
#include "Fauna/FaunaDrawing.h"

#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Render/ModelBatch.h"
#include "Render/TextureSlot.h"
#include "Math/HalfLifeMath.h"
#include "Models/Cloth.h"
#include "Math/OriginalRotation.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Fauna/FaunaObject.h"
#include "Fauna/FaunaState.h"
#include "Kernel/WorldObject.h"
#include "Kernel/ObjectPass.h"
#include "WorldObjects/WorldObjectsDrawing.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"

#include "Maps/MapId.h"
#include "support/SyntheticModels.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <cstdint>
#include <cstddef>
#include <array>
#include <span>
#include <vector>

namespace
{
class Models : public Client::Models::IModelLibrary
{
public:
    Client::Data::Models::Model model = Client::Tests::SampleModel();
    Client::Models::Skeleton skeleton;
    Models()
    {
        auto loaded = Client::Models::MakeSkeleton(model);
        if (loaded.HasValue())
            skeleton = loaded.Value();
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
        return {};
    }
};
class FaunaDrawingTest : public ::testing::Test
{
protected:
    Client::Fauna::FaunaState m_fauna;
    Models m_models;
    Client::Terrain::WorldTerrain m_terrain;
    Client::Terrain::TerrainLighting m_light;
    Client::Terrain::TerrainPolygon m_polygon{.everything = true};
    Client::Models::ClothWorld m_cloth;
    Client::Particles::FrameSprites m_sprites;
    Client::Kernel::PoseBuffer m_carry;
    Client::Render::ModelBatch m_batch;
    Client::Fauna::FaunaDrawContext Context()
    {
        return {m_fauna, m_models, m_terrain, m_light, m_polygon, m_cloth, m_sprites, m_carry, Client::Maps::MapId{0},
                0,       {}};
    }
    void SetUp() override
    {
        m_terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
        m_terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    }
    void Live(Client::Fauna::FaunaObject& object, std::int16_t model)
    {
        object.active = 1;
        object.model = model;
        object.bodyScale = 1;
        object.alpha = 1;
        object.hiddenMesh = object.blendMesh = -1;
        object.light = glm::vec3(.5f);
        object.position = {1000, 1000, 300};
    }
};
TEST_F(FaunaDrawingTest, DeadSlotsStillReceiveTheTwoRoundedYawStores)
{
    m_fauna.Birds()[0].angles.z = .000001f;
    m_fauna.Birds()[1].model = 0x10f;
    m_fauna.Birds()[1].angles.z = .000001f;
    auto context = Context();
    ASSERT_TRUE(DrawGameBirds(m_batch, context).HasValue());
    EXPECT_NE(m_fauna.Birds()[0].angles.z, .000001f);
    EXPECT_FLOAT_EQ(m_fauna.Birds()[1].angles.z, .000001f);
    m_fauna.Fish()[0].model = 0x10f;
    m_fauna.Fish()[0].angles.z = .000001f;
    ASSERT_TRUE(DrawGameFish(m_batch, context).HasValue());
    EXPECT_NE(m_fauna.Fish()[0].angles.z, .000001f);
    EXPECT_EQ(m_cloth.random.State(), 1U);
}
TEST_F(FaunaDrawingTest, AVisibleBirdDrawsItsOwnMeshesAndAFifthAlphaShadow)
{
    Live(m_fauna.Birds()[0], 0xad);
    auto context = Context();
    const auto result = DrawGameBirds(m_batch, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(m_fauna.Birds()[0].seen, 1);
    bool shadow = false;
    for (const auto& command : m_batch.Commands())
        if (command.state.blend == Client::Render::ModelBlend::BlendedShadow)
        {
            shadow = true;
            for (std::size_t i = command.firstVertex; i < command.firstVertex + command.vertexCount; ++i)
                EXPECT_FLOAT_EQ(m_batch.Vertices()[i].color.alpha, .2f);
        }
    EXPECT_TRUE(shadow);
    EXPECT_EQ(m_cloth.random.State(), 1U);
}
TEST_F(FaunaDrawingTest, FishTypesB9AndBaDoNotEmitShadowsOrRandomDraws)
{
    Live(m_fauna.Fish()[0], 0xb9);
    auto context = Context();
    const auto result = DrawGameFish(m_batch, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(m_fauna.Fish()[0].seen, 1);
    for (const auto& command : m_batch.Commands())
        EXPECT_NE(command.state.blend, Client::Render::ModelBlend::BlendedShadow);
    EXPECT_EQ(m_cloth.random.State(), 1U);
}
TEST_F(FaunaDrawingTest, ButterflySpendsOneSharedDrawAndCreatesOneSprite)
{
    Live(m_fauna.Birds()[0], 0xae);
    auto context = Context();
    Client::Crt::CrtRandom expected;
    static_cast<void>(expected.Next());
    const auto result = DrawGameBirds(m_batch, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(m_cloth.random.State(), expected.State());
    EXPECT_TRUE(m_sprites.Sprites()[0].alive);
    EXPECT_EQ(m_sprites.Sprites()[0].texture, 0x5ac);
    EXPECT_FALSE(m_sprites.Sprites()[1].alive);
}

TEST_F(FaunaDrawingTest, ABodyUsesTheRetainedDummyBoneInsteadOfARecreatedIdentity)
{
    Live(m_fauna.Birds()[0], 0xad);
    m_carry.bones.resize(3, Client::Math::BoneTransform(0));
    m_carry.bones[2][3] = {7, 8, 9};
    auto context = Context();
    const auto result = DrawGameBirds(m_batch, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_FALSE(m_batch.Vertices().empty());
    EXPECT_FLOAT_EQ(m_batch.Vertices()[0].position.x, 1007);
    EXPECT_FLOAT_EQ(m_batch.Vertices()[0].position.y, 1008);
    EXPECT_FLOAT_EQ(m_batch.Vertices()[0].position.z, 309);
}

TEST_F(FaunaDrawingTest, AnIntermediateFrameDrawsWithoutRepeatingNativeMutationsOrRandom)
{
    Live(m_fauna.Birds()[0], 0xae);
    m_fauna.Birds()[0].angles.z = .000001f;
    auto context = Context();
    context.originalFrame = false;
    const auto result = DrawGameBirds(m_batch, context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_FLOAT_EQ(m_fauna.Birds()[0].angles.z, .000001f);
    EXPECT_EQ(m_fauna.Birds()[0].seen, 0);
    EXPECT_EQ(m_cloth.random.State(), 1U);
    EXPECT_FALSE(m_sprites.Any());
    EXPECT_FALSE(m_batch.Vertices().empty());
}
TEST_F(FaunaDrawingTest, ThePrecedingWorldObjectsPublishOnlyActualPoses)
{
    std::array<Client::Kernel::WorldObject, 1> objects{};
    objects[0].type = 0;
    objects[0].transform.position = {1000, 1000, 0};
    Client::Kernel::GameObjectPass pass;
    pass.map = 0;
    pass.originalFrame = true;
    pass.random = &m_cloth.random;
    int publications = 0;
    pass.onPose = [&](const Client::Actors::Drawing::DrawnObject& drawn)
    {
        ++publications;
        return Client::Actors::Drawing::PublishPose(m_carry, m_models, drawn, true);
    };
    const auto result =
        Client::WorldObjects::DrawGameWorldObjects(m_batch, m_models, objects, m_polygon, &m_light, {}, pass);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(publications, 1);
    EXPECT_TRUE(m_carry.models.contains(0));
    objects[0].alpha = 0;
    ASSERT_TRUE(Client::WorldObjects::DrawGameWorldObjects(m_batch, m_models, objects, m_polygon, &m_light, {}, pass)
                    .HasValue());
    EXPECT_EQ(publications, 1);
}

TEST_F(FaunaDrawingTest, AnIntermediateWorldDrawDoesNotPublishTheNativeScratchAgain)
{
    std::array<Client::Kernel::WorldObject, 1> objects{};
    objects[0].transform.position = {1000, 1000, 0};
    Client::Kernel::GameObjectPass pass;
    pass.originalFrame = false;
    int publications = 0;
    pass.onPose = [&](const Client::Actors::Drawing::DrawnObject& drawn)
    {
        ++publications;
        return Client::Actors::Drawing::PublishPose(m_carry, m_models, drawn, true);
    };
    const auto result =
        Client::WorldObjects::DrawGameWorldObjects(m_batch, m_models, objects, m_polygon, &m_light, {}, pass);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(publications, 0);
    EXPECT_TRUE(m_carry.bones.empty());
}
} // namespace

namespace
{
TEST_F(FaunaDrawingTest, AShadowPublishesTheRetainedOriginUsedByTheNextTransparentBcGlow)
{
    Live(m_fauna.Birds()[0], 0xbc);
    Live(m_fauna.Birds()[1], 0xbc);
    m_fauna.Birds()[1].alpha = 0;
    m_fauna.Birds()[1].bodyScale = 7;
    m_fauna.Birds()[1].position = {2000, 2100, 900};
    auto context = Context();
    context.map = Client::Maps::MapId{11};
    const auto drawn = DrawGameBirds(m_batch, context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_TRUE(m_sprites.Sprites()[2].alive);
    // The first sprite already had an F32 spill when adding 300; do not subtract it to rebuild its local component.
    const auto expected = Client::Math::OriginalTransformPosition(Client::Math::OriginalMatrixOf(m_carry.bones[1]),
                                                                  {-5, 0, 0}, 1, {1000, 1000, 0});
    EXPECT_EQ(m_sprites.Sprites()[2].position, expected);
    ASSERT_TRUE(m_carry.models.contains(0xbc));
    EXPECT_EQ(m_carry.models.at(0xbc).position, glm::vec3(2000, 2100, 0));
    EXPECT_FLOAT_EQ(m_carry.models.at(0xbc).scale, 1);
}
TEST_F(FaunaDrawingTest, AShadowPublishesItsOriginEvenWhenTheModelHasNoMeshes)
{
    Live(m_fauna.Birds()[0], 0xad);
    m_fauna.Birds()[0].alpha = 0;
    m_models.model.meshes.clear();
    m_carry.models[0xad].position = {11, 22, 99};
    m_carry.models[0xad].scale = 4;
    auto context = Context();
    ASSERT_TRUE(DrawGameBirds(m_batch, context).HasValue());
    EXPECT_EQ(m_carry.models.at(0xad).position, glm::vec3(1000, 1000, 0));
    EXPECT_FLOAT_EQ(m_carry.models.at(0xad).scale, 4);
}
TEST_F(FaunaDrawingTest, AProjectedStormBirdKeepsBothPureShinePassesWithoutCreatingEffects)
{
    Live(m_fauna.Birds()[0], 0x171);
    m_fauna.Birds()[0].counter = 1;
    auto context = Context();
    context.map = Client::Maps::MapId{10};
    ASSERT_TRUE(DrawGameBirds(m_batch, context).HasValue());
    const auto commands = m_batch.Commands().size();
    const auto vertices = m_batch.Vertices().size();
    Client::Render::ModelBatch projected;
    context.originalFrame = false;
    const auto random = m_cloth.random.State();
    ASSERT_TRUE(DrawGameBirds(projected, context).HasValue());
    EXPECT_EQ(projected.Commands().size(), commands);
    EXPECT_EQ(projected.Vertices().size(), vertices);
    EXPECT_EQ(m_cloth.random.State(), random);
    EXPECT_FALSE(m_sprites.Any());
}
} // namespace

namespace
{
TEST_F(FaunaDrawingTest, DurableFixedHeightFeedsBirdAndFishShadowsAndTheirModelOrigin)
{
    m_terrain.attributes->cells.fill(0x40);
    Live(m_fauna.Birds()[0], 0xad);
    Live(m_fauna.Fish()[0], 0xb2);
    auto context = Context();
    context.fixedHeight = 1201;
    ASSERT_TRUE(DrawGameBirds(m_batch, context).HasValue());
    ASSERT_TRUE(DrawGameFish(m_batch, context).HasValue());
    EXPECT_FLOAT_EQ(m_carry.models.at(0xad).position.z, 1201);
    EXPECT_FLOAT_EQ(m_carry.models.at(0xb2).position.z, 1201);
    for (const auto& command : m_batch.Commands())
    {
        if (command.state.blend == Client::Render::ModelBlend::BlendedShadow)
        {
            for (std::size_t i = command.firstVertex; i < command.firstVertex + command.vertexCount; ++i)
            {
                EXPECT_FLOAT_EQ(m_batch.Vertices()[i].position.z, 1206);
            }
        }
    }
}
TEST_F(FaunaDrawingTest, TransparentFloorItemsPublishBonesWithoutReplacingTheMeshScratch)
{
    Client::Actors::Drawing::DrawnObject item;
    item.model = 0xad;
    item.alpha = 0;
    item.transform.position = {1000, 2000, 3000};
    item.transform.scale = 3;
    m_carry.meshes.resize(1);
    m_carry.meshes[0].positions = {{7, 8, 9}};
    ASSERT_TRUE(Client::Actors::Drawing::PublishFloorPose(m_carry, m_models, item).HasValue());
    ASSERT_FALSE(m_carry.bones.empty());
    EXPECT_EQ(m_carry.meshes[0].positions.front(), glm::vec3(7, 8, 9));
    EXPECT_EQ(m_carry.models.at(0xad).position, item.transform.position);
}
} // namespace

namespace
{
TEST_F(FaunaDrawingTest, AProjectedFrameKeepsItsPosesInTheBorrowedFrameScratch)
{
    Live(m_fauna.Birds()[0], 0xad);
    auto context = Context();
    context.originalFrame = false;
    context.projectedCarry = true;
    ASSERT_TRUE(DrawGameBirds(m_batch, context).HasValue());
    EXPECT_TRUE(m_carry.models.contains(0xad));
    EXPECT_FALSE(m_carry.meshes.empty());
    EXPECT_EQ(m_fauna.Birds()[0].seen, 0);
    EXPECT_EQ(m_cloth.random.State(), 1U);
}
// 0x5ffdf0 with the second argument at 0: 0x4eb860 (flag at 1) does not touch the scratch's dummy bone and 0x4ebc80,
// with Translate at 0, takes the vertex only through that matrix, without the object's scale or origin.
TEST_F(FaunaDrawingTest, WorldBodiesDrawThePublishedDummyScratchInsteadOfReposingFromIdentity)
{
    std::array<Client::Kernel::WorldObject, 1> objects{};
    objects[0].transform.position = {1000, 1000, 300};
    m_carry.bones.resize(3, Client::Math::BoneTransform(0));
    m_carry.bones[2][3] = {7, 8, 9};
    Client::Kernel::GameObjectPass pass;
    pass.random = &m_cloth.random;
    pass.retainedPose = &m_carry;
    pass.onPose = [&](const Client::Actors::Drawing::DrawnObject& object)
    { return Client::Actors::Drawing::PublishPose(m_carry, m_models, object, true); };
    ASSERT_TRUE(Client::WorldObjects::DrawGameWorldObjects(m_batch, m_models, objects, m_polygon, &m_light, {}, pass)
                    .HasValue());
    ASSERT_FALSE(m_batch.Vertices().empty());
    EXPECT_EQ(m_batch.Vertices()[0].position, glm::vec3(7, 8, 9));
}
} // namespace

namespace
{
TEST_F(FaunaDrawingTest, CharacterBodiesInitializeDummyMatricesFromTheSharedScratchBeforePosing)
{
    m_carry.bones.resize(3, Client::Math::BoneTransform(0));
    m_carry.bones[2][3] = {7, 8, 9};
    Client::Actors::Drawing::DrawnCharacter character;
    character.object.position = {1000, 1000, 300};
    character.castsShadow = false;
    character.poseBones = [&](std::uint16_t) { return std::span<const Client::Math::BoneTransform>(m_carry.bones); };
    std::optional<glm::vec3> dummy;
    character.onPose = [&](std::uint16_t model, std::span<const Client::Math::BoneTransform> bones,
                           const Client::Models::ObjectTransform& transform, bool translated)
    {
        ASSERT_EQ(bones.size(), 3u);
        dummy = bones[2][3];
        EXPECT_TRUE(
            Client::Actors::Drawing::PublishPoseRaw(m_carry, m_models, model, bones, transform, translated).HasValue());
    };
    DrawCharacter(m_batch, m_models, character, {}, Client::Actors::Drawing::CharacterDrawPass::Shadow);
    EXPECT_EQ(dummy, glm::vec3(7, 8, 9));
    EXPECT_EQ(m_carry.bones[2][3], glm::vec3(7, 8, 9));
}
} // namespace
