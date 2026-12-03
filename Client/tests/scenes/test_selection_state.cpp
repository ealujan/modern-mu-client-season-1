#include "FrontEnd/SelectionState.h"
#include "Session/MapLoad.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Maps/MapId.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Models/Cloth.h"
#include "Guild/GuildState.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Particles/Particles.h"
#include "Camera/GameCamera.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainState.h"
#include "Terrain/WorldTerrain.h"
#include "support/GoldenDir.h"
#include "support/TemporaryFolder.h"
#include "support/PlayerActors.h"
#include "Effects/ModelEffects.h"

#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::FrontEnd::SelectionState;
using Client::Kernel::WorldState;
using Client::Protocol::FrontEnd::CharacterEntry;
using Client::Protocol::FrontEnd::CharacterList;
using Client::Terrain::CullingScene;

Client::Terrain::WorldTerrain TerrainOf(float height, std::uint16_t attribute = 0)
{
    Client::Terrain::WorldTerrain terrain;
    terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    terrain.heights->cells.fill(height);
    terrain.attributes->cells.fill(attribute);
    return terrain;
}

CharacterEntry Entry(std::uint8_t slot = 0, bool pet = false)
{
    CharacterEntry entry;
    entry.slot = slot;
    entry.withoutEquipment = !pet;
    if (pet)
    {
        entry.equipment[4] = std::byte{3};
        entry.equipment[9] = std::byte{1};
    }
    return entry;
}

CharacterList List(std::initializer_list<CharacterEntry> entries)
{
    return {.characters = std::vector<CharacterEntry>(entries)};
}

class SelectionStateTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_state.BeginSelection();
        m_state.RetainTerrain(Client::Maps::MapId{55}, TerrainOf(100.0f));
    }

    Client::Core::Expected<void, std::string> ApplyList(const CharacterList& list)
    {
        return m_state.ApplyCharacterList(list, m_camera, m_input);
    }

    Client::Core::Expected<void, std::string> Create(const CharacterEntry& entry)
    {
        return m_state.ApplyCreatedCharacter(entry, m_camera, m_input);
    }

    WorldState m_world;
    Client::Terrain::TerrainState m_terrain;
    SelectionState m_state{m_world, m_world.Runtime().guild};
    Client::Camera::GameCamera m_camera;
    Client::Camera::GameCameraInput m_input;
};

// Catches queries with final XY: only the corners of (50,50) give 100.
TEST_F(SelectionStateTest, ConstructionReadsTheInitialCellBeforePlacingTheSlot)
{
    auto terrain = TerrainOf(900.0f);
    for (const std::size_t cell : {0u, 1u, 256u, 257u})
    {
        terrain.heights->cells[cell] = 100.0f;
    }
    m_state.RetainTerrain(Client::Maps::MapId{55}, std::move(terrain));
    ASSERT_TRUE(ApplyList(List({Entry()})).HasValue());
    EXPECT_EQ(m_state.Slots()[0].position.x, 12880.0f);
    EXPECT_EQ(m_state.Slots()[0].position.y, 15046.0f);
    EXPECT_EQ(m_state.Slots()[0].position.z, 100.0f);
    EXPECT_EQ(m_input.hero.x, 12880.0f);
    EXPECT_EQ(m_input.hero.y, 15046.0f);
    EXPECT_EQ(m_input.hero.z, 100.0f);
    EXPECT_EQ(m_state.Slots()[0].revision, 1u);
}

// 0x4c20b3..0x4c2101 (CL9 milestone 8): the list turns off the war and the rival and marks +0x374 of the living again
// by the published hero's guild, before building the characters (0x4c1800 inline).
TEST_F(SelectionStateTest, TheListEndsTheWarAndMarksTheHerosGuild)
{
    Client::Guild::GuildState& guild = m_world.Runtime().guild;
    guild.warOn = 1;
    guild.warType = 1;
    guild.rivalIndex = 4;
    guild.rival = {'R', 'i', 'v', 'a', 'l', '\0', '\0', '\0', '\0'};
    m_world.SetHero(7);
    m_world.Actors()[7].alive = true;
    m_world.Actors()[7].word1f2 = 2;
    auto& partner = m_world.Actors()[20];
    partner.alive = true;
    partner.word1f2 = 2;
    auto& rival = m_world.Actors()[21];
    rival.alive = true;
    rival.word1f2 = 4;
    rival.byte374 = 2;
    auto& gone = m_world.Actors()[22];
    gone.word1f2 = 4;
    gone.byte374 = 2;

    ASSERT_TRUE(ApplyList(List({Entry()})).HasValue());

    EXPECT_EQ(guild.warOn, 0);
    EXPECT_EQ(guild.warType, 1);
    EXPECT_EQ(guild.rivalIndex, -1);
    EXPECT_EQ(guild.rival[0], '\0');
    EXPECT_EQ(guild.rival[1], 'i');
    EXPECT_EQ(partner.byte374, 1);
    EXPECT_EQ(rival.byte374, 0);
    EXPECT_EQ(gone.byte374, 2);
}

