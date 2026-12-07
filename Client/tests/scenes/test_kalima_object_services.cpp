#include "Models/IModelLibrary.h"
#include "MapScripts/Kalima/KalimaObjectServices.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Render/ModelBatch.h"
#include "Math/HalfLifeMath.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/Pass3D.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Kernel/PoseBuffer.h"
#include "WorldObjects/WorldObjectsDrawing.h"
#include "Particles/Sprites.h"
#include "Kernel/KalimaWater.h"
#include "MapScripts/Kalima/KalimaWorld.h"
#include "Particles/Particles.h"
#include "Particles/ParticleOwner.h"
#include "Kernel/ActorState.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Audio/SoundId.h"
#include <limits>
#include <cmath>
#include "Maps/MapId.h"
#include "WorldObjects/WorldObjects.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{
class KalimaModel final : public Client::Models::IModelLibrary
{
public:
    explicit KalimaModel(bool twoMeshes = false)
    {
        Client::Data::Models::Mesh mesh;
        mesh.vertices = {{0, {0, 0, 0}}, {0, {1, 0, 100}}, {0, {0, 1, 0}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "test.jpg";
        m_model.meshes = {mesh};
        if (twoMeshes)
            m_model.meshes.push_back(mesh);
        Client::Models::SkeletonBone bone;
        bone.parent = -1;
        Client::Models::BoneKey key;
        key.rotation = Client::Math::AngleQuaternion({0, 0, 0});
        bone.actions = {{key}};
        m_skeleton.bones = {bone};
        m_skeleton.actions = {{.repeats = true, .speed = 0, .keyCount = 1, .lockPositions = false}};
    }
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return &m_model;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return &m_skeleton;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return m_textures;
    }
    std::optional<Client::Render::TextureSlot> TextureSlotOf(std::uint32_t selector) const override
    {
        if (selector == Client::Actors::Drawing::ChromeTextureSlot.value)
            return Client::Actors::Drawing::ChromeTextureSlot;
        if (water && selector >= 65 && selector < 97)
            return Client::Render::TextureSlot{static_cast<std::uint16_t>(selector)};
        return std::nullopt;
    }
    bool water = true;

private:
    Client::Data::Models::Model m_model;
    Client::Models::Skeleton m_skeleton;
    std::array<Client::Render::TextureSlot, 2> m_textures{Client::Render::TextureSlot{100},
                                                          Client::Render::TextureSlot{101}};
};

Client::Kernel::WorldObject Object(std::int16_t type)
{
    Client::Kernel::WorldObject object;
    object.type = type;
    object.transform.position = glm::vec3(100, 100, 0);
    object.light = glm::vec3(1);
    object.vertexLight = false;
    return object;
}

Client::Core::Expected<void, std::string> Draw(Client::Render::ModelBatch& batch, const KalimaModel& models,
                                               std::span<Client::Kernel::WorldObject> objects,
                                               const Client::Kernel::GameObjectPass& pass)
{
    batch.Begin(Client::Render::Pass3D{});
    return Client::WorldObjects::DrawGameWorldObjects(batch, models, objects, {.everything = true}, nullptr, {}, pass);
}
} // namespace

TEST(KalimaObjectServicesTest, MissingCycleRetainsTheBodyBeforeRandomAndLeavesTheSuffixUnvisited)
{
    const KalimaModel models;
    Client::Crt::CrtRandom random(7);
    std::array objects{Object(0), Object(2)};
    Client::Render::ModelBatch batch;
    const auto result = Draw(batch, models, objects, {.map = 24, .random = &random});
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x439593"), std::string::npos);
    EXPECT_EQ(batch.Vertices().size(), 3u);
    EXPECT_TRUE(objects[0].seen);
    EXPECT_FALSE(objects[1].seen);
    EXPECT_EQ(random.State(), 7u);
}

