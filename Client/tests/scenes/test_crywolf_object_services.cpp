#include "Math/X87.h"
#include "Models/IModelLibrary.h"
#include "MapScripts/Crywolf/CrywolfObjectServices.h"
#include "MapScripts/Crywolf/CrywolfObjectState.h"

#include "Core/Expected.h"

#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Kernel/CrywolfGlobals.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "WorldObjects/WorldObjectsDrawing.h"
#include "Kernel/ObjectPass.h"
#include "Particles/KalimaParticleKernels.h"
#include "Effects/ModelEffects.h"
#include "Kernel/WorldObject.h"
#include "Particles/ParticleOwner.h"
#include "Particles/Particles.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainCulling.h"
#include "WorldObjects/WorldObjects.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

// 0x430510 and 0x4306a0, the frame and the draw of the Crywolf objects (map 34), with the .bss state 0 and the
// others that only the packets set: 06 § Los objetos de Crywolf.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::CrywolfGlobals;
using Client::Kernel::GameObjectPass;
using Client::Kernel::ObjectDraw;
using Client::Kernel::ObjectDrawKind;
using Client::Kernel::WorldObject;
using Client::MapScripts::Crywolf::CrywolfObjectBody;
using Client::MapScripts::Crywolf::CrywolfObjectScene;
using Client::MapScripts::Crywolf::StepCrywolfObjectFrame;
using Client::Particles::Particle;

constexpr std::uint8_t CrywolfMap = 34;

struct Fixture
{
    std::unique_ptr<Client::Particles::Particles> particles = std::make_unique<Client::Particles::Particles>();
    std::unique_ptr<Client::Particles::FrameSprites> sprites = std::make_unique<Client::Particles::FrameSprites>();
    std::unique_ptr<Client::Effects::ModelEffects> effects = std::make_unique<Client::Effects::ModelEffects>();
    CrywolfGlobals crywolf;
    std::int32_t weather = 0;
    Client::MapScripts::Crywolf::CrywolfObjectState objects;
    std::int32_t drawCounter = 1;
    CrtRandom random{7};

    [[nodiscard]] GameObjectPass Pass()
    {
        GameObjectPass pass;
        pass.map = CrywolfMap;
        pass.random = &random;
        pass.worldClock = 2500.0f;
        pass.particles = particles.get();
        pass.sprites = sprites.get();
        pass.effects = effects.get();
        pass.objectDrawCounter = &drawCounter;
        pass.crywolf = &crywolf;
        pass.crywolfWeather = &weather;
        pass.crywolfObjects = &objects;
        return pass;
    }

    [[nodiscard]] CrywolfObjectScene Scene()
    {
        return {.random = &random,
                .particles = particles.get(),
                .sprites = sprites.get(),
                .effects = effects.get(),
                .worldClock = 2500.0f,
                .objectDrawCounter = &drawCounter,
                .crywolf = &crywolf,
                .weather = &weather,
                .objects = &objects};
    }

    [[nodiscard]] std::vector<const Particle*> Alive() const
    {
        std::vector<const Particle*> alive;
        for (const Particle& particle : particles->All())
            if (particle.alive)
                alive.push_back(&particle);
        return alive;
    }

    [[nodiscard]] std::vector<const Client::Particles::Sprite*> Sprites() const
    {
        std::vector<const Client::Particles::Sprite*> alive;
        for (const Client::Particles::Sprite& sprite : sprites->Sprites())
            if (sprite.alive)
                alive.push_back(&sprite);
        return alive;
    }

    [[nodiscard]] std::vector<const Client::Effects::ModelEffect*> Effects() const
    {
        std::vector<const Client::Effects::ModelEffect*> alive;
        for (const Client::Effects::ModelEffect& effect : effects->Effects())
            if (effect.alive)
                alive.push_back(&effect);
        return alive;
    }
};

WorldObject ObjectOf(std::int16_t type)
{
    WorldObject object;
    object.identity = 12;
    object.type = type;
    object.transform.scale = 1.25f;
    object.transform.position = {12550.0f, 4250.0f, 170.0f};
    object.transform.angles = {0.0f, 0.0f, 90.0f};
    return object;
}

