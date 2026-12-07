#include "Actors/ActorConstruction.h"

#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Tables/ModelSlot.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Models/Cloth.h"
#include "Math/HalfLifeMath.h"
#include "Kernel/ActorState.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/WorldTerrain.h"

#include "Maps/MapId.h"
#include "support/GoldenDir.h"
#include "support/PlayerActors.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace
{
using Client::Actors::ActorConstructionContext;
using Client::Actors::ActorPlacement;
using Client::Actors::ConstructActor;
using Client::Crt::CrtRandom;
using Client::Kernel::ActorState;
using Client::Kernel::NoItemModel;
using Client::Models::ClothWorld;

constexpr std::uint32_t Seed = 0xc0ffee;
constexpr Client::Tables::ModelSlot Player = Client::Tables::PlayerSkeletonModel;
constexpr std::uint16_t SafeBit = 1;
constexpr float FixedHeight = 1200.0f;

class ActorConstructionTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        auto loaded = Client::Terrain::LoadWorldTerrain(m_dataRoot, 0);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        terrain = std::move(loaded).Value();
    }

    [[nodiscard]] ActorConstructionContext Context(std::int32_t map = 0) const
    {
        return ActorConstructionContext{.terrain = terrain,
                                        .map = Client::Maps::MapId{map},
                                        .scene = Client::Terrain::CullingScene::Game,
                                        .fixedHeight = FixedHeight};
    }

    // The first Lorencia cell with the safe zone bit as `safe`.
    [[nodiscard]] std::pair<std::uint8_t, std::uint8_t> FirstCell(bool safe) const
    {
        for (std::size_t cell = 0; cell < Client::Data::Terrain::TerrainCellCount; ++cell)
        {
            if (((terrain.attributes->cells[cell] & SafeBit) != 0) == safe)
            {
                return {static_cast<std::uint8_t>(cell % Client::Data::Terrain::TerrainSide),
                        static_cast<std::uint8_t>(cell / Client::Data::Terrain::TerrainSide)};
            }
        }
        ADD_FAILURE() << "Lorencia no tiene esa celda";
        return {};
    }

    [[nodiscard]] double HeightAt(const glm::vec3& position) const
    {
        return Client::Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes, position.x, position.y,
                                                FixedHeight);
    }

    Client::Terrain::WorldTerrain terrain;
    ClothWorld cloth{.random = CrtRandom(Seed)};
};

// The cable's cell (133, 127): the center at x = 13,350 and y = 12,750, the angle at +0x24 and the terrain's Z.
TEST_F(ActorConstructionTest, PutsThePlayerInTheCentreOfItsCell)
{
    ActorState actor;

    ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{133, 127, -45.0f}, Context(), cloth).HasValue());

    EXPECT_TRUE(actor.alive);
    EXPECT_EQ(actor.type, Client::Tables::Word(Player));
    EXPECT_EQ(actor.position.x, 13350.0f);
    EXPECT_EQ(actor.position.y, 12750.0f);
    EXPECT_EQ(actor.position.z, static_cast<float>(HeightAt(actor.position)));
    EXPECT_EQ(actor.angles, glm::vec3(0.0f, 0.0f, -45.0f));
    EXPECT_EQ(actor.cellX, 133);
    EXPECT_EQ(actor.cellY, 127);
    const std::size_t cell = Client::Data::Terrain::CellIndex(133, 127);
    EXPECT_EQ(actor.safeZone, terrain.attributes->cells[cell] & SafeBit);
    EXPECT_EQ(actor.revision, 1u);
}

// Seven accesses of the protection table, each with its 4 rand() when closing from zero; the step counter's draws
// nothing if the cloth has it open.
TEST_F(ActorConstructionTest, SpendsTwentyEightRandomsFromZero)
{
    ActorState actor;
    ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{133, 127, 0.0f}, Context(), cloth).HasValue());
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 28).State());
    EXPECT_EQ(actor.cellXAccesses, 0);
    EXPECT_EQ(actor.cellYAccesses, 0);

    ClothWorld counting{.random = CrtRandom(Seed), .logicSteps = 77, .openCounterAccesses = 1};
    ActorState other;
    ASSERT_TRUE(ConstructActor(other, Player, ActorPlacement{133, 127, 0.0f}, Context(), counting).HasValue());
    EXPECT_EQ(counting.random.State(), Client::Tests::AfterDraws(Seed, 24).State());
    EXPECT_EQ(other.stepStamp, 77);
}

TEST_F(ActorConstructionTest, NewFacesKeepTheirClassAndHeadButStartAtActionZero)
{
    ActorState actor;
    actor.characterClass = 4;
    actor.headTurn.angles = {12.0f, 34.0f};
    actor.headTurn.target = {56.0f, 78.0f};

    const auto built = ConstructActor(actor, Client::Tables::ModelSlot{0xa9}, {}, Context(54), cloth);

    ASSERT_TRUE(built.HasValue()) << built.Error();
    EXPECT_TRUE(actor.alive);
    EXPECT_EQ(actor.type, 0xa9u);
    EXPECT_EQ(actor.characterClass, 4u);
    EXPECT_EQ(actor.animation.action, 0u);
    EXPECT_EQ(actor.animation.previousAction, 0u);
    EXPECT_EQ(actor.position.x, 50.0f);
    EXPECT_EQ(actor.position.y, 50.0f);
    EXPECT_EQ(actor.headTurn.angles, (glm::vec2{12.0f, 34.0f}));
    EXPECT_EQ(actor.headTurn.target, (glm::vec2{56.0f, 78.0f}));
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 28).State());
}

