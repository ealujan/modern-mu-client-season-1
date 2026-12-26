#include "Core/Expected.h"
#include "Models/IModelLibrary.h"
#include "Fauna/FaunaStep.h"

#include "Assets/ModelIds.h"
#include "Fauna/Birds.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"

#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Maps/MapId.h"
#include "Tables/ModelSlot.h"
#include "Models/Cloth.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Fauna/FaunaObject.h"
#include "Fauna/FaunaMotion.h"
#include "Data/Models/Model.h"
#include "Render/TextureSlot.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Fauna/FaunaState.h"
#include "Fauna/IBirdStepServices.h"
#include "Kernel/JointRequest.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <optional>
#include <cstdint>
#include <cstddef>
#include <system_error>
#include <glm/ext/vector_float3.hpp>
#include <span>

namespace
{
class Models : public Client::Models::IModelLibrary
{
public:
    Client::Models::Skeleton skeleton;
    bool missingPrefix = false;
    std::optional<Client::Tables::ModelSlot> missing;
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId model) const override
    {
        if (model.Value() == 0xffff && missingPrefix)
            return nullptr;
        if (missing.has_value() && model.Value() == Client::Tables::Word(*missing))
            return nullptr;
        return &skeleton;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
};
class FaunaStepTest : public ::testing::Test
{
protected:
    Client::Fauna::FaunaState m_fauna;
    Client::Maps::MapId m_map{};
    std::int32_t m_storm = 0;
    glm::vec3 m_hero{1000, 1000, 0};
    std::uint8_t m_action = 0, m_flag = 0;
    Client::Terrain::WorldTerrain m_terrain;
    Client::Terrain::TerrainLighting m_light;
    Models m_models;
    Client::Models::ClothWorld m_cloth;
    Client::Fauna::FaunaStepContext Context(float time = 0)
    {
        return {m_fauna, m_map, m_storm, m_hero, m_action, m_flag, m_terrain, m_light, m_models, m_cloth, time};
    }
    // A bird flying away from the hero, alone, for the steps given; how far it flew.
    double FlownFor(Client::Kernel::StepTime time, int steps,
                    Client::Tables::ModelSlot model = Client::Assets::BirdModel)
    {
        m_fauna.Clear();
        auto& bird = m_fauna.Birds()[0];
        bird = Client::Fauna::FaunaObject{};
        bird.active = 1;
        bird.model = Client::Tables::SignedWord(model);
        bird.scale = 1;
        bird.position = m_hero;
        auto context = Context();
        context.time = &time;
        for (int step = 0; step < steps; ++step)
        {
            time.Advance();
            static_cast<void>(RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::CommonMotion, bird, 0));
        }
        const double dx = static_cast<double>(bird.position.x) - m_hero.x;
        const double dy = static_cast<double>(bird.position.y) - m_hero.y;
        return std::sqrt(dx * dx + dy * dy);
    }
    // A bird whose flock lies at 45 degrees, after the steps given; its heading.
    float TurnedFor(Client::Kernel::StepTime time, int steps, std::int16_t model = 0)
    {
        m_fauna.Clear();
        auto& bird = m_fauna.Birds()[0];
        bird = Client::Fauna::FaunaObject{};
        bird.active = 1;
        bird.model = model;
        bird.turnRate = 13;
        bird.position = m_hero;
        auto& neighbor = m_fauna.Birds()[39];
        neighbor = Client::Fauna::FaunaObject{};
        neighbor.active = 1;
        neighbor.position = m_hero + glm::vec3(100, 100, 0);
        neighbor.aheadX = neighbor.position.x + 10;
        neighbor.aheadY = neighbor.position.y + 10;
        for (int step = 0; step < steps; ++step)
        {
            time.Advance();
            Client::Fauna::SteerFauna(bird, 0, m_fauna.Birds(), time);
        }
        return bird.angles.z;
    }
    void SetUp() override
    {
        m_terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
        m_terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
        m_terrain.mapping = std::make_unique<Client::Data::Terrain::TerrainMapping>();
    }
};
// 0x445b90: 0→1→3, two successive ifs and two height draws in the same step.
TEST_F(FaunaStepTest, LandingAndTakingOffRunTheirNewStatesInTheSameStep)
{
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    bird.position = {1200, 1000, -100};
    bird.scale = 1;
    Client::Crt::CrtRandom expected;
    const int first = expected.Next() % 16 - 8;
    const int second = expected.Next() % 16 - 8;
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::MoveBirdOrCrow, bird, 0);
    EXPECT_FALSE(result.error);
    EXPECT_EQ(bird.motionState, 3);
    EXPECT_FLOAT_EQ(bird.vertical, 20);
    EXPECT_FLOAT_EQ(bird.position.z, static_cast<float>(-100 + first + second));
    EXPECT_FLOAT_EQ(bird.scale, static_cast<float>(static_cast<double>(1.1f) - static_cast<double>(0.005f)));
    EXPECT_EQ(m_cloth.random.State(), expected.State());
}
TEST_F(FaunaStepTest, PerchedBirdAvoidsEveryCommonMovementDraw)
{
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    bird.motionState = 2;
    bird.position = {1200, 1000, 0};
    bird.model = 0xad;
    bird.scale = 1;
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::CommonMotion, bird, 0);
    EXPECT_FALSE(result.error);
    EXPECT_EQ(m_cloth.random.State(), 1U);
    EXPECT_EQ(bird.position, glm::vec3(1200, 1000, 0));
}
TEST_F(FaunaStepTest, CommonMovementSeesLivingNeighborsOutsideTheStepPrefix)
{
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    bird.active = 1;
    bird.model = 0xad;
    bird.scale = 1;
    bird.turnRate = 13;
    bird.position = m_hero;
    auto& last = m_fauna.Birds()[39];
    last.active = 1;
    last.position = m_hero + glm::vec3(100, 100, 0);
    last.aheadX = last.position.x + 10;
    last.aheadY = last.position.y + 10;
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::CommonMotion, bird, 0);
    EXPECT_FALSE(result.error);
    EXPECT_FLOAT_EQ(bird.angles.z, 13); // 4e97a0: (360 - trunc(atan(-1)*K24) + 360) % 360.
    EXPECT_NE(bird.position.x, m_hero.x + 25);
}
TEST_F(FaunaStepTest, KalimaGateReadsTheSharedCounterAndSpendsItsCloseDraws)
{
    m_map = Client::Maps::MapId{24};
    m_cloth.logicSteps = 99;
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    bird.active = 1;
    Client::Crt::CrtRandom expected;
    for (int i = 0; i < 4; ++i)
        static_cast<void>(expected.Next());
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::SpawnKalima, bird, 0);
    EXPECT_FALSE(result.error);
    EXPECT_EQ(result.value, 1);
    EXPECT_EQ(bird.active, 0);
    EXPECT_EQ(m_cloth.random.State(), expected.State());
}
TEST_F(FaunaStepTest, LorenciaBirthAndStepUseTheRealSharedRandomAndTerrain)
{
    auto context = Context();
    const auto result = StepGameFauna(context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    std::size_t alive = 0;
    for (const auto& bird : m_fauna.Birds())
        if (bird.active != 0)
            ++alive;
    EXPECT_EQ(alive, 5U);
    EXPECT_EQ(m_fauna.Birds()[0].model, 0xad);
    EXPECT_EQ(m_fauna.Birds()[0].timer, -1);
    EXPECT_GT(m_fauna.Birds()[0].alpha, 0);
    EXPECT_NE(m_fauna.Birds()[0].aheadX, 0);
    EXPECT_EQ(m_fauna.Fish()[0].active, 0);
}

TEST_F(FaunaStepTest, IcarusSpawnHasSixDrawsAndWritesTheNativeFlightFields)
{
    m_map = Client::Maps::MapId{10};
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::SpawnIcarus, bird, 0);
    ASSERT_FALSE(result.error);
    EXPECT_EQ(result.value, 1);
    EXPECT_EQ(bird.model, 0x171);
    EXPECT_EQ(bird.active, 1);
    EXPECT_FLOAT_EQ(bird.bodyScale, .4f);
    EXPECT_FLOAT_EQ(bird.scale, .34f);
    EXPECT_FLOAT_EQ(bird.turnRate, .7f);
    EXPECT_EQ(bird.position, glm::vec3(2169, 2724, -600));
    EXPECT_FLOAT_EQ(bird.angles.z, 220);
    EXPECT_EQ(bird.action, 7);
    EXPECT_EQ(bird.hiddenMesh, -1);
    EXPECT_EQ(bird.alphaMode, 0);
    Client::Crt::CrtRandom expected;
    for (int i = 0; i < 6; ++i)
        static_cast<void>(expected.Next());
    EXPECT_EQ(m_cloth.random.State(), expected.State());
}
TEST_F(FaunaStepTest, AtlansSpawnUsesItsOwnScaleHeightAndUpperWaterGate)
{
    m_map = Client::Maps::MapId{7};
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::SpawnAtlans, bird, 0);
    ASSERT_FALSE(result.error);
    EXPECT_EQ(result.value, 1);
    EXPECT_EQ(bird.model, 0xb4);
    EXPECT_EQ(bird.position, glm::vec3(1388, 1225, 274));
    EXPECT_FLOAT_EQ(bird.scale, .3f);
    EXPECT_FLOAT_EQ(bird.phase, 2.55f);
    EXPECT_EQ(bird.vertexLight, 0);
    const auto before = m_cloth.random.State();
    m_hero.y = 12801;
    bird.active = 1;
    EXPECT_FALSE(RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::SpawnAtlans, bird, 0).error);
    EXPECT_EQ(bird.active, 0);
    EXPECT_EQ(m_cloth.random.State(), before);
}
TEST_F(FaunaStepTest, KalimaBirthClosesCounterBeforeSixSpawnDraws)
{
    m_map = Client::Maps::MapId{24};
    m_cloth.logicSteps = 100;
    auto context = Context();
    auto& bird = m_fauna.Birds()[0];
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::SpawnKalima, bird, 0);
    ASSERT_FALSE(result.error);
    EXPECT_EQ(bird.model, 0x173);
    EXPECT_EQ(bird.active, 1);
    EXPECT_EQ(bird.position, glm::vec3(-162, 564, -800));
    EXPECT_FLOAT_EQ(bird.angles.z, -108);
    EXPECT_FLOAT_EQ(bird.bodyScale, 2.9f);
    EXPECT_FLOAT_EQ(bird.scale, .56f);
    EXPECT_FLOAT_EQ(bird.turnRate, -1.5f);
    EXPECT_EQ(bird.timer, 200);
    EXPECT_EQ(bird.hiddenMesh, 5);
    Client::Crt::CrtRandom expected;
    for (int i = 0; i < 10; ++i)
        static_cast<void>(expected.Next());
    EXPECT_EQ(m_cloth.random.State(), expected.State());
}
TEST_F(FaunaStepTest, MissingJointBindingStopsAfterTheIcarusBirthPrefix)
{
    m_map = Client::Maps::MapId{10};
    auto context = Context();
    auto& bird = m_fauna.Birds()[3];
    bird.active = 1;
    const auto result = RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::SpawnIcarus, bird, 3);
    EXPECT_EQ(result.error, std::make_error_code(std::errc::function_not_supported));
    EXPECT_EQ(bird.model, 0x10f);
    EXPECT_EQ(bird.timer, 9600);
    EXPECT_EQ(bird.position, glm::vec3(523, 678, 0));
    EXPECT_FLOAT_EQ(bird.angles.z, 0);
    Client::Crt::CrtRandom expected;
    for (int i = 0; i < 3; ++i)
        static_cast<void>(expected.Next());
    EXPECT_EQ(m_cloth.random.State(), expected.State());
}
// ADR 0030: at 60 a bat flies in a second as far as in the original's 25 steps.
TEST_F(FaunaStepTest, AtSixtyABatFliesAsFarInTheSameTime)
{
    const double original =
        FlownFor(Client::Kernel::StepTime(Client::Kernel::StepRate::Original), 25, Client::Assets::BatModel);
    EXPECT_DOUBLE_EQ(original, 625);
    EXPECT_NEAR(FlownFor(Client::Kernel::StepTime(Client::Kernel::StepRate::Sixty), 60, Client::Assets::BatModel),
                original, 1e-2);
}
// ADR 0030, item 12: at 60 a field bird or crow flies 3/5 as far in the same time, MuRet's own.
TEST_F(FaunaStepTest, AtSixtyAFieldBirdFliesThreeFifthsAsFarInTheSameTime)
{
    for (const Client::Tables::ModelSlot model : {Client::Assets::BirdModel, Client::Assets::CrowModel})
    {
        const double original = FlownFor(Client::Kernel::StepTime(Client::Kernel::StepRate::Original), 25, model);
        EXPECT_DOUBLE_EQ(original, 625) << Number(model);
        EXPECT_NEAR(FlownFor(Client::Kernel::StepTime(Client::Kernel::StepRate::Sixty), 60, model), 375, 1e-2)
            << Number(model);
    }
}
// The original turns 13 degrees a step: 39 in 120 ms. At 60 the turn is within one step of it at the same instant.
TEST_F(FaunaStepTest, AtSixtyABirdTurnsTowardItsFlockAsFast)
{
    const Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    const float original = TurnedFor(Client::Kernel::StepTime(Client::Kernel::StepRate::Original), 3);
    EXPECT_FLOAT_EQ(original, 39);
    EXPECT_NEAR(TurnedFor(sixty, 7), original, sixty.Rate(13.0f));
}
// ADR 0030, item 12: a field bird turns 3/5 as fast at 60, so its slower flight keeps the original's path.
TEST_F(FaunaStepTest, AtSixtyAFieldBirdTurnsThreeFifthsAsFast)
{
    const Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    const float original = TurnedFor(Client::Kernel::StepTime(Client::Kernel::StepRate::Original), 3,
                                     static_cast<std::int16_t>(Client::Assets::BirdModel));
    EXPECT_FLOAT_EQ(original, 39);
    EXPECT_NEAR(TurnedFor(sixty, 7, static_cast<std::int16_t>(Client::Assets::BirdModel)), 39.0f * 3 / 5,
                sixty.CalmRate(13.0f));
}
TEST_F(FaunaStepTest, AtSixtyABirdsTimerCountsTheOriginalsSteps)
{
    Client::Kernel::StepTime sixty(Client::Kernel::StepRate::Sixty);
    std::uint8_t alive = 1;
    std::int32_t state = 0;
    std::int32_t timer = 100;
    glm::vec3 angles{};
    const std::uint16_t attributes = 0;
    for (int step = 0; step < 60; ++step)
    {
        sixty.Advance();
        Client::Fauna::FinishOrdinaryBirdMotion({alive, state, timer, angles}, m_map, attributes, sixty);
    }
    EXPECT_EQ(timer, 75);
}
TEST_F(FaunaStepTest, WholeSteeringPreservesTheNativeEqualityAndOppositeTies)
{
    EXPECT_EQ(Client::Fauna::TurnFaunaAngle(90.0f, 90, 13.0f), 180.0f);
    EXPECT_EQ(Client::Fauna::TurnFaunaAngle(0.0f, 180, 13.0f), 347.0f);
    EXPECT_EQ(Client::Fauna::TurnFaunaAngle(180.0f, 0, 13.0f), 193.0f);
    EXPECT_EQ(Client::Fauna::TurnFaunaAngle(359.0f, 0, 13.0f), 12.0f);
}
TEST_F(FaunaStepTest, TheOrdinaryFamiliesAndAtlansRunBothRealSteps)
{
    for (const std::int32_t map : {0, 1, 3, 4, 7})
    {
        m_fauna.Clear();
        m_map = Client::Maps::MapId{map};
        auto context = Context();
        const auto result = StepGameFauna(context);
        ASSERT_TRUE(result.HasValue()) << map << ": " << result.Error();
        EXPECT_NE(m_fauna.Birds()[0].model, 0);
        if (map == 1 || map == 7)
        {
            EXPECT_NE(m_fauna.Fish()[0].active, 0);
        }
    }
}
} // namespace

