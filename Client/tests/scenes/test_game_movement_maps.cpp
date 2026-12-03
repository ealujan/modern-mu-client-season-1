#include "Network/Xor32Packet.h"
#include "Movement/GameMovement.h"
#include "Session/HeroMovementHooks.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Items/ItemsState.h"
#include "Maps/MapId.h"
#include "Tables/SkillTable.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainMapping.h"
#include "Pathfinding/Path.h"
#include "Pathfinding/PathCell.h"
#include "Network/Packet.h"
#include "Protocol/Movement/Movement.h"
#include "Models/LogicalAccess.h"
#include "Models/Skeleton.h"
#include "Kernel/MouseState.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorsState.h"
#include "Actors/CharacterStep.h"
#include "Session/CharacterStepHooks.h"
#include "Events/EventMapObject.h"
#include "Movement/GameMovementState.h"
#include "Session/MapLoad.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Actors/PlayerActionSpeeds.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Particles/Particles.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainHeight.h"
#include "Pathfinding/TerrainWalls.h"
#include "Terrain/WorldTerrain.h"
#include "Terrain/TerrainState.h"
#include "Assets/FaunaModels.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/PlayerActors.h"
#include "Events/EventsState.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// H2 T16: the MoveHero consumer matrix with explicit contract terrain and the real Skill.bmd. The KernelOnly names keep
// an isolated call from being mistaken for native input/1C/regen/render. The flat grid is 75 and open except where the
// test makes a corridor/border; Player only lends 205 actions without geometry. The picker lends an explicit cell: it
// validates no rays or GL.
namespace
{
const Client::Session::HeroMovementHooks MovementHooks{};
const Client::Session::CharacterStepHooks StepHooks{};
using Client::Core::Expected;
using Client::Kernel::ActorState;
using Client::Movement::HeroMovementContext;
using Client::Movement::StepHeroMovement;
using Client::Pathfinding::PathCell;
using Client::Protocol::Movement::Cell;

struct MapCase
{
    std::uint8_t map;
    const char* family;
};

constexpr std::array<MapCase, 37> MovementMaps{{
    {0, "Lorencia"},
    {1, "Dungeon"},
    {2, "Devias"},
    {3, "Noria"},
    {4, "LostTower"},
    {5, "MissingWorld6"},
    {6, "Arena"},
    {7, "Atlans"},
    {8, "Tarkan"},
    {9, "DevilSquare"},
    {10, "Icarus"},
    {11, "BloodCastle"},
    {12, "BloodCastle"},
    {13, "BloodCastle"},
    {14, "BloodCastle"},
    {15, "BloodCastle"},
    {16, "BloodCastle"},
    {17, "BloodCastle"},
    {18, "ChaosCastle"},
    {19, "ChaosCastle"},
    {20, "ChaosCastle"},
    {21, "ChaosCastle"},
    {22, "ChaosCastle"},
    {23, "ChaosCastle"},
    {24, "KalimaLoadBoundary"},
    {25, "KalimaLoadBoundary"},
    {26, "KalimaLoadBoundary"},
    {27, "KalimaLoadBoundary"},
    {28, "KalimaLoadBoundary"},
    {29, "KalimaLoadBoundary"},
    {30, "CastleSiege"},
    {31, "LorenDeep"},
    {32, "BeforeAliasToNine"},
    {33, "Aida"},
    {34, "Crywolf"},
    {35, "MissingWorld36"},
    {36, "KalimaLoadBoundary"},
}};

constexpr float FlatHeight = 75.0f;
constexpr std::uint32_t Seed = 0x1616;
constexpr int MaximumMovementSteps = 256;
// Two wait closes, three cell reads in the click and the own/real Skill suffix.
constexpr int CommonPrefixRandoms = 2 * Client::Models::SmallLogicalCloseRandoms +
                                    Client::Models::OwnRecordCloseRandoms +
                                    static_cast<int>(Client::Tables::SkillRecordSize);
constexpr int ClickPrefixRandoms =
    CommonPrefixRandoms + Client::Models::OwnRecordCloseRandoms + 3 * Client::Models::SmallLogicalCloseRandoms + 2;
// An ordinary Walk draws 1; the start of MovePath writes X/Y with two more closes.
constexpr int FirstMovingPrefixRandoms = CommonPrefixRandoms + 1 + 2 * Client::Models::SmallLogicalCloseRandoms;
constexpr float CellSize = 100.0f;
constexpr float CellCentre = 50.0f;

bool IsChaosCastle(std::uint8_t map)
{
    return map >= 18 && map <= 23;
}

class GameMovementMapMatrix : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<MapCase>
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        const auto path = DataFile("Local\\Skill.bmd");
        ASSERT_TRUE(path.has_value());
        const auto bytes = Client::Tests::ReadFileBytes(*path);
        ASSERT_TRUE(bytes.has_value());
        auto skills = Client::Tables::LoadSkillTable(std::as_bytes(std::span(*bytes)));
        ASSERT_TRUE(skills.HasValue());
        m_skills = std::move(skills).Value();
        m_world.CurrentMap() = Client::Maps::MapId{GetParam().map};
        m_world.SetHero(0);
        m_trapezoid.everything = true;
        m_world.OwnCharacter().ClearEquipmentForEntry();
        auto& terrain = m_terrain.current;
        terrain.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
        terrain.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
        terrain.heights->cells.fill(FlatHeight);
        terrain.mapping = std::make_unique<Client::Data::Terrain::TerrainMapping>();
        m_skeleton = Client::Tests::PlayerActionsSkeleton();
        for (auto& action : m_skeleton.actions)
        {
            action.keyCount = 20;
        }
        PutAt({10, 20});
    }

    ActorState& Hero()
    {
        return m_world.Actors()[0];
    }

    void PutAt(PathCell cell)
    {
        Hero() = Client::Tests::UnarmedPlayer();
        Hero().alive = true;
        // Built state, opaque and idle: avoids the click's native alpha/action guards.
        Hero().alpha = Hero().alphaTarget = 1.0f;
        Hero().animation.action = Hero().animation.previousAction = 1;
        Hero().byte88 = 1;
        Hero().baseMovementSpeed = 10;
        Hero().cellX = Hero().targetX = cell.x;
        Hero().cellY = Hero().targetY = cell.y;
        Hero().position = {static_cast<float>(cell.x) * CellSize + CellCentre,
                           static_cast<float>(cell.y) * CellSize + CellCentre, FlatHeight};
        Hero().key = 0x123;
        Hero().revision = 7;
    }

    Expected<void, std::string> Step(bool click = false)
    {
        HeroMovementContext context{.world = m_world,
                                    .movement = m_world.Runtime().movement,
                                    .floorItems = m_world.Runtime().items.floor,
                                    .random = m_random,
                                    .playerSkeleton = &m_skeleton,
                                    .skills = &*m_skills};
        context.hooks = &MovementHooks;
        context.terrain = &m_terrain.current;
        context.faunaModels = &m_faunaModels;
        context.input.leftPressed = click;
        context.input.leftDown = click;
        context.input.worldTime = static_cast<float>(m_ticks) * 40.0f;
        context.input.ticksMs = m_ticks++ * 40;
        context.pickTarget = [&]() -> Expected<std::optional<PathCell>, std::string> { return m_target; };
        context.sendWalk = [&](std::span<const Cell> cells, Cell target, float yaw) -> Expected<void, std::string>
        {
            const auto packet = Client::Protocol::Movement::WriteWalk(cells, target, yaw);
            if (!packet.HasValue())
            {
                return Client::Core::Unexpected(std::string("El callback recibió un camino D3 inválido"));
            }
            const auto decoded = Client::Network::Xor32Decode(packet.Value().packet);
            m_packets.emplace_back(decoded.Bytes().begin(), decoded.Bytes().end());
            m_sentPath.assign(cells.begin(), cells.end());
            m_sentTarget = target;
            return {};
        };
        return StepHeroMovement(context);
    }

    Expected<void, std::string> Click(PathCell target)
    {
        m_target = target;
        Client::Kernel::MouseState& mouse = m_world.Mouse();
        mouse.updateTime = mouse.updateTimeMax;
        return Step(true);
    }

    Expected<void, std::string> Finish()
    {
        for (int step = 0; step < MaximumMovementSteps && Hero().movement != 0; ++step)
        {
            const auto moved = Step();
            if (!moved.HasValue())
            {
                return moved;
            }
        }
        if (Hero().movement != 0)
        {
            return Client::Core::Unexpected(std::string("El fixture no llegó en 256 pasos"));
        }
        return {};
    }

    Client::Kernel::WorldState m_world;
    Client::Terrain::TerrainState m_terrain;
    Client::Crt::CrtRandom m_random{Seed};
    Client::Terrain::TerrainPolygon m_trapezoid{};
    Client::Models::Skeleton m_skeleton;
    Client::Assets::FaunaModels m_faunaModels;
    Client::Actors::ReportedCell m_reportedCell{};
    std::optional<Client::Tables::SkillTable> m_skills;
    std::optional<PathCell> m_target;
    std::vector<std::vector<std::byte>> m_packets;
    std::vector<Cell> m_sentPath;
    Cell m_sentTarget{};
    std::uint32_t m_ticks = 0;
};

