#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Tables/PlayerModels.h"
#include "Tables/ModelSlot.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Models/LogicalAccess.h"
#include "Math/HalfLifeMath.h"
#include "Math/OriginalRotation.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Actors/CharacterStep.h"
#include "Kernel/DrawTailState.h"
#include "Monsters/MonsterAttackStep.h"
#include "Monsters/MonsterCreation.h"
#include "FrontEnd/SelectionState.h"
#include "Session/CharacterStepHooks.h"
#include "Session/ModuleStates.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Camera/GameCamera.h"
#include "Particles/Particles.h"
#include "Effects/ModelEffects.h"
#include "Terrain/WorldTerrain.h"
#include "Effects/WizardModelEffects.h"
#include "Audio/SoundId.h"

#include "Session/RuntimeStates.h"
#include "Maps/MapId.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/ItemSetFiles.h"
#include "support/LentWorld.h"
#include "support/PlayerActors.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Client::Monsters::StepTheAttackCases: the monster cases of 0x4f5b70 (CL9 milestone 3, phase 2e-B) on created
// monsters (0x5141e0) with the repo's Data: the helpers of Kalima (24 and 36), the siege (30), 33 and 54, 35 and
// Crywolf (34), the switch on +0x376 and the two of the tail (0x11 and 3), with the same types in Lorencia (0) and
// Devias (2). The keys are made up; the creation loads the models from the repo's Data (0x612d90, CL9 milestone 2)
// with a fake texture table, and those it does not load take the 0x20a skeleton from the map's library. 06, "Los
// casos de los monstruos (0x4f5b70)".
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ActorState;

constexpr std::uint32_t Seed = 0x0c19;
constexpr std::int32_t MonsterKey = 0x0456;
// A read of +0x38e (0x517630 and its inline copies): one rand() when it closes at 0.
constexpr int SkillRead = 1;
constexpr int OwnRecord = Client::Models::OwnRecordCloseRandoms;
// The tail with the target in the pool, without 0x11 or 3 in +0x38e: the reads of 0x4f811b and 0x4f8a2c.
constexpr int Tail = 2 * SkillRead;
// 0x533bc2 and 0x533bf9: the 0x60f/7's delay and drift.
constexpr int WandererDraws = 2;
// '2' in +0x38e.
constexpr std::uint8_t CaseSkill = 0x32;
constexpr std::uint16_t NoTarget = 0xffff;
// A hero slot far from the created monster (the first free one in the pool).
constexpr std::size_t HeroAway = 399;
// The creation of the 0xf5 (0x5192ed): the scale, three rand() of the point and one of the fall before the joint
// 0x618/5, which stops (0x5193d6, CL11's joints batch).
constexpr int BlastDraws = 5;
// 0x41ed10(0x7a) of the child 0x105/1 of each 0x106/1 (0x51a08f).
constexpr std::int32_t StabSound = 0x7a;

// The burst of 0x51fff0 (eight 0x40) and the five 0x106/1 of 0x4f79db, each with its child's sound.
std::vector<std::int32_t> FiveStabSounds()
{
    std::vector<std::int32_t> sounds(8, 0x40);
    sounds.insert(sounds.end(), 5, StabSound);
    return sounds;
}

int DrawsSince(std::uint32_t state, const CrtRandom& random)
{
    constexpr int Limit = 100'000;
    CrtRandom probe(state);
    int draws = 0;
    while (probe.State() != random.State() && draws < Limit)
    {
        static_cast<void>(probe.Next());
        ++draws;
    }
    return draws;
}

std::uint32_t SeedForSecondRandomParity(bool odd)
{
    for (std::uint32_t seed = 1; seed < 1000; ++seed)
    {
        CrtRandom probe(seed);
        static_cast<void>(probe.Next());
        if (((probe.Next() & 1) != 0) == odd)
            return seed;
    }
    return Seed;
}

// The 0x20a skeleton for the models the creation does not load (the map's library, behind AssetsState::fauna).
class AnyModels final : public Client::Models::IModelLibrary
{
public:
    [[nodiscard]] const Client::Data::Models::Model* Find(Client::Models::ModelId /*model*/) const override
    {
        return nullptr;
    }
    [[nodiscard]] const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId /*model*/) const override
    {
        return &skeleton;
    }
    [[nodiscard]] std::span<const Client::Render::TextureSlot>
    MeshTextures(Client::Models::ModelId /*model*/) const override
    {
        return {};
    }

    Client::Models::Skeleton skeleton = Client::Tests::PlayerActionsSkeleton();
};

// The game world, on the heap: WorldState weighs about 350 KB.
struct Game
{
    // 0x612d90 uploads the textures of the models it loads through the table the game binds (CL9 milestone 2).
    Game()
    {
        states.assets.fauna.TextureTable().Bind(store);
        Client::Tests::LendTheWorldPorts(world);
    }
    Client::Kernel::WorldEntryResources Resources()
    {
        return {.world = world,
                .selection = selection,
                .dataRoot = dataRoot,
                .cloth = cloth,
                .camera = camera,
                .cameraInput = input,
                .models = models,
                .items = &items,
                .itemSetTables = &sets,
                .log = log,
                .states = &states};
    }
    // Before the world: FaunaModels releases its textures when destroyed.
    Client::Tests::FakeTextureStore store;
    Client::Kernel::WorldState world;
    Client::Session::ModuleStates states;
    std::filesystem::path dataRoot;
    Client::FrontEnd::SelectionState selection{world, world.States().guild};
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput input;
    Client::Models::ClothWorld cloth{.random = CrtRandom(Seed)};
    AnyModels models;
    Client::Tables::ItemTable items = Client::Tests::ItemsMarking({});
    Client::Tables::ItemSetTables sets =
        Client::Tests::ItemSetTablesFrom(std::vector<std::byte>(Client::Tables::ItemSetTypeTableSize),
                                         std::vector<std::byte>(Client::Tables::ItemSetOptionTableSize));
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Particles::Particles particles;
    std::vector<Client::Kernel::JointState> joints{};
};

// A created monster with +0x381, the action (+0x111), +0x38e and the target (+0x3a4), and what 0x4f5b70 does without
// its rand(): the stop (the error's prefix, empty without a stop), the rand() and the sounds. `kind` and `model`
// override the +0x376 and the type of those the creation stops at (the 0x618 joints of types 0x35 to 0x3f, CL11).
struct Probe
{
    std::string_view name{};
    std::int32_t type = 0;
    std::uint8_t step = 0;
    std::uint8_t action = 3;
    std::uint8_t skill = 0;
    std::string_view cut{};
    int draws = 0;
    std::vector<std::int32_t> sounds{};
    std::uint16_t target = 0;
    std::optional<std::uint16_t> kind{};
    std::optional<std::uint16_t> model{};
    std::optional<std::uint16_t> right{};
    std::optional<std::uint8_t> bone{};
    // The free places of the step's joint table (0x74a8d78): the 0x106/1 of the switch batch (CL11) ask for their child
    // 0x105/1's joints 0x610/0..3, and the 0xf5 for 0x618/5. Without a table, the step stops there.
    std::size_t joints = 0;
};

// The places of the game's joint table (GameDrawTailState::joints).
constexpr std::size_t JointTable = 500;

class MonsterAttackCasesTest : public Client::Tests::GoldenDataTest
{
protected:
    // The terrain of `terrain` with the map at `map`: the repo's Data lacks 35's World36.
    void Load(std::uint8_t map, std::uint8_t terrain)
    {
        game = std::make_unique<Game>();
        auto loaded = Client::Terrain::LoadWorldTerrain(m_dataRoot, terrain);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        game->states.terrain.current = std::move(loaded).Value();
        game->world.CurrentMap() = Client::Maps::MapId{map};
        game->dataRoot = m_dataRoot;
    }
    void Load(std::uint8_t map)
    {
        Load(map, map);
    }

    // The creation of `type` at (100, 100), only in the pool.
    ActorState& Create(std::int32_t type)
    {
        for (ActorState& actor : game->world.Actors())
            actor.alive = false;
        const auto created = Client::Monsters::CreateMonster(type, 100, 100, MonsterKey, game->Resources());
        EXPECT_TRUE(created.HasValue()) << (created.HasValue() ? "" : created.Error());
        slot = created.HasValue() ? created.Value() : 0;
        return game->world.Actors()[slot];
    }

    ActorState& Prepare(const Probe& probe)
    {
        ActorState& monster = Create(probe.type);
        if (probe.kind)
            monster.word376 = *probe.kind;
        if (probe.model)
            monster.type = *probe.model;
        if (probe.right)
            monster.hands[0].model = *probe.right;
        if (probe.bone)
            monster.hands[0].bone = *probe.bone;
        monster.byte381 = probe.step;
        monster.animation.action = probe.action;
        monster.byte38e = probe.skill;
        monster.byte38eAccesses = 0;
        monster.attackTarget = probe.target;
        game->joints.assign(probe.joints, Client::Kernel::JointState{});
        return monster;
    }

    Client::Core::Expected<void, std::string> Step(ActorState& monster, float leftoverSpeed = 0.0f)
    {
        sounds.clear();
        soundDraws.clear();
        before = game->cloth.random.State();
        const Client::Actors::CharacterStepContext context{.world = game->world,
                                                           .random = game->cloth.random,
                                                           .models = &game->models,
                                                           .terrain = &game->states.terrain.current,
                                                           .particles = withParticles ? &game->particles : nullptr,
                                                           .joints = game->joints,
                                                           .soundRequest =
                                                               [this](Client::Audio::SoundId sound)
                                                           {
                                                               sounds.push_back(sound.Value());
                                                               soundDraws.push_back(Draws());
                                                           },
                                                           .hooks = &stepHooks};
        return Client::Monsters::StepTheAttackCases(monster, slot, context,
                                                    withMonsters ? &game->states.monsters : nullptr, leftoverSpeed);
    }

    [[nodiscard]] int Draws() const
    {
        return DrawsSince(before, game->cloth.random);
    }

    void FillModelEffectPoolExceptLast(std::size_t freeSlots)
    {
        auto effects = game->world.Map().effects.Effects();
        for (Client::Effects::ModelEffect& effect : effects)
            effect.alive = true;
        for (std::size_t effectSlot = 0; effectSlot < freeSlots; ++effectSlot)
            effects[effects.size() - effectSlot - 1].alive = false;
    }

    void SaturatePools()
    {
        FillModelEffectPoolExceptLast(0);
        for (Client::Particles::Particle& particle : game->particles.All())
            particle.alive = true;
        game->joints.assign(1, Client::Kernel::JointState{});
        game->joints.front().alive = true;
    }

    void SetPoolAvailability(bool modelsFull, bool particlesFull, bool jointsFull)
    {
        FillModelEffectPoolExceptLast(modelsFull ? 0 : 1);
        for (Client::Particles::Particle& particle : game->particles.All())
            particle.alive = particlesFull;
        game->joints.assign(1, Client::Kernel::JointState{});
        game->joints.front().alive = jointsFull;
    }

    void SetFreeParticleSlots(std::size_t freeSlots)
    {
        auto particles = game->particles.All();
        for (Client::Particles::Particle& particle : particles)
            particle.alive = true;
        for (std::size_t freeSlot = 0; freeSlot < freeSlots; ++freeSlot)
            particles[particles.size() - freeSlot - 1].alive = false;
    }

    void ExpectWithOnlyModelPoolFull(const Probe& probe)
    {
        SCOPED_TRACE(probe.name);
        ActorState& monster = Prepare(probe);
        ASSERT_NE(game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(monster.type)}),
                  nullptr);
        SetPoolAvailability(true, false, false);
        EXPECT_TRUE(std::all_of(game->world.Map().effects.Effects().begin(), game->world.Map().effects.Effects().end(),
                                [](const auto& effect) { return effect.alive; }));
        EXPECT_TRUE(std::any_of(game->particles.All().begin(), game->particles.All().end(),
                                [](const auto& particle) { return !particle.alive; }));
        ASSERT_EQ(game->joints.size(), 1u);
        EXPECT_FALSE(game->joints.front().alive);
        const auto stepped = Step(monster);
        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.sounds);
    }

    void ExpectWithOnlyJointPoolFull(const Probe& probe)
    {
        SCOPED_TRACE(probe.name);
        ActorState& monster = Prepare(probe);
        ASSERT_NE(game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(monster.type)}),
                  nullptr);
        SetPoolAvailability(false, false, true);
        EXPECT_TRUE(std::any_of(game->world.Map().effects.Effects().begin(), game->world.Map().effects.Effects().end(),
                                [](const auto& effect) { return !effect.alive; }));
        EXPECT_TRUE(std::any_of(game->particles.All().begin(), game->particles.All().end(),
                                [](const auto& particle) { return !particle.alive; }));
        ASSERT_EQ(game->joints.size(), 1u);
        EXPECT_TRUE(game->joints.front().alive);
        const auto stepped = Step(monster);
        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.sounds);
    }

    void ExpectSaturated(const Probe& probe)
    {
        SCOPED_TRACE(probe.name);
        ActorState& monster = Prepare(probe);
        ASSERT_NE(game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(monster.type)}),
                  nullptr);
        SaturatePools();

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.sounds);
    }

    void Expect(const Probe& probe)
    {
        SCOPED_TRACE(probe.name);
        ActorState& monster = Prepare(probe);
        const auto stepped = Step(monster);
        if (probe.cut.empty())
        {
            EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        }
        else
        {
            EXPECT_TRUE(!stepped.HasValue() && stepped.Error().starts_with(probe.cut))
                << (stepped.HasValue() ? std::string("sin corte") : stepped.Error());
        }
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.sounds);
    }

    // The same types in Lorencia and Devias, without their map's helper: with no case on +0x376, they go to the tail.
    void ExpectTheTailIn(std::uint8_t map, const std::vector<std::int32_t>& types)
    {
        Load(map);
        for (const std::int32_t type : types)
            Expect(Probe{.name = "en Lorencia o Devias", .type = type, .step = 14, .draws = Tail});
    }

    std::unique_ptr<Game> game;
    std::size_t slot = 0;
    std::uint32_t before = 0;
    std::vector<std::int32_t> sounds;
    std::vector<int> soundDraws;
    bool withParticles = true;
    bool withMonsters = true;
    Client::Session::CharacterStepHooks stepHooks;
};

// 0x43a7a0 in Kalima (24 to 29 and 36): all its cases leave without the tail; particle 0x600/1 is born at 14
// (0x43a861 and 0x43abd9, on the target or the hero, with its rotation's rand() % 360 at 0x5431a1) and the effects of
// other batches stop after the +0x38e read and their helper's rand(). The wizard ones are created: 0xcb/3 and 0xcc/4
// of 0x439cd0 without rand(), the three 0xc2/7 of 0x43b18f with two rand() % 200 and the creation's five each; ring
// 0xc2/8 of 0x439bd0 (rand() % 360) creates its five fires, with four rand() and joint 0x5f2/0 (0x51b268, without
// rand()) each, and asks for sound 0x1e0; the three rings 0x11b/1 of 0x439b20 are created without rand(). Outside,
// the same types go to the tail.
TEST_F(MonsterAttackCasesTest, TheKalimaMonstersLeaveWithoutTheTail)
{
    constexpr int Fires = 5, FireDraws = 4;
    constexpr std::int32_t BurstSound = 0x1e0;
    constexpr int RingDraws = 1;
    const std::vector<Probe> probes{
        {.name = "0x90 en 13", .type = 0x90, .step = 13},
        {.name = "0x90 en 14", .type = 0x90, .step = 14, .draws = RingDraws},
        {.name = "0x92 en 14", .type = 0x92, .step = 14, .draws = RingDraws},
        {.name = "0x91 con 1 en 13",
         .type = 0x91,
         .step = 13,
         .skill = 1,
         .draws = SkillRead + 1 + Fires * FireDraws,
         .sounds = {BurstSound}},
        {.name = "0x91 con 0x37 en 13", .type = 0x91, .step = 13, .skill = 0x37, .draws = SkillRead, .sounds = {0x1df}},
        {.name = "0x91 con 0xc8 en 13", .type = 0x91, .step = 13, .skill = 0xc8, .draws = SkillRead},
        {.name = "0x91 con 1 en 12", .type = 0x91, .step = 12, .skill = 1, .draws = SkillRead},
        {.name = "0x91 en la 4 y en 14", .type = 0x91, .step = 14, .action = 4, .draws = SkillRead + 1 + 0xf08},
        {.name = "0x93 en la 4 y en 14", .type = 0x93, .step = 14, .action = 4},
        {.name = "0x93 en la 3 y en 14", .type = 0x93, .step = 14},
        {.name = "0x94 con 0x11 en 14", .type = 0x94, .step = 14, .skill = 0x11, .draws = SkillRead + 1 + 0xf08},
        {.name = "0x94 con 0x11 en 13", .type = 0x94, .step = 13, .skill = 0x11, .draws = SkillRead},
        {.name = "0x95 con 1 en 14", .type = 0x95, .step = 14, .skill = 1, .draws = SkillRead + 3 * (2 + 5)},
        {.name = "0x95 con 0x11 en 14",
         .type = 0x95,
         .step = 14,
         .skill = 0x11,
         .draws = SkillRead,
         .joints = JointTable},
        {.name = "0x95 con 0x11 en 14 sin blanco",
         .type = 0x95,
         .step = 14,
         .skill = 0x11,
         .draws = SkillRead,
         .target = NoTarget},
        {.name = "0xa0 en la 3 y en 13", .type = 0xa0, .step = 13},
        {.name = "0xa0 en la 4 y en 13", .type = 0xa0, .step = 13, .action = 4},
        {.name = "0xa1 en la 3 y en 7", .type = 0xa1, .step = 7, .draws = SkillRead + 1 + 0xf08},
        {.name = "0xa1 en la 3 y en 13", .type = 0xa1, .step = 13, .draws = SkillRead},
        {.name = "0xa1 en la 4 y en 13", .type = 0xa1, .step = 13, .action = 4, .draws = SkillRead},
        {.name = "0x113 con 1 en 13",
         .type = 0x113,
         .step = 13,
         .skill = 1,
         .draws = SkillRead + 1 + Fires * FireDraws,
         .sounds = {BurstSound}},
        {.name = "0x113 en la 3 y en 13", .type = 0x113, .step = 13, .draws = SkillRead}};
    for (const std::uint8_t map : {std::uint8_t{24}, std::uint8_t{36}})
    {
        SCOPED_TRACE(map);
        Load(map);
        // The hero far from the monster's slot: the 0xf6/0 of 0x43b5ac compares its owner with [0x743a170].
        game->world.SetHero(HeroAway);
        for (const Probe& probe : probes)
            Expect(probe);
    }
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        ExpectTheTailIn(map, {0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0xa0, 0xa1, 0x113});
    }
}

// 0x43b045..0x43b156: the 0x95 with 0x11 at 14 and the target of +0x3a4 in [0, 400) throws three 0x610/6 joints from
// bone 60's point (the same for the three) to the target's position, with it as owner, width 30, life 50 (the key),
// 16 points and speed 5; the z rotations are its own, that − 30 and that + 15. No rand() besides the +0x38e read.
TEST_F(MonsterAttackCasesTest, TheKalimaMageThrowsThreeBoltsAtItsTarget)
{
    Load(24);
    game->world.SetHero(HeroAway);
    constexpr std::uint16_t VictimSlot = 7;
    ActorState& monster =
        Prepare(Probe{.type = 0x95, .step = 14, .skill = 0x11, .target = VictimSlot, .joints = JointTable});
    monster.angles = {5.0f, 0.0f, 100.0f};
    // Bone 60 without rotation, shifted (12, −7, 45), with the type's model at scale 2 at (1000, 1100, 100): the point
    // is the translation times the scale plus the origin (0x4ec110 with the offset at 0).
    monster.bodyPose.assign(61, Client::Math::BoneTransform(1.0f));
    for (std::size_t bone = 0; bone < monster.bodyPose.size(); ++bone)
        monster.bodyPose[bone][3] = glm::vec3(static_cast<float>(bone), 0.0f, 0.0f);
    monster.bodyPose[60][3] = glm::vec3(12.0f, -7.0f, 45.0f);
    game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                           Client::Kernel::SharedModelPlacement{.scale = 2.0f, .origin = {1000.0f, 1100.0f, 100.0f}});
    ActorState& victim = game->world.Actors()[VictimSlot];
    victim.position = {1200.0f, 1300.0f, 140.0f};

    const auto stepped = Step(monster);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Draws(), SkillRead);
    const glm::vec3 bonePoint{1024.0f, 1086.0f, 190.0f};
    const std::array<float, 3> turns{100.0f, 70.0f, 85.0f};
    for (std::size_t bolt = 0; bolt < turns.size(); ++bolt)
    {
        SCOPED_TRACE(bolt);
        const Client::Kernel::JointState& joint = game->joints[bolt];
        ASSERT_TRUE(joint.alive);
        EXPECT_EQ(joint.type, 0x610);
        EXPECT_EQ(joint.subtype, 6);
        EXPECT_EQ(joint.ownerContext, &victim);
        EXPECT_EQ(joint.targetPosition, victim.position);
        EXPECT_EQ(joint.position, bonePoint);
        EXPECT_EQ(joint.angles, glm::vec3(5.0f, 0.0f, turns[bolt]));
        EXPECT_EQ(joint.width, 30.0f);
        EXPECT_EQ(joint.life, 50);
        EXPECT_EQ(joint.maximumCount, 16);
        EXPECT_EQ(joint.speed, 5.0f);
    }
    EXPECT_FALSE(game->joints[turns.size()].alive);
}