namespace
{
// 0x6070a3 releases models 0 to 159 only, so the original still has the fish's of the last map; MuRet released it with
// that map, and the fish swims without animating.
TEST_F(FaunaStepTest, AFishSwimsWithoutTheModelOfTheLastMap)
{
    m_map = Client::Maps::CharacterSelectMap;
    m_models.missing = Client::Assets::Fish01Model;
    auto& fish = m_fauna.Fish()[0];
    fish.active = 1;
    fish.model = Client::Tables::SignedWord(Client::Assets::Fish01Model);
    fish.position = m_hero;
    fish.scale = 1;
    fish.frame = 2;
    auto context = Context();
    const auto result = StepGameFish(context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_GT(fish.position.x, m_hero.x);
    EXPECT_EQ(fish.frame, 2);
}
TEST_F(FaunaStepTest, KalimaSetActionNeedsTheExplicitSignedPrefixModelLoan)
{
    m_map = Client::Maps::MapId{24};
    m_models.missingPrefix = true;
    auto context = Context();
    context.effects.effect =
        [](const Client::Kernel::JointRequest&) -> Client::Core::Expected<std::uint32_t, std::error_code>
    { return std::uint32_t{0}; };
    const auto missing = StepGameFish(context);
    EXPECT_FALSE(missing.HasValue());
    EXPECT_EQ(m_fauna.Fish()[0].model, -1);
    EXPECT_TRUE(m_fauna.Fish()[0].active);
    const Client::Models::Skeleton prefix;
    context.prefixModel = &prefix;
    const auto borrowed = StepGameFish(context);
    ASSERT_TRUE(borrowed.HasValue()) << borrowed.Error();
    EXPECT_EQ(m_fauna.Fish()[0].model, -1);
}
} // namespace

namespace
{
TEST_F(FaunaStepTest, RealBirdAndFishHeightServicesConsumeTheDurableFixedSurface)
{
    m_terrain.attributes->cells.fill(0x40);
    auto context = Context();
    context.fixedHeight = 1201;
    auto& bird = m_fauna.Birds()[0];
    bird.position = {1000, 1000, 0};
    ASSERT_FALSE(RunFaunaBirdHandler(context, Client::Fauna::BirdHandler::MoveBat, bird, 0).error);
    EXPECT_FLOAT_EQ(bird.position.z, 1551);
    m_map = Client::Maps::MapId{1};
    auto& liveFish = m_fauna.Fish()[0];
    liveFish.active = 1;
    liveFish.model = 0xb0;
    liveFish.position = {1000, 1000, 0};
    liveFish.scale = 1;
    liveFish.bodyScale = 1;
    liveFish.turnRate = 13;
    liveFish.timer = 1; // 0xb0 only takes FullMovement while timer>0.
    const auto fish = StepGameFish(context);
    ASSERT_TRUE(fish.HasValue()) << fish.Error();
    EXPECT_FLOAT_EQ(m_fauna.Fish()[0].position.z, 1201);
}
} // namespace