TEST_P(GameMovementMapMatrix, StraightClickPublishesD3BeforeMovingAndRetainsTheSameActor)
{
    ActorState* const actor = &Hero();
    m_world.Runtime().movement.heldSince = 73.0f;
    const auto clicked = Click({13, 20});
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(m_packets.size(), 1U);
    EXPECT_EQ(m_packets[0][0], std::byte{0xc1});
    EXPECT_EQ(m_packets[0][2], std::byte{0xd3});
    ASSERT_EQ(m_sentPath.size(), 4U);
    EXPECT_EQ(m_sentPath.front().x, 10);
    EXPECT_EQ(m_sentPath.front().y, 20);
    EXPECT_EQ(m_sentTarget.x, 13);
    EXPECT_EQ(m_sentTarget.y, 20);
    EXPECT_FLOAT_EQ(Hero().position.x, 1050.0f);
    EXPECT_EQ(Hero().movement, 1);
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(Seed, ClickPrefixRandoms).State());
    const auto moved = Step();
    ASSERT_TRUE(moved.HasValue()) << moved.Error();
    EXPECT_FLOAT_EQ(Hero().position.x, IsChaosCastle(GetParam().map) ? 1065.0f : 1062.0f);
    EXPECT_FLOAT_EQ(Hero().position.y, 2050.0f);
    EXPECT_FLOAT_EQ(Hero().position.z, FlatHeight);
    EXPECT_EQ(Hero().cellX, 11);
    EXPECT_EQ(m_random.State(), Client::Tests::AfterDraws(Seed, ClickPrefixRandoms + FirstMovingPrefixRandoms).State());
    const auto arrived = Finish();
    ASSERT_TRUE(arrived.HasValue()) << arrived.Error();
    EXPECT_EQ(&Hero(), actor);
    EXPECT_EQ(Hero().key, 0x123);
    EXPECT_EQ(Hero().revision, 7U);
    EXPECT_FLOAT_EQ(Hero().position.x, 1350.0f);
    EXPECT_FLOAT_EQ(Hero().position.y, 2050.0f);
    EXPECT_EQ(Hero().cellX, 13);
    EXPECT_EQ(Hero().cellY, 20);
    EXPECT_EQ(m_packets.size(), 1U);
    EXPECT_EQ(m_world.Runtime().movement.targetX, 13U);
    EXPECT_EQ(m_world.Runtime().movement.targetY, 20U);
    EXPECT_GT(m_world.Runtime().movement.heldSince, 73.0f);
    EXPECT_EQ(m_world.Runtime().movement.arrivalYaw, 90);
    EXPECT_EQ(m_world.OwnRecordDepth(), 0);
    EXPECT_EQ(m_world.Runtime().movement.warpDepth, 0);
    EXPECT_EQ(Hero().cellXAccesses, 0);
    EXPECT_EQ(Hero().cellYAccesses, 0);
    const auto skill = m_skills->Record(0);
    ASSERT_TRUE(skill.has_value());
    EXPECT_FLOAT_EQ(m_world.Runtime().movement.selectedSkillRange,
                    static_cast<float>(std::to_integer<std::uint8_t>((*skill)[0x26])));
    EXPECT_FLOAT_EQ(m_world.ActionSpeeds().Speed(13, 99.0f), 0.33f);
    EXPECT_FLOAT_EQ(m_skeleton.actions[13].speed, 0.0f);
}