TEST(KalimaObjectServicesTest, TheRealWaterFrameSelectsItsPhysicalTextureAndAddsTheAlphaBody)
{
    const KalimaModel models;
    Client::Crt::CrtRandom random(7);
    std::array objects{Object(0)};
    Client::Render::ModelBatch batch;
    const auto result = Draw(batch, models, objects, {.map = 36, .random = &random, .waterTextureFrame = 31});
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_EQ(batch.Vertices().size(), 6u);
    ASSERT_EQ(batch.Commands().size(), 2u);
    EXPECT_EQ(batch.Commands()[1].state.texture, Client::Render::TextureSlot{96});
    EXPECT_EQ(batch.Commands()[1].state.blend, Client::Render::ModelBlend::Alpha);
    EXPECT_FLOAT_EQ(batch.Vertices()[3].color.alpha, 0.3f);
    Client::Crt::CrtRandom expected(7);
    static_cast<void>(expected.Next());
    EXPECT_EQ(random.State(), expected.State());
}

TEST(KalimaObjectServicesTest, AProducerWithoutItsRealTextureStopsAfterTheFirstBody)
{
    KalimaModel models;
    models.water = false;
    Client::Crt::CrtRandom random(7);
    std::array objects{Object(0)};
    Client::Render::ModelBatch batch;
    const auto result = Draw(batch, models, objects, {.map = 24, .random = &random, .waterTextureFrame = 0});
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x4395ba"), std::string::npos);
    EXPECT_EQ(batch.Vertices().size(), 3u);
}

TEST(KalimaObjectServicesTest, AnExcludedTypeNeedsNoWaterAndADrawBetweenDrawnFramesConsumesNoRandom)
{
    const KalimaModel models;
    Client::Crt::CrtRandom random(7);
    Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    sixty.Advance();
    ASSERT_FALSE(sixty.DrawnFrame());
    std::array objects{Object(2)};
    Client::Render::ModelBatch batch;
    ASSERT_TRUE(Draw(batch, models, objects, {.map = 29, .random = &random, .time = &sixty}).HasValue());
    EXPECT_EQ(batch.Vertices().size(), 3u);
    EXPECT_EQ(random.State(), 7u);
    const auto other = Draw(batch, models, objects, {.map = 35, .random = &random, .time = &sixty});
    ASSERT_FALSE(other.HasValue());
    EXPECT_EQ(other.Error().find("0x602ef4"), std::string::npos) << other.Error();
}

TEST(KalimaObjectServicesTest, TheStepHidesExactlyThirtySevenThroughFortyAfterTheCommonAlphaGate)
{
    constexpr std::array<std::uint8_t, 7> Maps{24, 25, 26, 27, 28, 29, 36};
    for (const std::uint8_t map : Maps)
    {
        for (std::int16_t type = 36; type <= 41; ++type)
        {
            auto object = Object(type);
            Client::Crt::CrtRandom random(7);
            const auto result = Client::WorldObjects::StepWorldObjectChecked(object, map, nullptr, random, {});
            ASSERT_TRUE(result.HasValue()) << result.Error();
            EXPECT_EQ(object.state.hiddenMesh, type >= 37 && type <= 40 ? -2 : -1);
            EXPECT_EQ(random.State(), 7u);
        }
    }
    auto faded = Object(37);
    faded.alpha = 0;
    faded.targetAlpha = 0;
    Client::Crt::CrtRandom random(7);
    ASSERT_TRUE(Client::WorldObjects::StepWorldObjectChecked(faded, 24, nullptr, random, {}).HasValue());
    EXPECT_EQ(faded.state.hiddenMesh, -1);
}