ObjectDraw BodyDraw()
{
    ObjectDraw draw;
    draw.kind = ObjectDrawKind::Body;
    draw.posed = true;
    draw.color = glm::vec3(0.5f, 0.25f, 0.75f);
    return draw;
}

// The first seed whose first rand() % `modulus` gives `remainder`, and with a second rand() % `second` at
// `secondRemainder` if asked.
std::uint32_t SeedWith(int modulus, int remainder, int second = 0, int secondRemainder = 0)
{
    for (std::uint32_t seed = 1;; ++seed)
    {
        CrtRandom probe(seed);
        if (probe.Next() % modulus != remainder)
            continue;
        if (second != 0 && probe.Next() % second != secondRemainder)
            continue;
        return seed;
    }
}

using Client::Math::F32;

// A library without models: the draw of 0x6046a0 only counts and does not draw.
struct NoModels final : Client::Models::IModelLibrary
{
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
};
// Two meshes: case 0x51 must repeat only mesh 0. Each query during a pass observes model+0x88.
struct AltarModels final : Client::Models::IModelLibrary
{
    explicit AltarModels(Client::Kernel::ObjectModelStepState& state) : shared(state)
    {
        Client::Data::Models::Mesh mesh;
        mesh.vertices = {{0, {0, 0, 0}}, {0, {1, 0, 0}}, {0, {0, 1, 0}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0.125f, 0.25f}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "altar.jpg";
        model.meshes = {mesh, mesh};
        Client::Models::SkeletonBone bone;
        bone.actions = {{Client::Models::BoneKey{}}};
        skeleton.bones = {bone};
        skeleton.actions = {Client::Models::ActionInfo{.keyCount = 1}};
    }
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        const auto selected = shared.unlitMeshes.at(0x51);
        if (selected == 0 || selected == 1)
            selections.push_back(selected);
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
    Client::Kernel::ObjectModelStepState& shared;
    mutable std::vector<std::int8_t> selections;
    Client::Data::Models::Model model;
    Client::Models::Skeleton skeleton;
    std::array<Client::Render::TextureSlot, 2> textures{Client::Render::TextureSlot{0x41c},
                                                        Client::Render::TextureSlot{0x41d}};
};
} // namespace

// 0x430523..0x430561: each object adds 1 to 0x723c0c; past 70000, a rand() resets it to 0 and the weather
// 0x5763358 is left at rand() % 3. Before that, no rand().
TEST(CrywolfObjectServicesTest, TheWeatherIsDrawnOnceEverySeventyThousandAndOneObjectFrames)
{
    Fixture fixture;
    fixture.objects.frameCount = 69999;
    const auto other = ObjectOf(0x25);
    CrtRandom draws = fixture.random;
    ASSERT_TRUE(StepCrywolfObjectFrame(other, fixture.Scene()).HasValue());
    EXPECT_EQ(fixture.objects.frameCount, 70000);
    EXPECT_EQ(fixture.weather, 0);
    EXPECT_EQ(fixture.random.State(), draws.State());

    for (std::uint32_t seed = 1; seed <= 3; ++seed)
    {
        SCOPED_TRACE(seed);
        fixture.random = CrtRandom(seed);
        CrtRandom oracle(seed);
        fixture.objects.frameCount = 70000;
        ASSERT_TRUE(StepCrywolfObjectFrame(other, fixture.Scene()).HasValue());
        EXPECT_EQ(fixture.weather, oracle.Next() % 3);
        EXPECT_EQ(fixture.objects.frameCount, 0);
        EXPECT_EQ(fixture.random.State(), oracle.State());
    }
}