TEST_P(GameMovementMapMatrix, AForcedCornerPreservesTheCorridorInTheStoredPath)
{
    auto& walls = m_terrain.current.attributes->cells;
    walls.fill(Client::Pathfinding::BlockedWallBit);
    for (std::uint8_t x = 10; x <= 14; ++x)
    {
        walls[Client::Data::Terrain::CellIndex(x, 20)] = 0;
    }
    for (std::uint8_t y = 20; y <= 24; ++y)
    {
        walls[Client::Data::Terrain::CellIndex(14, y)] = 0;
    }
    const auto clicked = Click({14, 24});
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(m_packets.size(), 1U);
    ASSERT_GE(m_sentPath.size(), 7U);
    for (const Cell cell : m_sentPath)
    {
        EXPECT_EQ(walls[Client::Data::Terrain::CellIndex(cell.x, cell.y)], 0);
    }
    bool headedEast = false;
    bool turnedNorth = false;
    for (int step = 0; step < MaximumMovementSteps && Hero().movement != 0; ++step)
    {
        const auto moved = Step();
        ASSERT_TRUE(moved.HasValue()) << moved.Error();
        headedEast = headedEast || Hero().angles.z == 90.0f;
        turnedNorth = turnedNorth || Hero().angles.z > 100.0f;
        EXPECT_EQ(walls[Client::Data::Terrain::CellIndex(Hero().cellX, Hero().cellY)], 0);
    }
    EXPECT_TRUE(headedEast);
    EXPECT_TRUE(turnedNorth);
    EXPECT_EQ(Hero().movement, 0);
    EXPECT_EQ(Hero().cellX, 14);
    EXPECT_EQ(Hero().cellY, 24);
    EXPECT_FLOAT_EQ(Hero().position.x, 1450.0f);
    EXPECT_FLOAT_EQ(Hero().position.y, 2450.0f);
    EXPECT_EQ(m_packets.size(), 1U);
}

