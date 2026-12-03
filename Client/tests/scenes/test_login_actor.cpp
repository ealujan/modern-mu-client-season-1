#include "FrontEnd/LoginActor.h"

#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Maps/MapId.h"
#include "Models/Cloth.h"
#include "Actors/ActorConstruction.h"
#include "Actors/ActorCreation.h"
#include "Kernel/ActorState.h"
#include "Session/MapLoad.h"
#include "Kernel/WorldState.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/WorldTerrain.h"
#include "support/PlayerActors.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>

namespace
{
constexpr std::uint32_t Seed = 0xc0ffee;

TEST(LoginActorTest, MapCleanupDropsTheRavenEvenOfSurvivingActors)
{
    Client::Kernel::WorldState world;
    auto& survivor = world.Actors()[0];
    survivor.alive = true;
    survivor.key = 7;
    survivor.darkSpirit.emplace();
    world.Actors()[1].darkSpirit.emplace();
    world.Actors()[400].darkSpirit.emplace();
    Client::Session::KillOtherActors(world, 7);
    EXPECT_TRUE(survivor.alive);
    EXPECT_FALSE(survivor.darkSpirit);
    EXPECT_FALSE(world.Actors()[1].darkSpirit);
    EXPECT_TRUE(world.Actors()[400].darkSpirit);
}

// 0x510fd2: 0x414340 on the 400, alive or not: the GM layer is released and +0x360 returns to 0; without a layer,
// +0x360 stays as it was.
TEST(LoginActorTest, MapCleanupReleasesTheGameMasterLayers)
{
    Client::Kernel::WorldState world;
    auto& survivor = world.Actors()[0];
    survivor.alive = true;
    survivor.key = 7;
    survivor.byte360 = 5;
    survivor.layer.emplace();
    world.Actors()[1].byte360 = 5;
    world.Actors()[400].byte360 = 5;
    world.Actors()[400].layer.emplace();
    Client::Session::KillOtherActors(world, 7);
    EXPECT_FALSE(survivor.layer);
    EXPECT_EQ(survivor.byte360, 0);
    EXPECT_EQ(world.Actors()[1].byte360, 5);
    EXPECT_TRUE(world.Actors()[400].layer);
    EXPECT_EQ(world.Actors()[400].byte360, 5);
}

// 0x510f99 (CL9 milestone 2): 0x401040 removes the named bones of those that die; the survivor's stay.
TEST(LoginActorTest, MapCleanupForgetsTheNamedBonesOfTheKilled)
{
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    world->Actors()[0].alive = true;
    world->Actors()[0].key = 7;
    world->Actors()[1].alive = true;
    world->Actors()[1].key = 8;
    Client::Actors::NameABone(*world, 0, "Hueso_Uno", 3);
    Client::Actors::NameABone(*world, 1, "Hueso_Dos", 4);
    Client::Session::KillOtherActors(*world, 7);
    ASSERT_EQ(world->NamedBones().size(), 1u);
    EXPECT_EQ(world->NamedBones()[0].actor, 0u);
    EXPECT_EQ(world->NamedBones()[0].name, "Hueso_Uno");
}

TEST(LoginActorTest, MissingWorldDataCutsAfterThePreviousCellRandoms)
{
    for (const bool missingAttributes : {true, false})
    {
        Client::Terrain::WorldTerrain terrain;
        if (!missingAttributes)
        {
            terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
        }
        Client::Kernel::ActorState actor;
        const auto world = std::make_unique<Client::Kernel::WorldState>();
        Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed)};
        const auto skeleton = Client::Tests::PlayerActionsSkeleton();
        const auto built = Client::FrontEnd::ConstructLoginActor(actor,
                                                                 {.terrain = terrain,
                                                                  .map = Client::Maps::MapId{55},
                                                                  .scene = Client::Terrain::CullingScene::Login,
                                                                  .fixedHeight = 450.0f},
                                                                 *world, cloth, skeleton);
        ASSERT_FALSE(built.HasValue());
        EXPECT_NE(built.Error().find(missingAttributes ? "0x511b9f" : "0x51225f"), std::string::npos);
        EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, missingAttributes ? 16 : 28).State());
    }
}

TEST(LoginActorTest, TheHorseChoosesItsStandingActionWithoutItemBmd)
{
    Client::Terrain::WorldTerrain terrain;
    terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Kernel::ActorState actor;
    actor.headTurn.angles = {20.0f, 30.0f};
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed)};
    const auto skeleton = Client::Tests::PlayerActionsSkeleton();
    const auto built = Client::FrontEnd::ConstructLoginActor(actor,
                                                             {.terrain = terrain,
                                                              .map = Client::Maps::MapId{55},
                                                              .scene = Client::Terrain::CullingScene::Login,
                                                              .fixedHeight = 450.0f},
                                                             *world, cloth, skeleton);
    ASSERT_TRUE(built.HasValue()) << built.Error();
    EXPECT_EQ(actor.animation.action, 0x4a);
    EXPECT_EQ(actor.headTurn.angles, glm::vec2(20.0f, 30.0f));
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 41).State());
    ASSERT_TRUE(actor.darkSpirit);
    EXPECT_EQ(actor.darkSpirit->position.x, 50.0f);
    EXPECT_EQ(actor.darkSpirit->position.y, 50.0f);
}

TEST(LoginActorTest, OpenCellAndCounterAccessesKeepTheirBirthRandoms)
{
    Client::Terrain::WorldTerrain terrain;
    terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Client::Kernel::ActorState actor;
    actor.cellXAccesses = 1;
    actor.cellYAccesses = 1;
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed), .openCounterAccesses = 1};
    const auto skeleton = Client::Tests::PlayerActionsSkeleton();
    const auto built = Client::FrontEnd::ConstructLoginActor(actor,
                                                             {.terrain = terrain,
                                                              .map = Client::Maps::MapId{55},
                                                              .scene = Client::Terrain::CullingScene::Login,
                                                              .fixedHeight = 450.0f},
                                                             *world, cloth, skeleton);
    ASSERT_TRUE(built.HasValue()) << built.Error();
    // Neither the character nor the raven brings these counts to zero: only the standing suffix.
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 1).State());
    EXPECT_EQ(actor.cellXAccesses, 1);
    EXPECT_EQ(actor.cellYAccesses, 1);
    EXPECT_EQ(cloth.openCounterAccesses, 1);
}
} // namespace