TEST(KalimaObjectServicesTest, TheFlareUsesBoneTwentyAndDoesNotInventAnObjectOrigin)
{
    auto object = Object(12);
    Client::Kernel::PoseBuffer carry;
    Client::Particles::FrameSprites sprites;
    Client::Crt::CrtRandom random(7);
    const auto result = Client::MapScripts::Kalima::StepKalimaObjectFrame(
        object, {.map = 24, .random = &random, .sprites = &sprites, .retainedPose = &carry});
    ASSERT_TRUE(result.HasValue()) << result.Error();
    ASSERT_TRUE(sprites.Sprites()[0].alive);
    EXPECT_EQ(sprites.Sprites()[0].position, glm::vec3(0));
    EXPECT_EQ(sprites.Sprites()[0].texture, 0x5ac);
    EXPECT_FLOAT_EQ(sprites.Sprites()[0].scale, 0.9f);
    EXPECT_EQ(sprites.Sprites()[0].light, glm::vec3(0.6f, 0.6f, 1));
    EXPECT_EQ(random.State(), 7u);
}

TEST(KalimaObjectServicesTest, TheLastMarkerKeepsItsGuardBeforeTheScaleStoreOrTheParticleBoundary)
{
    bool skipped = false;
    bool emitted = false;
    for (std::uint32_t seed = 0; seed < 12; ++seed)
    {
        auto object = Object(40);
        object.transform.scale = 7;
        Client::Crt::CrtRandom random(seed);
        auto expected = random;
        const bool creates = expected.Next() % 4 == 0;
        const auto result = Client::MapScripts::Kalima::StepKalimaObjectFrame(object, {.map = 24, .random = &random});
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(result.HasValue(), !creates);
        EXPECT_FLOAT_EQ(object.transform.scale, creates ? 7 : 0.5f);
        if (creates)
        {
            EXPECT_NE(result.Error().find("0x53fe70"), std::string::npos);
            emitted = true;
        }
        else
            skipped = true;
    }
    EXPECT_TRUE(skipped);
    EXPECT_TRUE(emitted);
}

TEST(KalimaObjectServicesTest, TheThreeNativeShadowTypesEmitTheFlattenedSecondBody)
{
    const KalimaModel models;
    for (const std::int16_t type : {std::int16_t{15}, std::int16_t{29}, std::int16_t{32}})
    {
        std::array objects{Object(type)};
        objects[0].transform.position.z = 250;
        Client::Render::ModelBatch batch;
        Client::Crt::CrtRandom random(7);
        // A draw at 60 between drawn frames: only the bodies, without 0x438ad0's step (ADR 0030).
        Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
        sixty.Advance();
        const auto drawn = Draw(batch, models, objects, {.map = 24, .random = &random, .time = &sixty});
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        ASSERT_EQ(batch.Vertices().size(), 6u);
        EXPECT_FLOAT_EQ(batch.Vertices()[3].position.z, 255);
        // X=100+1+(2000+1)*100/(100-4000), with a single final binary32 store.
        EXPECT_EQ(std::bit_cast<std::uint32_t>(batch.Vertices()[4].position.x), 0x4246c4ecu);
        EXPECT_FLOAT_EQ(batch.Vertices()[3].color.red, 0.1f);
        EXPECT_FLOAT_EQ(batch.Vertices()[3].color.alpha, 1);
    }
}

TEST(KalimaObjectServicesTest, TheThirtyFourthBodyAddsOnlyItsSecondChromeMeshAfterTheWater)
{
    const KalimaModel models(true);
    Client::Crt::CrtRandom random(7);
    std::array objects{Object(34)};
    Client::Render::ModelBatch batch;
    const auto drawn = Draw(batch, models, objects, {.map = 24, .random = &random, .waterTextureFrame = 0});
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(batch.Vertices().size(), 15u);
    ASSERT_FALSE(batch.Commands().empty());
    EXPECT_EQ(batch.Commands().back().state.texture, Client::Actors::Drawing::ChromeTextureSlot);
    EXPECT_EQ(batch.Commands().back().state.blend, Client::Render::ModelBlend::Additive);
    EXPECT_EQ(batch.Commands().back().vertexCount, 3u);
}