// 0x4c20a0 → 0x517270: the same record 0x20a that 0x508f00 advances; the constructor keeps the four head fields that
// 0x511290 does not write.
TEST_F(SelectionStateTest, TheListConstructsTheCompletePlayerAndKeepsItsHead)
{
    auto& actor = m_world.Actors()[3];
    actor.headTurn.angles = {17.0f, 23.0f};
    actor.headTurn.target = {31.0f, 47.0f};
    CharacterEntry entry = Entry(3);
    entry.classByte = 0x40; // Elf: 0x4f2250 picks action 2 without weapons.
    entry.flags = 0x11;

    ASSERT_TRUE(ApplyList(List({entry})).HasValue());

    EXPECT_TRUE(actor.alive);
    EXPECT_EQ(actor.type, 0x20au);
    EXPECT_EQ(actor.key, 3u);
    EXPECT_EQ(actor.characterClass, 2u);
    EXPECT_EQ(actor.skin, 0u);
    EXPECT_EQ(actor.body[0].model, 0x2214u);
    EXPECT_EQ(actor.hands[0].model, 0xffffu);
    EXPECT_EQ(actor.hands[1].model, 0xffffu);
    EXPECT_EQ(actor.wings.model, 0xffffu);
    EXPECT_EQ(actor.pet.model, 0xffffu);
    EXPECT_FLOAT_EQ(actor.angles.z, 25.0f);
    EXPECT_FLOAT_EQ(actor.alpha, 1.0f);
    EXPECT_EQ(actor.pk, 3u);
    EXPECT_EQ(actor.byte88, 1u);
    EXPECT_EQ(actor.controlCode, 0x11u);
    EXPECT_EQ(actor.headTurn.angles, (glm::vec2{17.0f, 23.0f}));
    EXPECT_EQ(actor.headTurn.target, (glm::vec2{31.0f, 47.0f}));
}

TEST_F(SelectionStateTest, TheNativeListConstructorUsesTheSharedRandomBeforeApplyingEquipment)
{
    constexpr std::uint32_t Seed = 0x12345678;
    Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed)};
    const auto skeleton = Client::Tests::PlayerActionsSkeleton();
    CharacterEntry entry = Entry(3);
    entry.classByte = 0x40;
    entry.level = 123;
    const CharacterList events = List({entry});

    ASSERT_TRUE(m_state.ApplyCharacterList(events, m_camera, m_input, &cloth, &skeleton).HasValue());

    EXPECT_EQ(m_world.Actors()[3].animation.action, 2u);
    EXPECT_EQ(m_world.Actors()[3].level, 123u);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 29).State());
}

TEST_F(SelectionStateTest, TheRavenConstructorPrecedesTheGuardianAndKeepsTheListIdentity)
{
    constexpr std::uint32_t Seed = 0x12345678;
    Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed)};
    const auto skeleton = Client::Tests::PlayerActionsSkeleton();
    CharacterEntry entry;
    entry.slot = 4;
    entry.classByte = 0x80;
    entry.flags = 0x11;
    entry.name[0] = std::byte{'X'};
    entry.level = 321;
    entry.guildStatus = 7;
    entry.equipment[1] = std::byte{0x05};
    entry.equipment[12] = std::byte{0xa0};
    const CharacterList events = List({entry});

    ASSERT_TRUE(m_state.ApplyCharacterList(events, m_camera, m_input, &cloth, &skeleton).HasValue());

    const auto& actor = m_world.Actors()[4];
    ASSERT_TRUE(actor.darkSpirit.has_value());
    EXPECT_EQ(actor.hands[1].model, 0x1c17u);
    EXPECT_EQ(actor.name, entry.name);
    EXPECT_EQ(actor.level, 321u);
    EXPECT_EQ(actor.guildStatus, 7u);
    EXPECT_EQ(actor.controlCode, 0x11u);
    EXPECT_EQ(actor.animation.action, 1u);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 44).State());
    EXPECT_EQ(m_world.Helpers()[0].type, 0x1c12u);
}