// 0x43ac07..0x43ac29: the seven +0x376 numbers that 0x43b8fc's table sends to 0x43abea (0x93, 0xb1, 0xb9, 0xc1,
// 0x107, 0x10f and 0x117), in action 4 and at 14, put the seamanFX 0x11a over themselves, with their angles (life 20,
// the light the creation overrides with (1, 1, 1) and the start at their place), without rand() of their own.
TEST_F(MonsterAttackCasesTest, TheKalimaSeamenRaiseTheSeamanEffectOverThemselves)
{
    Load(24);
    for (const std::uint16_t kind : std::array<std::uint16_t, 7>{0x93, 0xb1, 0xb9, 0xc1, 0x107, 0x10f, 0x117})
    {
        SCOPED_TRACE(kind);
        for (Client::Effects::ModelEffect& effect : game->world.Map().effects.Effects())
            effect.alive = false;
        ActorState& monster =
            Prepare(Probe{.name = "en la 4 y en 14", .type = 0x93, .step = 14, .action = 4, .kind = kind});
        monster.light = {0.2f, 0.3f, 0.4f};
        ASSERT_TRUE(Step(monster).HasValue());
        const auto effects = game->world.Map().effects.Effects();
        const auto seaman = std::find_if(effects.begin(), effects.end(),
                                         [](const auto& effect) { return effect.alive && effect.type == 0x11a; });
        ASSERT_NE(seaman, effects.end());
        EXPECT_EQ(seaman->transform.position, monster.position);
        EXPECT_EQ(seaman->start, monster.position);
        EXPECT_EQ(seaman->transform.angles, monster.angles);
        EXPECT_EQ(seaman->light, glm::vec3(1.0f));
        EXPECT_EQ(seaman->life, 20);
        EXPECT_EQ(Draws(), 0);
    }
}

// 0x43ab04..0x43ab6b: the 0x91 in action 4 and at 14 creates the earthquake 0xfa/1 and, with another slot, the 0x615
// over itself (life 10, +0x88 at 1, the position shifted (−25, −80, 0) rotated by its angles), without rand() of its
// own; then, +0x381 at 15.
TEST_F(MonsterAttackCasesTest, Kalima91CreatesTheStateOneEarthquakeAndTheThunder)
{
    constexpr std::uint8_t InitialStep = 14;
    constexpr std::uint8_t StoredStep = 15;
    constexpr std::uint8_t InitialOwnCount = 0x17;
    for (const std::size_t freeSlots : {0u, 1u, 2u})
    {
        for (const std::uint8_t initialDepth : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{255}})
        {
            SCOPED_TRACE(testing::Message()
                         << "slots libres " << freeSlots << ", depth " << static_cast<int>(initialDepth));
            Load(24);
            ActorState& monster = Prepare(
                Probe{.name = "0x91, acción 4, paso 14", .type = 0x91, .step = InitialStep, .action = 4, .target = 0});
            game->world.OwnRecordDepth() = initialDepth;
            game->world.OwnCharacter().bytef04 = InitialOwnCount;
            FillModelEffectPoolExceptLast(freeSlots);

            CrtRandom expectedRandom(game->cloth.random.State());
            static_cast<void>(expectedRandom.Next());
            const auto expectedSubtype = expectedRandom.Next() % 100;
            const auto stepped = Step(monster);

            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(monster.byte381, StoredStep);
            EXPECT_EQ(game->world.OwnRecordDepth(), initialDepth);
            EXPECT_EQ(game->world.OwnCharacter().bytef04,
                      static_cast<std::uint8_t>(InitialOwnCount + (freeSlots == 0 ? 0 : 1)));
            EXPECT_EQ(Draws(), SkillRead + (freeSlots == 0 ? 0 : 1 + (initialDepth == 0 ? 0xf08 : 0)));

            const auto effects = game->world.Map().effects.Effects();
            const auto thunder = std::find_if(effects.begin(), effects.end(),
                                              [](const auto& effect) { return effect.alive && effect.type == 0x615; });
            if (freeSlots == 2)
            {
                ASSERT_NE(thunder, effects.end());
                EXPECT_EQ(thunder->life, 10);
                EXPECT_EQ(thunder->state, 1);
                EXPECT_EQ(thunder->ownerContext, &monster);
                const glm::vec3 offset = Client::Math::OriginalVectorRotate(
                    {-25.0f, -80.0f, 0.0f}, Client::Math::OriginalAngleMatrix(monster.angles));
                EXPECT_EQ(thunder->transform.position,
                          (glm::vec3{static_cast<float>(static_cast<double>(offset.x) + monster.position.x),
                                     static_cast<float>(static_cast<double>(offset.y) + monster.position.y),
                                     static_cast<float>(static_cast<double>(offset.z) + monster.position.z)}));
            }
            else
            {
                EXPECT_EQ(thunder, effects.end());
            }
            const auto earthquake = std::find_if(effects.begin(), effects.end(), [](const auto& effect)
                                                 { return effect.alive && effect.type == 0xfa; });
            if (freeSlots == 0)
            {
                EXPECT_EQ(earthquake, effects.end());
            }
            else
            {
                ASSERT_NE(earthquake, effects.end());
                EXPECT_EQ(earthquake->state, 1);
                EXPECT_EQ(earthquake->subtype, expectedSubtype);
                EXPECT_TRUE(earthquake->hasOwner);
                EXPECT_EQ(earthquake->owner.type, &monster.type);
                EXPECT_EQ(earthquake->owner.angles, &monster.angles);
                EXPECT_EQ(Client::Effects::OwnerTypeOf(earthquake->owner), std::optional<std::uint16_t>{monster.type});
                const std::uint16_t initialType = monster.type;
                monster.type = 0x1777;
                EXPECT_EQ(Client::Effects::OwnerTypeOf(earthquake->owner),
                          std::optional<std::uint16_t>{std::uint16_t{0x1777}});
                monster.type = initialType;
            }
        }
    }
}

TEST_F(MonsterAttackCasesTest, KalimaA1BindsTheLiveEarthquakeOwnerForDrawing)
{
    Load(24);
    ActorState& monster = Prepare(Probe{.name = "Kalima a1, acción 3, paso 7", .type = 0xa1, .step = 7});
    const auto stepped = Step(monster);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    const auto effects = game->world.Map().effects.Effects();
    const auto quake = std::find_if(effects.begin(), effects.end(), [](const auto& effect)
                                    { return effect.alive && effect.type == Client::Effects::EarthquakeEffect; });
    ASSERT_NE(quake, effects.end());
    EXPECT_EQ(quake->state, 0);
    EXPECT_EQ(quake->ownerContext, &monster);
    EXPECT_EQ(quake->itemType, &monster.word8c);
    EXPECT_EQ(quake->itemLevel, &monster.byte8e);
    monster.word8c = 0x123;
    monster.byte8e = 7;
    EXPECT_EQ(*quake->itemType, 0x123);
    EXPECT_EQ(*quake->itemLevel, 7);
}

TEST_F(MonsterAttackCasesTest, KalimaSkipsEffectsWhenTheirOwnPoolIsFull)
{
    for (const std::uint16_t kind : {std::uint16_t{0x90}, std::uint16_t{0x92}})
    {
        SCOPED_TRACE(kind);
        Load(24);
        ActorState& monster = Prepare(Probe{.name = "Kalima 14 con partículas llenas", .type = kind, .step = 14});
        for (Client::Particles::Particle& particle : game->particles.All())
            particle.alive = true;

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(monster.byte381, 14);
        EXPECT_EQ(Draws(), 0);
        EXPECT_TRUE(sounds.empty());
    }
}

TEST_F(MonsterAttackCasesTest, Kalima95SkipsJointsWhenTheirPoolIsFullAndChecksTheTargetRange)
{
    struct Case
    {
        std::uint16_t target;
        bool jointsFull;
    };
    constexpr std::array cases{Case{0, true}, Case{399, true}, Case{400, false}, Case{NoTarget, false}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(testing::Message() << "target " << probe.target << ", joints llenos " << probe.jointsFull);
        Load(24);
        ActorState& monster = Prepare(Probe{
            .name = "Kalima 95 skill 0x11 en 14", .type = 0x95, .step = 14, .skill = 0x11, .target = probe.target});
        if (probe.jointsFull)
        {
            game->joints.assign(1, Client::Kernel::JointState{});
            game->joints.front().alive = true;
        }

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(monster.byte381, 14);
        EXPECT_EQ(Draws(), SkillRead);
        EXPECT_TRUE(sounds.empty());
    }
}

TEST_F(MonsterAttackCasesTest, Kalima95UsesTheStepAndModelPoolForItsSkillOneEffects)
{
    Load(24);
    ActorState& early =
        Prepare(Probe{.name = "Kalima 95 skill 1 en 13", .type = 0x95, .step = 13, .skill = 1, .target = 0});

    const auto earlyStep = Step(early);

    EXPECT_TRUE(earlyStep.HasValue()) << earlyStep.Error();
    EXPECT_EQ(early.byte381, 13);
    EXPECT_EQ(Draws(), SkillRead);
    EXPECT_TRUE(sounds.empty());

    Load(24);
    ActorState& full =
        Prepare(Probe{.name = "Kalima 95 skill 1 en 14 con modelos llenos", .type = 0x95, .step = 14, .skill = 1});
    FillModelEffectPoolExceptLast(0);

    const auto fullStep = Step(full);

    EXPECT_TRUE(fullStep.HasValue()) << fullStep.Error();
    EXPECT_EQ(full.byte381, 14);
    EXPECT_EQ(Draws(), SkillRead + 6);
    EXPECT_TRUE(sounds.empty());
}

TEST_F(MonsterAttackCasesTest, KalimaSkillEffectsContinueWhenTheModelPoolIsFull)
{
    struct Case
    {
        std::uint8_t skill;
        int draws;
        std::vector<std::int32_t> sounds;
    };
    const std::array cases{Case{1, 2, {0x1e0}}, Case{0x37, 1, {0x1df}}, Case{0xc8, 1, {}}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(static_cast<int>(probe.skill));
        Load(24);
        ActorState& monster = Prepare(Probe{.name = "0x91 paso 13", .type = 0x91, .step = 13, .skill = probe.skill});
        FillModelEffectPoolExceptLast(0);

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(monster.byte381, 13);
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.sounds);
    }
}

TEST_F(MonsterAttackCasesTest, KalimaOtherFamiliesSkipFullModelEffectsAndKeepTheirNativeStepStores)
{
    struct Case
    {
        std::int32_t type;
        std::uint8_t step;
        std::uint8_t action;
        std::uint8_t skill;
        std::uint8_t storedStep;
        int draws;
    };
    const std::array cases{Case{0xa0, 13, 3, 0, 15, 0}, Case{0xa1, 13, 3, 0, 15, SkillRead}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(probe.type);
        Load(24);
        ActorState& monster = Prepare(Probe{.name = "efectos de Kalima llenos",
                                            .type = probe.type,
                                            .step = probe.step,
                                            .action = probe.action,
                                            .skill = probe.skill});
        FillModelEffectPoolExceptLast(0);

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(monster.byte381, probe.storedStep);
        EXPECT_EQ(Draws(), probe.draws);
    }

    Load(24);
    ActorState& earthquake =
        Prepare(Probe{.name = "0xa1 acción 3 paso 7", .type = 0xa1, .step = 7, .action = 3, .skill = 0});
    FillModelEffectPoolExceptLast(1);
    const auto made = Step(earthquake);
    ASSERT_TRUE(made.HasValue()) << made.Error();
    EXPECT_EQ(earthquake.byte381, 7);
    EXPECT_EQ(Draws(), SkillRead + 1 + 0xf08);
    const auto effects = game->world.Map().effects.Effects();
    const auto stateZero = std::find_if(effects.begin(), effects.end(),
                                        [](const auto& effect) { return effect.alive && effect.type == 0xfa; });
    ASSERT_NE(stateZero, effects.end());
    EXPECT_EQ(stateZero->state, 0);

    Load(24);
    ActorState& skillEleven =
        Prepare(Probe{.name = "0x94 skill 0x11 paso 14 acción 3", .type = 0x94, .step = 14, .skill = 0x11});
    FillModelEffectPoolExceptLast(1);
    const auto stateOne = Step(skillEleven);
    ASSERT_TRUE(stateOne.HasValue()) << stateOne.Error();
    EXPECT_EQ(skillEleven.byte381, 14);
    EXPECT_EQ(Draws(), SkillRead + 1 + 0xf08);
    const auto afterSkill = game->world.Map().effects.Effects();
    const auto quake = std::find_if(afterSkill.begin(), afterSkill.end(),
                                    [](const auto& effect) { return effect.alive && effect.type == 0xfa; });
    ASSERT_NE(quake, afterSkill.end());
    EXPECT_EQ(quake->state, 1);

    Load(24);
    ActorState& noStore = Prepare(Probe{.name = "0x93 acción 4 paso 14", .type = 0x93, .step = 14, .action = 4});
    FillModelEffectPoolExceptLast(0);
    const auto skipped = Step(noStore);
    EXPECT_TRUE(skipped.HasValue()) << skipped.Error();
    EXPECT_EQ(noStore.byte381, 14);
    EXPECT_EQ(Draws(), 0);
}

// Skills 0xc9 and 0xca of Kalima's three switches (0x43aabf, 0x43b4f4 and 0x43b878): from 13, +0x78 with 0x100 or
// 0x8, +0x381 at 15 and sound 0x1e1. What follows reads the new +0x381: the 0x91 in action 4 no longer sees 14 and the
// 0xa1 in action 3 drops its 0xf6/0 and 0x5de/1 from 13 (CL11).
TEST_F(MonsterAttackCasesTest, TheKalimaWardsSetTheFlagsAndEndTheCount)
{
    struct Case
    {
        std::string_view name;
        std::int32_t type;
        std::uint8_t step;
        std::uint8_t action;
        std::uint8_t skill;
        std::uint32_t flags;
        std::string_view cut;
    };
    constexpr std::uint32_t Earlier = 0x40;
    const std::vector<Case> cases{{"0x91 con 0xc9 en 13", 0x91, 13, 3, 0xc9, 0x100, ""},
                                  {"0x91 con 0xca en 14 y en la 4", 0x91, 14, 4, 0xca, 0x8, ""},
                                  {"0xa1 con 0xca en 13 y en la 3", 0xa1, 13, 3, 0xca, 0x8, ""},
                                  {"0x113 con 0xc9 en 14", 0x113, 14, 3, 0xc9, 0x100, ""}};
    for (const std::uint8_t map : {std::uint8_t{24}, std::uint8_t{36}})
    {
        SCOPED_TRACE(map);
        Load(map);
        game->world.SetHero(HeroAway);
        for (const Case& probe : cases)
        {
            SCOPED_TRACE(probe.name);
            ActorState& monster = Prepare(Probe{.name = probe.name,
                                                .type = probe.type,
                                                .step = probe.step,
                                                .action = probe.action,
                                                .skill = probe.skill});
            monster.flags78 = Earlier;
            const auto stepped = Step(monster);
            EXPECT_EQ(stepped.HasValue(), probe.cut.empty());
            if (!probe.cut.empty() && !stepped.HasValue())
            {
                EXPECT_TRUE(stepped.Error().starts_with(probe.cut)) << stepped.Error();
            }
            EXPECT_EQ(monster.flags78, Earlier | probe.flags);
            EXPECT_EQ(monster.byte381, 15);
            EXPECT_EQ(sounds, (std::vector<std::int32_t>{0x1e1}));
            EXPECT_EQ(Draws(), SkillRead);
        }
        ActorState& early = Prepare(Probe{.name = "en 12", .type = 0x91, .step = 12, .skill = 0xc9});
        early.flags78 = Earlier;
        ASSERT_TRUE(Step(early).HasValue());
        EXPECT_EQ(early.flags78, Earlier);
        EXPECT_EQ(early.byte381, 12);
        EXPECT_TRUE(sounds.empty());
    }
}

// 0x42dcf0 in the 30: the 0x68 drops the spearman 0x19f/0 only at 5 and the 0x120 the pulse 0x61c/0 always; the
// pulse's creation takes its rand() % 360 and creates its joint 0x61c/3 (0x51f1c5, without rand()).
// 0x429110 in the 33 and 54: at 10, the 0x134 drops the 0x141 and the 0x130 the 0x61c/1 (with its rand() % 360) in
// action 4.
TEST_F(MonsterAttackCasesTest, TheSiegeAndTheTrialMonstersLeaveOrCut)
{
    Load(30);
    for (const Probe& probe : std::vector<Probe>{{.name = "0x68 en 4", .type = 0x68, .step = 4},
                                                 {.name = "0x68 en 5", .type = 0x68, .step = 5},
                                                 {.name = "0x120", .type = 0x120, .step = 1, .draws = 1}})
        Expect(probe);
    const std::vector<Probe> trials{
        {.name = "0x135 en la 3 y en 10", .type = 0x135, .step = 10},
        {.name = "0x135 en la 4 y en 10", .type = 0x135, .step = 10, .action = 4},
        {.name = "0x134 en la 4 y en 10", .type = 0x134, .step = 10, .action = 4},
        {.name = "0x134 en la 4 y en 9", .type = 0x134, .step = 9, .action = 4},
        {.name = "0x130 en la 4 y en 10", .type = 0x130, .step = 10, .action = 4, .draws = 1},
        {.name = "0x130 en la 3 y en 10", .type = 0x130, .step = 10}};
    for (const std::uint8_t map : {std::uint8_t{33}, std::uint8_t{54}})
    {
        SCOPED_TRACE(map);
        Load(map);
        for (const Probe& probe : trials)
            Expect(probe);
    }
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        ExpectTheTailIn(map, {0x68, 0x120, 0x130, 0x134, 0x135});
    }
}

// 0x42dd23..0x42dda4: the full inputs, ownerless and with the key at −1, and the exit before the attack's tail. The
// creations: 0x61c/0 (0x51f154) with life 20, speed (0, −550, 0), angles (−90, 0, z), +0x28 and +0x2c at 0, +0x30 at
// rand() % 360 and the start at the position (with the joints full, without the 0x61c/3); 0x19f/0 (0x51e4ba) with
// life 20, +0x58 at 3, +0xd8 at 0.33f and the angles at 0.
TEST_F(MonsterAttackCasesTest, TheSiegeEffectsKeepTheCallerInputsAndUseTheFirstFreeEffectSlot)
{
    Load(30);
    withParticles = false;
    for (auto& joint : game->world.DrawTail().joints)
        joint.alive = true;
    for (const std::uint16_t kind : {std::uint16_t{0x68}, std::uint16_t{0x120}})
    {
        SCOPED_TRACE(kind);
        ActorState& monster = Prepare(Probe{.name = "efecto del asedio", .type = kind, .step = 5, .target = 0});
        monster.position = {1125.0f, 2250.0f, 37.25f};
        monster.angles = {12.0f, 34.0f, 56.0f};
        monster.light = {.2f, .4f, .6f};
        monster.flags78 = 0x12345678;
        FillModelEffectPoolExceptLast(2);
        auto effects = game->world.Map().effects.Effects();
        const auto unused = effects.back();
        const std::size_t firstFree = effects.size() - 2;
        const auto original = monster.position;

        const auto result = Step(monster);

        ASSERT_TRUE(result.HasValue()) << result.Error();
        const auto& cue = effects[firstFree];
        EXPECT_TRUE(cue.alive);
        EXPECT_EQ(cue.type, kind == 0x68 ? 0x19f : 0x61c);
        EXPECT_EQ(cue.subtype, 0);
        EXPECT_EQ(cue.transform.position, (glm::vec3{1125.0f, 2250.0f, kind == 0x68 ? 537.25f : 37.25f}));
        EXPECT_EQ(cue.transform.angles, (kind == 0x68 ? glm::vec3(0.0f) : glm::vec3{-90.0f, 0.0f, 56.0f}));
        EXPECT_EQ(cue.light, monster.light);
        EXPECT_EQ(cue.life, 20);
        if (kind == 0x68)
        {
            EXPECT_EQ(cue.objectState.hiddenMesh, 3);
            EXPECT_EQ(cue.speed, std::bit_cast<float>(0x3ea8f5c3u));
        }
        else
        {
            Client::Crt::CrtRandom expected(before);
            EXPECT_EQ(cue.velocity, (glm::vec3{0.0f, -550.0f, 0.0f}));
            EXPECT_EQ(cue.copiedAngles, (glm::vec3{0.0f, 0.0f, static_cast<float>(expected.Next() % 360)}));
            EXPECT_EQ(cue.start, cue.transform.position);
        }
        EXPECT_EQ(cue.ownerContext, nullptr);
        EXPECT_FALSE(cue.hasOwner);
        EXPECT_EQ(cue.disturbanceState, 0xffff);
        EXPECT_FALSE(effects.back().alive);
        EXPECT_EQ(effects.back().type, unused.type);
        EXPECT_EQ(effects.back().life, unused.life);
        EXPECT_EQ(effects.back().transform.position, unused.transform.position);
        EXPECT_EQ(monster.position, original);
        EXPECT_EQ(monster.flags78, 0x12345678u);
        EXPECT_EQ(monster.byte381, 5);
        EXPECT_EQ(Draws(), kind == 0x120 ? 1 : 0);
        EXPECT_TRUE(sounds.empty());
        EXPECT_TRUE(game->joints.empty());
    }
}