// The earlier word318 at 0x1c15 adds 30 (90 on maps 8 and 10) outside the safe zone and with a world; then the pet is
// left without an item.
TEST_F(ActorConstructionTest, TheOld1c15AddsThePetOffsetOutsideTheSafeZone)
{
    const auto [x, y] = FirstCell(false);
    for (const auto& [map, offset] : {std::pair{0, 30.0}, std::pair{8, 90.0}, std::pair{-1, 0.0}})
    {
        SCOPED_TRACE(map);
        ActorState actor;
        actor.previousHad1c15 = true;
        ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{x, y, 0.0f}, Context(map), cloth).HasValue());
        EXPECT_EQ(actor.position.z, static_cast<float>(HeightAt(actor.position) + offset));
        EXPECT_FALSE(actor.previousHad1c15);
        EXPECT_EQ(actor.safeZone, 0);
    }

    const auto [safeX, safeY] = FirstCell(true);
    ActorState safe;
    safe.previousHad1c15 = true;
    ASSERT_TRUE(ConstructActor(safe, Player, ActorPlacement{safeX, safeY, 0.0f}, Context(), cloth).HasValue());
    EXPECT_EQ(safe.position.z, static_cast<float>(HeightAt(safe.position)));
    EXPECT_EQ(safe.safeZone, 1);
}

// The starting state 0x512a30 reads afterwards: the equipment without items, the actions at 1, +0x3e3 at 0 and +0x358
// at 0 (0x511c99).
TEST_F(ActorConstructionTest, LeavesThePlayerReadyToDress)
{
    ActorState actor = Client::Tests::UnarmedPlayer(3);
    actor.hands[0].model = 0x300;
    actor.hands[0].level = 7;
    actor.hands[0].flags1b = 1;
    actor.hands[0].flags1c = 2;
    actor.wings.animation.frame = 3.5f;
    actor.byte3e3 = 1;
    actor.byte358 = 1;
    actor.animation.action = 40;
    actor.alpha = 0.0f;

    ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{133, 127, 0.0f}, Context(), cloth).HasValue());

    EXPECT_EQ(actor.hands[0].model, NoItemModel);
    EXPECT_EQ(actor.hands[0].level, 0);
    EXPECT_EQ(actor.hands[0].flags1b, 0);
    EXPECT_EQ(actor.hands[0].flags1c, 2);
    // 0x5126b2..0x5126d5: a 0x20a's hands hang from bones 33 and 42; what hangs keeps the animation it had.
    EXPECT_EQ(actor.hands[0].bone, 0x21);
    EXPECT_EQ(actor.hands[1].bone, 0x2a);
    EXPECT_EQ(actor.wings.animation.frame, 3.5f);
    EXPECT_EQ(actor.head, NoItemModel);
    for (const auto& part : actor.body)
    {
        EXPECT_EQ(part.model, NoItemModel);
    }
    EXPECT_EQ(actor.wings.model, NoItemModel);
    EXPECT_EQ(actor.pet.model, NoItemModel);
    EXPECT_EQ(actor.byte3e3, 0);
    EXPECT_EQ(actor.byte358, 0);
    EXPECT_EQ(actor.characterClass, 0);
    EXPECT_EQ(actor.animation.action, 1);
    EXPECT_EQ(actor.animation.previousAction, 1);
    EXPECT_EQ(actor.scale, 0.9f);
    EXPECT_EQ(actor.alpha, 1.0f);
    EXPECT_EQ(actor.alphaTarget, 1.0f);
    EXPECT_EQ(actor.pk, 3);
    EXPECT_EQ(actor.kind, 1);
    EXPECT_EQ(actor.word376, 0xffff);
}

// What the characters' step reads (0x508f00): not seen (+0x16c, 0x511bd8) and not dying (+0x389, 0x511c05), even if the
// slot had them from before. And what 0x4e9980 reads from its body (0x4fd5f0): the alpha in steps of 0.05 (+0x16d,
// 0x511bdf) and the blendMesh light at 1.0 (+0x68, 0x512499).
TEST_F(ActorConstructionTest, LeavesThePlayerUnseenAndNotDying)
{
    ActorState actor = Client::Tests::UnarmedPlayer(3);
    actor.seen = true;
    actor.dying = 1;
    actor.alphaMode = 0;
    actor.blendMeshLight = 0.25f;

    ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{133, 127, 0.0f}, Context(), cloth).HasValue());

    EXPECT_FALSE(actor.seen);
    EXPECT_EQ(actor.dying, 0);
    EXPECT_EQ(actor.alphaMode, 1);
    EXPECT_EQ(actor.blendMeshLight, 1.0f);
}

