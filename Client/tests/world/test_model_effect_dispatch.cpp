#include "Effects/BlastModelEffects.h"
#include "Effects/GameModelEffects.h"
#include "Effects/ModelEffects.h"
#include "Effects/WizardModelEffects.h"

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Kernel/JointRequest.h"
#include "Kernel/ModelEffectArguments.h"
#include "Maps/MapId.h"
#include "Particles/Particles.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainLighting.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>

namespace
{
using namespace Client;
using Effects::ModelEffect;

constexpr std::int32_t LastType = 0x7ff;
constexpr std::int32_t FirstSubtype = -1;
constexpr std::int32_t LastSubtype = 15;
constexpr int Steps = 6;
constexpr float Clock = 1234.0f;
constexpr std::int32_t Unused = std::numeric_limits<std::int32_t>::min();

using Stepped = Core::Expected<void, std::string>;
using Created = Core::Expected<std::optional<std::size_t>, std::string>;

// Every type and subtype through one creation or a bare live slot, and six steps of the pool, folded into one number
// (FNV-1a) with every service call. The numbers were taken on main at c734f8fc, before debt.2 cut the create and step
// chains of Effects: a cut that sends a type to another branch, moves a rand() or loses a write changes them.
// Those of the step and of the blast changed on 2026-12-30, when the stones 0x10a to 0x10d and 0x131 to 0x133 began to
// raise their dust (Q-C1176); compared type by type, no other changed.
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
    void Add(std::int32_t value)
    {
        Add(static_cast<std::uint32_t>(value));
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
    void Add(const std::string& text)
    {
        for (const char letter : text)
            Add(static_cast<std::uint32_t>(static_cast<unsigned char>(letter)));
    }
    void Add(const ModelEffect& effect)
    {
        for (const bool flag : {effect.alive, effect.seen, effect.vertexLight, effect.hasOwner,
                                effect.ownerContext != nullptr, effect.owner.effect != nullptr})
            Add(static_cast<std::uint32_t>(flag));
        for (const std::int32_t value :
             {std::int32_t{effect.type}, effect.subtype, effect.life, std::int32_t{effect.state},
              std::int32_t{effect.disturbanceState}, effect.textureFrame, std::int32_t{effect.animation.action},
              std::int32_t{effect.animation.previousAction}, std::int32_t{effect.animation.previousKey},
              std::int32_t{effect.objectState.blendMesh}, std::int32_t{effect.objectState.hiddenMesh},
              std::int32_t{effect.byte89}, std::int32_t{effect.byte1bd}, std::int32_t{effect.word8c}, effect.dword100,
              std::int32_t{effect.byte90}})
            Add(value);
        for (const std::uint32_t value : {effect.textureTime, effect.renderFlags, effect.flags78})
            Add(value);
        for (const float value :
             {effect.transform.scale, effect.transform.lockedRootHeight, effect.speed, effect.turnPending,
              effect.turnDirection, effect.flagEc, effect.reference, effect.animation.frame, effect.alpha,
              effect.objectState.light, effect.objectState.uv.x, effect.objectState.uv.y})
            Add(value);
        for (const glm::vec3& value :
             {effect.transform.position, effect.transform.angles, effect.velocity, effect.light, effect.point40,
              effect.point4c, effect.start, effect.previousPosition, effect.copiedAngles, effect.siegeTarget})
            Add(value);
    }
    [[nodiscard]] std::uint64_t Value() const
    {
        return m_hash;
    }

private:
    std::uint64_t m_hash = 0xcbf29ce484222325ull;
};

class ModelEffectDispatchTest : public ::testing::Test
{
protected:
    ModelEffectDispatchTest()
    {
        for (Particles::Particle& particle : particles->All())
            particle.type = Unused;
    }

    using Step = std::function<Stepped(ModelEffect&, Crt::CrtRandom&)>;
    using Create = std::function<Created(const Kernel::ModelEffectArguments&, Crt::CrtRandom&)>;