TEST_F(MonsterAttackCasesTest, TheSiegeEffectGatesUseTheMapAndKindFrameWithoutAnActionOrTargetRequirement)
{
    Load(30);
    withParticles = false;
    // No place for the pulse's joint 0x61c/3: its creation ends.
    for (auto& joint : game->world.DrawTail().joints)
        joint.alive = true;
    for (const std::uint8_t map :
         {std::uint8_t{0}, std::uint8_t{29}, std::uint8_t{30}, std::uint8_t{31}, std::uint8_t{34}, std::uint8_t{35}})
        for (const std::uint16_t kind : {std::uint16_t{0x68}, std::uint16_t{0x120}})
            for (const std::uint8_t frame :
                 {std::uint8_t{0}, std::uint8_t{4}, std::uint8_t{5}, std::uint8_t{6}, std::uint8_t{255}})
            {
                SCOPED_TRACE(testing::Message() << "map=" << static_cast<int>(map) << " kind=" << kind
                                                << " frame=" << static_cast<int>(frame));
                // The creation uses the 30; this case only varies the caller's gate, without loading other maps'
                // worlds.
                game->world.CurrentMap() = Client::Maps::MapId{30};
                ActorState& monster = Prepare(Probe{.name = "gate del efecto del asedio",
                                                    .type = kind,
                                                    .step = frame,
                                                    .action = 0xff,
                                                    .target = NoTarget,
                                                    .model = std::uint16_t{0x160}});
                game->world.Map().effects.Clear();
                game->world.CurrentMap() = Client::Maps::MapId{map};

                const auto result = Step(monster);

                ASSERT_TRUE(result.HasValue()) << result.Error();
                const bool emitted = map == 30 && (kind == 0x120 || frame == 5);
                EXPECT_EQ(std::ranges::count_if(game->world.Map().effects.Effects(),
                                                [](const auto& effect) { return effect.alive; }),
                          emitted ? 1 : 0);
                EXPECT_EQ(Draws(), emitted && kind == 0x120 ? 1 : 0);
                EXPECT_EQ(monster.byte381, frame);
                EXPECT_EQ(monster.animation.action, 0xff);
                EXPECT_TRUE(sounds.empty());
            }
}

// 0x4329ec returns AL=0 after the first fan. 0x4f6442 goes through the common branch again.
TEST_F(MonsterAttackCasesTest, CrywolfRunsItsRadialVolleyBeforeTheCommonVolley)
{
    withParticles = false;
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{34}})
    {
        Load(map);
        for (const std::size_t free : {0u, 1u, 40u})
        {
            SCOPED_TRACE(testing::Message() << "mapa " << static_cast<int>(map) << ", lugares " << free);
            auto& actor = Prepare(Probe{.name = "abanico de ataque",
                                        .type = 3,
                                        .step = 14,
                                        .skill = CaseSkill,
                                        .kind = std::uint16_t{0x3b},
                                        .model = std::uint16_t{0x17c}});
            actor.position = {1100, 2100, 40};
            actor.angles = {3, 5, 10};
            actor.light = {0.1f, 0.3f, 0.5f};
            FillModelEffectPoolExceptLast(free);

            const auto result = Step(actor);

            ASSERT_TRUE(result.HasValue()) << result.Error();
            constexpr std::size_t PerVolley = 18;
            const std::size_t made = std::min(free, map == 34 ? 2 * PerVolley : PerVolley);
            const auto effects = game->world.Map().effects.Effects().last(free);
            for (std::size_t i = 0; i < made; ++i)
            {
                const auto& shot = effects[i];
                EXPECT_TRUE(shot.alive);
                EXPECT_EQ(shot.type, 0xc1a);
                EXPECT_EQ(shot.subtype, 0);
                EXPECT_EQ(shot.transform.position, (glm::vec3{1100, 2100, 320}));
                EXPECT_EQ(shot.transform.angles, (glm::vec3{23, 5, 10.0f + 20.0f * static_cast<float>(i % PerVolley)}));
                EXPECT_EQ(shot.light, actor.light);
                EXPECT_EQ(shot.ownerContext, nullptr);
                EXPECT_EQ(shot.disturbanceState, 0xffffu);
            }
            EXPECT_TRUE(std::ranges::none_of(effects.subspan(made), [](const auto& effect) { return effect.alive; }));
            EXPECT_EQ(Draws(), (map == 34 ? 2 : 1) * SkillRead + Tail);
        }
    }
}

// 0x43257a and 0x42fd76: the 0xf8/1 with the actor as owner and its +0x8a as key. Its creation writes the actor's
// angles (0x51a347) before the three 0x60f/0x19 joints (0x51a3b7, one rand() each if there is room) and the own
// record (0x51a1b0).
TEST_F(MonsterAttackCasesTest, CrywolfAndFortressLaunchF8AtFrameFourteenAndPreserveTheOwnerAndKey)
{
    withParticles = false;
    for (const std::uint8_t map : {std::uint8_t{34}, std::uint8_t{35}})
    {
        Load(map, map == 35 ? std::uint8_t{0} : map);
        for (const bool jointRoom : {false, true})
            for (const std::size_t free : {0u, 1u})
            {
                SCOPED_TRACE(testing::Message()
                             << "mapa " << static_cast<int>(map) << ", lugares " << free << ", joints " << jointRoom);
                for (auto& joint : game->world.DrawTail().joints)
                    joint.alive = !jointRoom;
                auto& actor = Prepare(
                    Probe{.name = "flecha de Crywolf o Fortress", .type = map == 34 ? 0x13c : 0x136, .step = 14});
                actor.angles = {15, 25, 35};
                actor.word8a = 0x1234;
                FillModelEffectPoolExceptLast(free);
                const auto result = Step(actor);
                ASSERT_TRUE(result.HasValue()) << result.Error();
                EXPECT_EQ(Draws(), free == 0 ? 0 : (jointRoom ? 3 : 0) + OwnRecord);
                EXPECT_EQ(actor.angles, (free == 0 ? glm::vec3{15, 25, 35} : glm::vec3{0, 0, 35}));
                if (free == 0)
                    continue;
                const auto& arrow = game->world.Map().effects.Effects().back();
                EXPECT_TRUE(arrow.alive);
                EXPECT_EQ(arrow.type, 0xf8);
                EXPECT_EQ(arrow.subtype, 1);
                EXPECT_EQ(arrow.life, 30);
                EXPECT_EQ(arrow.ownerContext, &actor);
                EXPECT_EQ(arrow.disturbanceState, 0x1234u);
                EXPECT_EQ(arrow.transform.angles, (glm::vec3{15, 25, 35}));
                const auto& joints = game->world.DrawTail().joints;
                EXPECT_EQ(std::ranges::count_if(joints, [&arrow](const auto& joint)
                                                { return joint.alive && joint.ownerContext == &arrow; }),
                          jointRoom ? 3 : 0);
            }
    }
}

// 0x42fce0 in the 35 (with Lorencia's terrain: the repo's Data lacks World36) and 0x4324c0 in Crywolf, by type: the
// effects at 14 (0x1ad and 0x1b2) and at 15 (0x1b5); otherwise, they go on to the tail. The 0x17c and the 0x17e are
// created by types 0x3a, 0x3b, 0x3e, 0x52, 0x53 and 0x12c, which the creation stops at: the type and the +0x376 are
// set by hand.
TEST_F(MonsterAttackCasesTest, TheFortressAndCrywolfLookAtTheModel)
{
    Load(35, 0);
    EXPECT_EQ(Create(0x136).type, 0x1ad);
    EXPECT_EQ(Create(0x13c).type, 0x1b2);
    for (const Probe& probe :
         std::vector<Probe>{{.name = "0x1ad en 14", .type = 0x136, .step = 14, .draws = 3 + OwnRecord},
                            {.name = "0x1ad en 13", .type = 0x136, .step = 13, .draws = Tail},
                            {.name = "0x1b2 en 14", .type = 0x13c, .step = 14, .draws = OwnRecord}})
        Expect(probe);

    Load(34);
    EXPECT_EQ(Create(0x138).type, 0x1b2);
    EXPECT_EQ(Create(0x13c).type, 0x1ad);
    EXPECT_EQ(Create(0x15c).type, 0x1b5);
    constexpr int FlameDraws = 3;
    const std::vector<Probe> crywolf{{.name = "0x1b2 en 14", .type = 0x138, .step = 14, .draws = OwnRecord},
                                     {.name = "0x1b2 en 13", .type = 0x138, .step = 13, .draws = Tail},
                                     {.name = "0x1ad en 14", .type = 0x13c, .step = 14, .draws = 3 + OwnRecord},
                                     {.name = "0x1b5 en 15", .type = 0x15c, .step = 15, .draws = OwnRecord},
                                     {.name = "0x1b5 en 14", .type = 0x15c, .step = 14, .draws = Tail},
                                     {.name = "0x17c en 1",
                                      .type = 3,
                                      .step = 1,
                                      .draws = 2418,
                                      .sounds = std::vector<std::int32_t>(16, 0x40),
                                      .kind = std::uint16_t{0x3b},
                                      .model = std::uint16_t{0x17c}},
                                     {.name = "0x17c con '2' en 14",
                                      .type = 3,
                                      .step = 14,
                                      .skill = CaseSkill,
                                      .draws = 2 * SkillRead + Tail,
                                      .kind = std::uint16_t{0x3b},
                                      .model = std::uint16_t{0x17c}},
                                     // 0x4324c0 reads +0x38e and goes on; 0x4f5b70's case 0x3b reads it again at 14.
                                     {.name = "0x17c en 14",
                                      .type = 3,
                                      .step = 14,
                                      .draws = 2 * SkillRead + Tail,
                                      .kind = std::uint16_t{0x3b},
                                      .model = std::uint16_t{0x17c}},
                                     {.name = "0x17c del 0x3a con '2' en 14",
                                      .type = 3,
                                      .step = 14,
                                      .skill = CaseSkill,
                                      .draws = Tail,
                                      .kind = std::uint16_t{0x3a},
                                      .model = std::uint16_t{0x17c}},
                                     {.name = "0x17e en 1",
                                      .type = 3,
                                      .step = 1,
                                      .draws = 6 + 4 * (1 + FlameDraws) + Tail,
                                      .sounds = {0x75},
                                      .kind = std::uint16_t{0x3e},
                                      .model = std::uint16_t{0x17e}},
                                     {.name = "0x17e en 2",
                                      .type = 3,
                                      .step = 2,
                                      .draws = 6 + 4 * (1 + FlameDraws) + Tail,
                                      .kind = std::uint16_t{0x3e},
                                      .model = std::uint16_t{0x17e}}};
    for (const Probe& probe : crywolf)
        Expect(probe);

    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        ExpectTheTailIn(map, {0x136, 0x138, 0x13c, 0x15c});
    }
}

TEST_F(MonsterAttackCasesTest, TheSiegeTrialAndFortressHelpersExitWhenTheirModelEffectPoolIsFull)
{
    struct Case
    {
        std::uint8_t map;
        std::uint8_t terrain;
        std::int32_t type;
        std::uint8_t step;
        std::uint8_t action;
        std::string_view cut;
    };
    const std::array cases{Case{30, 30, 0x120, 1, 3, ""},  Case{30, 30, 0x68, 5, 3, ""},
                           Case{33, 33, 0x135, 10, 3, ""}, Case{54, 54, 0x134, 10, 4, ""},
                           Case{33, 33, 0x130, 10, 4, ""}, Case{35, 0, 0x136, 14, 3, ""},
                           Case{35, 0, 0x13c, 14, 3, ""}};
    withParticles = false;
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(testing::Message() << "map " << static_cast<int>(probe.map) << ", type " << probe.type);
        Load(probe.map, probe.terrain);
        // No place for the 0x120 pulse's joint 0x61c/3 (0x51f1c5).
        for (auto& joint : game->world.DrawTail().joints)
            joint.alive = true;
        ActorState& monster = Prepare(Probe{.name = "ayudante con efecto omitido",
                                            .type = probe.type,
                                            .step = probe.step,
                                            .action = probe.action,
                                            .target = 0});
        FillModelEffectPoolExceptLast(0);

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 0);
        EXPECT_TRUE(sounds.empty());
        ASSERT_EQ(game->world.Map().effects.Effects().size(), Client::Effects::ModelEffectCount);
        EXPECT_TRUE(std::all_of(game->world.Map().effects.Effects().begin(), game->world.Map().effects.Effects().end(),
                                [](const Client::Effects::ModelEffect& effect) { return effect.alive; }));

        FillModelEffectPoolExceptLast(1);
        const auto freeSlot = Step(monster);
        if (probe.map == 30 || probe.type == 0x134 || probe.type == 0x130)
        {
            EXPECT_TRUE(freeSlot.HasValue()) << freeSlot.Error();
            EXPECT_EQ(Draws(), probe.type == 0x120 || probe.type == 0x130 ? 1 : 0);
            const auto& made = game->world.Map().effects.Effects().back();
            EXPECT_TRUE(made.alive);
            const std::int16_t effect = probe.type == 0x120 || probe.type == 0x130 ? 0x61c
                                        : probe.type == 0x134                      ? 0x141
                                                                                   : 0x19f;
            EXPECT_EQ(made.type, effect);
            EXPECT_EQ(made.subtype, probe.type == 0x130 ? 1 : 0);
        }
        else if (probe.type == 0x135)
        {
            // 0x42919a: the first of the five 0xcf (the /3) takes the free slot; the others find none.
            EXPECT_TRUE(freeSlot.HasValue()) << (freeSlot.HasValue() ? std::string() : freeSlot.Error());
            EXPECT_EQ(Draws(), 0);
            const auto& twister = game->world.Map().effects.Effects().back();
            EXPECT_EQ(twister.type, Client::Effects::StormEffect);
            EXPECT_EQ(twister.subtype, 3);
        }
        else if (probe.cut.empty())
        {
            EXPECT_TRUE(freeSlot.HasValue()) << freeSlot.Error();
            EXPECT_EQ(Draws(), OwnRecord);
        }
        else
        {
            EXPECT_TRUE(!freeSlot.HasValue() && freeSlot.Error().starts_with(probe.cut))
                << (freeSlot.HasValue() ? std::string("sin corte") : freeSlot.Error());
            EXPECT_EQ(Draws(), 0);
        }
    }
    withParticles = true;
}

TEST_F(MonsterAttackCasesTest, Crywolf17cScattersAndContinuesThroughTheCommonKindCase)
{
    struct Case
    {
        std::uint16_t kind;
        std::uint16_t target;
        bool particlesFull;
        int draws;
        std::size_t sounds;
    };
    constexpr std::uint16_t NoKind = 0x2345;
    const std::array cases{Case{NoKind, 0, true, 338, 0},        Case{NoKind, 0, false, 1138, 8},
                           Case{0x3a, 0, true, 674, 0},          Case{0x3a, NoTarget, true, 672, 0},
                           Case{0x3b, 0, true, 674, 0},          Case{0x3a, 0, false, 2274, 16},
                           Case{0x3a, NoTarget, false, 2272, 16}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(testing::Message() << "kind " << probe.kind << ", target " << probe.target << ", particles full "
                                        << probe.particlesFull);
        Load(34);
        ActorState& monster = Prepare(Probe{.name = "0x17c en paso 1",
                                            .type = 3,
                                            .step = 1,
                                            .target = probe.target,
                                            .kind = probe.kind,
                                            .model = std::uint16_t{0x17c}});
        FillModelEffectPoolExceptLast(0);
        if (probe.particlesFull)
            SaturatePools();

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, std::vector<std::int32_t>(probe.sounds, 0x40));
        EXPECT_TRUE(std::all_of(game->world.Map().effects.Effects().begin(), game->world.Map().effects.Effects().end(),
                                [](const Client::Effects::ModelEffect& effect) { return effect.alive; }));
    }
}

TEST_F(MonsterAttackCasesTest, CrywolfScattersPairedStonesInSlotOrderBeforeTheCommonTail)
{
    struct Capacity
    {
        std::size_t freeSlots;
        int draws;
    };
    constexpr std::array capacities{Capacity{0, 674}, Capacity{1, 678}, Capacity{3, 687}, Capacity{32, 818}};
    constexpr std::array firstTypes{0xc9, 0xc8, 0xc8};
    constexpr std::array firstLives{34, 35, 38};
    constexpr std::array firstYaws{120.0f, 35.0f, 151.0f};
    constexpr std::array firstVerticalSpeeds{18.0f, 17.0f, 11.0f};
    for (const auto [freeSlots, draws] : capacities)
    {
        SCOPED_TRACE(freeSlots);
        Load(34);
        ActorState& monster = Prepare(
            Probe{.type = 3, .step = 1, .target = 0, .kind = std::uint16_t{0x3b}, .model = std::uint16_t{0x17c}});
        monster.position = {1000, 2000, 350};
        FillModelEffectPoolExceptLast(freeSlots);
        for (Client::Particles::Particle& particle : game->particles.All())
            particle.alive = true;
        game->cloth.random = CrtRandom(Seed);

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), draws);
        EXPECT_TRUE(sounds.empty());
        const auto effects = game->world.Map().effects.Effects().last(freeSlots);
        for (std::size_t index = 0; index < effects.size(); ++index)
        {
            SCOPED_TRACE(index);
            const auto& effect = effects[index];
            ASSERT_TRUE(effect.alive);
            EXPECT_EQ(effect.subtype, index % 2 == 0 ? 1 : 0);
            EXPECT_FALSE(effect.hasOwner);
            EXPECT_EQ(effect.transform.position.z, 350.0f);
            if (index < firstTypes.size())
            {
                EXPECT_EQ(effect.type, firstTypes[index]);
                EXPECT_EQ(effect.life, firstLives[index]);
                EXPECT_EQ(effect.transform.angles.z, firstYaws[index]);
                EXPECT_EQ(effect.turnDirection, firstVerticalSpeeds[index]);
            }
            if (index < 2 || index == 16)
            {
                EXPECT_EQ(effect.transform.position, (glm::vec3{1000, 1780, 350}));
            }
            if (index == 2)
            {
                EXPECT_NEAR(effect.transform.position.x, 1155.5635f, 0.001f);
                EXPECT_NEAR(effect.transform.position.y, 1844.4365f, 0.001f);
            }
            if (effect.subtype == 1)
            {
                EXPECT_EQ(effect.velocity, glm::vec3(0));
            }
        }
    }
}

// 0x432a92..0x432b21: two flames 0x5d9/0 at each hand's bone (Q-C1050).
TEST_F(MonsterAttackCasesTest, TheCrywolfFlamesBurnAtTheHands)
{
    Load(34);
    constexpr std::uint16_t NoKind = 0x2345;
    ActorState& monster =
        Prepare(Probe{.type = 3, .step = 2, .target = 0, .kind = NoKind, .model = std::uint16_t{0x17e}});
    monster.hands[0].bone = 1;
    monster.hands[1].bone = 2;
    monster.bodyPose.assign(3, Client::Math::BoneTransform(1.0f));
    monster.bodyPose[1][3] = glm::vec3(300.0f, 0.0f, 0.0f);
    monster.bodyPose[2][3] = glm::vec3(-300.0f, 0.0f, 0.0f);
    game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                           Client::Kernel::SharedModelPlacement{.scale = 1.0f, .origin = glm::vec3(0.0f)});

    const auto stepped = Step(monster);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_FALSE(game->particles.All()[4].alive);
    for (std::size_t flame = 0; flame < 4; ++flame)
    {
        SCOPED_TRACE(flame);
        const Client::Particles::Particle& lit = game->particles.All()[flame];
        EXPECT_TRUE(lit.alive);
        EXPECT_EQ(lit.type, Client::Particles::FireParticle);
        EXPECT_EQ(lit.position.x > 0.0f, flame < 2);
    }
}

TEST_F(MonsterAttackCasesTest, CrywolfFlamesWithAFullParticlePoolReachTheCommonTail)
{
    Load(34);
    constexpr std::uint16_t NoKind = 0x2345;
    for (const std::uint8_t step : {std::uint8_t{1}, std::uint8_t{2}})
    {
        ActorState& monster =
            Prepare(Probe{.type = 3, .step = step, .target = 0, .kind = NoKind, .model = std::uint16_t{0x17e}});
        for (auto& particle : game->particles.All())
        {
            particle.alive = true;
            particle.type = 0x5c5;
        }

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 6 + 4 + Tail);
        EXPECT_EQ(sounds.size(), static_cast<std::size_t>(step == 1));
        if (step == 1)
        {
            ASSERT_FALSE(sounds.empty());
            EXPECT_EQ(sounds.front(), 0x75);
            EXPECT_EQ(soundDraws.front(), 6);
        }
        EXPECT_TRUE(std::ranges::all_of(game->particles.All(),
                                        [](const auto& particle) { return particle.alive && particle.type == 0x5c5; }));
    }
}