// 0x4305db..0x43068c: the 0x29 turns the glow by 1 (at 360 it goes back to 0, comparing the x87 sum) and leaves two
// white 0x60f sprites of 1.3 at (x, y, 350 + count + z), with the count of 0x6046a0 or 40 minus it past 20: the
// first with no turn and the second with the new turn. No rand().
TEST(CrywolfObjectServicesTest, TheGlowLeavesTwoSpritesThatRiseAndFallWithTheDrawCounter)
{
    struct Case
    {
        std::int32_t counter;
        float rotation;
        float lift;
        float turned;
    };
    for (const Case c : {Case{7, 10.0f, 7.0f, 11.0f}, Case{20, 0.0f, 20.0f, 1.0f}, Case{21, 358.5f, 19.0f, 359.5f},
                         Case{41, 359.0f, -1.0f, 0.0f}})
    {
        SCOPED_TRACE(c.counter);
        Fixture fixture;
        fixture.drawCounter = c.counter;
        fixture.objects.glowRotation = c.rotation;
        CrtRandom draws = fixture.random;
        const auto object = ObjectOf(0x29);
        ASSERT_TRUE(StepCrywolfObjectFrame(object, fixture.Scene()).HasValue());
        EXPECT_EQ(fixture.objects.glowRotation, c.turned);
        EXPECT_EQ(fixture.random.State(), draws.State());
        const auto sprites = fixture.Sprites();
        ASSERT_EQ(sprites.size(), 2u);
        const glm::vec3 point(12550.0f, 4250.0f, F32((static_cast<double>(c.lift) + 350.0) + 170.0));
        for (const auto* sprite : sprites)
        {
            EXPECT_EQ(sprite->texture, 0x60f);
            EXPECT_EQ(sprite->position, point);
            EXPECT_EQ(sprite->scale, std::bit_cast<float>(0x3fa66666u));
            EXPECT_EQ(sprite->light, glm::vec3(1.0f));
        }
        EXPECT_EQ(sprites[0]->rotation, 0.0f);
        EXPECT_EQ(sprites[1]->rotation, c.turned);
    }
}

// 0x43057d..0x4305cc: the 0x54 draws a rand() and, at 0 modulo 3 only with the Crywolf state at 1, releases the
// smoke 0x5f2/21 with light (1, 1, 1), its scale and no owner. With the .bss state 0, only the rand().
TEST(CrywolfObjectServicesTest, TheChimneySmokesOnlyWithTheEventStateOne)
{
    for (const std::uint8_t state : {std::uint8_t{0}, std::uint8_t{1}})
    {
        for (const int remainder : {0, 1})
        {
            SCOPED_TRACE(std::to_string(state) + "/" + std::to_string(remainder));
            Fixture fixture;
            fixture.crywolf.state = state;
            fixture.random = CrtRandom(SeedWith(3, remainder));
            CrtRandom draws = fixture.random;
            const auto object = ObjectOf(0x54);
            ASSERT_TRUE(StepCrywolfObjectFrame(object, fixture.Scene()).HasValue());
            static_cast<void>(draws.Next());
            const auto alive = fixture.Alive();
            if (state != 1 || remainder != 0)
            {
                EXPECT_TRUE(alive.empty());
                EXPECT_EQ(fixture.random.State(), draws.State());
                continue;
            }
            ASSERT_EQ(alive.size(), 1u);
            EXPECT_EQ(alive[0]->type, 0x5f2);
            EXPECT_EQ(alive[0]->subtype, 21);
            EXPECT_EQ(alive[0]->light, glm::vec3(1.0f));
            EXPECT_EQ(alive[0]->owner, 0u);
            // 0x542370: three more rand().
            static_cast<void>(draws.Next());
            static_cast<void>(draws.Next());
            static_cast<void>(draws.Next());
            EXPECT_EQ(fixture.random.State(), draws.State());
        }
    }
}

// 0x4306db and 0x430b23: the 0x24 draws with the model's color at 0.4 and the 0xfa at (0; 0; 0.9); the 0x29 with
// the one it brings (its light from 0x4307d5 is not used). None draws a rand().
TEST(CrywolfObjectServicesTest, TheBodiesWithAColorOfTheirOwnDoNotDraw)
{
    Fixture fixture;
    CrtRandom draws = fixture.random;
    for (const std::int16_t type : {std::int16_t{0x24}, std::int16_t{0xfa}, std::int16_t{0x29}, std::int16_t{0x25}})
    {
        SCOPED_TRACE(type);
        ObjectDraw draw = BodyDraw();
        ASSERT_TRUE(CrywolfObjectBody(ObjectOf(type), draw, fixture.Scene()).HasValue());
        EXPECT_EQ(draw.kind, ObjectDrawKind::Body);
        const glm::vec3 expected = type == 0x24   ? glm::vec3(std::bit_cast<float>(0x3ecccccdu))
                                   : type == 0xfa ? glm::vec3(0.0f, 0.0f, std::bit_cast<float>(0x3f666666u))
                                                  : glm::vec3(0.5f, 0.25f, 0.75f);
        EXPECT_EQ(draw.color, expected);
    }
    EXPECT_EQ(fixture.random.State(), draws.State());
    EXPECT_TRUE(fixture.Alive().empty());
}

