#include "Pets/DarkSpirit.h"
#include "Actors/Drawing/GameCharacterEffects.h"

#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Kernel/ActorSpirit.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Math/X87.h"
#include "Math/HalfLifeMath.h"
#include "Math/OriginalRotation.h"
#include "Models/Skeleton.h"
#include "Particles/Particles.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainHeight.h"

#include "support/WorldObjectVectors.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Client::Kernel::DarkSpirit against the real main.exe code: constructor 0x4167b0 and step 0x416a20 with 0x53fe70's
// spark (0x5c6, subtype 5) and the cry, in 8 cases (cells (0, 0) and (13, 27), born on the cell or beside the owner,
// the owner with 0x4000 and with 0x1000, the cry counter a multiple of 60, the heading exactly at 180 and 300 below the
// owner), bit for bit (tests/vectors/world55/raven.txt, make_raven_vectors.py).
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::DarkSpirit;

constexpr std::size_t Bones = 77;
const glm::vec3 OwnerPosition{10603.0f, 14112.0f, 580.0f};

using Client::Math::Bits;

std::uint32_t Hex(const std::string& word)
{
    return static_cast<std::uint32_t>(std::stoul(word, nullptr, 16));
}

// DarkSpirit.bmd's actions: 6, 4, 4 (with lock_positions) and 4 keys, all repeating.
Client::Models::Skeleton RavenSkeleton()
{
    struct Action
    {
        std::int16_t keys = 0;
        bool lock = false;
    };
    Client::Models::Skeleton skeleton;
    for (const Action& action : std::array<Action, 4>{{{6, false}, {4, false}, {4, true}, {4, false}}})
    {
        skeleton.actions.push_back(Client::Models::ActionInfo{
            .repeats = true, .speed = 0.0f, .keyCount = action.keys, .lockPositions = action.lock});
    }
    return skeleton;
}

// The fake pose of make_raven_vectors.py's last draw: no rotation, bone i at (1000 + 7i, 2000 − 3i, 300 + 5i).
std::vector<Client::Math::OriginalMatrix> FakePose()
{
    std::vector<Client::Math::OriginalMatrix> pose(Bones);
    for (std::size_t i = 0; i < Bones; ++i)
    {
        const auto k = static_cast<float>(i);
        pose[i] = {1.0f, 0.0f, 0.0f, 1000.0f + (7.0f * k), 0.0f, 1.0f, 0.0f, 2000.0f - (3.0f * k),
                   0.0f, 0.0f, 1.0f, 300.0f + (5.0f * k)};
    }
    return pose;
}

// The 0x78 bytes of a 0x743a198 slot.
std::array<std::uint32_t, 30> WordsOf(const Client::Particles::Particle& particle)
{
    std::array<std::uint32_t, 30> words{};
    const auto put = [&words](std::size_t at, const glm::vec3& value)
    {
        for (int k = 0; k < 3; ++k)
        {
            words[at + static_cast<std::size_t>(k)] = Bits(value[k]);
        }
    };
    words[0] = particle.alive ? 1u : 0u;
    words[1] = static_cast<std::uint32_t>(particle.type);
    words[2] = static_cast<std::uint32_t>(particle.texture);
    words[3] = static_cast<std::uint32_t>(particle.subtype);
    words[4] = Bits(particle.scale);
    put(5, particle.position);
    put(8, particle.angles);
    put(11, particle.light);
    words[15] = static_cast<std::uint32_t>(particle.life);
    words[16] = particle.owner;
    words[17] = Bits(particle.rotation);
    words[18] = Bits(particle.field48);
    words[19] = particle.moves ? 1u : 0u;
    words[20] = Bits(particle.verticalSpeed);
    put(21, particle.velocity);
    put(27, particle.start);
    return words;
}

// make_raven_vectors.py's height map (make_leaf_vectors.py's): 100 + ((i·a + j·b + (i·j) % 97) % 512) · 0.5, without
// attributes.
struct Terrain
{
    std::unique_ptr<Client::Data::Terrain::TerrainHeights> heights =
        std::make_unique<Client::Data::Terrain::TerrainHeights>();
    std::unique_ptr<Client::Data::Terrain::TerrainAttributes> attributes =
        std::make_unique<Client::Data::Terrain::TerrainAttributes>();