TEST_F(MonsterAttackCasesTest, Crywolf17cStepFourteenContinuesPastTheFull18c1aPool)
{
    for (const bool allPoolsFull : {false, true})
    {
        for (const std::uint16_t target : {std::uint16_t{0}, NoTarget})
        {
            SCOPED_TRACE(testing::Message() << "pools llenos " << allPoolsFull << ", target " << target);
            Load(34);
            ActorState& monster = Prepare(Probe{.name = "0x17c paso 14 con '2'",
                                                .type = 3,
                                                .step = 14,
                                                .skill = CaseSkill,
                                                .target = target,
                                                .kind = std::uint16_t{0x3b},
                                                .model = std::uint16_t{0x17c}});
            if (allPoolsFull)
                SaturatePools();
            else
                FillModelEffectPoolExceptLast(0);

            const auto stepped = Step(monster);

            EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(monster.byte381, 14);
            EXPECT_EQ(Draws(), target == NoTarget ? 2 : 4);
            EXPECT_TRUE(sounds.empty());
        }
    }
}

// 0x432b30..0x432b63 and 0x42fd04..0x42fd37: the callers neither draw random values nor go through the attack's
// tail.
TEST_F(MonsterAttackCasesTest, CrywolfAndFortressMissilesPreserveTheirNativeArgumentsAndOwner)
{
    struct Missile
    {
        std::uint8_t map;
        std::int32_t kind;
        std::uint8_t step;
        std::int16_t effect;
    };
    const std::array cases{Missile{34, 0x15c, 15, 0xed}, Missile{35, 0x13c, 14, 0xe1}};
    for (const auto& missile : cases)
    {
        SCOPED_TRACE(missile.map);
        Load(missile.map, 0);
        auto& monster = Prepare({.type = missile.kind, .step = missile.step, .skill = 0x11});
        monster.position = {2100, 3100, 450};
        monster.angles = {10, 20, 30};
        monster.light = {.2f, .4f, .6f};
        monster.word8a = -0x1234;
        game->world.Map().effects.Clear();
        for (auto& joint : game->world.DrawTail().joints)
            joint.alive = false;
        game->world.OwnCharacter().bytef04 = 0x5a;
        const auto stepped = Step(monster);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        const auto effects = game->world.Map().effects.Effects();
        ASSERT_TRUE(effects[0].alive);
        const auto& effect = effects[0];
        EXPECT_EQ(effect.type, missile.effect);
        EXPECT_EQ(effect.subtype, 1);
        EXPECT_EQ(effect.ownerContext, &monster);
        EXPECT_EQ(effect.disturbanceState, static_cast<std::uint16_t>(monster.word8a));
        EXPECT_EQ(effect.word8c, 0x5a);
        EXPECT_EQ(effect.light, monster.light);
        EXPECT_EQ(effect.life, 30);
        const auto offset =
            Client::Math::OriginalVectorRotate({-10, -60, 135}, Client::Math::OriginalAngleMatrix(monster.angles));
        for (int axis = 0; axis < 3; ++axis)
            EXPECT_FLOAT_EQ(effect.transform.position[axis],
                            static_cast<float>(static_cast<double>(offset[axis]) + monster.position[axis]));
        EXPECT_FLOAT_EQ(effect.transform.angles.x, missile.effect == 0xed ? -80.f : 10.f);
        EXPECT_EQ(effect.byte89, 0);
        EXPECT_EQ(effect.state, 0);
        EXPECT_EQ(effect.byte1bd, 0);
        EXPECT_EQ(Draws(), OwnRecord);
        EXPECT_EQ(monster.byte38eAccesses, 0);
        EXPECT_TRUE(sounds.empty());
        const auto& joint = game->world.DrawTail().joints[0];
        EXPECT_EQ(joint.alive, missile.effect == 0xe1);
        if (missile.effect == 0xe1)
        {
            EXPECT_EQ(joint.type, 0x610);
            EXPECT_EQ(joint.subtype, 13);
            EXPECT_EQ(joint.ownerContext, &effect);
        }
    }
}
TEST_F(MonsterAttackCasesTest, CrywolfAndFortressMissilesExitWithoutReadingTheCountWithAFullModelPool)
{
    for (const bool fortress : {false, true})
    {
        Load(fortress ? 35 : 34, 0);
        auto& monster = Prepare(
            {.type = fortress ? 0x13c : 0x15c, .step = static_cast<std::uint8_t>(fortress ? 14 : 15), .skill = 0x11});
        FillModelEffectPoolExceptLast(0);
        for (auto& joint : game->world.DrawTail().joints)
            joint.alive = false;
        const auto stepped = Step(monster);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 0);
        EXPECT_EQ(monster.byte38eAccesses, 0);
        EXPECT_FALSE(game->world.DrawTail().joints[0].alive);
        EXPECT_TRUE(sounds.empty());
    }
}
TEST_F(MonsterAttackCasesTest, CrywolfAndFortressMissilesStillCopyTheCountWithAFullJointPool)
{
    for (const bool fortress : {false, true})
    {
        Load(fortress ? 35 : 34, 0);
        auto& monster = Prepare(
            {.type = fortress ? 0x13c : 0x15c, .step = static_cast<std::uint8_t>(fortress ? 14 : 15), .skill = 0x11});
        game->world.Map().effects.Clear();
        for (auto& joint : game->world.DrawTail().joints)
            joint.alive = true;
        auto& joint = game->world.DrawTail().joints[0];
        joint.alive = true;
        joint.type = 0x777;
        const auto stepped = Step(monster);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(game->world.Map().effects.Effects()[0].type, fortress ? 0xe1 : 0xed);
        EXPECT_EQ(joint.type, 0x777);
        EXPECT_EQ(Draws(), OwnRecord);
        EXPECT_EQ(monster.byte38eAccesses, 0);
        EXPECT_TRUE(sounds.empty());
    }
}

TEST_F(MonsterAttackCasesTest, CrywolfAttacksSkipTheirFullModelEffectAndExit)
{
    const std::array cases{Probe{.name = "0x1b2 en 14", .type = 0x138, .step = 14},
                           Probe{.name = "0x1ad en 14", .type = 0x13c, .step = 14},
                           Probe{.name = "0x1b5 en 15", .type = 0x15c, .step = 15}};
    for (const Probe& probe : cases)
    {
        SCOPED_TRACE(probe.name);
        Load(34);
        ActorState& monster = Prepare(probe);
        FillModelEffectPoolExceptLast(0);

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(monster.byte381, probe.step);
        EXPECT_EQ(Draws(), 0);
        EXPECT_TRUE(sounds.empty());
    }
}

// The switch on +0x376 (0x4f5c7e): each case with its +0x381, its action and '2' in +0x38e, the stop after its reads
// and rand(), or the tail. In Lorencia and Devias (the same on any map outside the helpers). The wizard fires are
// created: 0xc2/1 and /2, one rand() each (the scale); the surrounding 0xc2/0, its two rand() & 0x3ff and two of the
// creation (the scale and x).
TEST_F(MonsterAttackCasesTest, TheKindCasesCutAfterTheirDrawsOrGoOnToTheTail)
{
    constexpr int FallingFireDraws = 1;
    constexpr int ScatteredFireDraws = 2 + 2;
    const std::vector<Probe> probes{
        {.name = "0x46 en 5", .type = 0x46, .step = 5, .draws = 20 * 4 + Tail},
        {.name = "0x46 en 5 sin blanco", .type = 0x46, .step = 5, .target = NoTarget},
        {.name = "0x46 en 4", .type = 0x46, .step = 4, .draws = Tail},
        {.name = "0x3d en 1", .type = 3, .step = 1, .draws = Tail, .kind = std::uint16_t{0x3d}},
        {.name = "0x3d en 2", .type = 3, .step = 2, .draws = Tail, .kind = std::uint16_t{0x3d}},
        {.name = "0x3f en 1",
         .type = 3,
         .step = 1,
         .draws = 1208 + SkillRead + Tail,
         .sounds = std::vector<std::int32_t>(8, 0x40),
         .kind = std::uint16_t{0x3f}},
        // The 0xf5 hangs its joint 0x618/5 (0x5193d6, joints batch) and reads the own record before the tail.
        {.name = "0x3f con '2'",
         .type = 3,
         .step = 2,
         .skill = CaseSkill,
         .draws = SkillRead + 2 + BlastDraws + OwnRecord + Tail,
         .kind = std::uint16_t{0x3f},
         .joints = JointTable},
        {.name = "0x3f en 2", .type = 3, .step = 2, .draws = SkillRead + Tail, .kind = std::uint16_t{0x3f}},
        {.name = "0x42 con '2' en 1", .type = 0x42, .step = 1, .skill = CaseSkill, .draws = SkillRead + Tail},
        {.name = "0x42 con '2' en 2", .type = 0x42, .step = 2, .skill = CaseSkill, .draws = SkillRead + Tail},
        {.name = "0x35 en 1",
         .type = 3,
         .step = 1,
         .draws = 1210,
         .sounds = std::vector<std::int32_t>(8, 0x40),
         .kind = std::uint16_t{0x35}},
        {.name = "0x3b con '2' en 14",
         .type = 3,
         .step = 14,
         .skill = CaseSkill,
         .draws = SkillRead + Tail,
         .kind = std::uint16_t{0x3b}},
        {.name = "0x3a con '2' en 14",
         .type = 3,
         .step = 14,
         .skill = CaseSkill,
         .draws = Tail,
         .kind = std::uint16_t{0x3a}},
        {.name = "0x31 en 6", .type = 0x31, .step = 6, .draws = SkillRead + Tail},
        {.name = "0x31 con '2' en 2", .type = 0x31, .step = 2, .skill = CaseSkill, .draws = SkillRead + Tail},
        {.name = "0x2a con '2' en 1",
         .type = 0x2a,
         .step = 1,
         .skill = CaseSkill,
         .draws = SkillRead + 3 * FallingFireDraws + ScatteredFireDraws + Tail,
         .sounds = {0x42, 0x42}},
        {.name = "0x2a con '2' en 2",
         .type = 0x2a,
         .step = 2,
         .skill = CaseSkill,
         .draws = SkillRead + ScatteredFireDraws + Tail,
         .sounds = {0x42}},
        {.name = "0x2a en 2", .type = 0x2a, .step = 2, .draws = SkillRead + Tail},
        {.name = "0x23 con '2' en 1",
         .type = 0x23,
         .step = 1,
         .skill = CaseSkill,
         .draws = SkillRead + 18 * FallingFireDraws + Tail,
         .sounds = {0x42}},
        {.name = "0x23 con '2' en 2", .type = 0x23, .step = 2, .skill = CaseSkill, .draws = SkillRead + Tail},
        {.name = "0x26 con '2' en 1",
         .type = 0x26,
         .step = 1,
         .skill = CaseSkill,
         .draws = SkillRead + ScatteredFireDraws + Tail,
         .sounds = {0x77, 0x42}},
        {.name = "0x43 con '2' en 2",
         .type = 0x43,
         .step = 2,
         .skill = CaseSkill,
         .draws = SkillRead + ScatteredFireDraws + Tail,
         .sounds = {0x42}},
        {.name = "0x48 con '2' en 14",
         .type = 0x48,
         .step = 14,
         .skill = CaseSkill,
         .cut = "0x4f756a",
         .draws = SkillRead + 3},
        {.name = "0x48 con '2' en 13", .type = 0x48, .step = 13, .skill = CaseSkill, .draws = SkillRead + Tail},
        {.name = "0x47 en la 3 y en 5",
         .type = 0x47,
         .step = 5,
         .draws = 1208 + Tail,
         .sounds = std::vector<std::int32_t>(8, 0x40)},
        {.name = "0x4a en la 4 y en 5",
         .type = 0x4a,
         .step = 5,
         .action = 4,
         .draws = 1208 + Tail,
         .sounds = std::vector<std::int32_t>(8, 0x40)},
        {.name = "0x12d en la 5 y en 5", .type = 0x12d, .step = 5, .action = 5, .draws = Tail},
        {.name = "0x49 en la 3 y en 11",
         .type = 0x49,
         .step = 11,
         .draws = 1208 + 5 * 2 + Tail,
         .sounds = FiveStabSounds(),
         .joints = JointTable},
        {.name = "0x49 en la 3 y en 13", .type = 0x49, .step = 13, .draws = Tail},
        {.name = "0x4b en la 4 y en 13",
         .type = 0x4b,
         .step = 13,
         .action = 4,
         .draws = Tail,
         .sounds = {StabSound, 0x42},
         .joints = JointTable},
        {.name = "0x49 en la 4 y en 9", .type = 0x49, .step = 9, .action = 4, .draws = Tail},
        {.name = "0x4d con '2' en 2",
         .type = 0x4d,
         .step = 2,
         .skill = CaseSkill,
         .cut = "0x4f7f3c",
         .draws = SkillRead + 3},
        {.name = "0x4d con '2' en 6",
         .type = 0x4d,
         .step = 6,
         .skill = CaseSkill,
         .cut = "0x4f7f3c",
         .draws = SkillRead + 3},
        {.name = "0x4d con '2' en 3", .type = 0x4d, .step = 3, .skill = CaseSkill, .draws = SkillRead + Tail},
        {.name = "0x36 en 1", .type = 0x36, .step = 1, .draws = 0xf08 + Tail},
        {.name = "0x97 en 1", .type = 0x97, .step = 1, .draws = 0xf08 + Tail},
        {.name = "0x36 en 2", .type = 0x36, .step = 2, .draws = Tail},
        {.name = "0x67 con '2'",
         .type = 0x67,
         .step = 2,
         .skill = CaseSkill,
         .draws = SkillRead + ScatteredFireDraws + Tail,
         .sounds = {0x42}},
        {.name = "0x67", .type = 0x67, .step = 2, .draws = SkillRead + Tail},
        {.name = "sin caso", .type = 3, .step = 1, .draws = Tail},
        {.name = "sin caso ni blanco", .type = 3, .step = 1, .target = NoTarget}};
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        Load(map);
        for (const Probe& probe : probes)
            Expect(probe);
    }
}

// 0x4f5cb6..0x4f5d1e: the 0x46 at 5 drops twenty 0x625 at its target's (+0x3a4) position and with its angles, with
// the local light (1, 1, 1), and goes on to the tail; with the target outside the character table, MuRet stops.
TEST_F(MonsterAttackCasesTest, TheKind46DropsTwentyFallingStarsOnItsTarget)
{
    Load(0);
    ActorState& monster = Prepare({.type = 0x46, .step = 5, .target = 7});
    ActorState& target = game->world.Actors()[7];
    target.position = {3000, 4000, 120};
    target.angles = {0, 0, 30};
    game->world.Map().effects.Clear();
    const auto stepped = Step(monster);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    const auto effects = game->world.Map().effects.Effects();
    for (std::size_t star = 0; star < 20; ++star)
    {
        SCOPED_TRACE(star);
        EXPECT_TRUE(effects[star].alive);
        EXPECT_EQ(effects[star].type, 0x625);
        EXPECT_EQ(effects[star].subtype, 0);
        EXPECT_EQ(effects[star].transform.angles, target.angles);
        EXPECT_EQ(effects[star].transform.position.z, 620.0f);
        EXPECT_EQ(effects[star].disturbanceState, 0xffff);
    }
    EXPECT_FALSE(effects[20].alive);
    EXPECT_EQ(Draws(), 20 * 4 + Tail);
    EXPECT_EQ(game->world.LastSoundId(), Client::Audio::SoundId{0x42});

    ActorState& far = Prepare({.type = 0x46, .step = 5, .target = 400});
    const auto cut = Step(far);
    EXPECT_TRUE(!cut.HasValue() && cut.Error().starts_with("0x4f5cd4"))
        << (cut.HasValue() ? std::string("sin corte") : cut.Error());
}

TEST_F(MonsterAttackCasesTest, SaturatedPoolsPreserveTheCallersOfTheKindAndSkillCases)
{
    const std::vector<Probe> probes{
        {.name = "0x46 en 5", .type = 3, .step = 5, .draws = 2, .kind = std::uint16_t{0x46}},
        {.name = "0x3d en 1", .type = 3, .step = 1, .draws = 2, .kind = std::uint16_t{0x3d}},
        {.name = "0x3f en 1 con '2'",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 341,
         .kind = std::uint16_t{0x3f}},
        {.name = "0x35 en 1", .type = 3, .step = 1, .draws = 338, .kind = std::uint16_t{0x35}},
        {.name = "0x3a en 1", .type = 3, .step = 1, .draws = 338, .kind = std::uint16_t{0x3a}},
        {.name = "0x3b en 1", .type = 3, .step = 1, .draws = 338, .kind = std::uint16_t{0x3b}},
        {.name = "0x31 en 1 con '2'",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 3,
         .kind = std::uint16_t{0x31}},
        {.name = "0x31 en 2 sin habilidad de caso", .type = 3, .step = 2, .draws = 3, .kind = std::uint16_t{0x31}},
        {.name = "0x2a en 1 con '2'",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x42, 0x42},
         .kind = std::uint16_t{0x2a}},
        {.name = "0x23 en 1 con '2'",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 3,
         .sounds = {0x42},
         .kind = std::uint16_t{0x23}},
        {.name = "0x26 en 1 con '2'",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x77, 0x42},
         .kind = std::uint16_t{0x26}},
        {.name = "0x43 alias de 0x26 en 1 con '2'",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x77, 0x42},
         .kind = std::uint16_t{0x43}},
        {.name = "0x2d en 3", .type = 3, .step = 3, .draws = 14, .kind = std::uint16_t{0x2d}},
        {.name = "0x48 en 14 con '2'",
         .type = 3,
         .step = 14,
         .skill = CaseSkill,
         .draws = 111,
         .kind = std::uint16_t{0x48}},
        {.name = "0x47 en la 3 y en 5", .type = 3, .step = 5, .draws = 338, .kind = std::uint16_t{0x47}},
        {.name = "0x12d alias de 0x47 en 5", .type = 3, .step = 5, .draws = 338, .kind = std::uint16_t{0x12d}},
        {.name = "0x4a en la 4 y en 5", .type = 3, .step = 5, .action = 4, .draws = 338, .kind = std::uint16_t{0x4a}},
        {.name = "0x12d alias de 0x4a en 5",
         .type = 3,
         .step = 5,
         .action = 4,
         .draws = 338,
         .kind = std::uint16_t{0x12d}},
        {.name = "0x49 en la 3 y en 11", .type = 3, .step = 11, .draws = 348, .kind = std::uint16_t{0x49}},
        {.name = "0x4b en la 3 y en 11", .type = 3, .step = 11, .draws = 348, .kind = std::uint16_t{0x4b}},
        {.name = "0x4d en 2 con '2'",
         .type = 3,
         .step = 2,
         .skill = CaseSkill,
         .draws = 123,
         .kind = std::uint16_t{0x4d}},
        {.name = "0x4d skill 3 en 8", .type = 3, .step = 8, .skill = 3, .draws = 7, .kind = std::uint16_t{0x4d}},
        {.name = "0x3b en 14 con '2'",
         .type = 3,
         .step = 14,
         .skill = CaseSkill,
         .draws = 3,
         .kind = std::uint16_t{0x3b}},
        {.name = "0x36 en 1", .type = 3, .step = 1, .draws = 2, .kind = std::uint16_t{0x36}},
        {.name = "0x67 en 2 con '2'",
         .type = 3,
         .step = 2,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x42},
         .kind = std::uint16_t{0x67}},
        {.name = "0x3d skill 0x11",
         .type = 3,
         .step = 1,
         .skill = 0x11,
         .draws = 11,
         .sounds = {0x75},
         .kind = std::uint16_t{0x3d}},
        {.name = "0x3d skill 0x11 en 2 sin sonido",
         .type = 3,
         .step = 2,
         .skill = 0x11,
         .draws = 11,
         .kind = std::uint16_t{0x3d}},
        {.name = "0x25 skill 0x11",
         .type = 3,
         .step = 1,
         .skill = 0x11,
         .draws = 5,
         .sounds = {0x75},
         .kind = std::uint16_t{0x25}},
        {.name = "0x25 skill 0x11 en 2 sin sonido",
         .type = 3,
         .step = 2,
         .skill = 0x11,
         .draws = 5,
         .kind = std::uint16_t{0x25}},
        {.name = "0x25 skill 3",
         .type = 3,
         .step = 1,
         .skill = 3,
         .draws = 6,
         .sounds = {0x75},
         .kind = std::uint16_t{0x25}},
        {.name = "0x25 skill 3 en 2 sin sonido",
         .type = 3,
         .step = 2,
         .skill = 3,
         .draws = 6,
         .kind = std::uint16_t{0x25}},
        {.name = "0x2e skill 0x11",
         .type = 3,
         .step = 1,
         .skill = 0x11,
         .draws = 1,
         .sounds = {0x75},
         .kind = std::uint16_t{0x2e}},
        {.name = "0x2e skill 0x11 en 2 sin sonido",
         .type = 3,
         .step = 2,
         .skill = 0x11,
         .draws = 1,
         .kind = std::uint16_t{0x2e}},
        {.name = "0x42 skill 0x11",
         .type = 3,
         .step = 1,
         .skill = 0x11,
         .draws = 2,
         .sounds = {0x50},
         .kind = std::uint16_t{0x42}},
        {.name = "0x42 skill 0x11 en 2 sin sonido",
         .type = 3,
         .step = 2,
         .skill = 0x11,
         .draws = 2,
         .kind = std::uint16_t{0x42}},
        {.name = "0x45 skill 0x11 en 1", .type = 3, .step = 1, .skill = 0x11, .draws = 1, .kind = std::uint16_t{0x45}},
        {.name = "0x59 skill 0x11 en 1", .type = 3, .step = 1, .skill = 0x11, .draws = 2, .kind = std::uint16_t{0x59}},
        {.name = "0x8f skill 0x11 en 1", .type = 3, .step = 1, .skill = 0x11, .draws = 2, .kind = std::uint16_t{0x8f}},
        {.name = "0x22 skill 3", .type = 3, .step = 2, .skill = 3, .draws = 6, .kind = std::uint16_t{0x22}},
        {.name = "0x30 skill 3", .type = 3, .step = 2, .skill = 3, .draws = 8, .kind = std::uint16_t{0x30}},
        {.name = "0x27 skill 3", .type = 3, .step = 2, .skill = 3, .draws = 2, .kind = std::uint16_t{0x27}}};
    Load(0);
    for (const Probe& probe : probes)
        ExpectSaturated(probe);
}