// 0x430746..0x4307a3: the 0x38 is drawn and, with state 0, draws the light (rand() % 10000 · 0.0001f, on the three
// channels) and, with another rand() % 3 at 0, creates the 0x61d/3 with that light, its angles and 4 at +0x8a:
// life 20 and scale 0.5. In a draw that is not the original's it draws nothing; with state 1, neither.
TEST(CrywolfObjectServicesTest, TheBannerDropsAFadingDecalOnceInThreeWithTheStartingState)
{
    for (const int remainder : {0, 2})
    {
        SCOPED_TRACE(remainder);
        Fixture fixture;
        // The first rand() is the light: the second decides.
        for (std::uint32_t seed = 1;; ++seed)
        {
            CrtRandom probe(seed);
            static_cast<void>(probe.Next());
            if (probe.Next() % 3 == remainder)
            {
                fixture.random = CrtRandom(seed);
                break;
            }
        }
        CrtRandom draws = fixture.random;
        ObjectDraw draw = BodyDraw();
        const auto object = ObjectOf(0x38);
        ASSERT_TRUE(CrywolfObjectBody(object, draw, fixture.Scene()).HasValue());
        EXPECT_EQ(draw.kind, ObjectDrawKind::Body);
        const float level =
            F32(static_cast<double>(draws.Next() % 10000) * static_cast<double>(std::bit_cast<float>(0x38d1b717u)));
        static_cast<void>(draws.Next());
        EXPECT_EQ(fixture.random.State(), draws.State());
        const auto effects = fixture.Effects();
        if (remainder != 0)
        {
            EXPECT_TRUE(effects.empty());
            continue;
        }
        ASSERT_EQ(effects.size(), 1u);
        EXPECT_EQ(effects[0]->type, Client::Effects::FadingDecalEffect);
        EXPECT_EQ(effects[0]->subtype, 3);
        EXPECT_EQ(effects[0]->light, glm::vec3(level));
        EXPECT_EQ(effects[0]->transform.position, object.transform.position);
        EXPECT_EQ(effects[0]->transform.angles, object.transform.angles);
        EXPECT_EQ(effects[0]->disturbanceState, 4);
        EXPECT_EQ(effects[0]->life, 20);
        EXPECT_EQ(effects[0]->transform.scale, 0.5f);
    }
    {
        Fixture fixture;
        auto scene = fixture.Scene();
        scene.originalFrame = false;
        CrtRandom draws = fixture.random;
        ObjectDraw draw = BodyDraw();
        ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x38), draw, scene).HasValue());
        fixture.crywolf.state = 1;
        ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x38), draw, fixture.Scene()).HasValue());
        EXPECT_EQ(fixture.random.State(), draws.State());
        EXPECT_TRUE(fixture.Effects().empty());
    }
}

