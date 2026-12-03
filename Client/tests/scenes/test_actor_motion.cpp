#include "Actors/ActorMotion.h"

#include "Models/LogicalAccess.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Pathfinding/Path.h"
#include "Pathfinding/PathFinder.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Models/Skeleton.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorWalk.h"
#include "Actors/PlayerActionSpeeds.h"
#include "Kernel/SceneId.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Pathfinding/TerrainWalls.h"
#include "support/PlayerActors.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory>

namespace
{
class ActorMotionTest : public ::testing::Test
{
protected:
    void Step(Client::Kernel::ActorState& actor)
    {
        const Client::Actors::ActorWalkContext walk{
            {*m_world, m_map, Client::Kernel::SceneId::Game, m_skeleton, nullptr, m_random}, m_speeds, false};
        auto result = Client::Actors::StepOtherActorMotion(
            actor, walk, {m_world->MovementSpeed(), m_map, m_random, [](float, float) { return 7.0; }}, m_walls->cells);
        ASSERT_TRUE(result.HasValue()) << (result.HasValue() ? "" : result.Error());
    }
    std::unique_ptr<Client::Kernel::WorldState> m_world = std::make_unique<Client::Kernel::WorldState>();
    Client::Session::RuntimeStates& m_runtime = m_world->States();
    Client::Maps::MapId m_map = Client::Maps::MapId{0};
    Client::Models::Skeleton m_skeleton = Client::Tests::PlayerActionsSkeleton();
    Client::Crt::CrtRandom m_random{1};
    Client::Actors::PlayerActionSpeeds m_speeds;
    std::unique_ptr<Client::Pathfinding::TerrainWalls> m_walls = std::make_unique<Client::Pathfinding::TerrainWalls>();
};

TEST_F(ActorMotionTest, BeginningStoresCellAheadAndLeavesTheAuthoritativeTarget)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.cellX = 10;
    actor.cellY = 20;
    actor.targetX = 12;
    actor.targetY = 20;
    actor.position = {1050.0f, 2050.0f, 0.0f};
    actor.path.count = 3;
    actor.path.cells[0] = {10, 20};
    actor.path.cells[1] = {11, 20};
    actor.path.cells[2] = {12, 20};
    EXPECT_FALSE(Client::Actors::MoveActorPath(actor, 1, m_random));
    EXPECT_EQ(actor.cellX, 11);
    EXPECT_EQ(actor.cellY, 20);
    EXPECT_EQ(actor.targetX, 12);
    EXPECT_FLOAT_EQ(actor.position.x, 1050.0f);
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(1, 8).State());
    actor.cellXAccesses = 1;
    actor.cellYAccesses = 1;
    EXPECT_FALSE(Client::Actors::MoveActorPath(actor, 1, m_random));
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(1, 8).State());
}

TEST_F(ActorMotionTest, PositionUsesSharedSpeedAndTheFloatingHeight)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.byte88 = 1;
    actor.position = {1050.0f, 2050.0f, 900.0f};
    actor.angles.z = 90.0f;
    actor.pet.model = 0x1c15;
    m_map = Client::Maps::MapId{8};
    auto moved = Client::Actors::UpdateActorPosition(
        actor, {m_world->MovementSpeed(), m_map, m_random, [](float, float) { return 7.0; }});
    ASSERT_TRUE(moved.HasValue());
    EXPECT_FLOAT_EQ(actor.position.x, 1065.0f);
    EXPECT_FLOAT_EQ(actor.position.z, 97.0f);
    EXPECT_FLOAT_EQ(actor.movementPhase, 0.15f);
    EXPECT_EQ(actor.run, 40);
    EXPECT_EQ(m_random.State(), 1U);
}