// 0x511872: the layer at +0x364 is left at 0 without 0x414340, so +0x360 stays at the 5 of an earlier GM and the next
// draw creates it again (Q-C301).
TEST_F(ActorConstructionTest, DropsTheLayerButKeepsItsKind)
{
    ActorState actor = Client::Tests::UnarmedPlayer(3);
    actor.byte360 = 5;
    actor.layer.emplace();

    ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{133, 127, 0.0f}, Context(), cloth).HasValue());

    EXPECT_FALSE(actor.layer.has_value());
    EXPECT_EQ(actor.byte360, 5);
}

// 0x5123c4..0x5123ff: releases the own bones of the last draw (+0x120) and asks for others without initializing them;
// MuRet leaves them empty until the next draw (Q-C318).
TEST_F(ActorConstructionTest, ReleasesTheBonesOfTheLastDraw)
{
    ActorState actor = Client::Tests::UnarmedPlayer(3);
    actor.bodyPose.assign(30, Client::Math::BoneTransform(1.0f));

    ASSERT_TRUE(ConstructActor(actor, Player, ActorPlacement{133, 127, 0.0f}, Context(), cloth).HasValue());

    EXPECT_TRUE(actor.bodyPose.empty());
}

// Another type: action 0, the class at 0, the box from the table at 0x512700 and the bones from 0x512824.
TEST_F(ActorConstructionTest, MonstersTakeTheirBoxAndHandBonesFromTheType)
{
    ActorState actor;
    actor.characterClass = 4;

    const auto built =
        ConstructActor(actor, Client::Tables::ModelSlot{0x18e}, ActorPlacement{133, 127, 0.0f}, Context(), cloth);

    ASSERT_TRUE(built.HasValue()) << built.Error();
    EXPECT_EQ(actor.type, 0x18eu);
    EXPECT_EQ(actor.characterClass, 0u);
    EXPECT_EQ(actor.animation.action, 0u);
    EXPECT_EQ(actor.boundsMin, (glm::vec3{-90.0f, -50.0f, 0.0f}));
    EXPECT_EQ(actor.boundsMaxX, 90.0f);
    EXPECT_EQ(actor.boundsMaxY, 50.0f);
    EXPECT_EQ(actor.boundsTop, 200.0f);
    EXPECT_EQ(actor.hands[0].bone, 1u);
    EXPECT_EQ(actor.hands[1].bone, 1u);
    EXPECT_EQ(actor.dword58, -1);
    EXPECT_EQ(actor.dword64, -1);
    EXPECT_EQ(actor.float94, 1.2f);
    EXPECT_EQ(actor.dword428, -0x80);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 28).State());
}

// 0x51257f: 0x17b only writes the right hand; the left one stays as the earlier use left it.
TEST_F(ActorConstructionTest, SomeTypesLeaveTheLeftHandBone)
{
    ActorState actor;
    actor.hands[1].bone = 0x77;

    ASSERT_TRUE(
        ConstructActor(actor, Client::Tables::ModelSlot{0x17b}, ActorPlacement{133, 127, 0.0f}, Context(), cloth)
            .HasValue());

    EXPECT_EQ(actor.hands[0].bone, 23u);
    EXPECT_EQ(actor.hands[1].bone, 0x77u);
}

// 0x5126b2: 0x43a250 sets the bones of 0x195; 0x42d7f0 the box of 0x19b (without bones) and that of 0x1f8 (with 33 and
// 42).
TEST_F(ActorConstructionTest, TheDefaultCaseAsksTheEventTables)
{
    ActorState first;
    ASSERT_TRUE(
        ConstructActor(first, Client::Tables::ModelSlot{0x195}, ActorPlacement{133, 127, 0.0f}, Context(), cloth)
            .HasValue());
    EXPECT_EQ(first.hands[0].bone, 0x38u);
    EXPECT_EQ(first.hands[1].bone, 0x2au);

    ActorState gate;
    gate.attackCount = 9;
    gate.hands[0].bone = 0x77;
    ASSERT_TRUE(ConstructActor(gate, Client::Tables::ModelSlot{0x19b}, ActorPlacement{133, 127, 0.0f}, Context(), cloth)
                    .HasValue());
    EXPECT_EQ(gate.boundsMin, (glm::vec3{-140.0f, -140.0f, 0.0f}));
    EXPECT_EQ(gate.boundsTop, 300.0f);
    EXPECT_EQ(gate.attackCount, 0u);
    EXPECT_EQ(gate.hands[0].bone, 0x77u);

    ActorState statue;
    ASSERT_TRUE(
        ConstructActor(statue, Client::Tables::ModelSlot{0x1f8}, ActorPlacement{133, 127, 0.0f}, Context(), cloth)
            .HasValue());
    EXPECT_EQ(statue.boundsMin, (glm::vec3{-200.0f, -50.0f, -100.0f}));
    EXPECT_EQ(statue.boundsMaxX, 200.0f);
    EXPECT_EQ(statue.boundsTop, 100.0f);
    EXPECT_EQ(statue.hands[0].bone, 0x21u);
    EXPECT_EQ(statue.hands[1].bone, 0x2au);
}
} // namespace