TEST_F(MonsterAttackCasesTest, FullModelPoolSkipsItsEffectsAndContinuesTheCallers)
{
    Load(0);
    const std::vector<Probe> probes{
        {.name = "0x46 en 5", .type = 3, .step = 5, .draws = 2, .kind = std::uint16_t{0x46}},
        {.name = "0x3d skill 0x32 en 1 (cola neutra)",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 2,
         .kind = std::uint16_t{0x3d}},
        {.name = "0x42 skill 0x32 en 1 (cola neutra)",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 3,
         .kind = std::uint16_t{0x42}},
        {.name = "0x31 skill 0x32 en 1",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 3,
         .kind = std::uint16_t{0x31}},
        {.name = "0x2a skill 0x32 en 1",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x42, 0x42},
         .kind = std::uint16_t{0x2a}},
        {.name = "0x23 skill 0x32 en 1",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 3,
         .sounds = {0x42},
         .kind = std::uint16_t{0x23}},
        {.name = "0x26 skill 0x32 en 1",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x77, 0x42},
         .kind = std::uint16_t{0x26}},
        {.name = "0x43 alias skill 0x32 en 1",
         .type = 3,
         .step = 1,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x77, 0x42},
         .kind = std::uint16_t{0x43}},
        {.name = "0x67 skill 0x32 en 2",
         .type = 3,
         .step = 2,
         .skill = CaseSkill,
         .draws = 5,
         .sounds = {0x42},
         .kind = std::uint16_t{0x67}}};
    for (const Probe& probe : probes)
        ExpectWithOnlyModelPoolFull(probe);

    const std::vector<std::uint16_t> oddGroups{0x59, 0x5f, 0x70, 0x76, 0x7c, 0x82, 0x8f};
    for (const std::uint16_t kind : oddGroups)
    {
        SCOPED_TRACE(testing::Message() << "grupo/alias " << kind);
        game->cloth.random = CrtRandom(SeedForSecondRandomParity(true));
        ExpectWithOnlyModelPoolFull(Probe{.name = "skill 0x32, selector impar",
                                          .type = 3,
                                          .step = 1,
                                          .skill = CaseSkill,
                                          .draws = 6,
                                          .sounds = {0x42},
                                          .kind = kind});
    }
}

TEST_F(MonsterAttackCasesTest, FullJointPoolSkipsItsEffectsAndContinuesTheCallers)
{
    Load(0);
    const std::vector<Probe> probes{{.name = "0x48 skill 0x32 en 14",
                                     .type = 3,
                                     .step = 14,
                                     .skill = CaseSkill,
                                     .draws = 111,
                                     .kind = std::uint16_t{0x48}},
                                    {.name = "0x4d skill 0x32 en 2",
                                     .type = 3,
                                     .step = 2,
                                     .skill = CaseSkill,
                                     .draws = 123,
                                     .kind = std::uint16_t{0x4d}}};
    for (const Probe& probe : probes)
        ExpectWithOnlyJointPoolFull(probe);
}

// 0x4f74ee..0x4f7573 and 0x4f7ec0..0x4f7f45: with a single free slot, the first of the 0x613 joints comes out
// ownerless 100 above the monster, with the angles of its three rand() % 360, and the other attempts only take
// theirs. The /1 sounds 0x3e on birth (0x5330c5); the /3 does not. The tail's rand() (0x4f80e0) follow.
TEST_F(MonsterAttackCasesTest, AFreeJointAfterTheFullModelPoolTakesTheFirstSpirit)
{
    Load(0);
    struct Case
    {
        Probe probe;
        std::int32_t subtype;
        int joints;
        float width;
        float speed;
        std::vector<std::int32_t> expectedSounds;
    };
    const std::array cases{
        Case{Probe{.name = "0x48, 0x613/1", .type = 3, .step = 14, .skill = CaseSkill, .kind = std::uint16_t{0x48}}, 1,
             36, 60.0f, 70.0f, std::vector<std::int32_t>{0x3e}},
        Case{Probe{.name = "0x4d, 0x613/3", .type = 3, .step = 2, .skill = CaseSkill, .kind = std::uint16_t{0x4d}}, 3,
             40, 50.0f, 140.0f, std::vector<std::int32_t>{}}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(probe.probe.name);
        ActorState& monster = Prepare(probe.probe);
        monster.position = {1000.0f, 2000.0f, 30.0f};
        SetPoolAvailability(true, false, false);
        const std::uint32_t seed = game->cloth.random.State();
        const auto stepped = Step(monster);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), SkillRead + 3 * probe.joints + Tail);
        EXPECT_EQ(sounds, probe.expectedSounds);
        ASSERT_EQ(game->joints.size(), 1u);
        const Client::Kernel::JointState& joint = game->joints.front();
        ASSERT_TRUE(joint.alive);
        CrtRandom angles(seed);
        static_cast<void>(angles.Next()); // +0x38e
        const float x = static_cast<float>(angles.Next() % 360);
        const float y = static_cast<float>(angles.Next() % 360);
        const float z = static_cast<float>(angles.Next() % 360);
        EXPECT_EQ(joint.type, 0x613);
        EXPECT_EQ(joint.subtype, probe.subtype);
        EXPECT_EQ(joint.angles, glm::vec3(x, y, z));
        EXPECT_EQ(joint.position, glm::vec3(1000.0f, 2000.0f, 130.0f));
        EXPECT_EQ(joint.targetPosition, joint.position);
        EXPECT_EQ(joint.ownerContext, nullptr);
        EXPECT_EQ(joint.key, 0);
        EXPECT_EQ(joint.width, probe.width);
        EXPECT_EQ(joint.speed, probe.speed);
        EXPECT_EQ(joint.life, 49);
    }
}

// 0x4f834c, 0x4f8484 and 0x4f8553: with the effects pool full, the 0x106/1 does not come out and the joint 0x614/2
// does, hung from the target (ESI) and aimed at its bone 33 with the player model (0x5313fe), without rand() of its
// own.
TEST_F(MonsterAttackCasesTest, AFullModelPoolCreatesTheTailLightningOfTheTarget)
{
    struct Case
    {
        Probe probe;
        std::string_view address;
        int draws;
        std::vector<std::int32_t> expectedSounds;
    };
    const std::array cases{Case{Probe{.name = "grupo 0x59, skill 0x11, paso 14",
                                      .type = 3,
                                      .step = 14,
                                      .skill = 0x11,
                                      .target = 0,
                                      .kind = std::uint16_t{0x59}},
                                "0x4f834c",
                                2,
                                {}},
                           Case{Probe{.name = "0x4d, skill 0x11, paso 14",
                                      .type = 3,
                                      .step = 14,
                                      .skill = 0x11,
                                      .target = 0,
                                      .kind = std::uint16_t{0x4d}},
                                "0x4f8484",
                                2,
                                {}},
                           Case{Probe{.name = "0x49, acción 4, skill 0x11, paso 13",
                                      .type = 3,
                                      .step = 13,
                                      .action = 4,
                                      .skill = 0x11,
                                      .target = 0,
                                      .kind = std::uint16_t{0x49}},
                                "0x4f8553",
                                1,
                                {0x42}},
                           Case{Probe{.name = "0x4b, acción 4, skill 0x11, paso 13",
                                      .type = 3,
                                      .step = 13,
                                      .action = 4,
                                      .skill = 0x11,
                                      .target = 0,
                                      .kind = std::uint16_t{0x4b}},
                                "0x4f8553",
                                1,
                                {0x42}}};
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(probe.probe.name);
        Load(0);
        ActorState& monster = Prepare(probe.probe);
        constexpr glm::vec3 UntouchedTrail(-1.0f);
        monster.trailOrigin = UntouchedTrail;
        monster.bodyPose.assign(16, Client::Math::BoneTransform(1.0f));
        game->world.PlaceModel(
            Client::Tables::ModelSlot{monster.type},
            Client::Kernel::SharedModelPlacement{.scale = monster.scale, .origin = monster.position});
        SetPoolAvailability(true, false, false);

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << probe.address << ": " << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.expectedSounds);
        if (!probe.expectedSounds.empty())
        {
            EXPECT_NE(monster.trailOrigin, UntouchedTrail);
            EXPECT_EQ(soundDraws, std::vector<int>{0});
        }
        ASSERT_EQ(game->joints.size(), 1u);
        const Client::Kernel::JointState& joint = game->joints.front();
        ASSERT_TRUE(joint.alive);
        EXPECT_EQ(joint.type, 0x614);
        EXPECT_EQ(joint.subtype, 2);
        EXPECT_EQ(joint.width, 50.0f);
        EXPECT_EQ(joint.life, 2);
        EXPECT_EQ(joint.light, glm::vec3(1.0f, std::bit_cast<float>(0x3dcccccdu), 0.0f));
        const ActorState& victim = game->world.Actors()[0];
        EXPECT_EQ(joint.ownerContext, &victim);
        const auto player = game->world.ModelPlacement(Client::Tables::PlayerSkeletonModel);
        const Client::Math::BoneTransform chest =
            victim.bodyPose.size() > 33 ? victim.bodyPose[33] : Client::Math::BoneTransform(0.0f);
        EXPECT_EQ(joint.targetPosition,
                  Client::Math::OriginalTransformPosition(Client::Math::OriginalMatrixOf(chest),
                                                          glm::vec3(0.0f, -150.0f, 0.0f), player.scale, player.origin));
    }
}

TEST_F(MonsterAttackCasesTest, FullJointPoolsStillCreateTheSupportedFireParticlesFromSharedBonePoses)
{
    struct Case
    {
        std::uint16_t kind;
        std::uint8_t step;
        std::uint8_t skill;
        int draws;
        std::optional<std::int32_t> sound;
        int soundDraw;
        bool alternatingHands;
    };
    constexpr std::array cases{
        Case{0x3d, 1, 0x11, 23, 0x75, 7, false},     Case{0x25, 1, 0x11, 17, 0x75, 1, false},
        Case{0x42, 1, 0x11, 14, 0x50, 2, true},      Case{0x25, 2, 3, 18, std::nullopt, 0, false},
        Case{0x59, 2, 3, 15, std::nullopt, 0, true},
    };
    constexpr std::size_t Bones = 8;
    const glm::vec3 ModelOrigin(10.0f, 20.0f, 30.0f);
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(testing::Message() << "kind " << probe.kind);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "cola con 5d9/0 y joints llenos",
                                            .type = 3,
                                            .step = probe.step,
                                            .skill = probe.skill,
                                            .target = 0,
                                            .kind = probe.kind});
        monster.position = {100.0f, 200.0f, 300.0f};
        monster.scale = 4.0f;
        monster.angles = {13.0f, 27.0f, 41.0f};
        monster.light = {0.2f, 0.3f, 0.4f};
        monster.hands[0].bone = 2;
        monster.hands[1].bone = 3;
        monster.bodyPose.assign(Bones, Client::Math::BoneTransform(1.0f));
        for (std::size_t bone = 0; bone < Bones; ++bone)
            monster.bodyPose[bone][3] =
                glm::vec3(static_cast<float>(bone), 2.0f * static_cast<float>(bone), 30.0f + static_cast<float>(bone));
        game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                               Client::Kernel::SharedModelPlacement{.scale = 2.0f, .origin = ModelOrigin});
        SetPoolAvailability(true, false, true);
        CrtRandom expectedRandom(game->cloth.random.State());
        expectedRandom.Discard(static_cast<std::uint32_t>(probe.draws));

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(game->cloth.random.State(), expectedRandom.State());
        EXPECT_EQ(sounds, probe.sound ? std::vector<std::int32_t>{*probe.sound} : std::vector<std::int32_t>{});
        EXPECT_EQ(soundDraws, probe.sound ? std::vector<int>{probe.soundDraw} : std::vector<int>{});
        std::vector<const Client::Particles::Particle*> fires;
        for (const Client::Particles::Particle& particle : game->particles.All())
        {
            if (particle.alive && particle.type == Client::Particles::FireParticle)
                fires.push_back(&particle);
        }
        ASSERT_EQ(fires.size(), 4u);
        const std::array<std::size_t, 4> bones =
            probe.alternatingHands ? std::array<std::size_t, 4>{2, 3, 2, 3} : std::array<std::size_t, 4>{2, 2, 3, 3};
        for (std::size_t index = 0; index < fires.size(); ++index)
        {
            const auto& fire = *fires[index];
            const glm::vec3 expectedPosition = Client::Math::OriginalTransformPosition(
                Client::Math::OriginalMatrixOf(monster.bodyPose[bones[index]]), glm::vec3(0.0f), 2.0f, ModelOrigin);
            EXPECT_EQ(fire.subtype, 0);
            EXPECT_EQ(fire.position, expectedPosition);
            EXPECT_EQ(fire.angles, monster.angles);
            EXPECT_EQ(fire.light, monster.light);
            EXPECT_GT(fire.life, 0);
            EXPECT_GT(fire.scale, 0.0f);
            EXPECT_EQ(fire.owner, 0u);
        }
    }
}

TEST_F(MonsterAttackCasesTest, FullJointPoolsStillCreateTheSupportedThunderParticles)
{
    constexpr std::size_t Bones = 8;
    const glm::vec3 ModelOrigin(10.0f, 20.0f, 30.0f);
    Load(0);
    ActorState& monster = Prepare(Probe{.name = "skill 3, tipo 0x22, partículas 5ca/0",
                                        .type = 3,
                                        .step = 2,
                                        .skill = 3,
                                        .target = 0,
                                        .kind = std::uint16_t{0x22}});
    monster.position = {100.0f, 200.0f, 300.0f};
    monster.scale = 4.0f;
    monster.angles = {13.0f, 27.0f, 41.0f};
    monster.hands[0].bone = 2;
    monster.hands[1].bone = 3;
    monster.bodyPose.assign(Bones, Client::Math::BoneTransform(1.0f));
    for (std::size_t bone = 0; bone < Bones; ++bone)
        monster.bodyPose[bone][3] =
            glm::vec3(static_cast<float>(bone), 2.0f * static_cast<float>(bone), 30.0f + static_cast<float>(bone));
    game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                           Client::Kernel::SharedModelPlacement{.scale = 2.0f, .origin = ModelOrigin});
    SetPoolAvailability(true, false, true);
    CrtRandom expectedRandom(game->cloth.random.State());
    expectedRandom.Discard(14);

    const auto stepped = Step(monster);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Draws(), 14);
    EXPECT_EQ(game->cloth.random.State(), expectedRandom.State());
    EXPECT_TRUE(sounds.empty());
    const auto particles = game->particles.All();
    ASSERT_EQ(std::count_if(particles.begin(), particles.end(), [](const auto& particle)
                            { return particle.alive && particle.type == Client::Particles::ThunderParticle; }),
              4);
    const std::array<std::size_t, 4> bones{2, 2, 3, 3};
    for (std::size_t index = 0; index < bones.size(); ++index)
    {
        const auto& thunder = particles[index];
        const glm::vec3 expectedPosition = Client::Math::OriginalTransformPosition(
            Client::Math::OriginalMatrixOf(monster.bodyPose[bones[index]]), glm::vec3(0.0f), 2.0f, ModelOrigin);
        EXPECT_EQ(thunder.type, Client::Particles::ThunderParticle);
        EXPECT_EQ(thunder.subtype, 0);
        EXPECT_EQ(thunder.position, expectedPosition);
        EXPECT_EQ(thunder.angles, monster.angles);
        EXPECT_EQ(thunder.light, glm::vec3(1.0f));
        EXPECT_GT(thunder.life, 0);
        EXPECT_FLOAT_EQ(thunder.verticalSpeed, 20.0f);
        EXPECT_GT(thunder.scale, 0.0f);
    }
}

TEST_F(MonsterAttackCasesTest, ThunderSkillThreeUsesItsNativeBoneOffsetAndLocalLight)
{
    constexpr std::size_t Bones = 2;
    const glm::vec3 ModelOrigin(10.0f, 20.0f, 30.0f);
    const glm::vec3 ActorLight(0.2f, 0.3f, 0.4f);
    const glm::vec3 LocalLight(1.0f);
    struct Case
    {
        std::int32_t type;
        std::optional<std::uint16_t> model;
        std::optional<std::uint16_t> kind;
        glm::vec3 offset;
    };
    const std::array cases{
        Case{3, std::nullopt, std::uint16_t{0x27}, {0.0f, -130.0f, 0.0f}},
        Case{3, Client::Tables::Word(Client::Tables::PlayerSkeletonModel), std::nullopt, {0.0f, 0.0f, 0.0f}},
    };
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(probe.type);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "skill 3, rayo 5ca/0",
                                            .type = probe.type,
                                            .step = 2,
                                            .skill = 3,
                                            .target = 0,
                                            .kind = probe.kind,
                                            .model = probe.model});
        monster.position = {100.0f, 200.0f, 300.0f};
        monster.scale = 4.0f;
        monster.light = ActorLight;
        monster.hands[0].bone = 0;
        monster.bodyPose.assign(Bones, Client::Math::BoneTransform(1.0f));
        monster.bodyPose[0][3] = glm::vec3(1.0f, 2.0f, 3.0f);
        game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                               Client::Kernel::SharedModelPlacement{.scale = 2.0f, .origin = ModelOrigin});
        SetPoolAvailability(true, false, true);

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 4);
        EXPECT_TRUE(sounds.empty());
        const auto particles = game->particles.All();
        const auto thunder =
            std::find_if(particles.begin(), particles.end(), [](const auto& particle)
                         { return particle.alive && particle.type == Client::Particles::ThunderParticle; });
        ASSERT_NE(thunder, particles.end());
        const glm::vec3 expectedPosition = Client::Math::OriginalTransformPosition(
            Client::Math::OriginalMatrixOf(monster.bodyPose[0]), probe.offset, 2.0f, ModelOrigin);
        EXPECT_EQ(thunder->position, expectedPosition);
        EXPECT_EQ(thunder->light, LocalLight);
        EXPECT_EQ(monster.light, ActorLight);
        EXPECT_EQ(thunder->angles, monster.angles);
    }
}

TEST_F(MonsterAttackCasesTest, PartialParticlePoolsKeepFireCallerAndConstructorRandomInterleaved)
{
    constexpr int TailSkillReads = 2;
    constexpr int FireAttempts = 4;
    for (const std::size_t freeSlots : {1u, 2u, 3u})
    {
        SCOPED_TRACE(freeSlots);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "skill 3, fuego 0x25, pool parcial",
                                            .type = 3,
                                            .step = 2,
                                            .skill = 3,
                                            .target = 0,
                                            .kind = std::uint16_t{0x25}});
        monster.hands[0].bone = 0;
        monster.hands[1].bone = 1;
        monster.bodyPose.assign(2, Client::Math::BoneTransform(1.0f));
        SetPoolAvailability(true, true, true);
        SetFreeParticleSlots(freeSlots);

        CrtRandom expectedRandom(game->cloth.random.State());
        for (int read = 0; read < TailSkillReads; ++read)
            static_cast<void>(expectedRandom.Next());
        std::vector<float> expectedRotations;
        for (int attempt = 0; attempt < FireAttempts; ++attempt)
        {
            static_cast<void>(expectedRandom.Next());
            if (static_cast<std::size_t>(attempt) < freeSlots)
            {
                static_cast<void>(expectedRandom.Next());
                static_cast<void>(expectedRandom.Next());
                expectedRotations.push_back(static_cast<float>(expectedRandom.Next() % 360));
            }
        }

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), TailSkillReads + FireAttempts + 3 * static_cast<int>(freeSlots));
        EXPECT_EQ(game->cloth.random.State(), expectedRandom.State());
        std::vector<float> rotations;
        for (const Client::Particles::Particle& particle : game->particles.All())
        {
            if (particle.alive && particle.type == Client::Particles::FireParticle)
                rotations.push_back(particle.rotation);
        }
        EXPECT_EQ(rotations, expectedRotations);
        EXPECT_TRUE(sounds.empty());
    }
}

