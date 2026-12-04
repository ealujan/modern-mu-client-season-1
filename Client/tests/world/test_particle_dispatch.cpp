#include "Particles/Particles.h"

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Particles/ParticleOwner.h"
#include "Particles/PortableParticleTrigonometry.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainLighting.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace
{
using namespace Client;
using Particles::ParticleError;

constexpr std::int32_t LastType = 0x7ff;
constexpr std::int32_t FirstSubtype = -2;
constexpr std::int32_t LastSubtype = 47;
constexpr int Steps = 6;
constexpr Particles::ParticleOwner Owner{Particles::ParticleOwnerKind::Actor, 7};

// Every type and subtype through one creation overload and six steps, folded into one number (FNV-1a). The numbers
// were taken on main at c734f8fc, before debt.1 cut the create and step chains: a cut that sends a type to another
// branch, moves a rand() or loses a write changes them.
class Fingerprint
{
public:
    void Add(std::uint32_t value)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            m_hash ^= (value >> shift) & 0xffu;
            m_hash *= 0x100000001b3ull;
        }
    }
    void Add(float value)
    {
        Add(std::bit_cast<std::uint32_t>(value));
    }
    void Add(const glm::vec3& value)
    {
        Add(value.x);
        Add(value.y);
        Add(value.z);
    }
    void Add(const Particles::Particle& particle)
    {
        Add(static_cast<std::uint32_t>(particle.alive));
        for (const std::int32_t value : {particle.type, particle.texture, particle.subtype, particle.life})
            Add(static_cast<std::uint32_t>(value));
        for (const float value : {particle.scale, particle.rotation, particle.field48, particle.verticalSpeed,
                                  particle.rotationFactor, particle.field64.x, particle.field64.y})
            Add(value);
        for (const glm::vec3& value :
             {particle.position, particle.angles, particle.light, particle.velocity, particle.start})
            Add(value);
        Add(particle.field38);
        Add(particle.owner);
        Add(static_cast<std::uint32_t>(particle.moves));
        Add(static_cast<std::uint32_t>(particle.typedOwner.kind));
        Add(static_cast<std::uint32_t>(particle.typedOwner.identity));
    }
    [[nodiscard]] std::uint64_t Value() const
    {
        return m_hash;
    }

private:
    std::uint64_t m_hash = 0xcbf29ce484222325ull;
};

using Created = Core::Expected<std::optional<std::size_t>, ParticleError>;
using Create = std::function<Created(Particles::Particles&, const Particles::ParticleSpawn&, Crt::CrtRandom&)>;

class ParticleDispatchTest : public ::testing::Test
{
protected:
    std::uint64_t FingerprintOf(const Create& create, bool fullStep = true)
    {
        Fingerprint fingerprint;
        for (std::int32_t type = 0; type <= LastType; ++type)
        {
            for (std::int32_t subtype = FirstSubtype; subtype <= LastSubtype; ++subtype)
            {
                Crt::CrtRandom random(static_cast<std::uint32_t>(type * 64 + subtype + 3));
                const Particles::ParticleSpawn spawn{
                    type, {100.0f, 200.0f, 30.0f}, {10.0f, 20.0f, 30.0f}, {0.5f, 0.75f, 1.0f}, subtype, 1.25f};
                const Created created = create(particles, spawn, random);
                AddResult(fingerprint, created);
                if (created.HasValue() && created.Value())
                    StepAndAdd(fingerprint, random, fullStep);
                else
                    particles.All()[0].alive = false;
            }
        }
        return fingerprint.Value();
    }

    Particles::Particles particles;
    float clock = 1234.0f;
    Maps::MapId map = Maps::LorenciaMap;
    Particles::PortableParticleTrigonometry trigonometry;
    Particles::ParticleTerrainHeight terrainHeight = [](float x, float y)
    { return static_cast<double>(x) * 0.01 + static_cast<double>(y) * 0.02; };
    std::unique_ptr<Terrain::TerrainLighting> lighting = std::make_unique<Terrain::TerrainLighting>();
    Particles::FrameSprites sprites;
    int sounds = 0;

private:
    void AddResult(Fingerprint& fingerprint, const Created& created)
    {
        if (!created.HasValue())
        {
            fingerprint.Add(0xe0000000u | static_cast<std::uint32_t>(created.Error()));
            return;
        }
        fingerprint.Add(created.Value() ? static_cast<std::uint32_t>(*created.Value()) : 0xffffffffu);
        if (created.Value())
            fingerprint.Add(particles.All()[*created.Value()]);
    }

    void StepAndAdd(Fingerprint& fingerprint, Crt::CrtRandom& random, bool fullStep)
    {
        for (int step = 0; step < Steps; ++step)
        {
            const auto stepped = fullStep ? StepWithEverything(random)
                                          : Particles::StepParticlesChecked(particles, random, &map, terrainHeight);
            fingerprint.Add(stepped.HasValue() ? 0u : 0xe0000000u | static_cast<std::uint32_t>(stepped.Error()));
            for (const Particles::Particle& particle : particles.All())
                if (particle.alive)
                    fingerprint.Add(particle);
            if (!stepped.HasValue())
                break;
        }
        fingerprint.Add(static_cast<std::uint32_t>(sounds));
        fingerprint.Add(static_cast<std::uint32_t>(sprites.Any()));
        for (Particles::Particle& particle : particles.All())
            particle.alive = false;
        sprites.Clear();
        sounds = 0;
    }