TEST_P(GameMovementMapMatrix, ARouteAtTheUpperBorderDoesNotWrapTheLogicalCell)
{
    PutAt({254, 254});
    const auto clicked = Click({255, 255});
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(m_packets.size(), 1U);
    for (int step = 0; step < MaximumMovementSteps && Hero().movement != 0; ++step)
    {
        const auto moved = Step();
        ASSERT_TRUE(moved.HasValue()) << moved.Error();
        EXPECT_GE(Hero().cellX, 254);
        EXPECT_GE(Hero().cellY, 254);
        EXPECT_GE(Hero().position.x, 25450.0f);
        EXPECT_GE(Hero().position.y, 25450.0f);
        EXPECT_FLOAT_EQ(Hero().position.z, FlatHeight);
    }
    EXPECT_EQ(Hero().movement, 0);
    EXPECT_EQ(Hero().cellX, 255);
    EXPECT_EQ(Hero().cellY, 255);
    EXPECT_FLOAT_EQ(Hero().position.x, 25550.0f);
    EXPECT_FLOAT_EQ(Hero().position.y, 25550.0f);
}

TEST_P(GameMovementMapMatrix, AZeroStartAxisRetainsTheOldPathAndSendsNothing)
{
    PutAt({0, 20});
    Hero().path.count = 1;
    Hero().path.cells[0] = {9, 9};
    const auto clicked = Click({1, 20});
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    EXPECT_TRUE(m_packets.empty());
    EXPECT_EQ(Hero().movement, 0);
    EXPECT_EQ(Hero().path.count, 1);
    EXPECT_EQ(Hero().path.cells[0].x, 9);
    EXPECT_FLOAT_EQ(Hero().position.x, CellCentre);
    EXPECT_EQ(m_world.Runtime().movement.targetX, 1U);
    EXPECT_FALSE(m_world.Mouse().pendingClick);
}

TEST_P(GameMovementMapMatrix, SafeZoneResetsRunBeforeTheChaosCastleSpeedOverride)
{
    Hero().safeZone = 0x80;
    Hero().run = 39;
    m_terrain.current.attributes->cells.fill(Client::Pathfinding::SafeZoneWallBit);
    const auto clicked = Click({13, 20});
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    const auto moved = Step();
    ASSERT_TRUE(moved.HasValue()) << moved.Error();
    EXPECT_EQ(Hero().run, IsChaosCastle(GetParam().map) ? 40 : 0);
    EXPECT_EQ(Hero().animation.action, 13);
    EXPECT_FLOAT_EQ(Hero().position.x, IsChaosCastle(GetParam().map) ? 1065.0f : 1062.0f);
    EXPECT_EQ(Hero().safeZone, 0x80);
}

TEST_P(GameMovementMapMatrix, TheLogicalSafeCellIsPublishedUnlessTheBodyStopsEarlier)
{
    m_terrain.current.attributes->cells[Client::Data::Terrain::CellIndex(11, 20)] =
        Client::Pathfinding::SafeZoneWallBit;
    const auto clicked = Click({13, 20});
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    const auto moved = Step();
    ASSERT_TRUE(moved.HasValue()) << moved.Error();
    ASSERT_EQ(Hero().cellX, 11);
    ASSERT_LT(Hero().position.x, 1100.0f);
    // With the pool: the Atlans bubble (0x506d0a, with the clock at 0), the Devil Square rain (0x506d7f) and the Kalima
    // steps (0x5087fc) ask for it.
    auto particles = std::make_unique<Client::Particles::Particles>();
    const auto stepped = Client::Actors::StepCharacters({.world = m_world,
                                                         .random = m_random,
                                                         .playerSkeleton = &m_skeleton,
                                                         .terrain = &m_terrain.current,
                                                         .particles = particles.get(),
                                                         .trapezoid = &m_trapezoid,
                                                         .faunaModels = &m_faunaModels,
                                                         .reportedCell = &m_reportedCell,
                                                         .hooks = &StepHooks});
    // On 30, 0x412140 builds the siege panel with the startup status (0xff) and the step goes on.
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Hero().safeZone, 1);
}