TEST_F(MonsterAttackCasesTest, TailCasesWithoutParticlesContinueWhenTheirJointPoolIsFull)
{
    const std::vector<Probe> probes{
        {.name = "0x45, skill 0x11", .type = 3, .step = 1, .skill = 0x11, .draws = 1, .kind = std::uint16_t{0x45}},
        {.name = "0x2e, skill 0x11",
         .type = 3,
         .step = 1,
         .skill = 0x11,
         .draws = 1,
         .sounds = {0x75},
         .kind = std::uint16_t{0x2e}},
        {.name = "0x30, skill 3", .type = 3, .step = 2, .skill = 3, .draws = 8, .kind = std::uint16_t{0x30}},
        {.name = "0x4d, skill 3, desde 8", .type = 3, .step = 8, .skill = 3, .draws = 7, .kind = std::uint16_t{0x4d}}};
    withParticles = false;
    for (const Probe& probe : probes)
    {
        SCOPED_TRACE(probe.name);
        Load(0);
        ActorState& monster = Prepare(probe);
        SetPoolAvailability(false, false, true);
        const auto stepped = Step(monster);
        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(sounds, probe.sounds);
        EXPECT_TRUE(std::none_of(game->particles.All().begin(), game->particles.All().end(),
                                 [](const auto& particle) { return particle.alive; }));
    }
    withParticles = true;
}

TEST_F(MonsterAttackCasesTest, AFullJointPoolReachesTheMissingFireParticleAfterItsNativePrefix)
{
    Load(0);
    ActorState& monster = Prepare(Probe{.name = "0x3d, skill 0x11, sin partículas",
                                        .type = 3,
                                        .step = 1,
                                        .skill = 0x11,
                                        .target = 0,
                                        .kind = std::uint16_t{0x3d}});
    SetPoolAvailability(true, false, true);
    withParticles = false;

    const auto stepped = Step(monster);

    EXPECT_TRUE(!stepped.HasValue() && stepped.Error().starts_with("0x4f874f")) << stepped.Error();
    EXPECT_EQ(Draws(), 8);
    EXPECT_EQ(sounds, std::vector<std::int32_t>{0x75});
    EXPECT_EQ(soundDraws, std::vector<int>{7});
    withParticles = true;
}

TEST_F(MonsterAttackCasesTest, AFullJointPoolReachesTheMissingThunderParticleAfterItsNativePrefix)
{
    Load(0);
    ActorState& monster = Prepare(Probe{.name = "0x22, skill 3, sin partículas",
                                        .type = 3,
                                        .step = 2,
                                        .skill = 3,
                                        .target = 0,
                                        .kind = std::uint16_t{0x22}});
    SetPoolAvailability(true, false, true);
    withParticles = false;

    const auto stepped = Step(monster);

    EXPECT_TRUE(!stepped.HasValue() && stepped.Error().starts_with("0x4f8dab")) << stepped.Error();
    EXPECT_EQ(Draws(), 3);
    EXPECT_TRUE(sounds.empty());
    withParticles = true;
}

TEST_F(MonsterAttackCasesTest, SaturatedSkillTailsCoverTheFiniteStepCases)
{
    const std::vector<std::uint16_t> oddGroups{0x59, 0x5f, 0x70, 0x76, 0x7c, 0x82, 0x8f};
    Load(0);
    for (const std::uint16_t kind : oddGroups)
    {
        SCOPED_TRACE(testing::Message() << "grupo " << kind);
        ExpectSaturated(
            Probe{.name = "skill 0x11 del grupo en 1", .type = 3, .step = 1, .skill = 0x11, .draws = 2, .kind = kind});
        ExpectSaturated(Probe{.name = "skill 3 del grupo en 1",
                              .type = 3,
                              .step = 1,
                              .skill = 3,
                              .draws = 3,
                              .sounds = {0x50},
                              .kind = kind});
    }
    for (const std::uint16_t kind : {std::uint16_t{0x57}, std::uint16_t{0x5d}, std::uint16_t{0x63}, std::uint16_t{0x74},
                                     std::uint16_t{0x7a}, std::uint16_t{0x80}, std::uint16_t{0x8d}})
    {
        ExpectSaturated(
            Probe{.name = "skill 0x11 del alias en 1", .type = 3, .step = 1, .skill = 0x11, .draws = 1, .kind = kind});
    }
    for (const std::uint16_t kind : {std::uint16_t{0x49}, std::uint16_t{0x4b}, std::uint16_t{0x4d}})
    {
        SCOPED_TRACE(testing::Message() << "tipo " << kind);
        const int draws = kind == 0x4d ? 2 : 1;
        ExpectSaturated(Probe{
            .name = "skill 0x11 sin RNG extra", .type = 3, .step = 2, .skill = 0x11, .draws = draws, .kind = kind});
    }
    for (const std::uint16_t kind : {std::uint16_t{0xa3}, std::uint16_t{0xa5}, std::uint16_t{0xa7}, std::uint16_t{0xa9},
                                     std::uint16_t{0xab}, std::uint16_t{0xad}})
    {
        SCOPED_TRACE(testing::Message() << "tipo " << kind);
        ExpectSaturated(Probe{.name = "skill 0x11 acción 4 paso 8 sin arco",
                              .type = 3,
                              .step = 8,
                              .action = 4,
                              .skill = 0x11,
                              .draws = 2,
                              .kind = kind,
                              .right = std::uint16_t{0xc17}});
    }
    for (const std::uint16_t kind : {std::uint16_t{0xa3}, std::uint16_t{0xa5}, std::uint16_t{0xa7}, std::uint16_t{0xa9},
                                     std::uint16_t{0xab}, std::uint16_t{0xad}})
    {
        ExpectSaturated(Probe{.name = "skill 0x11 acción 3 paso 15",
                              .type = 3,
                              .step = 15,
                              .action = 3,
                              .skill = 0x11,
                              .draws = 1,
                              .kind = kind,
                              .right = std::uint16_t{0xc17}});
    }
    for (const std::size_t hero : {std::size_t{0}, std::size_t{399}})
    {
        game->world.SetHero(hero);
        for (const std::uint8_t step : {std::uint8_t{7}, std::uint8_t{8}})
        {
            const int draws = step == 8 ? (hero == 0 ? 3879 : 31) : 1;
            ExpectSaturated(Probe{.name = "0xa25 fallback de flecha",
                                  .type = 3,
                                  .step = step,
                                  .skill = 0x11,
                                  .draws = draws,
                                  .kind = std::uint16_t{0xa3},
                                  .right = std::uint16_t{0xa25}});
        }
    }
}

TEST_F(MonsterAttackCasesTest, SaturatedSoundsKeepTheirNativeRngOrder)
{
    const std::vector<Probe> probes{{.name = "0x3d sonido después de seis RNG",
                                     .type = 3,
                                     .step = 1,
                                     .skill = 0x11,
                                     .draws = 11,
                                     .sounds = {0x75},
                                     .kind = std::uint16_t{0x3d}},
                                    {.name = "0x25 sonido después de L",
                                     .type = 3,
                                     .step = 1,
                                     .skill = 0x11,
                                     .draws = 5,
                                     .sounds = {0x75},
                                     .kind = std::uint16_t{0x25}},
                                    {.name = "0x25 skill 3 sonido después de dos L",
                                     .type = 3,
                                     .step = 1,
                                     .skill = 3,
                                     .draws = 6,
                                     .sounds = {0x75},
                                     .kind = std::uint16_t{0x25}}};
    const std::vector<int> expectedSoundDraws{7, 1, 2};
    Load(0);
    for (std::size_t index = 0; index < probes.size(); ++index)
    {
        ExpectSaturated(probes[index]);
        EXPECT_EQ(soundDraws, std::vector<int>{expectedSoundDraws[index]});
    }
}

TEST_F(MonsterAttackCasesTest, Saturated49ActionFourStoresTheBoneTrailBeforeTheSoundAndTail)
{
    constexpr std::size_t TrailBone = 11;
    constexpr glm::vec3 Untouched(-1.0f);
    for (const std::uint16_t kind : {std::uint16_t{0x49}, std::uint16_t{0x4b}})
    {
        SCOPED_TRACE(kind);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "paso 13 acción 4",
                                            .type = 3,
                                            .step = 13,
                                            .action = 4,
                                            .skill = 0,
                                            .draws = 2,
                                            .sounds = {0x42},
                                            .kind = kind});
        monster.bodyPose.assign(16, Client::Math::BoneTransform(1.0f));
        for (std::size_t bone = 0; bone < monster.bodyPose.size(); ++bone)
            monster.bodyPose[bone][3] = glm::vec3(static_cast<float>(bone), 2.0f * static_cast<float>(bone), 30.0f);
        monster.trailOrigin = Untouched;
        game->world.PlaceModel(
            Client::Tables::ModelSlot{monster.type},
            Client::Kernel::SharedModelPlacement{.scale = monster.scale, .origin = monster.position});
        const glm::vec3 expectedTrail =
            Client::Math::OriginalTransformPosition(Client::Math::OriginalMatrixOf(monster.bodyPose[TrailBone]),
                                                    glm::vec3(-50.0f, 100.0f, 0.0f), monster.scale, monster.position);
        SaturatePools();

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 2);
        EXPECT_EQ(soundDraws, std::vector<int>{0});
        EXPECT_NE(monster.trailOrigin, Untouched);
        EXPECT_EQ(monster.trailOrigin, expectedTrail);
        EXPECT_EQ(monster.trailOrigin, Client::Math::OriginalTransformPosition(
                                           Client::Math::OriginalMatrixOf(monster.bodyPose[TrailBone]),
                                           glm::vec3(-50.0f, 100.0f, 0.0f), monster.scale, monster.position));
    }
}

TEST_F(MonsterAttackCasesTest, SaturatedOddGroupPreservesBothSelectorPaths)
{
    for (const std::uint16_t kind : {std::uint16_t{0x59}, std::uint16_t{0x5f}, std::uint16_t{0x70}, std::uint16_t{0x76},
                                     std::uint16_t{0x7c}, std::uint16_t{0x82}, std::uint16_t{0x8f}})
    {
        for (const bool odd : {false, true})
        {
            SCOPED_TRACE(testing::Message() << "tipo " << kind << ", impar " << odd);
            Load(0);
            const Probe probe{.name = "grupo con '2'",
                              .type = 3,
                              .step = 2,
                              .skill = CaseSkill,
                              .draws = odd ? 6 : 4,
                              .sounds = odd ? std::vector<std::int32_t>{0x42} : std::vector<std::int32_t>{},
                              .kind = kind};
            ActorState& monster = Prepare(probe);
            game->cloth.random = CrtRandom(SeedForSecondRandomParity(odd));
            SaturatePools();

            const auto stepped = Step(monster);

            EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(Draws(), probe.draws);
            EXPECT_EQ(sounds, probe.sounds);
        }
    }
}

TEST_F(MonsterAttackCasesTest, Saturated49AttackKeepsTheFifthTrailPointAndActorPosition)
{
    for (const std::uint16_t kind : {std::uint16_t{0x49}, std::uint16_t{0x4b}})
    {
        SCOPED_TRACE(kind);
        Load(0);
        const Probe probe{.name = "ataque con rastro", .type = 3, .step = 11, .action = 3, .draws = 348, .kind = kind};
        ActorState& monster = Prepare(probe);
        ASSERT_NE(game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(monster.type)}),
                  nullptr);
        const glm::vec3 actorPosition = monster.position;
        CrtRandom expected(game->cloth.random.State());
        expected.Discard(336);
        glm::vec3 expectedTrail{};
        constexpr int OffsetSpan = 1001;
        constexpr int OffsetCenter = 500;
        constexpr float TrailRise = 500.0f;
        for (int iteration = 0; iteration < 5; ++iteration)
        {
            const auto dx = static_cast<std::int32_t>(expected.Next() % OffsetSpan) - OffsetCenter;
            const auto dy = static_cast<std::int32_t>(expected.Next() % OffsetSpan) - OffsetCenter;
            expectedTrail = {static_cast<float>(static_cast<double>(actorPosition.x) + static_cast<double>(dx)),
                             static_cast<float>(static_cast<double>(actorPosition.y) + static_cast<double>(dy)),
                             static_cast<float>(static_cast<double>(actorPosition.z) + static_cast<double>(TrailRise))};
        }
        expected.Discard(Tail);
        SaturatePools();

        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), probe.draws);
        EXPECT_EQ(monster.position, actorPosition);
        EXPECT_EQ(monster.trailOrigin, expectedTrail);
        EXPECT_EQ(sounds, probe.sounds);
    }
}

// The wizard effects the monsters create, with their arguments: 0xcb/3 (owner c) and 0xcc/4 of 0x439cd0; the three
// 0xc2/7 of 0x43b172 around the hero, with the light (0.8f, 0.5, 0.1f) and key 0; the five 0xcf/3 to /7 of 0x429152
// with the light (1, 1, 1); the ownerless 0xcb/0 and 0xcc/0 of 0x4f7096; the eighteen 0xc2/1 of 0x4f7010 with c as
// owner and the heading in steps of 20; the three 0xc2/2 of bone 11 of 0x4f6e51 with the shifted angles and the
// surrounding 0xc2/0 (0x4f6fc5); and the 0xc2/5 of bone 6 of 0x4f8368.
TEST_F(MonsterAttackCasesTest, TheMonsterWizardEffectsKeepTheirArguments)
{
    const auto alive = [this](std::int16_t type)
    {
        std::vector<const Client::Effects::ModelEffect*> found;
        for (const Client::Effects::ModelEffect& effect : game->world.Map().effects.Effects())
        {
            if (effect.alive && effect.type == type)
                found.push_back(&effect);
        }
        return found;
    };
    const glm::vec3 meteorLight(0.8f, 0.5f, 0.1f);
    {
        Load(24);
        ActorState& monster = Prepare(Probe{.name = "0x91 con 0xc8", .type = 0x91, .step = 13, .skill = 0xc8});
        ASSERT_TRUE(Step(monster).HasValue());
        const auto inner = alive(Client::Effects::InnerCircleEffect);
        const auto outer = alive(Client::Effects::OuterCircleEffect);
        ASSERT_EQ(inner.size(), 1u);
        ASSERT_EQ(outer.size(), 1u);
        EXPECT_EQ(inner.front()->subtype, 3);
        EXPECT_EQ(inner.front()->ownerContext, &monster);
        EXPECT_EQ(inner.front()->life, 30);
        EXPECT_EQ(outer.front()->subtype, 4);
        EXPECT_EQ(outer.front()->ownerContext, nullptr);
        EXPECT_EQ(outer.front()->life, 20);
    }
    {
        Load(24);
        ActorState& monster = Prepare(Probe{.name = "0x95 con 1", .type = 0x95, .step = 14, .skill = 1});
        ActorState& hero = game->world.Hero();
        hero.position = glm::vec3(3000.0f, 4000.0f, 250.0f);
        ASSERT_TRUE(Step(monster).HasValue());
        const auto fires = alive(Client::Effects::FireEffect);
        ASSERT_EQ(fires.size(), 3u);
        for (const Client::Effects::ModelEffect* fire : fires)
        {
            EXPECT_EQ(fire->subtype, 7);
            EXPECT_EQ(fire->ownerContext, nullptr);
            EXPECT_EQ(fire->speed, 0.0f);
            EXPECT_EQ(fire->light, meteorLight);
            // The creation's x adds 200 to 299 and y −50 to 49 to the hero's ± 100.
            EXPECT_GE(fire->transform.position.x, 3000.0f - 100.0f + 200.0f);
            EXPECT_LT(fire->transform.position.x, 3000.0f + 100.0f + 300.0f);
            EXPECT_GE(fire->transform.position.y, 4000.0f - 100.0f - 50.0f);
            EXPECT_LT(fire->transform.position.y, 4000.0f + 100.0f + 50.0f);
        }
    }
    {
        Load(33);
        ActorState& monster = Prepare(Probe{.name = "0x135", .type = 0x135, .step = 10});
        ASSERT_TRUE(Step(monster).HasValue());
        const auto twisters = alive(Client::Effects::StormEffect);
        ASSERT_EQ(twisters.size(), 5u);
        for (std::size_t index = 0; index < twisters.size(); ++index)
        {
            EXPECT_EQ(twisters[index]->subtype, static_cast<std::int32_t>(3 + index));
            EXPECT_EQ(twisters[index]->light, glm::vec3(1.0f));
            EXPECT_EQ(twisters[index]->transform.position, monster.position);
        }
    }
    {
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "0x26 en 1", .type = 0x26, .step = 1, .skill = CaseSkill});
        ASSERT_TRUE(Step(monster).HasValue());
        const auto inner = alive(Client::Effects::InnerCircleEffect);
        ASSERT_EQ(inner.size(), 1u);
        EXPECT_EQ(inner.front()->subtype, 0);
        EXPECT_EQ(inner.front()->ownerContext, nullptr);
        EXPECT_EQ(alive(Client::Effects::OuterCircleEffect).size(), 1u);
        EXPECT_EQ(alive(Client::Effects::FireEffect).size(), 1u);
    }
    {
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "0x23 en 1", .type = 0x23, .step = 1, .skill = CaseSkill});
        ASSERT_TRUE(Step(monster).HasValue());
        const auto fires = alive(Client::Effects::FireEffect);
        ASSERT_EQ(fires.size(), 18u);
        for (std::size_t index = 0; index < fires.size(); ++index)
        {
            EXPECT_EQ(fires[index]->subtype, 1);
            EXPECT_EQ(fires[index]->ownerContext, &monster);
            EXPECT_EQ(fires[index]->transform.angles, glm::vec3(0.0f, 0.0f, static_cast<float>(index) * 20.0f));
        }
    }
    {
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "0x2a en 1", .type = 0x2a, .step = 1, .skill = CaseSkill});
        monster.angles = glm::vec3(5.0f, 7.0f, 90.0f);
        ASSERT_TRUE(Step(monster).HasValue());
        std::vector<glm::vec3> falling;
        std::size_t scattered = 0;
        for (const Client::Effects::ModelEffect* fire : alive(Client::Effects::FireEffect))
        {
            if (fire->subtype == 2)
                falling.push_back(fire->transform.angles);
            else if (fire->subtype == 0)
                ++scattered;
        }
        EXPECT_EQ(falling,
                  (std::vector<glm::vec3>{{-15.0f, 7.0f, 60.0f}, {-25.0f, 7.0f, 90.0f}, {-15.0f, 7.0f, 120.0f}}));
        EXPECT_EQ(scattered, 1u);
    }
    {
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "0x57 en 13", .type = 0x57, .step = 13, .skill = 0x11});
        ASSERT_TRUE(Step(monster).HasValue());
        const auto fires = alive(Client::Effects::FireEffect);
        ASSERT_EQ(fires.size(), 1u);
        EXPECT_EQ(fires.front()->subtype, 5);
        EXPECT_EQ(fires.front()->life, 40);
        EXPECT_EQ(fires.front()->light, monster.light);
    }
}

// 0x4f75b5 (0x59, 0x5f, 0x70, 0x76, 0x7c, 0x82 and 0x8f): with '2', rand() & 1; with 1, two more rand(), the 0xc2/0
// (0x4f7930, two rand() of its creation), sound 0x42 and the tail; with 0, at 1 the 0xf6/1 (0x4f789b) and otherwise
// the tail.
TEST_F(MonsterAttackCasesTest, TheOddDrawPicksTheEffectOfTheGroup)
{
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        Load(map);
        for (const std::int32_t type : {0x59, 0x5f, 0x70, 0x76, 0x7c, 0x82, 0x8f})
        {
            for (const std::uint8_t step : {std::uint8_t{1}, std::uint8_t{2}})
            {
                SCOPED_TRACE(type);
                ActorState& monster = Prepare(Probe{.name = "grupo", .type = type, .step = step, .skill = CaseSkill});
                CrtRandom expected(game->cloth.random.State());
                expected.Discard(SkillRead);
                const bool odd = (expected.Next() & 1) != 0;
                const auto stepped = Step(monster);
                if (odd)
                {
                    EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? std::string() : stepped.Error());
                    EXPECT_EQ(Draws(), SkillRead + 1 + 2 + 2 + Tail);
                    EXPECT_EQ(sounds, (std::vector<std::int32_t>{0x42}));
                    EXPECT_TRUE(std::ranges::any_of(
                        game->world.Map().effects.Effects(), [](const Client::Effects::ModelEffect& effect)
                        { return effect.alive && effect.type == Client::Effects::FireEffect; }));
                    // The fire is still alive; it is turned off so the even round only looks for its 0xf6.
                    for (auto& effect : game->world.Map().effects.Effects())
                    {
                        effect.alive = false;
                    }
                }
                else if (step == 1)
                {
                    EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
                    EXPECT_EQ(Draws(), SkillRead + 1 + Tail);
                    const auto effects = game->world.Map().effects.Effects();
                    const auto inferno =
                        std::find_if(effects.begin(), effects.end(), [](const auto& effect) { return effect.alive; });
                    ASSERT_NE(inferno, effects.end());
                    EXPECT_EQ(inferno->type, 0xf6);
                    EXPECT_EQ(inferno->subtype, 1);
                    EXPECT_EQ(inferno->transform.position, monster.position);
                    EXPECT_EQ(inferno->ownerContext, nullptr);
                    EXPECT_EQ(inferno->life, 35);
                    inferno->alive = false;
                }
                else
                {
                    EXPECT_TRUE(stepped.HasValue());
                    EXPECT_EQ(Draws(), SkillRead + 1 + Tail);
                }
            }
        }
    }
}