// 0x4307f7..0x4308a5: the 0x39 and the 0x47 go without a body; with rand() % 3 at 0, the spark 0x6ec/5 (life 20
// and two rand()) and, the 0x39, also the smoke 0x5f2/21 (three rand()), with light (1, 1, 1), its scale and no
// owner.
TEST(CrywolfObjectServicesTest, TheTorchesHideTheirBodyAndSparkOnceInThree)
{
    for (const std::int16_t type : {std::int16_t{0x39}, std::int16_t{0x47}})
    {
        for (const int remainder : {0, 1})
        {
            SCOPED_TRACE(std::to_string(type) + "/" + std::to_string(remainder));
            Fixture fixture;
            fixture.random = CrtRandom(SeedWith(3, remainder));
            CrtRandom draws = fixture.random;
            ObjectDraw draw = BodyDraw();
            const auto object = ObjectOf(type);
            ASSERT_TRUE(CrywolfObjectBody(object, draw, fixture.Scene()).HasValue());
            EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
            static_cast<void>(draws.Next());
            const auto alive = fixture.Alive();
            if (remainder != 0)
            {
                EXPECT_TRUE(alive.empty());
                EXPECT_EQ(fixture.random.State(), draws.State());
                continue;
            }
            ASSERT_EQ(alive.size(), type == 0x39 ? 2u : 1u);
            EXPECT_EQ(alive[0]->type, Client::Particles::CrywolfFanta);
            EXPECT_EQ(alive[0]->subtype, 5);
            EXPECT_EQ(alive[0]->life, 20);
            EXPECT_EQ(alive[0]->scale, 1.25f);
            EXPECT_EQ(alive[0]->light, glm::vec3(1.0f));
            for (int fanta = 0; fanta < 2; ++fanta)
                static_cast<void>(draws.Next());
            if (type == 0x39)
            {
                EXPECT_EQ(alive[1]->type, 0x5f2);
                EXPECT_EQ(alive[1]->subtype, 21);
                for (int smoke = 0; smoke < 3; ++smoke)
                    static_cast<void>(draws.Next());
            }
            EXPECT_EQ(fixture.random.State(), draws.State());
        }
    }
}

// 0x4309bd..0x430a23: the 0x4d and the 0x4e go without a body and, with rand() % 6 at 0, release the cloud 0x622/9
// with their light (0.02; 0.03; 0.02) and (0.03; 0.06; 0.05) and seven rand() of 0x54330a.
TEST(CrywolfObjectServicesTest, TheMistObjectsReleaseACloudOnceInSix)
{
    for (const std::int16_t type : {std::int16_t{0x4d}, std::int16_t{0x4e}})
    {
        SCOPED_TRACE(type);
        Fixture fixture;
        fixture.random = CrtRandom(SeedWith(6, 0));
        CrtRandom draws = fixture.random;
        ObjectDraw draw = BodyDraw();
        ASSERT_TRUE(CrywolfObjectBody(ObjectOf(type), draw, fixture.Scene()).HasValue());
        EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
        for (int drawn = 0; drawn < 8; ++drawn)
            static_cast<void>(draws.Next());
        EXPECT_EQ(fixture.random.State(), draws.State());
        const auto alive = fixture.Alive();
        ASSERT_EQ(alive.size(), 1u);
        EXPECT_EQ(alive[0]->type, 0x622);
        EXPECT_EQ(alive[0]->subtype, 9);
        EXPECT_EQ(alive[0]->life, 300);
        const glm::vec3 light = type == 0x4d
                                    ? glm::vec3(std::bit_cast<float>(0x3ca3d70au), std::bit_cast<float>(0x3cf5c28fu),
                                                std::bit_cast<float>(0x3ca3d70au))
                                    : glm::vec3(std::bit_cast<float>(0x3cf5c28fu), std::bit_cast<float>(0x3d75c28fu),
                                                std::bit_cast<float>(0x3d4ccccdu));
        EXPECT_EQ(alive[0]->light, light);
    }
}

// 0x430942..0x430950 and 0x43095e: the 0x49 sets the HUD's sand to 1 with the weather at 0, and the 0x4a, with
// state 0, only draws its rand(). Both without a body.
TEST(CrywolfObjectServicesTest, TheSandAndTheQuietSmokeHideTheirBody)
{
    Fixture fixture;
    fixture.weather = 1;
    ObjectDraw draw = BodyDraw();
    ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x49), draw, fixture.Scene()).HasValue());
    EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
    EXPECT_EQ(fixture.crywolf.sandOverlay, 0);
    fixture.weather = 0;
    draw = BodyDraw();
    ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x49), draw, fixture.Scene()).HasValue());
    EXPECT_EQ(fixture.crywolf.sandOverlay, 1);

    fixture.random = CrtRandom(SeedWith(3, 0));
    CrtRandom draws = fixture.random;
    draw = BodyDraw();
    ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x4a), draw, fixture.Scene()).HasValue());
    EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
    static_cast<void>(draws.Next());
    EXPECT_EQ(fixture.random.State(), draws.State());
    EXPECT_TRUE(fixture.Alive().empty());
}