    void Build(int a, int b)
    {
        constexpr int Side = 256;
        for (int i = 0; i < Side; ++i)
        {
            for (int j = 0; j < Side; ++j)
            {
                const auto index = static_cast<std::size_t>((i * Side) + j);
                heights->cells[index] = static_cast<float>(100.0 + (((i * a) + (j * b) + ((i * j) % 97)) % 512) * 0.5);
                attributes->cells[index] = 0;
            }
        }
    }
};

TEST(DarkSpiritTest, TheConstructorAndTheStepMatchTheBinary)
{
    std::ifstream file(Client::Tests::World55VectorsDir() / "raven.txt");
    ASSERT_TRUE(file);
    std::string line;
    ASSERT_TRUE(std::getline(file, line));
    ASSERT_EQ(line, "raven 1");
    const Client::Models::Skeleton skeleton = RavenSkeleton();
    Terrain terrain;
    CrtRandom random;
    DarkSpirit spirit;
    Client::Pets::DarkSpiritOwner owner;
    std::int32_t counter = 0;
    std::string start;
    auto particles = std::make_unique<Client::Particles::Particles>();
    std::size_t cases = 0;
    std::size_t steps = 0;
    std::size_t sparks = 0;
    std::size_t shouts = 0;
    std::size_t step = 0;
    bool sparked = false;
    while (std::getline(file, line) && line != "end")
    {
        std::istringstream words(line);
        std::string kind;
        words >> kind;
        const auto next = [&words]()
        {
            std::string value;
            words >> value;
            return std::bit_cast<float>(Hex(value));
        };
        const std::string where = "caso " + std::to_string(cases) + ", paso " + std::to_string(step);
        if (kind == "case")
        {
            ++cases;
            step = 0;
            std::string seed;
            std::string flags;
            std::string count;
            int cellX = 0;
            int cellY = 0;
            int a = 0;
            int b = 0;
            int total = 0;
            words >> seed >> cellX >> cellY >> start >> flags >> count >> a >> b >> total;
            terrain.Build(a, b);
            random = CrtRandom(Hex(seed));
            const double ground = Client::Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes,
                                                                   static_cast<float>((cellX * 100) + 50),
                                                                   static_cast<float>((cellY * 100) + 50));
            spirit = Client::Pets::CreateDarkSpirit(cellX, cellY, ground, random);
            owner = Client::Pets::DarkSpiritOwner{.position = OwnerPosition, .flags = Hex(flags)};
            counter = static_cast<std::int32_t>(Hex(count));
        }
        else if (kind == "ctor")
        {
            std::string state;
            words >> state;
            EXPECT_EQ(random.State(), Hex(state)) << where << ": el rand() del constructor";
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.position[k]), Bits(next())) << where << ": la posición " << k;
            }
            EXPECT_EQ(Bits(spirit.scale), Bits(next())) << where;
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.light[k]), Bits(next())) << where << ": la luz";
            }
            EXPECT_EQ(Bits(spirit.speed), Bits(next())) << where;
            EXPECT_EQ(Bits(spirit.alpha), Bits(next())) << where;
            int state8 = 0;
            int action = 0;
            words >> state8 >> action;
            EXPECT_EQ(spirit.state, state8) << where;
            EXPECT_EQ(spirit.animation.action, action) << where;
            EXPECT_EQ(Bits(spirit.animation.frame), Bits(next())) << where;
            std::string far;
            words >> far;
            EXPECT_EQ(spirit.far, static_cast<std::int32_t>(Hex(far))) << where;
            if (start == "near")
            {
                spirit.position = glm::vec3(OwnerPosition.x, OwnerPosition.y,
                                            static_cast<float>(static_cast<double>(OwnerPosition.z) + 250.0));
            }
            if (start == "yaw180")
            {
                spirit.angles.z = 180.0f;
            }
            if (start == "low")
            {
                spirit.position = glm::vec3(OwnerPosition.x, OwnerPosition.y,
                                            static_cast<float>(static_cast<double>(OwnerPosition.z) - 300.0));
            }
            spirit.pose = FakePose();
        }
        else if (kind == "step")
        {
            if (sparked)
            {
                EXPECT_FALSE(particles->All()[0].alive) << where << ": nació una chispa que el original no";
            }
            ++step;
            ++steps;
            particles->Clear();
            const bool shout =
                Client::Pets::StepDarkSpirit(spirit, skeleton, owner, 0x37, *particles, 0.0f, random, counter).shouts;
            sparked = true;
            std::string state;
            words >> state;
            EXPECT_EQ(random.State(), Hex(state)) << where << ": el rand()";
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.position[k]), Bits(next())) << where << ": la posición " << k;
            }
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.angles[k]), Bits(next())) << where << ": los ángulos " << k;
            }
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.direction[k]), Bits(next())) << where << ": la dirección " << k;
            }
            EXPECT_EQ(Bits(spirit.speed), Bits(next())) << where << ": la velocidad";
            int state8 = 0;
            int action = 0;
            words >> state8 >> action;
            EXPECT_EQ(spirit.state, state8) << where << ": el estado";
            EXPECT_EQ(spirit.animation.action, action) << where << ": la acción";
            EXPECT_EQ(Bits(spirit.animation.frame), Bits(next())) << where << ": el frame";
            int far = 0;
            std::string sound;
            words >> far >> sound;
            EXPECT_EQ(spirit.far, far) << where << ": el contador";
            EXPECT_EQ(shout, sound == "1d1") << where << ": el grito";
            shouts += shout ? 1u : 0u;
        }
        else if (kind == "spark")
        {
            sparked = false;
            const std::array<std::uint32_t, 30> got = WordsOf(particles->All()[0]);
            for (std::size_t k = 0; k < got.size(); ++k)
            {
                std::string value;
                words >> value;
                EXPECT_EQ(got[k], Hex(value)) << where << ": la chispa, palabra " << k;
            }
            ++sparks;
        }
        if (HasFailure())
        {
            break;
        }
    }
    EXPECT_EQ(cases, 8u);
    EXPECT_EQ(steps, 1740u);
    EXPECT_EQ(sparks, 1600u);
    EXPECT_GE(shouts, 1u);
}