TEST_F(ActorMotionTest, OtherArrivalStopsSetsMinus45ThenStillMoves)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.byte88 = 1;
    actor.movement = 1;
    actor.direction = 0;
    actor.position = {1150.0f, 2050.0f, 0.0f};
    actor.path.count = 2;
    actor.path.progress = 3;
    actor.path.cells[0] = {10, 20};
    actor.path.cells[1] = {11, 20};
    Step(actor);
    EXPECT_EQ(actor.movement, 0);
    EXPECT_EQ(actor.animation.action, 1);
    EXPECT_FLOAT_EQ(actor.angles.z, -45.0f);
    EXPECT_NEAR(actor.position.x, 1150.0f - 8.485281f, 0.001f);
    EXPECT_NEAR(actor.position.y, 2050.0f - 8.485281f, 0.001f);
    EXPECT_FLOAT_EQ(actor.position.z, 7.0f);
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(1, 10).State());
}

TEST_F(ActorMotionTest, RetryIsRepeatedOnFailureAndSuccessfulSearchWaitsOneStep)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.cellX = 10;
    actor.cellY = 20;
    actor.targetX = 12;
    actor.targetY = 20;
    actor.position = {1050.0f, 2050.0f, 0.0f};
    m_walls->cells.fill(Client::Pathfinding::BlockedWallBit);
    Step(actor);
    EXPECT_EQ(actor.movement, 0);
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(1, 12).State());
    Step(actor);
    EXPECT_EQ(actor.movement, 0);
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(1, 24).State());
    m_walls->cells.fill(0);
    Step(actor);
    EXPECT_EQ(actor.movement, 1);
    EXPECT_GT(actor.path.count, 0);
    EXPECT_FLOAT_EQ(actor.position.x, 1050.0f);
    EXPECT_FLOAT_EQ(actor.movementPhase, 0.0f);
}

TEST_F(ActorMotionTest, CooldownOrPathlessActorSkipsTheLogicalReads)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.cellX = 10;
    actor.targetX = 20;
    actor.movementCooldown = 1;
    Step(actor);
    EXPECT_EQ(m_random.State(), 1U);
    EXPECT_EQ(actor.movementCooldown, 1);
    actor.movementCooldown = 0;
    actor.type = 0x159;
    Step(actor);
    EXPECT_EQ(m_random.State(), 1U);
}
} // namespace

TEST(ActorMotionPathFinderTest, RawTerrainGridConstructorClearsTheLiveGoal)
{
    auto cells = std::make_unique<Client::Data::Terrain::TerrainLayer<std::uint16_t>>();
    const auto goal = Client::Data::Terrain::CellIndex(12, 20);
    (*cells)[goal] = Client::Pathfinding::BlockedWallBit;
    const auto path = Client::Pathfinding::PathFinder(*cells).Find({10, 20}, {12, 20}, true);
    ASSERT_TRUE(path.has_value());
    EXPECT_EQ((*cells)[goal], 0);
}

TEST_F(ActorMotionTest, MissingHeightRetainsTheSpeedAndPositionPrefix)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.byte88 = 1;
    actor.pet.model = 0x1c16;
    actor.position = {100.0f, 200.0f, 3.0f};
    actor.angles.z = 90.0f;
    const auto moved = Client::Actors::UpdateActorPosition(actor, {m_world->MovementSpeed(), m_map, m_random, {}});
    EXPECT_FALSE(moved.HasValue());
    EXPECT_FLOAT_EQ(actor.position.x, 117.0f);
    EXPECT_FLOAT_EQ(actor.position.y, 200.0f);
    EXPECT_FLOAT_EQ(actor.position.z, 3.0f);
    EXPECT_FLOAT_EQ(actor.movementPhase, 0.0f);
    EXPECT_EQ(actor.run, 40);
}