TEST_F(SelectionStateTest, ALaterPetOverrideKeepsTheHelperCreatedByTheEarlierPacketBits)
{
    constexpr std::uint32_t Seed = 0x12345678;
    Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed)};
    const auto skeleton = Client::Tests::PlayerActionsSkeleton();
    CharacterEntry entry;
    entry.equipment[11] = std::byte{1};
    const CharacterList events = List({entry});

    ASSERT_TRUE(m_state.ApplyCharacterList(events, m_camera, m_input, &cloth, &skeleton).HasValue());

    EXPECT_EQ(m_world.Actors()[0].pet.model, 0x1c16u);
    EXPECT_TRUE(m_world.Helpers()[0].alive);
    EXPECT_EQ(m_world.Helpers()[0].type, 0x1c12u);
    EXPECT_TRUE(m_world.Helpers()[1].alive);
    EXPECT_EQ(m_world.Helpers()[1].type, 0xbfu);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 32).State());
}

TEST_F(SelectionStateTest, BssSlotsAndAnEmptyPollPreserveTheCurrentHero)
{
    m_input.hero = {7.0f, 8.0f, 9.0f};
    m_state.RefreshCameraAttribute(m_input);
    for (const auto& slot : m_state.Slots())
    {
        EXPECT_EQ(slot.position.x, 0.0f);
        EXPECT_EQ(slot.position.y, 0.0f);
        EXPECT_EQ(slot.position.z, 0.0f);
        EXPECT_EQ(slot.revision, 0u);
        EXPECT_FALSE(slot.previousHad1c15);
    }
    EXPECT_EQ(m_input.hero.z, 9.0f);
}

TEST_F(SelectionStateTest, OnlyTheRecordsPresentInTheListConstruct)
{
    m_input.hero = {7.0f, 8.0f, 9.0f};
    ASSERT_TRUE(ApplyList(List({Entry(4)})).HasValue());
    EXPECT_EQ(m_state.Slots()[0].revision, 0u);
    EXPECT_EQ(m_state.Slots()[4].revision, 1u);
    EXPECT_EQ(m_state.Slots()[4].position.x, 13349.6f);
    EXPECT_EQ(m_state.Slots()[4].position.y, 15527.0f);
    EXPECT_EQ(m_state.Slots()[4].position.z, 100.0f);
    EXPECT_EQ(m_input.hero.z, 9.0f);
}

TEST_F(SelectionStateTest, AnEmptyListIsReceivedWithoutAConstructor)
{
    ASSERT_TRUE(ApplyList(List({})).HasValue());
    EXPECT_TRUE(m_state.HasReceivedList());
    EXPECT_FALSE(m_state.IsInitialized());
    EXPECT_EQ(Client::Maps::Number(m_state.Map()), 55);
    EXPECT_EQ(m_state.Slots()[0].revision, 0u);
}

TEST_F(SelectionStateTest, EveryIdenticalReceptionConstructsAgainUsingThePreviousPet)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    EXPECT_EQ(m_state.Slots()[0].revision, 2u);
    EXPECT_EQ(m_state.Slots()[0].position.z, 130.0f);
    EXPECT_TRUE(m_state.Slots()[0].previousHad1c15);
}

TEST_F(SelectionStateTest, DuplicateSlotsAreAppliedInRecordOrder)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true), Entry(0)})).HasValue());
    EXPECT_EQ(m_state.Slots()[0].revision, 2u);
    EXPECT_EQ(m_state.Slots()[0].position.z, 130.0f);
    EXPECT_FALSE(m_state.Slots()[0].previousHad1c15);
}

TEST_F(SelectionStateTest, ACreationConsumesTheOldPetAndThenClearsItsEquipment)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    ASSERT_TRUE(Create(Entry()).HasValue());
    ASSERT_TRUE(Create(Entry()).HasValue());
    EXPECT_EQ(m_state.Slots()[0].revision, 3u);
    EXPECT_EQ(m_state.Slots()[0].position.z, 100.0f);
    EXPECT_FALSE(m_state.Slots()[0].previousHad1c15);
}