// The owner's own bones of make_raven_safe_zone_vectors.py: a rotation of 0.6 and 0.8 about z and bone i at
// (−40 + 3i, 25 − 2i, 90 + 4i).
std::vector<Client::Math::BoneTransform> OwnerPose()
{
    constexpr std::size_t OwnerBones = 60;
    std::vector<Client::Math::BoneTransform> pose(OwnerBones);
    for (std::size_t i = 0; i < OwnerBones; ++i)
    {
        const auto k = static_cast<float>(i);
        const std::array<float, 12> rows{0.6f, -0.8f, 0.0f, -40.0f + (3.0f * k), 0.8f, 0.6f, 0.0f, 25.0f - (2.0f * k),
                                         0.0f, 0.0f,  1.0f, 90.0f + (4.0f * k)};
        for (int row = 0; row < 3; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                pose[i][column][row] = rows[static_cast<std::size_t>((row * 4) + column)];
            }
        }
    }
    return pose;
}

std::uint8_t ZoneAt(const std::vector<std::pair<std::size_t, int>>& zones, std::size_t step)
{
    int zone = 0;
    for (const auto& [from, value] : zones)
    {
        if (step >= from)
        {
            zone = value;
        }
    }
    return static_cast<std::uint8_t>(zone);
}

// 0x416a20 in the safe zone (Q-C412 to Q-C414), against the real emulated code (raven_safe_zone.txt, from
// make_raven_safe_zone_vectors.py): it enters the zone from far and descends (state 4) speeding up until the distance
// counter brings it, perches (3) on the owner's bone 37 with the shared model's scale and position, leaves the zone
// (0) and comes back; it perches right away from beside the owner; with pet 0x1a04 on map 0 it flies at 350; and
// +0x3e2 at 2 is not the safe zone. Bit for bit, step by step.
TEST(DarkSpiritTest, TheSafeZoneStepMatchesTheBinary)
{
    std::ifstream file(Client::Tests::World55VectorsDir() / "raven_safe_zone.txt");
    ASSERT_TRUE(file);
    std::string line;
    ASSERT_TRUE(std::getline(file, line));
    ASSERT_EQ(line, "raven-safe-zone 1");
    const Client::Models::Skeleton skeleton = RavenSkeleton();
    const std::vector<Client::Math::BoneTransform> ownerPose = OwnerPose();
    Terrain terrain;
    terrain.Build(3, 5);
    CrtRandom random;
    DarkSpirit spirit;
    Client::Pets::DarkSpiritOwner owner;
    std::uint8_t map = 0;
    std::string start;
    std::vector<std::pair<std::size_t, int>> zones;
    auto particles = std::make_unique<Client::Particles::Particles>();
    std::size_t cases = 0;
    std::size_t steps = 0;
    std::size_t step = 0;
    std::array<std::size_t, 5> seenStates{};
    while (std::getline(file, line) && line != "end")
    {
        std::istringstream words(line);
        std::string kind;
        words >> kind;
        const auto next = [&words]()
        {
            std::string value;
            words >> value;
            return std::bit_cast<float>(Hex(value));
        };
        const std::string where = "caso " + std::to_string(cases) + ", paso " + std::to_string(step);
        if (kind == "case")
        {
            ++cases;
            step = 0;
            std::string seed;
            std::string mapWord;
            std::string pet;
            int cellX = 0;
            int cellY = 0;
            words >> seed >> mapWord >> cellX >> cellY >> start >> pet;
            const float scale = next();
            glm::vec3 origin{};
            for (int k = 0; k < 3; ++k)
            {
                origin[k] = next();
            }
            int total = 0;
            words >> total;
            zones.clear();
            std::string zone;
            while (words >> zone)
            {
                const std::size_t colon = zone.find(':');
                zones.emplace_back(std::stoul(zone.substr(0, colon)), std::stoi(zone.substr(colon + 1)));
            }
            map = static_cast<std::uint8_t>(Hex(mapWord));
            random = CrtRandom(Hex(seed));
            const double ground = Client::Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes,
                                                                   static_cast<float>((cellX * 100) + 50),
                                                                   static_cast<float>((cellY * 100) + 50));
            spirit = Client::Pets::CreateDarkSpirit(cellX, cellY, ground, random);
            owner = Client::Pets::DarkSpiritOwner{.position = OwnerPosition,
                                                  .flags = 0,
                                                  .angles = {3.0f, 0.0f, 188.0f},
                                                  .pet = static_cast<std::uint16_t>(Hex(pet)),
                                                  .safeZone = 0,
                                                  .pose = ownerPose,
                                                  .modelScale = scale,
                                                  .modelOrigin = origin};
        }
        else if (kind == "ctor")
        {
            std::string state;
            words >> state;
            EXPECT_EQ(random.State(), Hex(state)) << where << ": el rand() del constructor";
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.position[k]), Bits(next())) << where << ": la posición " << k;
            }
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.angles[k]), Bits(next())) << where << ": los ángulos " << k;
            }
            EXPECT_EQ(Bits(spirit.speed), Bits(next())) << where;
            if (start == "near")
            {
                spirit.position = glm::vec3(OwnerPosition.x, OwnerPosition.y,
                                            static_cast<float>(static_cast<double>(OwnerPosition.z) + 250.0));
            }
            spirit.pose = FakePose();
        }
        else if (kind == "step")
        {
            owner.safeZone = ZoneAt(zones, step);
            ++step;
            ++steps;
            particles->Clear();
            const bool shout =
                Client::Pets::StepDarkSpirit(spirit, skeleton, owner, map, *particles, 0.0f, random, 0x12345677).shouts;
            std::string state;
            words >> state;
            EXPECT_EQ(random.State(), Hex(state)) << where << ": el rand()";
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.position[k]), Bits(next())) << where << ": la posición " << k;
            }
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.angles[k]), Bits(next())) << where << ": los ángulos " << k;
            }
            for (int k = 0; k < 3; ++k)
            {
                EXPECT_EQ(Bits(spirit.direction[k]), Bits(next())) << where << ": la dirección " << k;
            }
            EXPECT_EQ(Bits(spirit.speed), Bits(next())) << where << ": la velocidad";
            int state8 = 0;
            int action = 0;
            words >> state8 >> action;
            EXPECT_EQ(spirit.state, state8) << where << ": el estado";
            EXPECT_EQ(spirit.animation.action, action) << where << ": la acción";
            EXPECT_EQ(Bits(spirit.animation.frame), Bits(next())) << where << ": el frame";
            int far = 0;
            std::string sound;
            words >> far >> sound;
            EXPECT_EQ(spirit.far, far) << where << ": el contador";
            EXPECT_EQ(shout, sound == "1d1") << where << ": el grito";
            if (spirit.state < seenStates.size())
            {
                ++seenStates[spirit.state];
            }
        }
        if (HasFailure())
        {
            break;
        }
    }
    EXPECT_EQ(cases, 4u);
    EXPECT_EQ(steps, 610u);
    EXPECT_GT(seenStates[3], 100u) << "posado";
    EXPECT_GT(seenStates[4], 100u) << "bajando";
}