// 0x4308b5..0x430932: the 0x48 goes without a body and, with rand() % 10 at 0, draws another rand() for the light
// L = ((rand() & 3) + 3) · 0.1f (fst of the red; the green times 0.6f and the blue times 0.2f from the unrounded L)
// and releases the smoke 0x53fe70(0x5f2, (x, y, z + 50), angles, light, 33, scale, 0), with the four rand() of
// 0x541a8d. Without an original frame, it draws nothing; without the pool, it cuts at the creation after its two
// rand().
TEST(CrywolfObjectServicesTest, TheRisingSmokeLeavesOnceInTenFiftyAboveTheObject)
{
    for (const int remainder : {0, 1})
    {
        SCOPED_TRACE(remainder);
        Fixture fixture;
        fixture.random = CrtRandom(SeedWith(10, remainder));
        CrtRandom draws = fixture.random;
        ObjectDraw draw = BodyDraw();
        const WorldObject object = ObjectOf(0x48);
        ASSERT_TRUE(CrywolfObjectBody(object, draw, fixture.Scene()).HasValue());
        EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
        static_cast<void>(draws.Next());
        const auto alive = fixture.Alive();
        if (remainder != 0)
        {
            EXPECT_TRUE(alive.empty());
            EXPECT_EQ(fixture.random.State(), draws.State());
            continue;
        }
        ASSERT_EQ(alive.size(), 1u);
        const Particle& smoke = *alive[0];
        const double level =
            static_cast<double>((draws.Next() & 3) + 3) * static_cast<double>(std::bit_cast<float>(0x3dcccccdu));
        EXPECT_EQ(smoke.type, 0x5f2);
        EXPECT_EQ(smoke.subtype, 33);
        EXPECT_EQ(smoke.light,
                  glm::vec3(F32(level), F32(level * static_cast<double>(std::bit_cast<float>(0x3f19999au))),
                            F32(level * static_cast<double>(std::bit_cast<float>(0x3e4ccccdu)))));
        EXPECT_EQ(smoke.life, draws.Next() % 150);
        EXPECT_EQ(smoke.scale, F32(1.25 + static_cast<double>(std::bit_cast<float>(0x3dcccccdu))));
        EXPECT_EQ(smoke.position, glm::vec3(12550.0f, 4250.0f, 220.0f));
        const int tilt = draws.Next() % 90 - 45;
        const int turn = draws.Next() % 360;
        EXPECT_EQ(smoke.angles, glm::vec3(static_cast<float>(tilt), 0.0f, static_cast<float>(turn)));
        EXPECT_EQ(smoke.velocity, glm::vec3(0.0f, -static_cast<float>(draws.Next() & 7), 0.0f));
        EXPECT_EQ(smoke.typedOwner, Client::Particles::ParticleOwner{});
        EXPECT_EQ(fixture.random.State(), draws.State());
    }

    Fixture between;
    between.random = CrtRandom(SeedWith(10, 0));
    const std::uint32_t before = between.random.State();
    CrywolfObjectScene scene = between.Scene();
    scene.originalFrame = false;
    ObjectDraw draw = BodyDraw();
    ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x48), draw, scene).HasValue());
    EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
    EXPECT_EQ(between.random.State(), before);

    Fixture missing;
    missing.random = CrtRandom(SeedWith(10, 0));
    CrtRandom draws = missing.random;
    scene = missing.Scene();
    scene.particles = nullptr;
    const auto cut = CrywolfObjectBody(ObjectOf(0x48), draw, scene);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x430932"), std::string::npos) << cut.Error();
    static_cast<void>(draws.Next());
    static_cast<void>(draws.Next());
    EXPECT_EQ(missing.random.State(), draws.State());
}