    Core::Expected<void, ParticleError> StepWithEverything(Crt::CrtRandom& random)
    {
        return Particles::StepParticlesChecked(
            particles, random, std::cref(clock), &map, trigonometry, terrainHeight,
            [](std::uint64_t) -> Kernel::WorldObject* { return nullptr; }, [](std::uint64_t)
            { return std::optional(std::uint8_t{3}); }, [](std::int32_t) { return std::optional<float>{16.0f}; },
            lighting.get(), [](std::uint64_t, std::int32_t) { return std::optional(glm::vec3(5.0f, 6.0f, 7.0f)); },
            [](const Particles::Particle&) { return std::optional(glm::vec3(8.0f, 9.0f, 10.0f)); },
            [this](Audio::SoundId) { ++sounds; },
            [](const Particles::ParticleOwner&)
            {
                return std::optional(
                    Particles::ParticleOwnerState{true, {11.0f, 12.0f, 13.0f}, glm::vec3(14.0f, 15.0f, 16.0f), 2});
            },
            &sprites);
    }
};

TEST_F(ParticleDispatchTest, CreateCheckedWithTheClockValue)
{
    EXPECT_EQ(FingerprintOf([](auto& pool, const auto& spawn, auto& random)
                            { return pool.CreateChecked(spawn, 1234.0f, random, 9); }),
              0x3ca659428edd01a0ull);
}

TEST_F(ParticleDispatchTest, CreateCheckedWithTheClockValueAndTheLoginStep)
{
    EXPECT_EQ(FingerprintOf([](auto& pool, const auto& spawn, auto& random)
                            { return pool.CreateChecked(spawn, 1234.0f, random, 9); }, false),
              0x0807d051dcf3b90aull);
}

TEST_F(ParticleDispatchTest, CreateCheckedWithTheBorrowedClockAndTheTrigonometry)
{
    EXPECT_EQ(FingerprintOf([this](auto& pool, const auto& spawn, auto& random)
                            { return pool.CreateChecked(spawn, std::cref(clock), random, 9, trigonometry, Owner); }),
              0xc77c98d7ec538457ull);
}

TEST_F(ParticleDispatchTest, CreateKalimaCheckedInEachScene)
{
    for (const auto& [scene, expected] : {std::pair{0, 0xe5580c24482430c7ull}, std::pair{24, 0x9d21cf0ad1716cbaull},
                                          std::pair{33, 0x9d21cf0ad1716cbaull}, std::pair{54, 0x9d21cf0ad1716cbaull}})
        EXPECT_EQ(FingerprintOf([scene](auto& pool, const auto& spawn, auto& random)
                                { return pool.CreateKalimaChecked(spawn, 1234.0f, random, scene, Owner); }),
                  expected)
            << scene;
}

TEST_F(ParticleDispatchTest, CreateOwnedCheckedInEachScene)
{
    for (const auto& [scene, expected] : {std::pair{0, 0xfbfcef089425aaa1ull}, std::pair{24, 0x692c19ada3173729ull},
                                          std::pair{33, 0x692c19ada3173729ull}, std::pair{54, 0x692c19ada3173729ull}})
        EXPECT_EQ(FingerprintOf([scene](auto& pool, const auto& spawn, auto& random)
                                { return pool.CreateOwnedChecked(spawn, 1234.0f, random, scene, Owner); }),
                  expected)
            << scene;
}

TEST_F(ParticleDispatchTest, CreateFollowingChecked)
{
    EXPECT_EQ(FingerprintOf(
                  [](auto& pool, const auto& spawn, auto&)
                  {
                      return pool.CreateFollowingChecked(spawn, Owner, [](const Particles::Particle&)
                                                         { return std::optional(glm::vec3(1.0f, 2.0f, 3.0f)); });
                  }),
              0x52e9d35f8b49a040ull);
}

TEST_F(ParticleDispatchTest, CreateTowardChecked)
{
    EXPECT_EQ(FingerprintOf(
                  [this](auto& pool, const auto& spawn, auto& random)
                  {
                      return pool.CreateTowardChecked(spawn, std::cref(clock), random, trigonometry, Owner,
                                                      glm::vec3(150.0f, 250.0f, 40.0f));
                  }),
              0x41a760d3b06e90d4ull);
}

TEST_F(ParticleDispatchTest, CreateOnGroundChecked)
{
    EXPECT_EQ(FingerprintOf(
                  [this](auto& pool, const auto& spawn, auto& random)
                  { return pool.CreateOnGroundChecked(spawn, std::cref(clock), random, trigonometry, terrainHeight); }),
              0x87793a1600673046ull);
}
} // namespace