// 0x415be0 stores the terrain height as a float (0x415ea7) and 0x4169ec adds 300 from there: f(f(h) + 300), not
// f(h + 300). The cells go through `and 0xff` (0x415c25): 259 is 3.
TEST(DarkSpiritTest, TheBirthRoundsTheGroundFirstAndWrapsTheCells)
{
    CrtRandom random(1);
    const DarkSpirit spirit = Client::Pets::CreateDarkSpirit(259, 1, 450.00003069877624, random);
    EXPECT_EQ(spirit.position.x, 350.0f);
    EXPECT_EQ(spirit.position.y, 150.0f);
    EXPECT_EQ(spirit.position.z, 750.0f) << "f(f(h) + 300); con f(h + 300) daría 750,00006";
}

// 0x4167b0 closes the owner's Y, then its X, then 0x415be0 the counter: that close leaves rand() 9 to 12 & 0xff in
// 0x7d3a0f0, the first one lowest.
TEST(DarkSpiritTest, TheBirthLeavesTheCounterCloseInTheVariable)
{
    CrtRandom random(1);
    CrtRandom replay(1);
    replay.Discard(8);
    std::uint32_t expected = 0;
    for (std::uint32_t index = 0; index < 4; ++index)
        expected |= (static_cast<std::uint32_t>(replay.Next()) & 0xffu) << (8u * index);
    std::uint32_t left = 0;

    static_cast<void>(Client::Pets::CreateDarkSpirit(3, 1, 450.0, random, {.counterLeft = &left}));

    EXPECT_EQ(left, expected);
    EXPECT_EQ(random.State(), replay.State());
}