// 0x4f715a (+0x376 0x2d), on each step: four times three rand() & 31 − 16, bone 2's point (without own bones, the
// matrix at zero: the position, Q-C318) and the particles 0x607/0 (two rand()) and 0x5e4 (four). Then, the tail.
// Without the pool it stops at the first, after the three of the offset.
TEST_F(MonsterAttackCasesTest, TheBleedingMonsterDropsFourPairs)
{
    constexpr int Pairs = 4;
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        Load(map);
        ActorState& monster = Prepare(Probe{.name = "0x2d", .type = 0x2d, .step = 3});
        game->world.PlaceModel(monster);
        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), Pairs * (3 + 2 + 4) + Tail);
        int drops = 0;
        int blood = 0;
        for (const Client::Particles::Particle& particle : game->particles.All())
        {
            if (!particle.alive)
                continue;
            EXPECT_EQ(particle.position, monster.position);
            // The blood overrides the x rotation with rand() % 360 (0x542b3b); the drop keeps the request's angles.
            EXPECT_EQ(particle.angles.y, monster.angles.y);
            EXPECT_EQ(particle.angles.z, monster.angles.z);
            if (particle.type == Client::Particles::DropParticle)
            {
                EXPECT_EQ(particle.angles.x, monster.angles.x);
            }
            drops += particle.type == Client::Particles::DropParticle ? 1 : 0;
            blood += particle.type == Client::Particles::BloodParticle ? 1 : 0;
        }
        EXPECT_EQ(drops, Pairs);
        EXPECT_EQ(blood, Pairs);

        withParticles = false;
        ActorState& dry = Prepare(Probe{.name = "0x2d sin pool", .type = 0x2d, .step = 3});
        game->world.PlaceModel(dry);
        const auto cut = Step(dry);
        EXPECT_TRUE(!cut.HasValue() && cut.Error().starts_with("0x4f71ed"));
        EXPECT_EQ(Draws(), 3);
        withParticles = true;
    }
}

// 0x4f7ab9 (+0x376 0x49 and 0x4b outside action 3, at 13): the point (−50, 100, 0) of bone 11 of the own bones goes
// to +0x17c..+0x184 before the effect 0x106/1 (0x4f80cf, CL11), which comes out of there with c as owner and 45 more
// on the angles' x; then, sound 0x42 and the tail.
TEST_F(MonsterAttackCasesTest, TheTrailStartsAtTheEleventhBone)
{
    constexpr std::size_t Bones = 16;
    constexpr std::size_t TrailBone = 11;
    const glm::vec3 untouched(-1.0f);
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        Load(map);
        ActorState& monster =
            Prepare(Probe{.name = "0x49", .type = 0x49, .step = 13, .action = 4, .joints = JointTable});
        monster.bodyPose.assign(Bones, Client::Math::BoneTransform(1.0f));
        for (std::size_t bone = 0; bone < Bones; ++bone)
            monster.bodyPose[bone][3] = glm::vec3(static_cast<float>(bone), 2.0f * static_cast<float>(bone), 30.0f);
        monster.trailOrigin = untouched;
        game->world.PlaceModel(
            Client::Tables::ModelSlot{monster.type},
            Client::Kernel::SharedModelPlacement{.scale = monster.scale, .origin = monster.position});

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        const glm::vec3 expected =
            Client::Math::OriginalTransformPosition(Client::Math::OriginalMatrixOf(monster.bodyPose[TrailBone]),
                                                    glm::vec3(-50.0f, 100.0f, 0.0f), monster.scale, monster.position);
        EXPECT_EQ(monster.trailOrigin, expected);
        EXPECT_NE(monster.trailOrigin, monster.position);
        EXPECT_EQ(Draws(), Tail);
        EXPECT_EQ(sounds, (std::vector<std::int32_t>{StabSound, 0x42}));
        const auto effects = game->world.Map().effects.Effects();
        const auto stab = std::find_if(effects.begin(), effects.end(),
                                       [](const auto& effect) { return effect.alive && effect.type == 0x106; });
        ASSERT_NE(stab, effects.end());
        EXPECT_EQ(stab->subtype, 1);
        EXPECT_EQ(stab->ownerContext, &monster);
        EXPECT_EQ(stab->transform.angles.x, monster.angles.x + 45.0f);
        for (auto& effect : effects)
            effect.alive = false;

        // At 9, the same 0x4ec110 without writing anything.
        ActorState& later = Prepare(Probe{.name = "0x4b en 9", .type = 0x4b, .step = 9, .action = 4});
        later.trailOrigin = untouched;
        ASSERT_TRUE(Step(later).HasValue());
        EXPECT_EQ(later.trailOrigin, untouched);
    }
}

// The tail with 0x11 in +0x38e (0x4f8147): the cases always leave, without the second read; sounds 0x75 and 0x50 at
// 1 come out before the joint that stops. The 0x57 at 13 creates its 0xc2/5 from bone 6 (without rand()). The switch
// batch's 0x106/1 ask for their child's joints and their sound 0x7a before the joint 0x614/2, which no longer stops;
// the 0x4b in action 4 and at 13 reaches 0x4f8493 after the 0x106/1 of its +0x376 case (0x4f80cf) and its sound 0x42.
// The odd ones from 0xa3 to 0xad draw the right hand in the creation (0x51443f): 0xa25 (the bow) or 0xc17; here it is
// written. With the bow, at 8, the arrow of 0x4f816f (0x53e2b0 → 0x53d9a0 with the hands) gives the 0x111 with its
// joint 0x618/5 (0x51bf35), the own record's close and the fifteen turns of the bow hand 0xa25
// (0x53e630..0x53e73a): in each, the rand() % 360 of 0x53e6b0, the coin of 0x53e6d4 and the five of 0x5c5/0
// (0x540333, 0x54041f, 0x540436, 0x54045c and 0x540480). The 0x617/3 of the even coin takes nothing: here the joint
// pool is empty.
TEST_F(MonsterAttackCasesTest, TheSkill0x11CasesLeaveAfterTheirEffect)
{
    constexpr int ReignShine = 15 * (2 + 5);
    constexpr std::uint16_t Bow = 0xa25;
    constexpr std::uint16_t Staff = 0xc17;
    const std::vector<Probe> probes{
        {.name = "0xa3 con el arco en 8",
         .type = 0xa3,
         .step = 8,
         .skill = 0x11,
         .draws = SkillRead + OwnRecord + ReignShine,
         .right = Bow},
        {.name = "0xa9 con el arco en 9", .type = 0xa9, .step = 9, .skill = 0x11, .draws = SkillRead, .right = Bow},
        {.name = "0xa7 en la 3 y en 15", .type = 0xa7, .step = 15, .skill = 0x11, .draws = SkillRead, .right = Staff},
        {.name = "0xad en la 3 y en 14", .type = 0xad, .step = 14, .skill = 0x11, .draws = SkillRead, .right = Staff},
        {.name = "0xad en la 4 y en 7",
         .type = 0xad,
         .step = 7,
         .action = 4,
         .skill = 0x11,
         .draws = SkillRead,
         .right = Staff},
        {.name = "0xab con el arco en la 4 y en 8",
         .type = 0xab,
         .step = 8,
         .action = 4,
         .skill = 0x11,
         .draws = SkillRead + OwnRecord + ReignShine,
         .right = Bow},
        {.name = "0x59 en 14",
         .type = 0x59,
         .step = 14,
         .skill = 0x11,
         .draws = 2 * SkillRead,
         .sounds = {StabSound},
         .joints = JointTable},
        {.name = "0x8f en 13", .type = 0x8f, .step = 13, .skill = 0x11, .draws = 2 * SkillRead},
        {.name = "0x57 en 13", .type = 0x57, .step = 13, .skill = 0x11, .draws = SkillRead},
        {.name = "0x8d en 14", .type = 0x8d, .step = 14, .skill = 0x11, .draws = SkillRead},
        {.name = "0x4d en 14",
         .type = 0x4d,
         .step = 14,
         .skill = 0x11,
         .draws = 2 * SkillRead,
         .sounds = {StabSound},
         .joints = JointTable},
        {.name = "0x4b en la 4 y en 13",
         .type = 0x4b,
         .step = 13,
         .action = 4,
         .skill = 0x11,
         .draws = SkillRead,
         .sounds = {StabSound, 0x42, StabSound},
         .joints = JointTable},
        {.name = "0x49 en la 4 y en 12", .type = 0x49, .step = 12, .action = 4, .skill = 0x11, .draws = SkillRead},
        {.name = "0x45 en 1",
         .type = 0x45,
         .step = 1,
         .skill = 0x11,
         .draws = SkillRead + 8 * WandererDraws,
         .joints = JointTable},
        {.name = "0x45 en 2", .type = 0x45, .step = 2, .skill = 0x11, .draws = SkillRead},
        {.name = "0x3d en 2",
         .type = 3,
         .step = 2,
         .skill = 0x11,
         .cut = "0x4f8654",
         .draws = SkillRead + 1,
         .kind = std::uint16_t{0x3d}},
        {.name = "0x2e en 1",
         .type = 0x2e,
         .step = 1,
         .skill = 0x11,
         .cut = "0x4f87f8",
         .draws = SkillRead,
         .sounds = {0x75}},
        {.name = "0x2e en 2", .type = 0x2e, .step = 2, .skill = 0x11, .cut = "0x4f87f8", .draws = SkillRead},
        {.name = "0x25 en 1",
         .type = 0x25,
         .step = 1,
         .skill = 0x11,
         .cut = "0x4f88d0",
         .draws = SkillRead + 1,
         .sounds = {0x75}},
        {.name = "0x42 en 1",
         .type = 0x42,
         .step = 1,
         .skill = 0x11,
         .cut = "0x4f89df",
         .draws = 2 * SkillRead,
         .sounds = {0x50}},
        {.name = "sin caso", .type = 3, .step = 1, .skill = 0x11, .draws = SkillRead}};
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        Load(map);
        // The hero far from the monster's slot: 0x53d9a0 compares o with [0x743a170] and, with the hero, reads the
        // weapons from the own record.
        game->world.SetHero(HeroAway);
        for (const Probe& probe : probes)
            Expect(probe);
        // Without the 0xa25 bow, in action 4 and at 8: rand() & 1 picks two 0xf5 (0x4f8227), each with its joint
        // 0x618/5 (0x5193d6) and the own record, or two 0xc2/6 (0x4f8287 and 0x4f82a5), each with its creation's five
        // rand() and its joint 0x5f2/0 (0x51b098, without rand()).
        for (const std::int32_t type : {0xa5, 0xa7, 0xad, 0xa3})
        {
            ActorState& monster = Prepare(Probe{.name = "sin el arco",
                                                .type = type,
                                                .step = 8,
                                                .action = 4,
                                                .skill = 0x11,
                                                .right = Staff,
                                                .joints = JointTable});
            CrtRandom expected(game->cloth.random.State());
            expected.Discard(SkillRead);
            const bool odd = (expected.Next() & 1) != 0;
            const auto stepped = Step(monster);
            constexpr int MeteorDraws = 5;
            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            if (odd)
            {
                EXPECT_EQ(Draws(), SkillRead + 1 + 2 * MeteorDraws);
                const auto trails =
                    std::ranges::count_if(game->joints, [](const Client::Kernel::JointState& joint)
                                          { return joint.alive && joint.type == 0x5f2 && joint.subtype == 0; });
                EXPECT_EQ(trails, 2);
                continue;
            }
            EXPECT_EQ(Draws(), SkillRead + 1 + 2 * (BlastDraws + OwnRecord));
            const auto beams =
                std::ranges::count_if(game->joints, [](const Client::Kernel::JointState& joint)
                                      { return joint.alive && joint.type == 0x618 && joint.subtype == 5; });
            EXPECT_EQ(beams, 2);
        }
    }
}

// 0x4f8562: Alquamos (+0x376 at 0x45) at 1 creates four pairs of 0x60f/7 owned by the target (ESI), each with its two
// rand(): the first at the monster's position, the second at the origin, both with the angles (0, speed, 0) that
// 0x4f9580 left on the stack (Q-C1845). With the pool full, nothing and no rand().
TEST_F(MonsterAttackCasesTest, TheAlquamosWanderersKeepTheSpeedLeftOnTheStack)
{
    Load(0);
    constexpr std::uint16_t VictimSlot = 7;
    constexpr float LeftoverSpeed = 0.25f;
    ActorState& monster = Prepare(Probe{.type = 0x45, .step = 1, .skill = 0x11, .target = VictimSlot, .joints = 8});
    const glm::vec3 position = monster.position;

    const auto stepped = Step(monster, LeftoverSpeed);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Draws(), SkillRead + 8 * WandererDraws);
    const ActorState* victim = &game->world.Actors()[VictimSlot];
    for (std::size_t index = 0; index < game->joints.size(); ++index)
    {
        SCOPED_TRACE(index);
        const Client::Kernel::JointState& joint = game->joints[index];
        const glm::vec3 point = index % 2 == 0 ? position : glm::vec3(0.0f);
        ASSERT_TRUE(joint.alive);
        EXPECT_EQ(joint.type, 0x60f);
        EXPECT_EQ(joint.subtype, 7);
        EXPECT_EQ(joint.ownerContext, victim);
        EXPECT_EQ(joint.position, point);
        EXPECT_EQ(joint.targetPosition, point);
        EXPECT_EQ(joint.angles, glm::vec3(0.0f, LeftoverSpeed, 0.0f));
    }

    ActorState& full = Prepare(Probe{.type = 0x45, .step = 1, .skill = 0x11, .target = VictimSlot});
    SaturatePools();
    const auto skipped = Step(full, LeftoverSpeed);
    ASSERT_TRUE(skipped.HasValue()) << skipped.Error();
    EXPECT_EQ(Draws(), SkillRead);
}

// The tail with 3 in +0x38e (0x4f8a56): the cases with their sounds at 1 and their rand() % 360 before the joint,
// which stops without the frame's joint pool; with no case, 0x4f8f5b creates its two 0x614/0 (0x4f8fef and 0x4f9012)
// and the 0x5ca/0.
TEST_F(MonsterAttackCasesTest, TheSkill3CasesLeaveAfterTheirJoints)
{
    const std::vector<Probe> probes{
        {.name = "0x59 en 1",
         .type = 0x59,
         .step = 1,
         .skill = 3,
         .cut = "0x4f8b31",
         .draws = SkillRead + Tail,
         .sounds = {0x50}},
        {.name = "0x70 en 2", .type = 0x70, .step = 2, .skill = 3, .cut = "0x4f8b31", .draws = SkillRead + Tail},
        {.name = "0x4d en 8", .type = 0x4d, .step = 8, .skill = 3, .cut = "0x4f8bfb", .draws = SkillRead + Tail + 1},
        {.name = "0x4d en 7", .type = 0x4d, .step = 7, .skill = 3, .draws = SkillRead + Tail},
        {.name = "0x25 en 1",
         .type = 0x25,
         .step = 1,
         .skill = 3,
         .cut = "0x4f8ca6",
         .draws = Tail + 1,
         .sounds = {0x75}},
        {.name = "0x22", .type = 0x22, .step = 2, .skill = 3, .cut = "0x4f8d63", .draws = Tail + 1},
        {.name = "0x30", .type = 0x30, .step = 2, .skill = 3, .cut = "0x4f8e46", .draws = Tail + 1},
        {.name = "0x27", .type = 0x27, .step = 2, .skill = 3, .cut = "0x4f8f07", .draws = Tail}};
    for (const std::uint8_t map : {std::uint8_t{0}, std::uint8_t{2}})
    {
        SCOPED_TRACE(map);
        Load(map);
        for (const Probe& probe : probes)
            Expect(probe);

        ActorState& fallback = Prepare(Probe{.name = "skill 3 sin caso",
                                             .type = 3,
                                             .step = 2,
                                             .skill = 3,
                                             .target = 0,
                                             .kind = std::uint16_t{0x2345},
                                             .bone = std::uint8_t{0}});
        ASSERT_NE(game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(fallback.type)}),
                  nullptr);
        ASSERT_NE(
            game->states.assets.fauna.SkeletonOf(Client::Models::ModelId{static_cast<std::uint16_t>(fallback.type)}),
            nullptr);
        game->joints.assign(1, Client::Kernel::JointState{});
        const auto stepped = Step(fallback);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        // The first 0x614/0 (0x4f8fef) takes the only slot; the second (0x4f9012) has nowhere to go and the 0x5ca/0
        // (0x4f9034) takes its two rand().
        EXPECT_EQ(Draws(), Tail + 2);
        const Client::Kernel::JointState& joint = game->joints.front();
        ASSERT_TRUE(joint.alive);
        EXPECT_EQ(joint.type, 0x614);
        EXPECT_EQ(joint.subtype, 0);
        EXPECT_EQ(joint.width, 50.0f);
        EXPECT_EQ(joint.life, 2);
        EXPECT_EQ(joint.ownerContext, &game->world.Actors()[0]);
        EXPECT_EQ(joint.angles, glm::vec3(-60.0f, 0.0f, fallback.angles.z));
    }
}

// 0x4f8b92: the 0x4d from step 8 reads the phoenix's matrix at 0x743748c; without the monsters' state it stops there,
// after the skill and tail draws and before the joints' turns.
TEST_F(MonsterAttackCasesTest, ThePhoenixSkill3StopsWithoutTheMonstersState)
{
    Load(0);
    withMonsters = false;
    Expect(Probe{.name = "0x4d en 8 sin estado",
                 .type = 0x4d,
                 .step = 8,
                 .skill = 3,
                 .cut = "0x4f8b92",
                 .draws = SkillRead + Tail});
}

TEST_F(MonsterAttackCasesTest, TheSkill3FallbackUsesLoadedSkeletonMetadataBeforeTheRetainedPose)
{
    Load(0);
    ActorState& monster = Prepare(Probe{.type = 3, .step = 2, .skill = 3, .target = 0, .kind = std::uint16_t{0x2345}});
    const auto* model =
        game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(monster.type)});
    ASSERT_NE(model, nullptr);
    const auto* skeleton =
        game->states.assets.fauna.SkeletonOf(Client::Models::ModelId{static_cast<std::uint16_t>(monster.type)});
    ASSERT_NE(skeleton, nullptr);
    ASSERT_LT(skeleton->bones.size() + 1, 256u);
    monster.bodyPose.clear();
    monster.hands[0].bone = static_cast<std::uint8_t>(skeleton->bones.size() + 1);
    EXPECT_LT(monster.bodyPose.size(), monster.hands[0].bone);

    const auto stepped = Step(monster);

    EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Draws(), Tail);
}

TEST_F(MonsterAttackCasesTest, SaturatedSkill3FallbackPreservesLogicalDepthAndLeavesAllPoolsAlone)
{
    Load(0);
    ActorState& loaded =
        Prepare(Probe{.name = "skill 3 sin caso", .type = 3, .step = 2, .skill = 3, .kind = std::uint16_t{0x2345}});
    ASSERT_NE(game->states.assets.fauna.Find(Client::Models::ModelId{static_cast<std::uint16_t>(loaded.type)}),
              nullptr);
    const auto* skeleton =
        game->states.assets.fauna.SkeletonOf(Client::Models::ModelId{static_cast<std::uint16_t>(loaded.type)});
    ASSERT_NE(skeleton, nullptr);
    ASSERT_GT(skeleton->bones.size(), 0u);
    for (const std::uint8_t logicalDepth : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{255}})
    {
        SCOPED_TRACE(logicalDepth);
        ActorState& monster =
            Prepare(Probe{.name = "skill 3 sin caso", .type = 3, .step = 2, .skill = 3, .kind = std::uint16_t{0x2345}});
        monster.hands[0].bone = 0;
        monster.byte38eAccesses = logicalDepth;
        SaturatePools();
        const auto stepped = Step(monster);

        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), logicalDepth == 0 ? Tail : 0);
        EXPECT_EQ(monster.byte38eAccesses, logicalDepth);
        EXPECT_TRUE(std::all_of(game->world.Map().effects.Effects().begin(), game->world.Map().effects.Effects().end(),
                                [](const Client::Effects::ModelEffect& effect) { return effect.alive; }));
        EXPECT_TRUE(std::all_of(game->particles.All().begin(), game->particles.All().end(),
                                [](const Client::Particles::Particle& particle) { return particle.alive; }));
        EXPECT_TRUE(std::all_of(game->joints.begin(), game->joints.end(),
                                [](const Client::Kernel::JointState& joint) { return joint.alive; }));
    }
}