INSTANTIATE_TEST_SUITE_P(KernelOnly, GameMovementMapMatrix, ::testing::ValuesIn(MovementMaps),
                         [](const ::testing::TestParamInfo<MapCase>& mapInfo)
                         { return "Map" + std::to_string(mapInfo.param.map) + mapInfo.param.family; });

using GameMovementMapEvidenceTest = Client::Tests::GoldenDataTest;

TEST_F(GameMovementMapEvidenceTest, EntryFrontiersStaySeparateFromTheSyntheticWalkingMatrix)
{
    struct Boundary
    {
        std::uint8_t map;
        std::string_view message;
    };
    constexpr std::array<Boundary, 3> Boundaries{{
        {5, "World6"},
        {35, "World36"},
        {55, "0x6188ae"},
    }};
    for (const auto boundary : Boundaries)
    {
        SCOPED_TRACE(boundary.map);
        Client::Kernel::WorldState world;
        Client::Terrain::TerrainState terrain;
        world.CurrentMap() = Client::Maps::MapId{boundary.map};
        Client::Crt::CrtRandom random(Seed);
        const auto loaded = Client::Session::LoadMap(
            boundary.map, {m_dataRoot, world, terrain, Client::Kernel::SceneId::Game, 5, random});
        ASSERT_FALSE(loaded.HasValue());
        EXPECT_NE(loaded.Error().find(boundary.message), std::string::npos) << loaded.Error();
    }
}

// 0x61a560 takes 32 to 9 and 0x447d70, with the current world, arms the Devil Square object.
TEST_F(GameMovementMapEvidenceTest, TheAliasOfDevilSquareArmsItsEventObject)
{
    Client::Kernel::WorldState world;
    Client::Terrain::TerrainState terrain;
    world.CurrentMap() = Client::Maps::MapId{32};
    Client::Crt::CrtRandom random(Seed);
    const auto loaded =
        Client::Session::LoadMap(32, {m_dataRoot, world, terrain, Client::Kernel::SceneId::Game, 5, random});
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    EXPECT_EQ(Client::Maps::Number(world.CurrentMap()), 9);
    Client::Session::ArmEventMapObject(world.CurrentMap(), world);
    ASSERT_TRUE(world.Runtime().events.eventObject.has_value());
    EXPECT_EQ(world.Runtime().events.eventObject->kind, Client::Events::EventMapKind::DevilSquare);
}

TEST_F(GameMovementMapEvidenceTest, TheTwoSceneMapsExposeTerrainHeightsWithoutClaimingHeroMovement)
{
    for (const std::uint8_t map : std::array<std::uint8_t, 2>{54, 55})
    {
        SCOPED_TRACE(map);
        const auto loaded = Client::Terrain::LoadWorldTerrain(m_dataRoot, map);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        const auto& terrain = loaded.Value();
        ASSERT_NE(terrain.attributes, nullptr);
        ASSERT_NE(terrain.heights, nullptr);
        const double height =
            Client::Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes, 10050.0f, 10050.0f);
        EXPECT_TRUE(std::isfinite(height));
        EXPECT_GE(height, 0.0);
        // 54/55 run other scenes: StepHeroMovement is not called here.
    }
}

TEST(GameMovementMapHeightTest, TheCastleFixedHeightContractDoesNotClaimItsLoaderIsImplemented)
{
    auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    heights->cells.fill(FlatHeight);
    auto attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    constexpr std::uint16_t FixedHeightBit = 0x40;
    attributes->cells[Client::Data::Terrain::CellIndex(10, 20)] = FixedHeightBit;
    EXPECT_DOUBLE_EQ(Client::Terrain::TerrainHeightAt(*heights, *attributes, 1050.0f, 2050.0f, 1201.0f), 1201.0);
    EXPECT_DOUBLE_EQ(Client::Terrain::TerrainHeightAt(*heights, *attributes, 1150.0f, 2050.0f, 1201.0f), FlatHeight);
}
} // namespace