    // A live slot 0 of each type and subtype, as if a creation had left it there, stepped with `step`.
    std::uint64_t StepEveryBareEffect(const Step& step, bool owned, std::int32_t life)
    {
        print = {};
        for (std::int32_t type = 0; type <= LastType; ++type)
        {
            for (std::int32_t subtype = FirstSubtype; subtype <= LastSubtype; ++subtype)
            {
                Crt::CrtRandom random(static_cast<std::uint32_t>(type * 64 + subtype + life + 7));
                ModelEffect& effect = effects->Effects()[0];
                effect = ModelEffect{};
                effect.alive = true;
                effect.type = static_cast<std::int16_t>(type);
                effect.subtype = subtype;
                effect.life = life;
                effect.transform.position = {1000.0f, 2000.0f, 300.0f};
                effect.transform.angles = {10.0f, 20.0f, 30.0f};
                effect.light = {0.5f, 0.75f, 1.0f};
                effect.start = {3.0f, 2.0f, 1.0f};
                effect.velocity = {1.0f, -2.0f, 3.0f};
                effect.animation.action = 2;
                if (owned)
                    Own(effect);
                StepThePool(step, random);
            }
        }
        return print.Value();
    }

    // Each type and subtype through `create`, and the pool's steps after a creation.
    std::uint64_t CreateEveryEffect(const Create& create, const Step& step, bool owned)
    {
        print = {};
        for (std::int32_t type = 0; type <= LastType; ++type)
        {
            for (std::int32_t subtype = FirstSubtype; subtype <= LastSubtype; ++subtype)
            {
                Crt::CrtRandom random(static_cast<std::uint32_t>(type * 64 + subtype + 5));
                const Kernel::ModelEffectArguments arguments{.type = static_cast<std::int16_t>(type),
                                                             .position = {1000.0f, 2000.0f, 300.0f},
                                                             .angles = {10.0f, 20.0f, 30.0f},
                                                             .light = {0.5f, 0.75f, 1.0f},
                                                             .subtype = subtype,
                                                             .owner = owned ? &hero : nullptr,
                                                             .key = 0xffff,
                                                             .byte89 = 2,
                                                             .byte88 = 1,
                                                             .byte1bd = 3,
                                                             .scale = 1.25f};
                const Created created = create(arguments, random);
                if (!created.HasValue())
                {
                    print.Add(created.Error());
                    Clear();
                    continue;
                }
                print.Add(created.Value() ? static_cast<std::uint32_t>(*created.Value()) : 0xffffffffu);
                StepThePool(step, random);
            }
        }
        return print.Value();
    }

    Stepped StepAsTheGame(ModelEffect& effect, Crt::CrtRandom& random, const Effects::ModelEffectStepServices& services)
    {
        return Effects::StepGameModelEffect(effect, nullptr, *particles, Clock, random, nullptr, services);
    }

    Effects::ModelEffectStepServices StepServices(bool owned)
    {
        return {.terrainHeight = [](float x, float y)
                { return static_cast<double>(x) * 0.01 + static_cast<double>(y) * 0.02; },
                .sprites = &sprites,
                .effects = effects.get(),
                .lighting = lighting.get(),
                .systemTime = [this] { return time += 40; },
                .terrainAttributes = attributes.get(),
                .map = &map,
                .cameraShake = &shake,
                .sound = [this](Audio::SoundId id) { print.Add(0x50000000u | static_cast<std::uint32_t>(id.Value())); },
                .joint = [this](const Kernel::JointRequest& request) -> Stepped
                {
                    AddJoint(request, false);
                    return {};
                },
                .publishAction = [this](std::uint16_t type, std::uint8_t action)
                { print.Add(0x70000000u | (std::uint32_t{type} << 8u) | action); },
                .soundAt =
                    [this](Audio::SoundId id, const glm::vec3& where)
                {
                    print.Add(0x51000000u | static_cast<std::uint32_t>(id.Value()));
                    print.Add(where);
                },
                .hero = owned ? &hero : nullptr,
                .skillHits = [this](const ModelEffect&, float radius) -> Stepped
                {
                    print.Add(radius);
                    return {};
                },
                .ownRecordDepth = &depth,
                .ownRecordCount = &count};
    }

    Effects::BlastEffectServices BlastServices(bool owned)
    {
        return {.ownRecordDepth = &depth,
                .ownRecordCount = &count,
                .hero = owned ? &hero : nullptr,
                .skillHits = [this](const ModelEffect&, float radius) -> Stepped
                {
                    print.Add(radius);
                    return {};
                },
                .joint = [this](const Kernel::JointRequest& request, bool effectOwner) -> Stepped
                {
                    AddJoint(request, effectOwner);
                    return {};
                },
                .sound = [this](Audio::SoundId id)
                { print.Add(0x50000000u | static_cast<std::uint32_t>(id.Value())); }};
    }