// The monster cases of 0x4339d0 keep their guard; without globals no state is invented.
TEST(CrywolfObjectServicesTest, TheUnportedCasesCutWhereTheBinaryReachesThem)
{
    Fixture fixture;
    ObjectDraw draw = BodyDraw();
    ASSERT_TRUE(CrywolfObjectBody(ObjectOf(0x51), draw, fixture.Scene()).HasValue());
    EXPECT_EQ(draw.kind, ObjectDrawKind::Hidden);
    auto cut = CrywolfObjectBody(ObjectOf(0x171), draw, fixture.Scene());
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x4339d0"), std::string::npos) << cut.Error();

    auto scene = fixture.Scene();
    scene.crywolf = nullptr;
    cut = CrywolfObjectBody(ObjectOf(0x24), draw, scene);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x4306a0"), std::string::npos) << cut.Error();
    scene = fixture.Scene();
    scene.weather = nullptr;
    cut = CrywolfObjectBody(ObjectOf(0x24), draw, scene);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x4306a0"), std::string::npos) << cut.Error();
}

// 0x6046be..0x6046ce: with an original frame, 0x6046a0 resets the count to 0 after 40 and adds 1 to it before
// looking at an object, even with no objects. A MuRet draw between frames does not touch it.
TEST(CrywolfObjectServicesTest, TheObjectDrawCountsFromOneToFortyOne)
{
    Fixture fixture;
    const NoModels models;
    Client::Render::ModelBatch batch;
    const Client::Terrain::TerrainPolygon polygon{};
    std::vector<WorldObject> objects;
    fixture.drawCounter = 0;
    std::vector<std::int32_t> seen;
    for (int frame = 0; frame < 43; ++frame)
    {
        ASSERT_TRUE(
            Client::WorldObjects::DrawGameWorldObjects(batch, models, objects, polygon, nullptr, {}, fixture.Pass())
                .HasValue());
        seen.push_back(fixture.drawCounter);
    }
    EXPECT_EQ(seen[0], 1);
    EXPECT_EQ(seen[39], 40);
    EXPECT_EQ(seen[40], 41);
    EXPECT_EQ(seen[41], 1);
    EXPECT_EQ(seen[42], 2);
    auto pass = fixture.Pass();
    pass.originalFrame = false;
    ASSERT_TRUE(
        Client::WorldObjects::DrawGameWorldObjects(batch, models, objects, polygon, nullptr, {}, pass).HasValue());
    EXPECT_EQ(fixture.drawCounter, 2);
}