TEST(KalimaObjectServicesTest, HeightWrapperClampsUnorderedAndNegativeCoordinatesBeforeTheRealOwner)
{
    auto object = Object(15);
    object.transform.position = {std::numeric_limits<float>::quiet_NaN(), -100, 999};
    const Client::Kernel::ActorState hero;
    Client::MapScripts::Kalima::KalimaWorld water(Client::Maps::MapId{24});
    const auto result =
        Client::MapScripts::Kalima::StepKalimaObjectFrame(object, {.map = 24, .hero = &hero, .kalima = &water});
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(object.transform.position.z, 355);
    EXPECT_TRUE(std::isnan(object.transform.position.x));
}

TEST(KalimaObjectServicesTest, FullParticlePoolStillHidesMarkersStoresScaleAndRequestsBothSounds)
{
    Client::Particles::Particles particles;
    for (auto& p : particles.All())
        p.alive = true;
    Client::Crt::CrtRandom random(7);
    std::vector<std::int32_t> sounds;
    const Client::Kernel::GameObjectPass pass{
        .map = 24, .random = &random, .particles = &particles, .requestSound = [&](Client::Audio::SoundId sound) {
            sounds.push_back(sound.Value());
        }};
    for (std::int16_t type = 35; type <= 40; ++type)
    {
        auto object = Object(type);
        object.transform.scale = 7;
        ASSERT_TRUE(Client::MapScripts::Kalima::StepKalimaObjectFrame(object, pass).HasValue());
        EXPECT_EQ(object.transform.scale, type == 35 ? 7 : 0.5f);
        if (type <= 36)
        {
            EXPECT_EQ(object.state.hiddenMesh, -2);
        }
    }
    EXPECT_EQ(sounds, (std::vector<std::int32_t>{0x1d6, 0x1d6}));
    EXPECT_EQ(random.State(), 0xbb6f8e98u); // Only the guards of 38, 39 and 40, never the creator's CRT.
}

TEST(KalimaObjectServicesTest, MissingSoundKeepsTheDifferentNativeScaleStoreOrderOfThirtySevenAndThirtyEight)
{
    for (const std::int16_t type : std::array<std::int16_t, 2>{37, 38})
    {
        auto object = Object(type);
        object.transform.scale = 7;
        Client::Particles::Particles particles;
        Client::Crt::CrtRandom random(7);
        const auto result = Client::MapScripts::Kalima::StepKalimaObjectFrame(
            object, {.map = 24, .random = &random, .particles = &particles});
        ASSERT_FALSE(result.HasValue());
        EXPECT_NE(result.Error().find(type == 37 ? "0x438e84" : "0x438ee6"), std::string::npos);
        EXPECT_EQ(object.transform.scale, type == 37 ? 0.5f : 7);
        EXPECT_EQ(particles.Any(), type == 37);
        EXPECT_EQ(random.State(), type == 37 ? 0xc40e66b9u : 0x003d7aaeu);
    }
}

TEST(KalimaObjectServicesTest, ObjectOwnedFlareKeepsItsStableIdentityAcrossTheFrameCopy)
{
    auto object = Object(35);
    object.identity = 0x100000042ull;
    Client::Particles::Particles particles;
    Client::Crt::CrtRandom random(7);
    const auto made = Client::MapScripts::Kalima::StepKalimaObjectFrame(
        object, {.map = 24, .random = &random, .particles = &particles});
    ASSERT_TRUE(made.HasValue()) << made.Error();
    EXPECT_EQ(object.state.hiddenMesh, -2);
    EXPECT_EQ(particles.All()[0].typedOwner.kind, Client::Particles::ParticleOwnerKind::WorldObject);
    EXPECT_EQ(particles.All()[0].typedOwner.identity, 0x100000042ull);
    const auto projected = particles;
    particles.Clear();
    EXPECT_TRUE(projected.All()[0].alive);
    EXPECT_EQ(projected.All()[0].typedOwner.identity, 0x100000042ull);
}