TEST_F(SelectionStateTest, TheOffsetUsesTheExactWorldGuardAndWorldEightOrTen)
{
    struct Case
    {
        int map;
        float expected;
    };
    for (const Case test : {Case{-1, 100.0f}, Case{-2, 130.0f}, Case{8, 190.0f}, Case{10, 190.0f}, Case{55, 130.0f}})
    {
        SCOPED_TRACE(test.map);
        WorldState world;
        SelectionState state(world, world.Runtime().guild);
        state.BeginSelection();
        state.RetainTerrain(Client::Maps::MapId{test.map}, TerrainOf(100.0f));
        ASSERT_TRUE(state.ApplyCharacterList(List({Entry(0, true)}), m_camera, m_input).HasValue());
        ASSERT_TRUE(state.ApplyCreatedCharacter(Entry(), m_camera, m_input).HasValue());
        EXPECT_EQ(state.Slots()[0].position.z, test.expected);
    }
}

TEST_F(SelectionStateTest, NewSafetyComesFromAttributeZeroAndCancelsTheOldPetOffset)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    auto terrain = TerrainOf(200.0f);
    terrain.attributes->cells[0] = 1;
    m_state.RetainTerrain(Client::Maps::MapId{8}, std::move(terrain));
    ASSERT_TRUE(Create(Entry()).HasValue());
    EXPECT_EQ(m_state.Slots()[0].position.z, 200.0f);
}

TEST_F(SelectionStateTest, HeightIsSkippedOnlyInScenesZeroOneAndThree)
{
    for (const std::uint8_t scene : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{3}})
    {
        SCOPED_TRACE(static_cast<int>(scene));
        m_state.SetScene(static_cast<CullingScene>(scene));
        ASSERT_TRUE(Create(Entry(0, true)).HasValue());
        ASSERT_TRUE(Create(Entry()).HasValue());
        EXPECT_EQ(m_state.Slots()[0].position.z, 30.0f);
    }
    for (const CullingScene scene : {CullingScene::Login, CullingScene::CharacterSelect, CullingScene::Game})
    {
        m_state.SetScene(scene);
        ASSERT_TRUE(Create(Entry()).HasValue());
        EXPECT_EQ(m_state.Slots()[0].position.z, 100.0f);
    }
}

TEST_F(SelectionStateTest, FixedHeightIsLiveAndIsNotResetToItsPeInitializer)
{
    m_camera.fixedHeight = 87.25f;
    m_state.RetainTerrain(Client::Maps::MapId{55}, TerrainOf(400.0f, 0x40));
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    ASSERT_TRUE(Create(Entry()).HasValue());
    EXPECT_EQ(m_state.Slots()[0].position.z, 117.25f);
    EXPECT_EQ(m_camera.fixedHeight, 87.25f);
}

TEST_F(SelectionStateTest, TheBranchWithoutAnOffsetPreservesNegativeZero)
{
    m_camera.fixedHeight = -0.0f;
    m_state.RetainTerrain(Client::Maps::MapId{55}, TerrainOf(400.0f, 0x40));
    ASSERT_TRUE(ApplyList(List({Entry()})).HasValue());
    EXPECT_EQ(std::bit_cast<std::uint32_t>(m_state.Slots()[0].position.z), 0x80000000u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(m_input.hero.z), 0x80000000u);
}

TEST_F(SelectionStateTest, TheHeightIsStoredAsFloatOnlyAfterAddingThePetOffset)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    auto terrain = TerrainOf(1.00000095367431640625f);
    terrain.heights->cells[0] = 1.00000107288360595703125f;
    m_state.RetainTerrain(Client::Maps::MapId{55}, std::move(terrain));
    ASSERT_TRUE(Create(Entry()).HasValue());
    // h=1+2^-20+2^-25; h+30 rounds to 31+2^-19. Rounding h first would give 31.
    EXPECT_EQ(std::bit_cast<std::uint32_t>(m_state.Slots()[0].position.z), 0x41f80001u);
}

