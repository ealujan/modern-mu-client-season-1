#include "Effects/GameParticles.h"
#include "Models/IModelLibrary.h"
#include "Particles/PortableParticleTrigonometry.h"

#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/NamedBone.h"
#include "Maps/MapId.h"
#include "Render/ModelBatch.h"
#include "Math/HalfLifeMath.h"
#include "Math/OriginalRotation.h"
#include "Models/Skeleton.h"
#include "Kernel/ActorState.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Kernel/PoseBuffer.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldMap.h"
#include "Effects/ModelEffects.h"
#include "Effects/ParticleDrawServices.h"
#include "Math/Ftol.h"
#include "Particles/ParticleDrawing.h"
#include "Particles/ParticleOwner.h"
#include "Particles/Particles.h"
#include "Kernel/WorldObject.h"
#include "Kernel/StepTime.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Audio/SoundId.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Effects
{
namespace
{
constexpr std::int32_t ScrollPeriod = 1000;
constexpr float ScrollFactor = std::bit_cast<float>(0x3a83126fu); // 0x6b89c8.
constexpr int DropSpread = 32;
constexpr int DropCenter = 16;
constexpr int DropGuard = 2;
constexpr std::int32_t DropSubtype = 0;
constexpr float DropScale = 1.0f;

struct WaterspoutDrop
{
    std::size_t bone;
    float y;
    std::string_view poseAddress;
    std::string_view createAddress;
};

// 0x603053..0x60313f: the second pair of draws comes AFTER the first drop's Create.
constexpr std::array<WaterspoutDrop, 2> Drops{
    {{1, -20.0f, "0x6030a5", "0x6030c7"}, {4, -80.0f, "0x603121", "0x60313a"}}};

Core::Expected<void, std::string> EmitDrop(const WaterspoutDrop& drop, const Kernel::WorldObject& object,
                                           Particles::Particles& particles, Crt::CrtRandom& random,
                                           const float& worldClock, const WaterspoutBonePoint& bonePoint)
{
    const int x = (random.Next() % DropSpread) - DropCenter;
    const int z = (random.Next() % DropSpread) - DropCenter;
    const glm::vec3 offset(static_cast<float>(x), drop.y, static_cast<float>(z));
    if (!bonePoint)
    {
        return Core::Unexpected(
            std::format("{}: falta el buffer global del hueso {} de la fuente", drop.poseAddress, drop.bone));
    }
    const auto position = bonePoint(drop.bone, offset);
    if (!position.HasValue())
    {
        return Core::Unexpected(std::format("{}: {}", drop.poseAddress, position.Error()));
    }
    const auto created = particles.CreateChecked(
        {Particles::BreathParticle, position.Value(), object.transform.angles, object.light, DropSubtype, DropScale},
        worldClock, random);
    if (!created.HasValue())
    {
        return Core::Unexpected(std::format("{}: el alta de la gota 0x5f2 falla con error {}", drop.createAddress,
                                            static_cast<unsigned>(created.Error())));
    }
    return {};
}

Core::Expected<glm::vec3, std::string> PosedDropPoint(const Models::IModelLibrary& models,
                                                      const Actors::Drawing::DrawnObject& drawn, std::size_t bone,
                                                      const glm::vec3& offset, const Kernel::PoseBuffer* retainedPose)
{
    if (retainedPose != nullptr)
    {
        if (bone >= retainedPose->bones.size())
            return Core::Unexpected(std::format("falta el hueso {} del buffer global prestado", bone));
        // 0x6030a5/0x603121 pass Translate=0: 0x4ec16d..0x4ec17e does not consult the model's scale/origin.
        return Math::OriginalVectorTransform(offset, Math::OriginalMatrixOf(retainedPose->bones[bone]));
    }
    // 0x5ffdf0 returns before posing with alpha < 0.01; the dummies do not write the global buffer either.
    constexpr float VisibleAlpha = 0.01f;
    const Models::Skeleton* skeleton = models.SkeletonOf(Models::ModelId{drawn.model});
    if (drawn.alpha < VisibleAlpha || models.Find(Models::ModelId{drawn.model}) == nullptr || skeleton == nullptr ||
        bone >= skeleton->bones.size() || skeleton->bones[bone].dummy)
    {
        return Core::Unexpected(std::format("el hueso {} quedó de una pose anterior que MuRet no conserva", bone));
    }
    const std::vector<Math::OriginalMatrix> world = Actors::Drawing::PosedWorldBones(models, drawn);
    if (bone >= world.size())
    {
        return Core::Unexpected(std::format("no se pudo posar el hueso {} de la fuente", bone));
    }
    // 0x4ec179 → 0x5fccc0, Translate=0: the bone is ALREADY scaled and translated to the world.
    return Math::OriginalVectorTransform(offset, world[bone]);
}
} // namespace

Core::Expected<void, std::string> StepGameWaterspoutFrame(Kernel::WorldObject& object, Particles::Particles& particles,
                                                          Crt::CrtRandom& random, const float& worldClock,
                                                          const WaterspoutBonePoint& bonePoint,
                                                          const Kernel::StepTime& time)
{
    object.state.light = 1.0f; // 0x603011, even when the next ftol fails.
    const std::optional<std::int32_t> clock = Math::OriginalFtolLow(static_cast<double>(worldClock));
    if (!clock)
    {
        return Core::Unexpected(std::string("0x60301e: ftol del reloj del mundo fuera de lo acreditado"));
    }
    const auto negated = std::bit_cast<std::int32_t>(0u - std::bit_cast<std::uint32_t>(*clock));
    object.state.uv.y =
        static_cast<float>(static_cast<double>(negated % ScrollPeriod) * static_cast<double>(ScrollFactor));
    if (!time.FrameChance(DropGuard, random.Next())) // 0x60303c
    {
        return {};
    }
    for (const WaterspoutDrop& drop : Drops)
    {
        const auto emitted = EmitDrop(drop, object, particles, random, worldClock, bonePoint);
        if (!emitted.HasValue())
        {
            return emitted;
        }
    }
    return {};
}

Core::Expected<void, std::string> StepGameWaterspoutFrame(Kernel::WorldObject& object, Particles::Particles& particles,
                                                          Crt::CrtRandom& random, const float& worldClock,
                                                          const Models::IModelLibrary& models,
                                                          const Actors::Drawing::DrawnObject& drawn,
                                                          const Kernel::PoseBuffer* retainedPose,
                                                          const Kernel::StepTime& time)
{
    const auto point = [&models, &drawn, retainedPose](std::size_t bone, const glm::vec3& offset)
    { return PosedDropPoint(models, drawn, bone, offset, retainedPose); };
    return StepGameWaterspoutFrame(object, particles, random, worldClock, point, time);
}

Core::Expected<void, std::string>
StepGameParticles(Particles::Particles& particles, Crt::CrtRandom& random, const Maps::MapId& map,
                  const std::function<double(float, float)>& terrainHeight, const float& worldClock,
                  const std::function<Kernel::WorldObject*(std::uint64_t)>& owners,
                  const std::function<std::optional<std::uint8_t>(std::uint64_t)>& actorActions,
                  const std::function<std::optional<float>(std::int32_t)>& textureHeight,
                  Terrain::TerrainLighting* lighting,
                  const std::function<std::optional<glm::vec3>(std::uint64_t, std::int32_t)>& actorHands,
                  const std::function<std::optional<glm::vec3>(const Particles::Particle&)>& ownerBones)
{
    Particles::PortableParticleTrigonometry trigonometry;
    const auto stepped =
        Particles::StepParticlesChecked(particles, random, std::cref(worldClock), &map, trigonometry, terrainHeight,
                                        owners, actorActions, textureHeight, lighting, actorHands, ownerBones);
    if (!stepped.HasValue())
    {
        return Core::Unexpected(std::format("0x637128 → 0x5446e0: el paso de las partículas falla con error {}",
                                            static_cast<unsigned>(stepped.Error())));
    }
    return {};
}

Core::Expected<void, std::string> StepGameParticles(
    Particles::Particles& particles, Crt::CrtRandom& random, const Maps::MapId& map,
    const std::function<double(float, float)>& terrainHeight, const float& worldClock,
    const std::function<Kernel::WorldObject*(std::uint64_t)>& owners,
    const std::function<std::optional<std::uint8_t>(std::uint64_t)>& actorActions,
    const std::function<std::optional<float>(std::int32_t)>& textureHeight, Terrain::TerrainLighting* lighting,
    const std::function<std::optional<glm::vec3>(std::uint64_t, std::int32_t)>& actorHands,
    const std::function<std::optional<glm::vec3>(const Particles::Particle&)>& ownerBones,
    const std::function<void(Audio::SoundId)>& sound,
    const std::function<std::optional<Particles::ParticleOwnerState>(const Particles::ParticleOwner&)>& ownerStates,
    Particles::FrameSprites* sprites)
{
    Particles::PortableParticleTrigonometry trigonometry;
    const auto stepped = Particles::StepParticlesChecked(particles, random, std::cref(worldClock), &map, trigonometry,
                                                         terrainHeight, owners, actorActions, textureHeight, lighting,
                                                         actorHands, ownerBones, sound, ownerStates, sprites);
    if (!stepped.HasValue())
    {
        return Core::Unexpected(std::format("0x637128 → 0x5446e0: el paso de las partículas falla con error {}",
                                            static_cast<unsigned>(stepped.Error())));
    }
    return {};
}

std::function<std::optional<float>(std::int32_t)> ParticleTextureHeightsOf(const Models::IModelLibrary& textures)
{
    return [&textures](std::int32_t slot) -> std::optional<float>
    {
        const auto metadata = textures.TextureMetadataOf(static_cast<std::uint32_t>(slot));
        return metadata ? std::optional(metadata->size.y) : std::nullopt;
    };
}

std::function<Kernel::WorldObject*(std::uint64_t)> ParticleOwnersAmong(std::span<Kernel::WorldObject> objects)
{
    return [objects](std::uint64_t identity) -> Kernel::WorldObject*
    {
        for (Kernel::WorldObject& object : objects)
        {
            if (object.identity == identity)
                return &object;
        }
        return nullptr;
    };
}

std::function<std::optional<std::uint8_t>(std::uint64_t)>
ParticleActorActionsAmong(std::span<const Kernel::ActorState> actors)
{
    return [actors](std::uint64_t slot) -> std::optional<std::uint8_t>
    {
        if (slot >= actors.size())
            return std::nullopt;
        return actors[static_cast<std::size_t>(slot)].animation.action;
    };
}

std::function<std::optional<Particles::ParticleOwnerState>(const Particles::ParticleOwner&)>
ParticleOwnerStatesOf(Kernel::WorldState& world)
{
    return [&world](const Particles::ParticleOwner& owner) -> std::optional<Particles::ParticleOwnerState>
    {
        if (owner.kind == Particles::ParticleOwnerKind::ModelEffect)
        {
            const auto effects = world.Map().effects.Effects();
            if (owner.identity >= effects.size())
                return std::nullopt;
            const auto& effect = effects[static_cast<std::size_t>(owner.identity)];
            return Particles::ParticleOwnerState{effect.alive, effect.transform.position, effect.start,
                                                 effect.animation.action};
        }
        const auto actors = world.Actors();
        if (owner.kind != Particles::ParticleOwnerKind::Actor || owner.identity >= actors.size())
            return std::nullopt;
        const auto slot = static_cast<std::size_t>(owner.identity);
        const Kernel::ActorState& actor = actors[slot];
        // 0x4010b0 → 0x4016c0 (the slot and the exact name in 0x401000's list) and 0x401550: 0x4ec110 without
        // translating with the own bones (+0x120), times the scale (+0xc) and plus the position (+0x10).
        auto namedBone = [&world, slot](std::string_view name) -> std::optional<glm::vec3>
        {
            const auto& bones = world.NamedBones();
            const auto found = std::ranges::find_if(bones, [slot, name](const Kernel::NamedBone& bone)
                                                    { return bone.actor == slot && bone.name == name; });
            if (found == bones.end())
                return std::nullopt;
            const Kernel::ActorState& named = world.Actors()[slot];
            return Math::OriginalBonePoint(named.bodyPose, found->bone, {}, named.scale, named.position);
        };
        return Particles::ParticleOwnerState{actor.alive, actor.position, std::nullopt, actor.animation.action,
                                             std::move(namedBone)};
    };
}

std::optional<glm::vec3> OwnerBonePointOf(Kernel::WorldState& world, const Particles::Particle& particle)
{
    constexpr std::int32_t ShineOwnerType = 0x62d;
    constexpr glm::vec3 ShineOffset{0.0f, -120.0f, 0.0f}; // 0x53fdfd: 0xc2f00000
    if (particle.type == Particles::SparkParticle && particle.subtype == Particles::PiercingSparkSubtype &&
        particle.typedOwner.kind == Particles::ParticleOwnerKind::ModelEffect)
    {
        const auto effects = world.Map().effects.Effects();
        if (particle.typedOwner.identity >= effects.size())
            return std::nullopt;
        const auto& owner = effects[static_cast<std::size_t>(particle.typedOwner.identity)];
        return owner.alive ? std::optional(owner.transform.position) : std::nullopt;
    }
    const auto actors = world.Actors();
    if (particle.typedOwner.kind != Particles::ParticleOwnerKind::Actor ||
        particle.typedOwner.identity >= actors.size())
        return std::nullopt;
    const Kernel::ActorState& owner = actors[static_cast<std::size_t>(particle.typedOwner.identity)];
    if (particle.type == Particles::SwellLifeParticle && particle.subtype == Particles::SwellLifeParticleSubtype)
    {
        // 0x544a9d..0x544b09: retained direction, without reading alive or flags. It uses neither the model's scale nor
        // 0x53fdb0.
        constexpr Tables::ModelSlot PlayerType = Tables::PlayerSkeletonModel;
        if (Tables::ModelSlot{owner.type} != PlayerType || owner.kind != 1)
            return std::nullopt;
        const auto bone = Math::OriginalFtolLow(static_cast<double>(particle.rotation));
        if (!bone)
            return std::nullopt;
        const Math::BoneTransform matrix = *bone >= 0 && static_cast<std::size_t>(*bone) < owner.bodyPose.size()
                                               ? owner.bodyPose[static_cast<std::size_t>(*bone)]
                                               : Math::BoneTransform(0.0f);
        glm::vec3 point = Math::OriginalVectorTransform(particle.angles, Math::OriginalMatrixOf(matrix));
        for (int axis = 0; axis < 3; ++axis)
            point[axis] = static_cast<float>(static_cast<double>(point[axis]) + owner.position[axis]);
        return point;
    }
    // 0x53fe20..0x53fe42: the subtype and 0x80000001 with the sign correction.
    const Kernel::ActorState& hero = world.Hero();
    std::uint8_t bone = 0;
    switch (particle.subtype % 2)
    {
    case 0:
        bone = hero.hands[0].bone;
        break;
    case 1:
        bone = hero.hands[1].bone;
        break;
    default:
        bone = hero.body.back().bone;
        break;
    }
    const glm::vec3 offset = particle.type == Particles::SkillShineParticle || particle.type == ShineOwnerType
                                 ? ShineOffset
                                 : glm::vec3(0.0f);
    // 0x53fe0b..0x53fe1a: the model's origin.
    Kernel::SharedModelPlacement model = world.ModelPlacement(Tables::ModelSlot{owner.type});
    model.origin = owner.position;
    world.PlaceModel(Tables::ModelSlot{owner.type}, model);
    return Math::OriginalBonePoint(owner.bodyPose, bone, offset, model.scale, model.origin);
}

std::function<std::optional<glm::vec3>(const Particles::Particle&)> ParticleOwnerBonesOf(Kernel::WorldState& world)
{
    return [&world](const Particles::Particle& particle) { return OwnerBonePointOf(world, particle); };
}

Core::Expected<void, std::string> DrawGameParticles(Render::ModelBatch& batch, Particles::Particles& particles,
                                                    const Models::IModelLibrary& textures,
                                                    const Math::OriginalMatrix& view, float worldClock,
                                                    std::uint8_t mode)
{
    const auto drawn = Effects::DrawParticles(batch, particles, textures, view, worldClock, mode);
    if (!drawn.HasValue())
    {
        const Particles::ParticleDrawingFailure& failure = drawn.Error();
        return Core::Unexpected(
            std::format("0x637558 → 0x548550: el dibujo se corta en el lugar {} (el {:#x}/{}): error {}, fase {}{}",
                        failure.slot, particles.All()[failure.slot].type, particles.All()[failure.slot].subtype,
                        static_cast<unsigned>(failure.error.reason), static_cast<unsigned>(failure.error.phase),
                        failure.error.backendError ? ": " + Core::ErrorText(failure.error.backendError) : ""));
    }
    return {};
}
} // namespace Client::Effects