// 0x4f7fd2: the E2 have a constructor; a full pool skips only each creation and the tail goes on.
TEST_F(MonsterAttackCasesTest, TheAquagoldCasesCreateTheirArrowsAndContinueTheTail)
{
    constexpr int RecordCloseDraws = 0xf08;
    for (const std::uint16_t kind : {std::uint16_t{0x36}, std::uint16_t{0x39}, std::uint16_t{0x97}})
    {
        for (const bool full : {false, true})
        {
            SCOPED_TRACE(testing::Message() << kind << ", lleno " << full);
            Load(0);
            ActorState& monster = Prepare(Probe{.type = 3, .step = 1, .target = 0, .kind = kind});
            monster.angles.z = 100.3f;
            if (full)
                for (Client::Effects::ModelEffect& effect : game->world.Map().effects.Effects())
                    effect.alive = true;
            const auto stepped = Step(monster);
            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            const int arrows = kind == 0x39 ? 3 : 1;
            EXPECT_EQ(Draws(), (full ? 0 : arrows * RecordCloseDraws) + Tail);
            if (full)
                continue;
            const auto effects = game->world.Map().effects.Effects();
            const float secondYaw = static_cast<float>(static_cast<double>(100.3f) + 20.0);
            const std::array<float, 3> expectedYaws{100.3f, secondYaw,
                                                    static_cast<float>(static_cast<double>(secondYaw) - 40.0)};
            for (int index = 0; index < arrows; ++index)
            {
                const auto& effect = effects[static_cast<std::size_t>(index)];
                EXPECT_TRUE(effect.alive);
                EXPECT_EQ(effect.type, 0xe2);
                EXPECT_EQ(effect.ownerContext, &monster);
                EXPECT_EQ(effect.disturbanceState, 0xffff);
                EXPECT_EQ(effect.byte89, 0);
                EXPECT_EQ(effect.subtype, 0);
                EXPECT_EQ(effect.life, 40);
                EXPECT_EQ(effect.transform.angles.z, expectedYaws[static_cast<std::size_t>(index)]);
            }
            EXPECT_EQ(monster.angles.z, 100.3f);
        }
    }
}

// 0x51fff0: with full models, the eight bursts and 16 selectors keep their draws.
TEST_F(MonsterAttackCasesTest, TheScatteredBurstSkipsFullModelPoolsAndKeepsAllCallerDraws)
{
    for (const bool particlesFull : {false, true})
    {
        SCOPED_TRACE(particlesFull);
        Load(0);
        ActorState& monster = Prepare(Probe{.type = 3, .step = 1, .target = NoTarget, .kind = std::uint16_t{0x35}});
        for (Client::Effects::ModelEffect& effect : game->world.Map().effects.Effects())
            effect.alive = true;
        if (particlesFull)
            for (Client::Particles::Particle& particle : game->particles.All())
                particle.alive = true;
        const auto stepped = Step(monster);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), particlesFull ? 336 : 1136);
        EXPECT_EQ(sounds.size(), particlesFull ? 0u : 8u);
    }
}

TEST_F(MonsterAttackCasesTest, ACombatBurstWithoutParticlesKeepsItsTwoCallerDrawsBeforeTheDiagnostic)
{
    Load(0);
    ActorState& monster = Prepare(Probe{
        .name = "0x35 en 1 sin pool de partículas", .type = 3, .step = 1, .target = 0, .kind = std::uint16_t{0x35}});
    withParticles = false;

    const auto stepped = Step(monster);

    EXPECT_TRUE(!stepped.HasValue() && stepped.Error().starts_with("0x51fe9e")) << stepped.Error();
    EXPECT_EQ(Draws(), 2);
}

TEST_F(MonsterAttackCasesTest, TheScatteredBurstKeepsItsRngWithAPartialParticlePool)
{
    for (const int freeParticles : {0, 20, 21})
    {
        SCOPED_TRACE(freeParticles);
        Load(0);
        ActorState& monster = Prepare(Probe{.type = 3, .step = 1, .target = NoTarget, .kind = std::uint16_t{0x35}});
        auto particles = game->particles.All();
        for (std::size_t index = 0; index < particles.size(); ++index)
            particles[index].alive = index >= static_cast<std::size_t>(freeParticles);
        const auto stepped = Step(monster);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 408 + 5 * std::min(freeParticles, 20));
        EXPECT_EQ(sounds.size(), freeParticles == 21 ? 1u : 0u);
    }
}

TEST_F(MonsterAttackCasesTest, FullModelPoolContinuesPastScatterHelpersIntoFollowingEffectsAndStores)
{
    struct Case
    {
        std::uint16_t kind;
        std::uint8_t step;
        std::uint8_t action;
        std::uint8_t skill;
        int drawsAfterScatter;
        bool storesFifthTrailPoint;
    };
    constexpr std::array Cases{
        Case{0x3f, 1, 3, CaseSkill, 3, false}, Case{0x35, 1, 3, 0, 0, false}, Case{0x3a, 1, 3, 0, 0, false},
        Case{0x3b, 1, 3, 0, 0, false},         Case{0x47, 5, 3, 0, 0, false}, Case{0x4a, 5, 4, 0, 0, false},
        Case{0x12d, 5, 3, 0, 0, false},        Case{0x49, 11, 3, 0, 0, true}, Case{0x4b, 11, 3, 0, 0, true}};
    constexpr std::size_t ParticlesPerBurst = 20;
    for (const std::size_t freeParticles : {std::size_t{0}, ParticlesPerBurst, ParticlesPerBurst + 1})
    {
        SCOPED_TRACE(testing::Message() << "slots de partículas libres " << freeParticles);
        for (const Case& probe : Cases)
        {
            SCOPED_TRACE(testing::Message() << "tipo " << probe.kind << ", paso " << static_cast<int>(probe.step));
            Load(0);
            ActorState& monster = Prepare(Probe{.name = "continuación del helper scatter",
                                                .type = 3,
                                                .step = probe.step,
                                                .action = probe.action,
                                                .skill = probe.skill,
                                                .target = 0,
                                                .kind = probe.kind});
            constexpr glm::vec3 UntouchedTrail(-1.0f);
            monster.trailOrigin = UntouchedTrail;
            const glm::vec3 actorPosition = monster.position;
            FillModelEffectPoolExceptLast(0);
            SetFreeParticleSlots(freeParticles);
            game->cloth.random = CrtRandom(Seed);

            const std::size_t createdParticles = std::min(freeParticles, ParticlesPerBurst);
            const int scatterDraws = 336 + static_cast<int>(5 * createdParticles);
            const int soundCount = freeParticles == 0 ? 0 : (freeParticles <= ParticlesPerBurst ? 0 : 1);
            CrtRandom expectedRandom(game->cloth.random.State());
            expectedRandom.Discard(static_cast<std::uint32_t>(scatterDraws + probe.drawsAfterScatter));
            glm::vec3 expectedTrail = UntouchedTrail;
            if (probe.storesFifthTrailPoint)
            {
                constexpr int OffsetSpan = 1001;
                constexpr int OffsetCenter = 500;
                constexpr float TrailRise = 500.0f;
                for (int iteration = 0; iteration < 5; ++iteration)
                {
                    const auto dx = static_cast<std::int32_t>(expectedRandom.Next() % OffsetSpan) - OffsetCenter;
                    const auto dy = static_cast<std::int32_t>(expectedRandom.Next() % OffsetSpan) - OffsetCenter;
                    expectedTrail = {
                        static_cast<float>(static_cast<double>(actorPosition.x) + static_cast<double>(dx)),
                        static_cast<float>(static_cast<double>(actorPosition.y) + static_cast<double>(dy)),
                        static_cast<float>(static_cast<double>(actorPosition.z) + static_cast<double>(TrailRise)),
                    };
                }
            }
            expectedRandom.Discard(Tail);

            const auto stepped = Step(monster);

            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(Draws(), scatterDraws + probe.drawsAfterScatter + (probe.storesFifthTrailPoint ? 10 : 0) + Tail);
            EXPECT_EQ(sounds, std::vector<std::int32_t>(static_cast<std::size_t>(soundCount), 0x40));
            if (soundCount == 0)
                EXPECT_FALSE(game->world.LastSoundId().has_value());
            else
                EXPECT_EQ(game->world.LastSoundId(), Client::Audio::SoundId{0x40});
            EXPECT_EQ(monster.position, actorPosition);
            EXPECT_EQ(monster.trailOrigin, expectedTrail);
            EXPECT_EQ(game->cloth.random.State(), expectedRandom.State());
            EXPECT_TRUE(std::none_of(game->particles.All().begin(), game->particles.All().end(),
                                     [](const Client::Particles::Particle& particle) { return !particle.alive; }));
            EXPECT_TRUE(std::all_of(game->world.Map().effects.Effects().begin(),
                                    game->world.Map().effects.Effects().end(),
                                    [](const Client::Effects::ModelEffect& effect) { return effect.alive; }));
        }
    }
}

TEST_F(MonsterAttackCasesTest, FullModelPoolStoresTheHandTrailThenRequestsTheSoundAndContinues)
{
    constexpr std::size_t TrailBone = 11;
    constexpr std::size_t Bones = 16;
    constexpr glm::vec3 UntouchedTrail(-1.0f);
    for (const std::uint16_t kind : {std::uint16_t{0x49}, std::uint16_t{0x4b}})
    {
        SCOPED_TRACE(kind);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "acción 4, paso 13 con pool de modelos lleno",
                                            .type = 3,
                                            .step = 13,
                                            .action = 4,
                                            .target = 0,
                                            .kind = kind});
        monster.bodyPose.assign(Bones, Client::Math::BoneTransform(1.0f));
        for (std::size_t bone = 0; bone < Bones; ++bone)
            monster.bodyPose[bone][3] = glm::vec3(static_cast<float>(bone), 2.0f * static_cast<float>(bone), 30.0f);
        monster.trailOrigin = UntouchedTrail;
        game->world.PlaceModel(
            Client::Tables::ModelSlot{monster.type},
            Client::Kernel::SharedModelPlacement{.scale = monster.scale, .origin = monster.position});
        const glm::vec3 expectedTrail =
            Client::Math::OriginalTransformPosition(Client::Math::OriginalMatrixOf(monster.bodyPose[TrailBone]),
                                                    glm::vec3(-50.0f, 100.0f, 0.0f), monster.scale, monster.position);
        FillModelEffectPoolExceptLast(0);

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), Tail);
        EXPECT_EQ(sounds, std::vector<std::int32_t>{0x42});
        EXPECT_EQ(soundDraws, std::vector<int>{0});
        EXPECT_EQ(monster.trailOrigin, expectedTrail);
    }
}

TEST_F(MonsterAttackCasesTest, TheHandTrailUsesThePublishedSharedModelPlacement)
{
    constexpr std::size_t TrailBone = 11;
    constexpr glm::vec3 UntouchedTrail(-1.0f);
    const glm::vec3 PublishedOrigin(10.0f, 20.0f, 30.0f);
    for (const std::uint16_t kind : {std::uint16_t{0x49}, std::uint16_t{0x4b}})
    {
        SCOPED_TRACE(kind);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "acción 4, paso 13, modelo compartido anterior",
                                            .type = 3,
                                            .step = 13,
                                            .action = 4,
                                            .target = NoTarget,
                                            .kind = kind});
        monster.position = {100.0f, 200.0f, 300.0f};
        monster.scale = 4.0f;
        monster.bodyPose.assign(16, Client::Math::BoneTransform(1.0f));
        monster.trailOrigin = UntouchedTrail;
        game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                               Client::Kernel::SharedModelPlacement{.scale = 2.0f, .origin = PublishedOrigin});
        FillModelEffectPoolExceptLast(0);

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        const glm::vec3 expectedTrail =
            Client::Math::OriginalTransformPosition(Client::Math::OriginalMatrixOf(monster.bodyPose[TrailBone]),
                                                    glm::vec3(-50.0f, 100.0f, 0.0f), 2.0f, PublishedOrigin);
        EXPECT_EQ(monster.trailOrigin, expectedTrail);
        EXPECT_EQ(monster.position, glm::vec3(100.0f, 200.0f, 300.0f));
        EXPECT_EQ(monster.scale, 4.0f);
        EXPECT_EQ(Draws(), 0);
        EXPECT_EQ(sounds, std::vector<std::int32_t>{0x42});
        EXPECT_EQ(soundDraws, std::vector<int>{0});
        EXPECT_EQ(game->world.ModelPlacement(Client::Tables::ModelSlot{monster.type}).origin, PublishedOrigin);
        EXPECT_FLOAT_EQ(game->world.ModelPlacement(Client::Tables::ModelSlot{monster.type}).scale, 2.0f);
    }
}

TEST_F(MonsterAttackCasesTest, Kind49And4bStepNineUseTheirOrangeTailLightWithoutWritingATrail)
{
    constexpr glm::vec3 UntouchedTrail(-1.0f);
    const glm::vec3 PublishedOrigin(10.0f, 20.0f, 30.0f);
    const glm::vec3 Orange(1.0f, 0.5f, 0.0f);
    for (const std::uint16_t kind : {std::uint16_t{0x49}, std::uint16_t{0x4b}})
    {
        SCOPED_TRACE(kind);
        Load(0);
        ActorState& monster = Prepare(Probe{.name = "acción 4, paso 9, skill 3",
                                            .type = 3,
                                            .step = 9,
                                            .action = 4,
                                            .skill = 3,
                                            .target = 0,
                                            .kind = kind});
        monster.position = {100.0f, 200.0f, 300.0f};
        monster.scale = 4.0f;
        monster.light = {0.2f, 0.3f, 0.4f};
        monster.hands[0].bone = 0;
        monster.bodyPose.assign(1, Client::Math::BoneTransform(1.0f));
        monster.trailOrigin = UntouchedTrail;
        game->world.PlaceModel(Client::Tables::ModelSlot{monster.type},
                               Client::Kernel::SharedModelPlacement{.scale = 2.0f, .origin = PublishedOrigin});
        SetPoolAvailability(true, false, true);

        const auto stepped = Step(monster);

        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(Draws(), 4);
        EXPECT_TRUE(sounds.empty());
        EXPECT_EQ(monster.trailOrigin, UntouchedTrail);
        EXPECT_EQ(monster.position, glm::vec3(100.0f, 200.0f, 300.0f));
        const auto particles = game->particles.All();
        ASSERT_EQ(std::count_if(particles.begin(), particles.end(), [](const auto& particle)
                                { return particle.alive && particle.type == Client::Particles::ThunderParticle; }),
                  1);
        const auto thunder =
            std::find_if(particles.begin(), particles.end(), [](const auto& particle)
                         { return particle.alive && particle.type == Client::Particles::ThunderParticle; });
        ASSERT_NE(thunder, particles.end());
        const glm::vec3 expectedPosition = Client::Math::OriginalTransformPosition(
            Client::Math::OriginalMatrixOf(monster.bodyPose[0]), glm::vec3(0.0f, -130.0f, 0.0f), 2.0f, PublishedOrigin);
        EXPECT_EQ(thunder->position, expectedPosition);
        EXPECT_EQ(thunder->light, Orange);
        EXPECT_EQ(thunder->angles, monster.angles);
        EXPECT_EQ(thunder->subtype, 0);
        EXPECT_GT(thunder->life, 0);
    }
}

// 0x43b5ac/0x43b5cc and 0x43b241/0x43b25e (CL11): the 0xa1 in action 3 from 13 drops 0xf6/0 and 0x5de/1, and the
// 0xa0 0xf6/5 and 0x5de/2, over c and with c as owner, and leaves +0x381 at 15. With the pool full, both are skipped
// and the 15 stays.
TEST_F(MonsterAttackCasesTest, TheKalimaInfernosLeaveTheirOwnerAndEndTheCount)
{
    struct Case
    {
        std::int32_t type;
        std::int32_t inferno;
        std::int32_t jet;
        int draws;
    };
    for (const Case probe : {Case{0xa1, 0, 1, SkillRead}, Case{0xa0, 5, 2, 0}})
    {
        for (const bool full : {false, true})
        {
            SCOPED_TRACE(testing::Message() << probe.type << ", lleno " << full);
            Load(24);
            game->world.SetHero(HeroAway);
            ActorState& monster = Prepare(Probe{.type = probe.type, .step = 13});
            if (full)
                FillModelEffectPoolExceptLast(0);

            const auto stepped = Step(monster);

            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(monster.byte381, 15);
            EXPECT_EQ(Draws(), probe.draws);
            EXPECT_TRUE(sounds.empty());
            if (full)
                continue;
            const auto effects = game->world.Map().effects.Effects();
            ASSERT_TRUE(effects[0].alive);
            ASSERT_TRUE(effects[1].alive);
            EXPECT_FALSE(effects[2].alive);
            EXPECT_EQ(effects[0].type, 0xf6);
            EXPECT_EQ(effects[0].subtype, probe.inferno);
            EXPECT_EQ(effects[1].type, Client::Effects::FlameJetEffect);
            EXPECT_EQ(effects[1].subtype, probe.jet);
            for (const Client::Effects::ModelEffect* effect : {&effects[0], &effects[1]})
            {
                EXPECT_EQ(effect->transform.position, monster.position);
                EXPECT_EQ(effect->ownerContext, &monster);
                EXPECT_EQ(effect->itemType, &monster.word8c);
                EXPECT_EQ(effect->itemLevel, &monster.byte8e);
            }
            EXPECT_EQ(effects[0].light, glm::vec3(0.8f));
            EXPECT_EQ(effects[0].life, 15);
            EXPECT_EQ(effects[1].life, 10);
        }
    }
}

// 0x4f8227 and 0x4f8244 (CL11): with the even draw, the two 0xf5 fall on the target (+0x3a4) with c as owner; each
// creation takes its five rand(), skips the joint 0x618/5 with the table full and closes the own record (3848
// rand()).
TEST_F(MonsterAttackCasesTest, TheEvenDrawDropsTwoBlastsOnTheTarget)
{
    constexpr std::uint16_t Staff = 0xc17;
    constexpr std::uint16_t TargetSlot = 7;
    constexpr int OwnRecordDraws = Client::Models::OwnRecordCloseRandoms;
    Load(0);
    game->world.SetHero(HeroAway);
    ActorState& target = game->world.Actors()[TargetSlot];
    target.position = glm::vec3(1234.0f, 2345.0f, 345.0f);
    const std::uint32_t seed = SeedForSecondRandomParity(false);
    ActorState& monster = Prepare(
        Probe{.type = 0xa5, .step = 8, .action = 4, .skill = 0x11, .target = TargetSlot, .right = Staff, .joints = 1});
    game->joints.front().alive = true;
    game->cloth.random = CrtRandom(seed);

    const auto stepped = Step(monster);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Draws(), SkillRead + 1 + 2 * (BlastDraws + OwnRecordDraws));
    const auto effects = game->world.Map().effects.Effects();
    for (std::size_t blast = 0; blast < 2; ++blast)
    {
        SCOPED_TRACE(blast);
        const Client::Effects::ModelEffect& effect = effects[blast];
        ASSERT_TRUE(effect.alive);
        EXPECT_EQ(effect.type, 0xf5);
        EXPECT_EQ(effect.subtype, 0);
        EXPECT_EQ(effect.ownerContext, &monster);
        EXPECT_EQ(effect.life, 30);
        // 0x51931b..0x51936a: the point rises 300 to 799 over the target, with x in [200, 300) and y in [−50, 50).
        EXPECT_GE(effect.transform.position.x, target.position.x + 200.0f);
        EXPECT_LT(effect.transform.position.x, target.position.x + 300.0f);
        EXPECT_GE(effect.transform.position.z, target.position.z + 300.0f);
    }
    EXPECT_FALSE(effects[2].alive);
}

// 0x4f79db..0x4f7aae (CL11): the 0x49 in action 3 and at 11, after the burst and the 0xf6/0, drops five 0x106/1 from
// the +0x17c points with c as owner; each leaves its child 0x105/1 and its four joints 0x610/0..3.
TEST_F(MonsterAttackCasesTest, TheFiveStabsFallFromTheTrailPoints)
{
    Load(0);
    ActorState& monster = Prepare(Probe{.type = 0x49, .step = 11, .joints = JointTable});

    const auto stepped = Step(monster);

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    int infernos = 0;
    int stabs = 0;
    int children = 0;
    for (const Client::Effects::ModelEffect& effect : game->world.Map().effects.Effects())
    {
        if (!effect.alive)
            continue;
        infernos += effect.type == 0xf6 && effect.subtype == 0 ? 1 : 0;
        stabs += effect.type == 0x106 && effect.subtype == 1 && effect.ownerContext == &monster ? 1 : 0;
        children += effect.type == 0x105 && effect.subtype == 1 ? 1 : 0;
    }
    EXPECT_EQ(infernos, 1);
    EXPECT_EQ(stabs, 5);
    EXPECT_EQ(children, 5);
    const auto joints = std::count_if(game->joints.begin(), game->joints.end(),
                                      [](const Client::Kernel::JointState& joint) { return joint.alive; });
    EXPECT_EQ(joints, 5 * 4);
    EXPECT_NE(monster.trailOrigin, monster.position);
}
} // namespace