    Effects::WizardEffectServices WizardServices(bool owned)
    {
        return {.particles = particles.get(),
                .worldClock = Clock,
                .sprites = &sprites,
                .lighting = lighting.get(),
                .effects = effects.get(),
                .terrainHeight = [](float x, float y)
                { return static_cast<double>(x) * 0.01 + static_cast<double>(y) * 0.02; },
                .terrainAttributes = attributes.get(),
                .map = &map,
                .cameraShake = &shake,
                .siegeActive = owned,
                .sound = [this](Audio::SoundId id) { print.Add(0x50000000u | static_cast<std::uint32_t>(id.Value())); },
                .joint = [this](const Kernel::JointRequest& request, bool effectOwner) -> Stepped
                {
                    AddJoint(request, effectOwner);
                    return {};
                },
                .ownerOf = [this](const void* owner) -> std::optional<Effects::WizardOwnerView>
                {
                    if (owner != &hero)
                        return std::nullopt;
                    return Effects::WizardOwnerView{true, ownerType, ownerPosition, 4, 3, true, 1};
                },
                .hero = owned ? &hero : nullptr,
                .skillHits = [this](const ModelEffect&, float radius) -> Stepped
                {
                    print.Add(radius);
                    return {};
                },
                .ownRecordDepth = &depth,
                .ownRecordCount = &count,
                .publishAction = [this](std::uint16_t type, std::uint8_t action)
                { print.Add(0x70000000u | (std::uint32_t{type} << 8u) | action); },
                .otherEffect = [this](const Kernel::ModelEffectArguments& arguments) -> Stepped
                {
                    print.Add(0x60000000u | static_cast<std::uint32_t>(arguments.type));
                    print.Add(arguments.subtype);
                    print.Add(arguments.position);
                    return {};
                },
                .pushAround = [this](float x, float y) -> Stepped
                {
                    print.Add(x);
                    print.Add(y);
                    return {};
                }};
    }

    Effects::ModelEffectOwner Owner()
    {
        return {.type = &ownerType,
                .effect = &ownerEffect,
                .angles = &ownerAngles,
                .position = &ownerPosition,
                .alive = &ownerAlive,
                .seen = &ownerSeen};
    }

    std::unique_ptr<Effects::ModelEffects> effects = std::make_unique<Effects::ModelEffects>();
    std::unique_ptr<Particles::Particles> particles = std::make_unique<Particles::Particles>();
    std::unique_ptr<Terrain::TerrainLighting> lighting = std::make_unique<Terrain::TerrainLighting>();
    std::unique_ptr<Data::Terrain::TerrainAttributes> attributes = std::make_unique<Data::Terrain::TerrainAttributes>();
    Particles::FrameSprites sprites;
    Maps::MapId map = Maps::LorenciaMap;
    Fingerprint print;
    float shake = 0.0f;
    std::uint32_t time = 5000;
    std::uint8_t depth = 0;
    std::uint8_t count = 7;
    int hero = 0;
    std::uint16_t ownerType = 0x10;
    std::int16_t itemType = 0x1c15;
    std::uint8_t itemLevel = 9;
    glm::vec3 ownerPosition{1100.0f, 2100.0f, 310.0f};
    glm::vec3 ownerAngles{0.0f, 0.0f, 45.0f};
    bool ownerAlive = true;
    bool ownerSeen = true;
    ModelEffect ownerEffect = OwnerEffect();

private:
    static ModelEffect OwnerEffect()
    {
        ModelEffect effect;
        effect.alive = true;
        effect.type = 0xe4;
        effect.transform.position = {1200.0f, 2200.0f, 320.0f};
        effect.transform.angles = {5.0f, 6.0f, 7.0f};
        return effect;
    }

    void Own(ModelEffect& effect)
    {
        effect.hasOwner = true;
        effect.ownerContext = &hero;
        effect.owner = Owner();
        effect.itemType = &itemType;
        effect.itemLevel = &itemLevel;
    }

    void AddJoint(const Kernel::JointRequest& request, bool effectOwner)
    {
        print.Add(0x40000000u | static_cast<std::uint32_t>(request.type));
        for (const std::int32_t value :
             {request.subtype, request.key, request.skill, request.skillSerial, request.target})
            print.Add(value);
        print.Add(request.scale);
        print.Add(request.firstPosition);
        print.Add(request.secondPosition);
        print.Add(request.angles);
        print.Add(static_cast<std::uint32_t>(effectOwner));
    }