TEST_F(SelectionStateTest, DrawingWritesAllFiveHeightsAndLeavesTheirPositionsAndHistory)
{
    ASSERT_TRUE(ApplyList(List({Entry(1, true)})).HasValue());
    m_input.hero = {7.0f, 8.0f, 9.0f};
    m_state.DrawSelection(m_input);
    for (const auto& slot : m_state.Slots())
    {
        EXPECT_EQ(slot.position.z, 163.0f);
        EXPECT_EQ(slot.light, glm::vec3(0.0f));
    }
    EXPECT_EQ(m_state.Slots()[0].position.x, 0.0f);
    EXPECT_EQ(m_state.Slots()[1].position.x, 12863.0f);
    EXPECT_EQ(m_state.Slots()[1].position.y, 15251.0f);
    EXPECT_TRUE(m_state.Slots()[1].previousHad1c15);
    EXPECT_EQ(m_state.Slots()[1].revision, 1u);
    EXPECT_EQ(m_input.hero.x, 7.0f);
    EXPECT_EQ(m_input.hero.y, 8.0f);
    EXPECT_EQ(m_input.hero.z, 163.0f);
}

// Q-C213: after an F1 02 with 1 the published hero is the slot the game drew. One of the five carries the camera;
// outside them, the construction does not move it and the draw does not give it the selection's Z.
TEST_F(SelectionStateTest, TheCameraFollowsAHeroPublishedByTheGame)
{
    m_world.SetHero(4);
    m_input.hero = {7.0f, 8.0f, 9.0f};
    ASSERT_TRUE(ApplyList(List({Entry(0), Entry(4)})).HasValue());
    EXPECT_EQ(m_input.hero, m_state.Slots()[4].position);
    m_state.DrawSelection(m_input);
    EXPECT_EQ(m_input.hero.z, 163.0f);

    m_world.SetHero(237);
    m_input.hero = {7.0f, 8.0f, 9.0f};
    ASSERT_TRUE(ApplyList(List({Entry(0), Entry(4)})).HasValue());
    EXPECT_EQ(m_input.hero, (glm::vec3{7.0f, 8.0f, 9.0f}));
    m_state.DrawSelection(m_input);
    EXPECT_EQ(m_input.hero.z, 9.0f);
    EXPECT_EQ(m_state.Slots()[0].position.z, 163.0f);
}

TEST_F(SelectionStateTest, ReconstructingAfterDrawingReplacesTheRenderedHeight)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true)})).HasValue());
    m_state.DrawSelection(m_input);
    ASSERT_TRUE(Create(Entry()).HasValue());
    EXPECT_EQ(m_input.hero.z, 130.0f);
    EXPECT_EQ(m_state.Slots()[0].position.z, 130.0f);
    m_state.RefreshCameraAttribute(m_input);
    EXPECT_EQ(m_input.hero.z, 130.0f);
}

TEST_F(SelectionStateTest, DeletionAndReentryPreserveTheSlotHistoryAndCoordinates)
{
    ASSERT_TRUE(ApplyList(List({Entry(1, true)})).HasValue());
    m_state.ApplyDeletedCharacter(m_input);
    m_state.BeginSelection();
    EXPECT_FALSE(m_state.HasReceivedList());
    EXPECT_EQ(m_state.Slots()[1].position.z, 100.0f);
    EXPECT_EQ(m_state.Slots()[1].revision, 1u);
    EXPECT_TRUE(m_state.Slots()[1].previousHad1c15);
    ASSERT_TRUE(ApplyList(List({Entry(1)})).HasValue());
    EXPECT_EQ(m_state.Slots()[1].position.z, 130.0f);
}

TEST_F(SelectionStateTest, EnteringLoginClearsOnlyTheSecondSceneActorPet)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true), Entry(1, true), Entry(2, true)})).HasValue());
    m_state.EnterLogin();
    EXPECT_TRUE(m_state.Slots()[0].previousHad1c15);
    EXPECT_TRUE(m_state.Slots()[1].previousHad1c15);
    EXPECT_FALSE(m_state.Slots()[2].previousHad1c15);
    EXPECT_EQ(m_state.Slots()[0].position.z, 100.0f);
    EXPECT_EQ(m_input.hero.z, 100.0f);
    EXPECT_EQ(m_state.Slots()[2].revision, 1u);
}