TEST_F(ActorMotionTest, SixStraightCellsUseTwelveUnitsUntilTheFinalSnap)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.byte88 = 1;
    actor.position = {1050.0f, 2050.0f, 0.0f};
    actor.angles.z = 90.0f;
    actor.path.count = 7;
    for (std::uint8_t cell = 0; cell < actor.path.count; ++cell)
    {
        actor.path.cells[cell] = {static_cast<std::uint8_t>(10 + cell), 20};
    }
    const Client::Actors::ActorWalkContext walk{
        {*m_world, m_map, Client::Kernel::SceneId::Game, m_skeleton, nullptr, m_random}, m_speeds, true};
    bool arrived = false;
    int steps = 0;
    while (!arrived && steps < 100)
    {
        ++steps;
        ASSERT_TRUE(Client::Actors::SetActorWalk(actor, walk).HasValue());
        arrived = Client::Actors::MoveActorPath(actor, 1, m_random);
        if (!arrived)
        {
            ASSERT_TRUE(Client::Actors::UpdateActorPosition(
                            actor, {m_world->MovementSpeed(), m_map, m_random, [](float, float) { return 7.0; }})
                            .HasValue());
        }
    }
    ASSERT_TRUE(arrived);
    // From the exact center: 49 advances of 12 leave 588/600; call 50 snaps from 12.
    // The old research says 49, but gives no starting position or phase to reproduce it.
    EXPECT_EQ(steps, 50);
    EXPECT_FLOAT_EQ(actor.position.x, 1650.0f);
    EXPECT_FLOAT_EQ(actor.position.y, 2050.0f);
    EXPECT_EQ(actor.cellX, 16);
    EXPECT_EQ(actor.cellY, 20);
}

TEST_F(ActorMotionTest, ATransformedActorStopsWithItsOwnSkeletonAtArrival)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.type = 0x154;
    // 0x511d48: the construction leaves 10 at +0x386; the noPlayer uses that speed, not Player's.
    constexpr std::uint16_t ConstructedMovementSpeed = 10;
    actor.baseMovementSpeed = ConstructedMovementSpeed;
    actor.movement = 1;
    actor.position = {1050.0f, 2050.0f, 0.0f};
    actor.path.count = 2;
    actor.path.cells[0] = {10, 20};
    actor.path.cells[1] = {11, 20};
    actor.cellX = 10;
    actor.cellY = 20;
    actor.targetX = 11;
    actor.targetY = 20;
    Client::Models::Skeleton transformed;
    transformed.actions.resize(7);
    for (auto& action : transformed.actions)
        action.keyCount = 10;
    const std::array<std::int16_t, 10> sounds{};
    const Client::Actors::ActorWalkContext walk{
        {*m_world, m_map, Client::Kernel::SceneId::Game, m_skeleton, nullptr, m_random},
        m_speeds,
        false,
        &transformed,
        sounds};
    Client::Actors::ActorMotionContext motion{m_world->MovementSpeed(), m_map, m_random,
                                              [](float, float) { return 0.0; }};

    for (int frame = 0; frame < 60 && actor.movement != 0; ++frame)
    {
        const auto stepped = Client::Actors::StepOtherActorMotion(actor, walk, motion, m_walls->cells);
        ASSERT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
    }

    EXPECT_EQ(actor.movement, 0);
    EXPECT_EQ(actor.animation.action, 0);
}

TEST_F(ActorMotionTest, AnIdleTransformedActorReadsYAndXAndPreservesTheTwoCloseRngs)
{
    auto actor = Client::Tests::UnarmedPlayer();
    actor.type = 0x154;
    actor.movement = 0;
    actor.cellX = actor.targetX = 10;
    actor.cellY = actor.targetY = 20;
    const Client::Actors::ActorWalkContext walk{
        {*m_world, m_map, Client::Kernel::SceneId::Game, m_skeleton, nullptr, m_random}, m_speeds, false};
    Client::Crt::CrtRandom expected = m_random;
    for (int access = 0; access < 2 * Client::Models::SmallLogicalCloseRandoms; ++access)
        static_cast<void>(expected.Next());

    const auto stepped = Client::Actors::StepOtherActorMotion(
        actor, walk, {m_world->MovementSpeed(), m_map, m_random, {}}, m_walls->cells);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(actor.movement, 0);
    EXPECT_EQ(actor.cellXAccesses, 0);
    EXPECT_EQ(actor.cellYAccesses, 0);
    EXPECT_EQ(m_random.State(), expected.State());
}