    void StepThePool(const Step& step, Crt::CrtRandom& random)
    {
        for (int round = 0; round < Steps; ++round)
        {
            bool failed = false;
            for (ModelEffect& effect : effects->Effects())
            {
                if (!effect.alive)
                    continue;
                if (const Stepped stepped = step(effect, random); !stepped.HasValue())
                {
                    print.Add(stepped.Error());
                    failed = true;
                    break;
                }
            }
            for (const ModelEffect& effect : effects->Effects())
                if (effect.alive)
                    print.Add(effect);
            if (failed)
                break;
        }
        Clear();
    }

    // The pool takes the first free slot, so what a run used is a prefix: the walk stops at the first slot no run
    // has used since the last clear.
    void Clear()
    {
        for (Particles::Particle& particle : particles->All())
        {
            if (!particle.alive && particle.type == Unused)
                break;
            if (particle.alive)
            {
                print.Add(particle.type);
                print.Add(particle.subtype);
                print.Add(particle.position);
            }
            particle.alive = false;
            particle.type = Unused;
        }
        print.Add(static_cast<std::uint32_t>(sprites.Any()));
        print.Add(shake);
        print.Add(static_cast<std::uint32_t>(depth) << 8u | count);
        for (ModelEffect& effect : effects->Effects())
            effect.alive = false;
        sprites.Clear();
        shake = 0.0f;
        depth = 0;
        count = 7;
    }
};

TEST_F(ModelEffectDispatchTest, StepGameModelEffectOnEveryBareEffect)
{
    for (const bool owned : {false, true})
    {
        const Effects::ModelEffectStepServices services = StepServices(owned);
        const Step step = [this, &services](ModelEffect& effect, Crt::CrtRandom& random)
        { return StepAsTheGame(effect, random, services); };
        EXPECT_EQ(StepEveryBareEffect(step, owned, 4), owned ? 0x47481e43c7873517ull : 0x9e567d0f81e5221aull) << owned;
        EXPECT_EQ(StepEveryBareEffect(step, owned, 14), owned ? 0x38c0d0e3c1998a6bull : 0x3ae29be79740451cull) << owned;
    }
}

TEST_F(ModelEffectDispatchTest, CreateBlastModelEffectAndStepThePool)
{
    for (const bool owned : {false, true})
    {
        const Effects::ModelEffectStepServices services = StepServices(owned);
        const Effects::BlastEffectServices blast = BlastServices(owned);
        const Effects::ModelEffectOwner owner = owned ? Owner() : Effects::ModelEffectOwner{};
        const Create create =
            [this, &blast, &owner](const Kernel::ModelEffectArguments& arguments, Crt::CrtRandom& random)
        { return Effects::CreateBlastModelEffect(*effects, arguments, owner, random, blast); };
        const Step step = [this, &services](ModelEffect& effect, Crt::CrtRandom& random)
        { return StepAsTheGame(effect, random, services); };
        EXPECT_EQ(CreateEveryEffect(create, step, owned), owned ? 0xdd2192747796db1cull : 0x3b1877cfdeec2363ull)
            << owned;
    }
}

TEST_F(ModelEffectDispatchTest, CreateWizardModelEffectAndStepThePool)
{
    for (const bool owned : {false, true})
    {
        const Effects::ModelEffectStepServices services = StepServices(owned);
        const Effects::WizardEffectServices wizard = WizardServices(owned);
        glm::vec3 callerLight{0.25f, 0.5f, 0.75f};
        const Create create =
            [this, &wizard, &callerLight](const Kernel::ModelEffectArguments& arguments, Crt::CrtRandom& random)
        {
            auto created = Effects::CreateWizardModelEffect(*effects, arguments, random, wizard, &callerLight);
            print.Add(callerLight);
            return created;
        };
        const Step step = [this, &services, &wizard](ModelEffect& effect, Crt::CrtRandom& random)
        {
            if (Effects::IsWizardModelEffect(effect.type))
                return Effects::StepWizardModelEffect(effect, nullptr, random, wizard);
            return StepAsTheGame(effect, random, services);
        };
        EXPECT_EQ(CreateEveryEffect(create, step, owned), owned ? 0xdcbaadbd64e00a89ull : 0x2868a559c24d946dull)
            << owned;
    }
}
} // namespace