// 0x4c20a0 builds in chars[slot]: the five slots are records 0 to 4 of the durable pool, without another copy, and
// the other records are not touched.
TEST_F(SelectionStateTest, TheFiveSlotsAreTheFirstRecordsOfTheDurablePool)
{
    ASSERT_TRUE(ApplyList(List({Entry(0, true), Entry(4)})).HasValue());
    for (std::size_t slot = 0; slot < Client::Kernel::SelectionActorCount; ++slot)
    {
        EXPECT_EQ(&m_state.Slots()[slot], &m_world.Actors()[slot]);
    }
    EXPECT_TRUE(m_world.Actors()[0].previousHad1c15);
    EXPECT_EQ(m_world.Actors()[0].revision, 1u);
    EXPECT_EQ(m_world.Actors()[4].revision, 1u);
    EXPECT_EQ(m_world.Actors()[4].position.x, 13349.6f);
    for (const auto& actor : m_world.Actors().subspan<Client::Kernel::SelectionActorCount>())
    {
        EXPECT_EQ(actor.revision, 0u);
        EXPECT_EQ(actor.position.x, 0.0f);
        EXPECT_EQ(actor.position.z, 0.0f);
    }
    // The creation without equipment (Q-C103) leaves in the record the word318 the next constructor will read.
    ASSERT_TRUE(Create(Entry()).HasValue());
    EXPECT_FALSE(m_world.Actors()[0].previousHad1c15);
    EXPECT_EQ(m_world.Actors()[0].revision, 2u);
}

// Whoever calls 0x61a560 first writes the current world (DAT_006c9dd0, 05 "La carpeta de cada mapa"): the tables
// leave it in the pool's WorldRuntime, not in a copy of the selection.
TEST_F(SelectionStateTest, TheTablesWriteTheLiveMapOfTheWorldState)
{
    EXPECT_EQ(Client::Maps::Number(m_world.CurrentMap()), 55);
    m_state.BorrowTerrain(Client::Maps::MapId{8}, nullptr);
    EXPECT_EQ(Client::Maps::Number(m_world.CurrentMap()), 8);
    EXPECT_EQ(Client::Maps::Number(m_state.Map()), 8);
    m_state.RetainTerrain(Client::Maps::MapId{54}, TerrainOf(100.0f));
    EXPECT_EQ(Client::Maps::Number(m_world.CurrentMap()), 54);
    EXPECT_EQ(Client::Maps::Number(m_state.Map()), 54);
}

TEST_F(SelectionStateTest, MissingTablesFailExplicitlyEvenWhenTheSceneSkipsHeight)
{
    WorldState world;
    SelectionState state(world, world.Runtime().guild);
    state.SetScene(CullingScene::Other);
    const CharacterList events = List({Entry()});
    const auto applied = state.ApplyCharacterList(events, m_camera, m_input);
    ASSERT_FALSE(applied.HasValue());
    EXPECT_FALSE(applied.Error().empty());
    EXPECT_EQ(state.Slots()[0].revision, 0u);
    EXPECT_TRUE(state.Failure().has_value());
    state.BeginSelection();
    EXPECT_TRUE(state.Failure().has_value());
}

TEST_F(SelectionStateTest, MissingTablesKeepTheNativeConstructorRandomsAndPartialRecord)
{
    constexpr std::uint32_t Seed = 0x12345678;
    Client::Models::ClothWorld cloth{.random = Client::Crt::CrtRandom(Seed)};
    m_state.BorrowTerrain(Client::Maps::MapId{55}, nullptr);
    const CharacterList events = List({Entry(3)});

    const auto applied = m_state.ApplyCharacterList(events, m_camera, m_input, &cloth);

    ASSERT_FALSE(applied.HasValue());
    EXPECT_NE(applied.Error().find("0x511b9f"), std::string::npos);
    EXPECT_EQ(cloth.random.State(), Client::Tests::AfterDraws(Seed, 16).State());
    EXPECT_TRUE(m_world.Actors()[3].alive);
    EXPECT_EQ(m_world.Actors()[3].type, 0x20au);
    EXPECT_EQ(m_world.Actors()[3].revision, 0u);
}

TEST_F(SelectionStateTest, BorrowingTheOwnedTerrainDoesNotDestroyItsTables)
{
    const auto* terrain = m_state.Terrain();
    ASSERT_NE(terrain, nullptr);
    m_state.BorrowTerrain(Client::Maps::MapId{8}, terrain);
    EXPECT_EQ(m_state.Terrain(), terrain);
    ASSERT_TRUE(ApplyList(List({Entry()})).HasValue());
    EXPECT_EQ(m_input.hero.z, 100.0f);
}