// 0x430a40..0x430b14: two RenderMesh(0), 0x44→0x240; the second receives the RGB the first multiplied by alpha.
TEST(CrywolfObjectServicesTest, TheStateTwoAltarDrawsBothNativePassesAndPublishesTheirStores)
{
    struct Case
    {
        std::int32_t light;
        float clock;
        std::array<std::uint32_t, 3> rgb;
    };
    // PC53 values of 0x430a5f..0x430ac1, after the FSTPs; negative channels and channels above 1 are not clamped.
    constexpr std::array<Case, 4> cases{{{0, 0.0f, {0x40a00000, 0xbf800000, 0xbf000000}},
                                         {10, 250.0f, {0x40e0c7fe, 0xbf19999a, 0x32000000}},
                                         {11, 250.0f, {0x40967a66, 0xbf0f5c29, 0x3d4ccccf}},
                                         {40, 250.0f, {0x405027ff, 0x3f199999, 0x3fc00000}}}};
    for (const auto& given : cases)
    {
        for (const bool original : {false, true})
        {
            SCOPED_TRACE(std::to_string(given.light) + "/" + std::to_string(original));
            Fixture fixture;
            fixture.crywolf.state = 2;
            fixture.crywolf.ui.light = given.light;
            Client::Kernel::ObjectModelStepState shared;
            shared.unlitMeshes[0x51] = 7;
            AltarModels models(shared);
            std::array objects{ObjectOf(0x51)};
            objects[0].alpha = 0.2f; // 0x4304a6, the native producer of the 0x51.
            objects[0].state.blendMesh = 1;
            objects[0].state.light = 0.375f;
            objects[0].state.uv = {0.125f, 0.25f};
            auto pass = fixture.Pass();
            pass.worldClock = given.clock;
            pass.originalFrame = original;
            pass.publishProjectedPose = true;
            pass.modelState = &shared;
            std::vector<float> posedScales;
            pass.onPose = [&](const Client::Actors::Drawing::DrawnObject& object)
            {
                posedScales.push_back(object.transform.scale);
                EXPECT_EQ(shared.unlitMeshes.at(0x51), 7);
                return Client::Core::Expected<void, std::string>{};
            };
            Client::Render::ModelBatch batch;
            batch.Begin(Client::Render::Pass3D{});
            const auto seed = fixture.random;
            const auto drawn = Client::WorldObjects::DrawGameWorldObjects(
                batch, models, objects, Client::Terrain::TerrainPolygon{.everything = true}, nullptr, {}, pass);
            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
            ASSERT_EQ(posedScales, (std::vector<float>{1.25f}));
            EXPECT_EQ(objects[0].transform.scale, std::bit_cast<float>(0x3f83d70au));
            EXPECT_EQ(objects[0].alpha, 0.2f);
            EXPECT_EQ(shared.unlitMeshes.at(0x51), -1);
            EXPECT_EQ(models.selections, (std::vector<std::int8_t>{0, 1}));
            const auto vertices = batch.Vertices();
            ASSERT_EQ(vertices.size(), 6u) << "sólo la malla0, sin RenderBody extra";
            std::vector<const Client::Render::ModelDrawCommand*> commands;
            for (const auto& command : batch.Commands())
                if (command.operation == Client::Render::ModelStateOperation::Draw && command.vertexCount != 0)
                    commands.push_back(&command);
            ASSERT_EQ(commands.size(), 2u);
            EXPECT_EQ(commands[0]->state.texture, Client::Render::TextureSlot{0x5c0});
            EXPECT_EQ(commands[1]->state.texture, Client::Render::TextureSlot{0x620});
            const glm::vec3 color(std::bit_cast<float>(given.rgb[0]), std::bit_cast<float>(given.rgb[1]),
                                  std::bit_cast<float>(given.rgb[2]));
            const glm::vec3 first = color * 0.2f;
            const glm::vec3 second = first * 0.2f;
            for (std::size_t index = 0; index < vertices.size(); ++index)
            {
                const auto& vertex = vertices[index];
                const auto& expected = index < 3 ? first : second;
                EXPECT_FLOAT_EQ(vertex.color.red, expected.r);
                EXPECT_FLOAT_EQ(vertex.color.green, expected.g);
                EXPECT_FLOAT_EQ(vertex.color.blue, expected.b);
                EXPECT_FLOAT_EQ(vertex.color.alpha, 1.0f);
            }
            for (const auto* command : commands)
            {
                EXPECT_EQ(command->state.blend, Client::Render::ModelBlend::Additive);
                EXPECT_TRUE(command->state.depthTest);
                EXPECT_EQ(command->vertexCount, 3u);
            }
            EXPECT_EQ(vertices[1].position, glm::vec3(12550.0f, 4251.25f, 170.0f));
            EXPECT_EQ(vertices[4].position, vertices[1].position);
            auto expectedRandom = seed;
            if (original)
                static_cast<void>(expectedRandom.Next()); // Only 0x602ef4; 0x430a33 draws nothing.
            EXPECT_EQ(fixture.random.State(), expectedRandom.State());
        }
    }
}

TEST(CrywolfObjectServicesTest, OtherAltarStatesStayHiddenWithoutScaleOrModelStores)
{
    for (const std::uint8_t state : std::array<std::uint8_t, 3>{0, 1, 3})
    {
        Fixture fixture;
        fixture.crywolf.state = state;
        Client::Kernel::ObjectModelStepState shared;
        shared.unlitMeshes[0x51] = 7;
        AltarModels models(shared);
        std::array objects{ObjectOf(0x51)};
        auto pass = fixture.Pass();
        pass.originalFrame = false;
        pass.modelState = &shared;
        Client::Render::ModelBatch batch;
        batch.Begin(Client::Render::Pass3D{});
        const auto drawn = Client::WorldObjects::DrawGameWorldObjects(
            batch, models, objects, Client::Terrain::TerrainPolygon{.everything = true}, nullptr, {}, pass);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_TRUE(batch.Vertices().empty());
        EXPECT_EQ(objects[0].transform.scale, 1.25f);
        EXPECT_EQ(shared.unlitMeshes.at(0x51), 7);
        EXPECT_TRUE(models.selections.empty());
    }
}