// 0x418365: a raven outside the trapezoid goes at speed 3 and, except in state 4, to state 0.
TEST(DarkSpiritTest, OutOfTheViewItSlowsDownAndForgetsItsState)
{
    DarkSpirit spirit;
    spirit.position = {50.0f, 50.0f, 750.0f};
    EXPECT_TRUE(Client::Actors::Drawing::DarkSpiritSeen(spirit, Client::Terrain::TerrainPolygon{.everything = true}));
    const auto far =
        Client::Terrain::TerrainPolygonOf(Client::Terrain::CullingScene::Game, 0, {14350.0f, 12050.0f, 165.0f}, -45.0f);
    EXPECT_FALSE(Client::Actors::Drawing::DarkSpiritSeen(spirit, far));
    spirit.state = 1;
    Client::Actors::Drawing::MissTheView(spirit);
    EXPECT_EQ(spirit.speed, 3.0f);
    EXPECT_EQ(spirit.state, 0);
    spirit.state = 4;
    Client::Actors::Drawing::MissTheView(spirit);
    EXPECT_EQ(spirit.state, 4);
}

// 0x417791: with the state past 0x417f0c's table, the action on turning around is 0.
TEST(DarkSpiritTest, AStateBeyondTheTableTakesActionZero)
{
    const Client::Models::Skeleton skeleton = RavenSkeleton();
    auto particles = std::make_unique<Client::Particles::Particles>();
    DarkSpirit spirit;
    spirit.position = OwnerPosition + glm::vec3(0.0f, 0.0f, 350.0f);
    spirit.state = 6;
    spirit.animation.action = 1;
    spirit.animation.frame = 3.9f;
    CrtRandom random(5);
    (void)Client::Pets::StepDarkSpirit(spirit, skeleton,
                                       Client::Pets::DarkSpiritOwner{.position = OwnerPosition, .flags = 0}, 0x37,
                                       *particles, 0.0f, random, 1);
    EXPECT_EQ(spirit.animation.action, 0);
}