TEST_F(SelectionStateTest, BorrowedTablesStayLiveUntilOwnershipIsTransferred)
{
    auto terrain = TerrainOf(200.0f);
    m_state.BorrowTerrain(Client::Maps::MapId{55}, &terrain);
    terrain.heights->cells.fill(300.0f);
    ASSERT_TRUE(ApplyList(List({Entry()})).HasValue());
    EXPECT_EQ(m_input.hero.z, 300.0f);
    m_state.RetainTerrain(Client::Maps::MapId{55}, std::move(terrain));
    ASSERT_TRUE(Create(Entry()).HasValue());
    EXPECT_EQ(m_input.hero.z, 300.0f);
}

TEST_F(SelectionStateTest, AnEmptyListRefreshesTheLiveLogicalZeroAttributeWithoutMovingHero)
{
    m_input.cellAttribute = 7;
    m_input.hero = {7.0f, 8.0f, 9.0f};
    m_state.RetainTerrain(Client::Maps::MapId{55}, TerrainOf(200.0f, 0x140));
    ASSERT_TRUE(ApplyList(List({})).HasValue());
    EXPECT_EQ(m_input.cellAttribute, 0x40u);
    EXPECT_EQ(m_input.hero.z, 9.0f);
}

TEST_F(SelectionStateTest, RefreshReadsBorrowedAttributeChangesAndPreservesInputWhenTablesAreMissing)
{
    auto terrain = TerrainOf(200.0f, 0x140);
    m_state.BorrowTerrain(Client::Maps::MapId{55}, &terrain);
    m_state.RefreshCameraAttribute(m_input);
    EXPECT_EQ(m_input.cellAttribute, 0x40u);
    terrain.attributes->cells[0] = 0x104;
    m_state.RefreshCameraAttribute(m_input);
    EXPECT_EQ(m_input.cellAttribute, 4u);
    m_state.BorrowTerrain(Client::Maps::MapId{55}, nullptr);
    m_state.RefreshCameraAttribute(m_input);
    EXPECT_EQ(m_input.cellAttribute, 4u);
}

TEST_F(SelectionStateTest, InitializationWaitsForAListAndReturnsLoadFailures)
{
    const Client::Tests::TemporaryFolder empty("selection-state");
    ASSERT_TRUE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                    .HasValue());
    EXPECT_FALSE(m_state.IsInitialized());
    EXPECT_EQ(Client::Maps::Number(m_state.Map()), 55);
    ASSERT_TRUE(ApplyList(List({})).HasValue());
    const auto initialized =
        m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input);
    ASSERT_FALSE(initialized.HasValue());
    EXPECT_FALSE(initialized.Error().empty());
    EXPECT_FALSE(m_state.IsInitialized());
    // 0x633f44 writes the 54 into 0x6c9dd0 before the load (0x61a560), which is the one that fails.
    EXPECT_EQ(Client::Maps::Number(m_state.Map()), 54);
    ASSERT_TRUE(m_state.Failure().has_value());
    const CharacterEntry missing = Entry();
    m_state.BorrowTerrain(Client::Maps::MapId{55}, nullptr);
    EXPECT_FALSE(m_state.ApplyCreatedCharacter(missing, m_camera, m_input).HasValue());
    EXPECT_EQ(*m_state.Failure(), initialized.Error());
}

// 0x633f30: the loaded world is marked by the 54's load, before loading it (0x633f4e), and not by entering scene 4
// (BeginSelection, 0x6342cb). Without the list it is neither loaded nor marked.
TEST_F(SelectionStateTest, TheWorld54LoadMarksTheLoadedWorld)
{
    EXPECT_FALSE(m_world.DrawingEnabled());
    const Client::Tests::TemporaryFolder empty("selection-state-drawing");
    ASSERT_TRUE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                    .HasValue());
    EXPECT_FALSE(m_world.DrawingEnabled());
    ASSERT_TRUE(ApplyList(List({})).HasValue());

    // The empty folder makes the load fail, which comes after the mark.
    EXPECT_FALSE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                     .HasValue());

    EXPECT_TRUE(m_world.DrawingEnabled());
}