// Q-C131: on map 0x37 it circles at 350 above the owner; on the others, at 250. The mean height above the owner, from
// beside it and past the climb, with the same seed.
TEST(DarkSpiritTest, ItFliesHigherInTheLoginMap)
{
    const Client::Models::Skeleton skeleton = RavenSkeleton();
    const auto meanHeight = [&skeleton](std::uint8_t map)
    {
        auto particles = std::make_unique<Client::Particles::Particles>();
        DarkSpirit spirit;
        spirit.position = OwnerPosition + glm::vec3(0.0f, 0.0f, 250.0f);
        CrtRandom random(77);
        double sum = 0.0;
        int count = 0;
        for (int step = 0; step < 3000; ++step)
        {
            particles->Clear();
            (void)Client::Pets::StepDarkSpirit(spirit, skeleton,
                                               Client::Pets::DarkSpiritOwner{.position = OwnerPosition, .flags = 0},
                                               map, *particles, 0.0f, random, 1);
            if (step >= 500)
            {
                sum += static_cast<double>(spirit.position.z - OwnerPosition.z);
                ++count;
            }
        }
        return sum / count;
    };
    const double login = meanHeight(0x37);
    const double other = meanHeight(0);
    EXPECT_GT(login, 350.0);
    EXPECT_LT(login, 500.0);
    EXPECT_GT(login - other, 75.0);
}

// What one 40 ms step on a mark moved the raven 12 forward, turned it 12° and advanced its frame 0.4.
DarkSpirit MovedByAStep(const Client::Kernel::StepTime& time, const Client::Pets::DarkSpiritStepped& stepped = {})
{
    DarkSpirit spirit;
    spirit.animation.action = 1;
    const Client::Pets::DarkSpiritBefore before = Client::Pets::BeforeTheRavensStep(spirit);
    spirit.position.y = 12.0f;
    spirit.angles.z = 12.0f;
    spirit.animation.frame = 0.4f;
    Client::Pets::SpreadTheRavensStep(spirit, before, stepped, time);
    return spirit;
}

// ADR 0030: at 60 the raven keeps 5/12 of what its step on a mark changed, and goes on with as much in each step up to
// the next mark.
TEST(DarkSpiritTest, AtSixtyTheRavenFliesInEveryStep)
{
    const Client::Kernel::StepTime time(Client::Kernel::StepRate::Sixty);
    const Client::Models::Skeleton skeleton = RavenSkeleton();
    DarkSpirit spirit = MovedByAStep(time);
    EXPECT_FLOAT_EQ(spirit.position.y, 5.0f);
    EXPECT_FLOAT_EQ(spirit.angles.z, 5.0f);
    EXPECT_FLOAT_EQ(spirit.animation.frame, 0.4f * 5.0f / 12.0f);
    Client::Pets::GoOnWithTheRavensStep(spirit, skeleton, {}, time);
    EXPECT_FLOAT_EQ(spirit.position.y, 10.0f);
    EXPECT_FLOAT_EQ(spirit.angles.z, 10.0f);
    EXPECT_FLOAT_EQ(spirit.animation.frame, 0.4f * 10.0f / 12.0f);
}

TEST(DarkSpiritTest, AtTwentyFiveTheRavenKeepsTheWholeStep)
{
    const DarkSpirit spirit = MovedByAStep(Client::Kernel::StepTime(Client::Kernel::StepRate::Original));
    EXPECT_EQ(spirit.position.y, 12.0f);
    EXPECT_EQ(spirit.angles.z, 12.0f);
    EXPECT_EQ(spirit.animation.frame, 0.4f);
}

// A jump next to the owner is not spread: the raven is there at once and waits for the next mark.
TEST(DarkSpiritTest, AtSixtyTheJumpIsNotSpread)
{
    const Client::Kernel::StepTime time(Client::Kernel::StepRate::Sixty);
    DarkSpirit spirit = MovedByAStep(time, {.jumps = true});
    EXPECT_EQ(spirit.position.y, 12.0f);
    Client::Pets::GoOnWithTheRavensStep(spirit, RavenSkeleton(), {}, time);
    EXPECT_EQ(spirit.position.y, 12.0f);
}
} // namespace