TEST_F(SelectionStateTest, TheWorld54LoadClearsLiveEffectsBeforeAFileFailure)
{
    auto effects = m_world.Map().effects.Effects();
    effects[0].alive = true;
    effects[0].seen = true;
    const Client::Tests::TemporaryFolder empty("selection-effects-history");
    ASSERT_TRUE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                    .HasValue());
    EXPECT_TRUE(effects[0].alive);
    ASSERT_TRUE(ApplyList(List({})).HasValue());
    EXPECT_FALSE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                     .HasValue());
    EXPECT_FALSE(effects[0].alive);
    EXPECT_TRUE(effects[0].seen);
}

TEST_F(SelectionStateTest, TheWorld54LoadClearsParticlesBeforeAFileFailureAndRetainsWind)
{
    auto& particles = m_world.Particles();
    particles.All()[0].alive = true;
    particles.Wind().wind = {3.0f, 4.0f};
    const Client::Tests::TemporaryFolder empty("selection-particle-history");
    ASSERT_TRUE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                    .HasValue());
    EXPECT_TRUE(particles.Any());
    ASSERT_TRUE(ApplyList(List({})).HasValue());
    EXPECT_FALSE(m_state.InitializeSelection(&Client::Session::LoadTheSelectionMap, empty.Path(), m_terrain, m_input)
                     .HasValue());
    EXPECT_FALSE(particles.Any());
    EXPECT_EQ(particles.Wind().wind, glm::vec2(3.0f, 4.0f));
}

class GoldenSelectionStateTest : public Client::Tests::GoldenDataTest
{
};

TEST_F(GoldenSelectionStateTest, TheFirstListUsesLoginTablesAndOnlyTheNextConstructionUsesWorld54)
{
    WorldState world;
    Client::Terrain::TerrainState terrain;
    SelectionState state(world, world.Runtime().guild);
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput input;
    state.BeginSelection();
    state.RetainTerrain(Client::Maps::MapId{55}, TerrainOf(987.0f));
    const CharacterList events = List({Entry()});
    ASSERT_TRUE(state.ApplyCharacterList(events, camera, input).HasValue());
    EXPECT_EQ(input.hero.z, 987.0f);
    const auto initialized =
        state.InitializeSelection(&Client::Session::LoadTheSelectionMap, m_dataRoot, terrain, input);
    ASSERT_TRUE(initialized.HasValue()) << initialized.Error();
    ASSERT_TRUE(state.IsInitialized());
    EXPECT_EQ(Client::Maps::Number(state.Map()), 54);
    // 0x633f20 leaves the 54 as the WorldState's current world (06, "Al entrar").
    EXPECT_EQ(Client::Maps::Number(world.CurrentMap()), 54);
    EXPECT_EQ(input.map, 54u);
    EXPECT_EQ(input.hero.z, 987.0f);
    EXPECT_EQ(state.Slots()[0].revision, 1u);
    ASSERT_TRUE(state.InitializeSelection(&Client::Session::LoadTheSelectionMap, m_dataRoot / "missing", terrain, input)
                    .HasValue());
    ASSERT_TRUE(state.ApplyCharacterList(events, camera, input).HasValue());
    EXPECT_NE(input.hero.z, 987.0f);
    EXPECT_EQ(state.Slots()[0].revision, 2u);
}

TEST_F(GoldenSelectionStateTest, AnEmptyListLoads54WithoutInventingHeroConstruction)
{
    WorldState world;
    Client::Terrain::TerrainState terrain;
    SelectionState state(world, world.Runtime().guild);
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput input;
    input.hero = {7.0f, 8.0f, 9.0f};
    state.BeginSelection();
    state.RetainTerrain(Client::Maps::MapId{55}, TerrainOf(900.0f, 0x40));
    const CharacterList events = List({});
    ASSERT_TRUE(state.ApplyCharacterList(events, camera, input).HasValue());
    EXPECT_EQ(input.cellAttribute, 0x40u);
    const auto initialized =
        state.InitializeSelection(&Client::Session::LoadTheSelectionMap, m_dataRoot, terrain, input);
    ASSERT_TRUE(initialized.HasValue()) << initialized.Error();
    EXPECT_TRUE(state.IsInitialized());
    EXPECT_EQ(input.hero.z, 9.0f);
    EXPECT_EQ(state.Slots()[0].revision, 0u);
    EXPECT_EQ(state.Slots()[0].position.z, 0.0f);
    EXPECT_NE(input.cellAttribute, 0x40u);
    // Attribute 0 of the repo's World55 is 0x0c, unlike the synthetic login's 0x40.
    EXPECT_EQ(input.cellAttribute, 0x0cu);
}
} // namespace
