#include "Monsters/MonsterAttackStep.h"

#include "Maps/MapId.h"
#include "Monsters/MonstersState.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ModelEffectArguments.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Math/Angles.h"
#include "Math/HalfLifeMath.h"
#include "Models/LogicalAccess.h"
#include "Math/OriginalRotation.h"
#include "Models/Skeleton.h"
#include "Kernel/ActorState.h"
#include "Effects/ArrowEffects.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/CharacterStep.h"
#include "Actors/CharacterStepHooks.h"
#include "Joints/FaunaJointCreation.h"
#include "Effects/HighModelEffects.h"
#include "Effects/RingEffects.h"
#include "Joints/JointFamilies.h"
#include "Joints/JointKernels.h"
#include "Effects/KalimaMonsterEffects.h"
#include "Effects/WizardEffects.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Kernel/JointRequest.h"
#include "Effects/ModelEffects.h"
#include "Particles/Particles.h"
#include "Effects/WizardModelEffects.h"
#include "Assets/FaunaModels.h"
#include "Audio/SoundId.h"
#include "Sound/SoundIds.h"
#include "Tables/SkillId.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// 0x4f5b70 with its helpers 0x43a7a0, 0x4436f0, 0x42dcf0, 0x429110, 0x42fce0 and 0x4324c0, checked against PE c32bbd5f:
// 06, "Los casos de los monstruos (0x4f5b70)".
namespace Client::Monsters
{
namespace
{
using Crt::CrtRandom;
using Models::LogicalAccess;

// 0x517630 and the inline reads of +0x38e: a one-byte entry, one rand() when it closes at 0.
constexpr std::uint16_t SkillCloseRandoms = 1;
// 0x4f80e0..0x4f80f4, 0x43b055..0x43b069: the pool slots accepted as a target.
constexpr std::int16_t PoolSlots = 400;
// '2' in +0x38e: the skill that fires the effect of the 0x4f5b70 cases and of the 0x17c in 0x4324c0.
constexpr std::uint8_t CaseSkill = Tables::FlameOfEvilSkill;
// 0x4f811b, 0x4f8a2c: the skills of the tail's two switches.
constexpr std::uint8_t KindSkill = Tables::EnergyBallSkill;
constexpr std::uint8_t BoneSkill = 3;
constexpr std::uint16_t ThreeAquagoldArrowsKind = 0x39;
// The +0x381 values the cases check.
constexpr std::uint8_t FirstStep = 1;
constexpr std::uint8_t FifthStep = 5;
constexpr std::uint8_t EighthStep = 8;
constexpr std::uint8_t NinthStep = 9;
constexpr std::uint8_t TenthStep = 10;
constexpr std::uint8_t ThirteenthStep = 13;
constexpr std::uint8_t FourteenthStep = 14;
constexpr std::uint8_t FifteenthStep = 15;
// A monster's attack actions (+0x111).
constexpr std::uint8_t FirstAttack = 3;
constexpr std::uint8_t SecondAttack = 4;
constexpr Audio::SoundId RoarSound{0x75};
constexpr Audio::SoundId HowlSound{0x50};
constexpr Audio::SoundId HitSound = Sound::MeteoriteSound;
constexpr Audio::SoundId AngryRoarSound{0x77};
constexpr std::int32_t TailFireParticle = Particles::FireParticle;
constexpr std::int32_t TailThunderParticle = Particles::ThunderParticle;
constexpr float TailParticleScale = 1.0f;
constexpr glm::vec3 InitialTailLight(1.0f);
constexpr glm::vec3 TrailAttackLight(1.0f, 0.5f, 0.0f);
constexpr glm::vec3 Kind31TailLight(std::bit_cast<float>(0x3ed70a3eu), std::bit_cast<float>(0x3f570a3eu),
                                    std::bit_cast<float>(0x3fb33333u));

// A switch case of 0x4f5b70 or its helpers: the +0x376 (or the type) and where it starts.
struct KindCase
{
    std::uint16_t kind = 0;
    std::uint32_t address = 0;
};

// 0x43a7a0 (byte table at 0x43b8fc over +0x376 − 0x90, jumps at 0x43b8d4): the Kalima monsters; the rest go to 0x43b8cb
// (AL at 0).
constexpr std::array KalimaCases{
    KindCase{0x90, 0x43a7fe},  KindCase{0xae, 0x43a7fe},  KindCase{0xb6, 0x43a7fe},  KindCase{0xbe, 0x43a7fe},
    KindCase{0x104, 0x43a7fe}, KindCase{0x10c, 0x43a7fe}, KindCase{0x114, 0x43a7fe}, KindCase{0x91, 0x43a872},
    KindCase{0xaf, 0x43a872},  KindCase{0xb7, 0x43a872},  KindCase{0xbf, 0x43a872},  KindCase{0x105, 0x43a872},
    KindCase{0x10d, 0x43a872}, KindCase{0x115, 0x43a872}, KindCase{0x92, 0x43ab7a},  KindCase{0xb0, 0x43ab7a},
    KindCase{0xb8, 0x43ab7a},  KindCase{0xc0, 0x43ab7a},  KindCase{0x106, 0x43ab7a}, KindCase{0x10e, 0x43ab7a},
    KindCase{0x116, 0x43ab7a}, KindCase{0x93, 0x43abea},  KindCase{0xb1, 0x43abea},  KindCase{0xb9, 0x43abea},
    KindCase{0xc1, 0x43abea},  KindCase{0x107, 0x43abea}, KindCase{0x10f, 0x43abea}, KindCase{0x117, 0x43abea},
    KindCase{0x94, 0x43ac3a},  KindCase{0xb2, 0x43ac3a},  KindCase{0xba, 0x43ac3a},  KindCase{0xc2, 0x43ac3a},
    KindCase{0x108, 0x43ac3a}, KindCase{0x110, 0x43ac3a}, KindCase{0x118, 0x43ac3a}, KindCase{0x95, 0x43ae56},
    KindCase{0xb3, 0x43ae56},  KindCase{0xbb, 0x43ae56},  KindCase{0xc3, 0x43ae56},  KindCase{0x109, 0x43ae56},
    KindCase{0x111, 0x43ae56}, KindCase{0x119, 0x43ae56}, KindCase{0xa0, 0x43b208},  KindCase{0xb4, 0x43b208},
    KindCase{0xbc, 0x43b208},  KindCase{0xc4, 0x43b208},  KindCase{0x10a, 0x43b208}, KindCase{0x112, 0x43b208},
    KindCase{0xa1, 0x43b279},  KindCase{0xb5, 0x43b279},  KindCase{0xbd, 0x43b279},  KindCase{0xc5, 0x43b279},
    KindCase{0x10b, 0x43b279}, KindCase{0x113, 0x43b5e4}};
// 0x4436f0 (table at 0x443734 over +0x376 − 0x123): the ones that return 1 (0x443721) and do nothing else.
constexpr std::array<std::uint16_t, 5> TrialsQuietKinds{0x123, 0x124, 0x125, 0x127, 0x12f};
// 0x42dcf0 (0x42dd11..0x42dd1b) and 0x429110 (0x429131..0x429142).
constexpr std::array SiegeCases{KindCase{0x68, 0x42dd56}, KindCase{0x120, 0x42dd23}};
constexpr std::array DoppelgangerCases{KindCase{0x130, 0x429211}, KindCase{0x134, 0x4291b1}, KindCase{0x135, 0x42914b}};
// 0x42fce0 (0x42fcf3..0x42fd02): by type (+2).
constexpr std::array FortressCases{KindCase{0x1ad, 0x42fd43}, KindCase{0x1b2, 0x42fd04}};
// 0x4324c0 (table at 0x432b8c over type − 0x17c).
constexpr std::array CrywolfCases{KindCase{0x1b2, 0x4324fb}, KindCase{0x1ad, 0x432543}, KindCase{0x17c, 0x43258b},
                                  KindCase{0x17e, 0x432a0c}, KindCase{0x1b5, 0x432b30}};
// 0x4f5c7e..0x4f75ae: the cases by +0x376 (tables at 0x4f9074 over +0x376 − 0x23 and at 0x4f90b8 over +0x376 − 0x49,
// and the 0x48 of 0x4f5c95); the rest, and the players' 0xffff, go to 0x4f80e0.
constexpr std::array AttackKindCases{
    KindCase{0x23, 0x4f6fea}, KindCase{0x26, 0x4f7074}, KindCase{0x2a, 0x4f6b78}, KindCase{0x2d, 0x4f715a},
    KindCase{0x31, 0x4f67ad}, KindCase{0x35, 0x4f6442}, KindCase{0x36, 0x4f7f67}, KindCase{0x39, 0x4f7f67},
    KindCase{0x3a, 0x4f6442}, KindCase{0x3b, 0x4f6442}, KindCase{0x3d, 0x4f5d23}, KindCase{0x3f, 0x4f5d23},
    KindCase{0x42, 0x4f6152}, KindCase{0x43, 0x4f7074}, KindCase{0x46, 0x4f5cb6}, KindCase{0x47, 0x4f793e},
    KindCase{0x48, 0x4f7223}, KindCase{0x49, 0x4f798d}, KindCase{0x4a, 0x4f793e}, KindCase{0x4b, 0x4f798d},
    KindCase{0x4d, 0x4f7bc8}, KindCase{0x59, 0x4f75b5}, KindCase{0x5f, 0x4f75b5}, KindCase{0x67, 0x4f804e},
    KindCase{0x70, 0x4f75b5}, KindCase{0x76, 0x4f75b5}, KindCase{0x7c, 0x4f75b5}, KindCase{0x82, 0x4f75b5},
    KindCase{0x8f, 0x4f75b5}, KindCase{0x97, 0x4f7f67}, KindCase{0x12d, 0x4f793e}};
// 0x4f8147: the cases with skill 0x11 (table at 0x4f91cc over +0x376 − 0x25); the rest exit (0x4f903c).
constexpr std::array KindSkillCases{
    KindCase{0x25, 0x4f8837}, KindCase{0x2e, 0x4f876e}, KindCase{0x3d, 0x4f85ca}, KindCase{0x42, 0x4f890b},
    KindCase{0x45, 0x4f8562}, KindCase{0x49, 0x4f8493}, KindCase{0x4b, 0x4f8493}, KindCase{0x4d, 0x4f83f4},
    KindCase{0x57, 0x4f835b}, KindCase{0x5d, 0x4f835b}, KindCase{0x63, 0x4f835b}, KindCase{0x74, 0x4f835b},
    KindCase{0x7a, 0x4f835b}, KindCase{0x80, 0x4f835b}, KindCase{0x8d, 0x4f835b}, KindCase{0x59, 0x4f82b4},
    KindCase{0x5f, 0x4f82b4}, KindCase{0x70, 0x4f82b4}, KindCase{0x76, 0x4f82b4}, KindCase{0x7c, 0x4f82b4},
    KindCase{0x82, 0x4f82b4}, KindCase{0x8f, 0x4f82b4}, KindCase{0xa3, 0x4f814e}, KindCase{0xa5, 0x4f814e},
    KindCase{0xa7, 0x4f814e}, KindCase{0xa9, 0x4f814e}, KindCase{0xab, 0x4f814e}, KindCase{0xad, 0x4f814e}};
// 0x4f8a56: the cases with skill 3 (table at 0x4f9274 over +0x376 − 0x22); the rest go to 0x4f8f5b.
constexpr std::array BoneSkillCases{KindCase{0x22, 0x4f8ce1}, KindCase{0x25, 0x4f8c0d}, KindCase{0x27, 0x4f8e85},
                                    KindCase{0x30, 0x4f8dc4}, KindCase{0x4d, 0x4f8b78}, KindCase{0x59, 0x4f8a5d},
                                    KindCase{0x5f, 0x4f8a5d}, KindCase{0x70, 0x4f8a5d}, KindCase{0x76, 0x4f8a5d},
                                    KindCase{0x7c, 0x4f8a5d}, KindCase{0x82, 0x4f8a5d}, KindCase{0x8f, 0x4f8a5d}};

// What a 0x4f5b70 helper returns: AL at 0 goes on to the +0x376 switch; AL at 1 exits (0x4f903c).
enum class Helped : std::uint8_t
{
    Continue,
    Exit,
};

template <std::size_t N> const KindCase* CaseOf(const std::array<KindCase, N>& cases, std::uint16_t kind)
{
    const auto found = std::ranges::find(cases, kind, &KindCase::kind);
    return found != cases.end() ? &*found : nullptr;
}

// 0x517630 (thiscall on 0x57630c8) and its inline copies: opens +0x38e, reads it and closes it.
std::uint8_t ReadTheSkill(Kernel::ActorState& actor, CrtRandom& random)
{
    const LogicalAccess access(actor.byte38eAccesses, random, SkillCloseRandoms);
    return actor.byte38e;
}

// 0x41ed10(sound, 0, 0): CL10 decides how it sounds.
void RequestTheSound(const Actors::CharacterStepContext& context, Audio::SoundId sound)
{
    if (context.soundRequest)
        context.soundRequest(sound);
}

bool HasFreeModelEffect(const Actors::CharacterStepContext& context)
{
    const auto effects = context.world.Map().effects.Effects();
    return std::ranges::any_of(effects, [](const Effects::ModelEffect& effect) { return !effect.alive; });
}

std::optional<std::size_t> CreateKalimaEarthquake(Kernel::ActorState& actor, std::uint8_t state,
                                                  const Actors::CharacterStepContext& context)
{
    const auto created = context.world.Map().effects.CreateEarthquake(
        actor.position, actor.angles, actor.light, state,
        Effects::ModelEffectOwner{.type = &actor.type, .effect = nullptr, .angles = &actor.angles},
        context.world.OwnRecordDepth(), context.world.OwnCharacter().bytef04, context.random);
    if (created)
    {
        auto& quake = context.world.Map().effects.Effects()[*created];
        quake.ownerContext = &actor;
        quake.itemType = &actor.word8c;
        quake.itemLevel = &actor.byte8e;
    }
    return created;
}

// 0x518cf0 with an effect from the CL11 switch batch (Combat/BlastEffectCalls); `owner` goes in +0x108.
Core::Expected<void, std::string> CreateTheBlastEffect(std::int16_t type, std::int32_t subtype,
                                                       const glm::vec3& position, const glm::vec3& angles,
                                                       const glm::vec3& light, Kernel::ActorState* owner,
                                                       const Actors::CharacterStepContext& context)
{
    const Kernel::ModelEffectArguments arguments{.type = type,
                                                 .position = position,
                                                 .angles = angles,
                                                 .light = light,
                                                 .subtype = subtype,
                                                 .owner = owner,
                                                 .key = 0xffff,
                                                 .byte89 = 0,
                                                 .byte88 = 0,
                                                 .byte1bd = 0,
                                                 .scale = 0.0f};
    if (context.hooks == nullptr)
        return Core::Unexpected(std::format("0x518cf0: faltan los ganchos del paso para el efecto {:#x}", type));
    const auto made = context.hooks->CreateTheBlastEffect(arguments, owner, context);
    if (!made.HasValue())
        return Core::Unexpected(made.Error());
    return {};
}

// 0x518cf0 on c (the arguments of 0x43b21d..0x43b25e, 0x4f6129..0x4f6145, …).
Core::Expected<void, std::string> CreateOnTheActor(std::int16_t type, std::int32_t subtype, Kernel::ActorState& actor,
                                                   Kernel::ActorState* owner,
                                                   const Actors::CharacterStepContext& context)
{
    return CreateTheBlastEffect(type, subtype, actor.position, actor.angles, actor.light, owner, context);
}

// An unported effect, joint or particle in a case of 0x4f5b70 or its helpers, keeping what it did before and its
// rand().
Core::Unexpected<std::string> CutAt(std::uint32_t address, std::string_view what, const Kernel::ActorState& actor,
                                    std::size_t slot)
{
    return Core::Unexpected(
        std::format("{:#x}: {} del lugar {} (tipo {:#x}, +0x376 en {:#x}, +0x381 en {}), sin portar", address, what,
                    slot, actor.type, actor.word376, actor.byte381));
}

// The light (0.8f, 0.5, 0.1f) of fires 0xc2/6, /7 and /8 (0x439c1f, 0x43b172, 0x4f8272).
constexpr glm::vec3 MeteorLight{std::bit_cast<float>(0x3f4ccccdu), 0.5f, std::bit_cast<float>(0x3dcccccdu)};

// With the table full, nothing and no rand(); what the effect needs and MuRet lacks cuts with the call's address.
Core::Expected<void, std::string> CreateWizard(std::uint32_t address, const Kernel::ModelEffectArguments& arguments,
                                               const Kernel::ActorState& actor, std::size_t slot,
                                               const Actors::CharacterStepContext& context)
{
    const auto created = Effects::CreateWizardEffect(context, arguments);
    if (!created.HasValue())
    {
        return Core::Unexpected(std::format("{:#x}: el efecto {:#x}/{} del lugar {} (tipo {:#x}, +0x376 en {:#x}): {}",
                                            address, arguments.type, arguments.subtype, slot, actor.type, actor.word376,
                                            created.Error()));
    }
    return {};
}

// 0x4ec110(model, own bones + bone · 0x30, offset, point, 1) with the scale and position that 0x4fd69b copied from the
// monster to the model before the step. Without own bones (before the first draw), a zero matrix (Q-C318), like
// OwnBonePoint in CharacterStep.cpp.
glm::vec3 BonePoint(const Kernel::ActorState& actor, std::size_t bone, const glm::vec3& offset,
                    const Actors::CharacterStepContext& context)
{
    const Kernel::SharedModelPlacement placement = context.world.ModelPlacement(Tables::ModelSlot{actor.type});
    return Math::OriginalBonePoint(actor.bodyPose, bone, offset, placement.scale, placement.origin);
}

// 0x4ec110 with a matrix that is not one of the actor's bones: the phoenix ones the last draw stored
// (MonstersState::phoenixBones, 0x743748c..0x74374ec).
glm::vec3 MatrixPoint(const Kernel::ActorState& actor, const Math::BoneTransform& matrix, const glm::vec3& offset,
                      const Actors::CharacterStepContext& context)
{
    const Kernel::SharedModelPlacement placement = context.world.ModelPlacement(Tables::ModelSlot{actor.type});
    return Math::OriginalTransformPosition(Math::OriginalMatrixOf(matrix), offset, placement.scale, placement.origin);
}

// What a joint's creation asks of the step: the player's bone 33, the CL10 sound and the own record.
Joints::JointKernels::CreationServices JointServices(const Actors::CharacterStepContext& context)
{
    return {.playerBonePoint =
                [&context](const Kernel::ActorState& bones, std::size_t bone, const glm::vec3& offset)
            {
                const Kernel::SharedModelPlacement placement =
                    context.world.ModelPlacement(Tables::PlayerSkeletonModel);
                return Math::OriginalBonePoint(bones.bodyPose, bone, offset, placement.scale, placement.origin);
            },
            .soundRequest = [&context](Audio::SoundId sound) { RequestTheSound(context, sound); },
            .ownRecordDepth = &context.world.OwnRecordDepth(),
            .ownVolley = &context.world.OwnCharacter().bytef04};
}

// 0x4f74ee..0x4f7573, 0x4f7ec0..0x4f7f45. With the pool full, only the angles' rand().
Core::Expected<void, std::string> ThrowTheSpirit(const Kernel::ActorState& actor,
                                                 const Actors::CharacterStepContext& context, std::uint32_t address,
                                                 std::int32_t subtype, float width)
{
    using Math::FullTurn;
    glm::vec3 angles{};
    angles.x = static_cast<float>(context.random.Next() % FullTurn);
    angles.y = static_cast<float>(context.random.Next() % FullTurn);
    angles.z = static_cast<float>(context.random.Next() % FullTurn);
    glm::vec3 point{actor.position.x, actor.position.y,
                    static_cast<float>(static_cast<double>(actor.position.z) + 100.0)};
    if (context.joints.empty())
        return Core::Unexpected(std::format("{:#x}: faltan los joints del frame (0x530860)", address));
    const Joints::JointKernels::CreationServices services = JointServices(context);
    const Kernel::JointRequest request{.type = Joints::JointFamilies::SpiritJoint,
                                       .firstPosition = point,
                                       .secondPosition = point,
                                       .angles = angles,
                                       .subtype = subtype,
                                       .ownerContext = nullptr,
                                       .scale = width,
                                       .key = 0,
                                       .skill = 0,
                                       .skillSerial = 0,
                                       .target = -1};
    const auto created =
        Joints::CreateFaunaJoint(context.joints, request, context.random, Kernel::JointOwnerKind::ByType, &services);
    if (!created.HasValue())
        return Core::Unexpected(std::format("{:#x}: {}", address, created.Error()));
    return {};
}

// 0x530860 from the tail of 0x4f5b70 (key −1) and from 0x43b0ed (key 50): the owner is the target (ESI). The 0x614/2
// reads the target's bone 33 with the player's model (0x5313fe: 0x5769ad8 + 0x20a · 0xe0). With the pool full, nothing
// and no rand().
Core::Expected<void, std::string> CreateTheJoint(Kernel::ActorState& owner, const Actors::CharacterStepContext& context,
                                                 std::uint32_t address, std::int32_t type, std::int32_t subtype,
                                                 glm::vec3 from, glm::vec3 to, glm::vec3 angles, float width,
                                                 std::int32_t key = -1)
{
    if (context.joints.empty())
        return Core::Unexpected(std::format("{:#x}: faltan los joints del frame (0x530860)", address));
    const Joints::JointKernels::CreationServices services = JointServices(context);
    const Kernel::JointRequest request{.type = type,
                                       .firstPosition = from,
                                       .secondPosition = to,
                                       .angles = angles,
                                       .subtype = subtype,
                                       .ownerContext = &owner,
                                       .scale = width,
                                       .key = key,
                                       .skill = 0,
                                       .skillSerial = 0,
                                       .target = -1};
    const auto created =
        Joints::CreateFaunaJoint(context.joints, request, context.random, Kernel::JointOwnerKind::Actor, &services);
    if (!created.HasValue())
        return Core::Unexpected(std::format("{:#x}: {}", address, created.Error()));
    return {};
}

// 0x4f8620..0x4f8651 and its copies.
glm::vec3 RandomTurn(CrtRandom& random)
{
    using Math::FullTurn;
    return {0.0f, 0.0f, static_cast<float>(random.Next() % FullTurn)};
}

Core::Expected<void, std::string> CreateTailParticle(Kernel::ActorState& actor, std::size_t slot,
                                                     const Actors::CharacterStepContext& context, std::int32_t type,
                                                     const glm::vec3& position, const glm::vec3& light,
                                                     std::uint32_t address)
{
    if (context.particles == nullptr)
    {
        return Core::Unexpected(
            std::format("{:#x}: falta el pool de partículas para {:#x}/0 del lugar {}", address, type, slot));
    }
    const auto created = context.particles->CreateChecked({type, position, actor.angles, light, 0, TailParticleScale},
                                                          context.worldClock, context.random);
    if (!created.HasValue())
    {
        return Core::Unexpected(std::format("{:#x}: la partícula {:#x}/0 del lugar {} falla con error {}", address,
                                            type, slot, static_cast<unsigned>(created.Error())));
    }
    return {};
}

// 0x4f8c0d, 0x4f8837, 0x4f86a6..0x4f8761.
Core::Expected<void, std::string> ThrowTheHandBolts(Kernel::ActorState& actor, Kernel::ActorState& target,
                                                    std::size_t slot, const Actors::CharacterStepContext& context,
                                                    std::uint32_t jointAddress, std::uint32_t particleAddress)
{
    constexpr int Bolts = 4;
    constexpr int FirstHandBolts = 2;
    constexpr float Width = 50.0f; // 0x42480000
    for (int bolt = 0; bolt < Bolts; ++bolt)
    {
        const std::size_t bone = actor.hands[bolt < FirstHandBolts ? 0 : 1].bone;
        const glm::vec3 point = BonePoint(actor, bone, glm::vec3(0.0f), context);
        const glm::vec3 angles = RandomTurn(context.random);
        if (auto made = CreateTheJoint(target, context, jointAddress, 0x61b, 0, point, target.position, angles, Width);
            !made.HasValue())
            return made;
        if (auto particle =
                CreateTailParticle(actor, slot, context, TailFireParticle, point, actor.light, particleAddress);
            !particle.HasValue())
            return particle;
    }
    return {};
}

// 0x4f8a5d, 0x4f890b; 45 at 0x6b8848, 180 at 0x6b86bc, 270 at 0x6ba10c. No rand() of its own.
Core::Expected<void, std::string> TurnTheHandBolts(Kernel::ActorState& actor, Kernel::ActorState& target,
                                                   std::size_t slot, const Actors::CharacterStepContext& context,
                                                   std::uint32_t clockAddress, std::uint32_t jointAddress,
                                                   std::uint32_t particleAddress)
{
    constexpr std::int32_t ClockDivisor = 10;
    constexpr std::int32_t StepTurn = 3;
    constexpr std::int32_t Swing = 90;
    constexpr double SwingCenter = 45.0;
    constexpr double HalfTurn = Math::HalfTurnAsDouble;
    constexpr double NextTurn = 270.0;
    constexpr int Bolts = 4;
    constexpr float Width = 50.0f;
    const auto clock = Math::OriginalFtolLow(context.worldClock);
    if (!clock)
        return Core::Unexpected(std::format("{:#x}: el reloj del giro excede ftol (0x69fd3c)", clockAddress));
    const std::int32_t phase = (*clock / ClockDivisor + static_cast<std::int32_t>(actor.byte381) * StepTurn) % Swing;
    auto angle = static_cast<float>((SwingCenter - static_cast<double>(phase)) + HalfTurn);
    for (int bolt = 0; bolt < Bolts; ++bolt)
    {
        const std::size_t bone = actor.hands[static_cast<std::size_t>(bolt % 2)].bone;
        const glm::vec3 point = BonePoint(actor, bone, glm::vec3(0.0f), context);
        const glm::vec3 angles{0.0f, 0.0f, angle};
        if (auto made = CreateTheJoint(target, context, jointAddress, 0x61b, 1, point, target.position, angles, Width);
            !made.HasValue())
            return made;
        if (auto particle =
                CreateTailParticle(actor, slot, context, TailFireParticle, point, actor.light, particleAddress);
            !particle.HasValue())
            return particle;
        angle = static_cast<float>(static_cast<double>(angle) + NextTurn);
    }
    return {};
}

// The hand lightning of 0x614 joints; 0x4f8ce1 adds particle 0x5ca/0 with the local light.
struct HandLightning
{
    std::int32_t subtype = 0;
    int count = 0;
    std::uint32_t wideAddress = 0;
    std::uint32_t thinAddress = 0;
    std::uint32_t thunderAddress = 0; // 0: no particle.
};

Core::Expected<void, std::string> ThrowTheHandLightning(Kernel::ActorState& actor, Kernel::ActorState& target,
                                                        std::size_t slot, const Actors::CharacterStepContext& context,
                                                        const HandLightning& cast, const glm::vec3& localLight)
{
    constexpr float WideWidth = 50.0f; // 0x42480000
    constexpr float ThinWidth = 10.0f; // 0x41200000
    for (int bolt = 0; bolt < cast.count; ++bolt)
    {
        const std::size_t bone = actor.hands[bolt < cast.count / 2 ? 0 : 1].bone;
        const glm::vec3 point = BonePoint(actor, bone, glm::vec3(0.0f), context);
        const glm::vec3 angles = RandomTurn(context.random);
        if (auto made = CreateTheJoint(target, context, cast.wideAddress, 0x614, cast.subtype, point, target.position,
                                       angles, WideWidth);
            !made.HasValue())
            return made;
        if (auto made = CreateTheJoint(target, context, cast.thinAddress, 0x614, cast.subtype, point, target.position,
                                       angles, ThinWidth);
            !made.HasValue())
            return made;
        if (cast.thunderAddress == 0)
            continue;
        if (auto particle =
                CreateTailParticle(actor, slot, context, TailThunderParticle, point, localLight, cast.thunderAddress);
            !particle.HasValue())
            return particle;
    }
    return {};
}

// 0x4f8e85, 0x4f8f5b; no rand() of its own.
Core::Expected<void, std::string> CastTheHandLightning(Kernel::ActorState& actor, Kernel::ActorState& target,
                                                       std::size_t slot, const Actors::CharacterStepContext& context,
                                                       const glm::vec3& localLight, std::uint32_t wideAddress)
{
    constexpr glm::vec3 Offset20A(0.0f);
    constexpr glm::vec3 OtherOffset(0.0f, -130.0f, 0.0f); // 0xc3020000
    constexpr float Tilt = -60.0f;                        // 0xc2700000
    constexpr float WideWidth = 50.0f;
    constexpr float ThinWidth = 10.0f;
    constexpr std::uint32_t ThinOffset = 0x23;    // 0x4f8f07 → 0x4f8f2a, 0x4f8fef → 0x4f9012
    constexpr std::uint32_t ThunderOffset = 0x45; // → 0x4f8f4c, → 0x4f9034
    const Tables::ModelSlot model{static_cast<std::uint16_t>(actor.type)};
    const glm::vec3& offset = model == Tables::PlayerSkeletonModel ? Offset20A : OtherOffset;
    const glm::vec3 point = BonePoint(actor, actor.hands[0].bone, offset, context);
    const glm::vec3 angles{Tilt, 0.0f, actor.angles.z};
    if (auto made = CreateTheJoint(target, context, wideAddress, 0x614, 0, point, target.position, angles, WideWidth);
        !made.HasValue())
        return made;
    if (auto made = CreateTheJoint(target, context, wideAddress + ThinOffset, 0x614, 0, point, target.position, angles,
                                   ThinWidth);
        !made.HasValue())
        return made;
    return CreateTailParticle(actor, slot, context, TailThunderParticle, point, localLight,
                              wideAddress + ThunderOffset);
}

// 0x4f79db..0x4f7aae: the point also stays in +0x17c..+0x184.
Core::Expected<void, std::string> LaunchTheFiveStabs(Kernel::ActorState& actor,
                                                     const Actors::CharacterStepContext& context)
{
    constexpr int Iterations = 5;
    constexpr int OffsetSpan = 1001;
    constexpr int OffsetCenter = 500;
    constexpr double Rise = 500.0, Tilt = 45.0; // 0x6b8a98, 0x6b8848
    constexpr std::int16_t StabEffect = 0x106;
    for (int iteration = 0; iteration < Iterations; ++iteration)
    {
        const glm::vec3 angles{static_cast<float>(static_cast<double>(actor.angles.x) + Tilt), actor.angles.y,
                               actor.angles.z};
        const auto dx = static_cast<std::int32_t>(context.random.Next() % OffsetSpan) - OffsetCenter;
        const auto dy = static_cast<std::int32_t>(context.random.Next() % OffsetSpan) - OffsetCenter;
        actor.trailOrigin = {
            static_cast<float>(static_cast<double>(dx) + static_cast<double>(actor.position.x)),
            static_cast<float>(static_cast<double>(dy) + static_cast<double>(actor.position.y)),
            static_cast<float>(static_cast<double>(actor.position.z) + Rise),
        };
        if (auto made =
                CreateTheBlastEffect(StabEffect, 1, actor.trailOrigin, angles, TrailAttackLight, &actor, context);
            !made.HasValue())
            return made;
    }
    return {};
}

// 0x439bd0(c, +0x381, 13), Kalima skill 1: the turn's rand() % 360 goes through fild and is stored as float, each 72
// through fadd and fstp; the point is rotated with 0x5fc8f0 and 0x5fcbd0 and added to c's position per axis on the x87.
Core::Expected<void, std::string> ThrowTheFireRing(const Kernel::ActorState& actor, std::size_t slot,
                                                   const Actors::CharacterStepContext& context)
{
    constexpr int Fires = 5;
    constexpr double FireTurn = 72.0; // 0x6b8ba0
    constexpr glm::vec3 FireReach{0.0f, 300.0f, 0.0f};
    constexpr std::int32_t FireSubtype = 8;
    constexpr std::uint16_t FireKey = 0;
    constexpr Audio::SoundId BurstSound{0x1e0};
    constexpr int FullTurn = Math::FullTurn;
    glm::vec3 turn{0.0f, 0.0f, static_cast<float>(context.random.Next() % FullTurn)};
    for (int fire = 0; fire < Fires; ++fire)
    {
        turn.z = static_cast<float>(static_cast<double>(turn.z) + FireTurn);
        const glm::vec3 reach = Math::OriginalVectorRotate(FireReach, Math::OriginalAngleMatrix(turn));
        glm::vec3 point{};
        for (int axis = 0; axis < 3; ++axis)
            point[axis] =
                static_cast<float>(static_cast<double>(reach[axis]) + static_cast<double>(actor.position[axis]));
        if (auto created = CreateWizard(0x439ca6,
                                        Effects::WizardArguments(Effects::FireEffect, point, actor.angles, MeteorLight,
                                                                 FireSubtype, nullptr, FireKey),
                                        actor, slot, context);
            !created.HasValue())
            return created;
    }
    RequestTheSound(context, BurstSound);
    return {};
}

// 0x439b20(c, +0x381, 13, 200.0f), Kalima skill 0x37: z + 200 by fadd of the float and its fstp; the rings (0x439ba5)
// draw no rand() before their creation's own (its joints 0x618/0xa and /0xb).
Core::Expected<void, std::string> RaiseTheRings(Kernel::ActorState& actor, std::size_t slot,
                                                const Actors::CharacterStepContext& context)
{
    constexpr float Hover = 200.0f;    // the fourth argument of 0x439b20
    constexpr float RingTurn = 120.0f; // 0x6b86c8
    constexpr int Rings = 3;
    constexpr std::int32_t RingSubtype = 1;
    constexpr Audio::SoundId RingSound{0x1df};
    const glm::vec3 point{actor.position.x, actor.position.y,
                          static_cast<float>(static_cast<double>(actor.position.z) + static_cast<double>(Hover))};
    for (int ring = 0; ring < Rings; ++ring)
    {
        const glm::vec3 angles{0.0f, 0.0f,
                               static_cast<float>(static_cast<double>(ring) * static_cast<double>(RingTurn))};
        if (auto created = Effects::CreateHighModelEffect({.type = Effects::RingEffect,
                                                           .position = point,
                                                           .angles = angles,
                                                           .light = glm::vec3(0.0f),
                                                           .subtype = RingSubtype,
                                                           .owner = &actor},
                                                          Effects::HighContextOf(context));
            !created.HasValue())
            return Core::Unexpected(std::format("{} (0x439ba5, el lugar {})", created.Error(), slot));
    }
    RequestTheSound(context, RingSound);
    return {};
}

// 0x43aa46..0x43ab01 and its copies at 0x43b47c and 0x43b7e7: the switch on the skill read (byte tables at 0x43b9a0,
// 0x43ba84 and 0x43bb68), all with +0x381 from 13 (JL or JC, the byte unsigned).
Core::Expected<void, std::string> StepTheKalimaSkill(Kernel::ActorState& actor, std::uint8_t skill, std::size_t slot,
                                                     const Actors::CharacterStepContext& context)
{
    constexpr std::uint8_t BurstSkill = Tables::PoisonSkill;
    constexpr std::uint8_t RingSkill = Tables::FireSlashSkill;
    constexpr std::uint8_t ShieldSkill = 0xc8;
    constexpr std::uint8_t WardSkill = 0xc9;
    constexpr std::uint8_t GuardSkill = 0xca;
    constexpr std::uint32_t WardFlag = 0x100;
    constexpr std::uint32_t GuardFlag = 0x8;
    constexpr Audio::SoundId GuardSound{0x1e1};
    constexpr Audio::SoundId BurstSound{0x1e0};
    constexpr Audio::SoundId RingSound{0x1df};
    if (actor.byte381 >= ThirteenthStep && !HasFreeModelEffect(context) &&
        (skill == BurstSkill || skill == RingSkill || skill == ShieldSkill))
    {
        if (skill == BurstSkill)
        {
            static_cast<void>(context.random.Next());
            RequestTheSound(context, BurstSound);
        }
        else if (skill == RingSkill)
        {
            RequestTheSound(context, RingSound);
        }
        return {};
    }
    if (actor.byte381 < ThirteenthStep)
        return {};
    switch (skill)
    {
    case BurstSkill:
        return ThrowTheFireRing(actor, slot, context);
    case RingSkill:
        return RaiseTheRings(actor, slot, context);
    case ShieldSkill:
    {
        // 0x439cd0(c, +0x381, 13), without sound.
        if (auto inner = CreateWizard(0x439d09,
                                      Effects::WizardArguments(Effects::InnerCircleEffect, actor.position, actor.angles,
                                                               actor.light, 3, &actor),
                                      actor, slot, context);
            !inner.HasValue())
            return inner;
        return CreateWizard(
            0x439d24,
            Effects::WizardArguments(Effects::OuterCircleEffect, actor.position, actor.angles, actor.light, 4), actor,
            slot, context);
    }
    case WardSkill:
    case GuardSkill:
        // 0x43aabf..0x43aaf7
        actor.flags78 |= skill == WardSkill ? WardFlag : GuardFlag;
        actor.byte381 = FifteenthStep;
        RequestTheSound(context, GuardSound);
        return {};
    default:
        return {};
    }
}

// 0x53fe70 on the target or the hero ([0x743a170]), z + 0x6b87ac.
Core::Expected<void, std::string> RingTheKalimaTarget(const Kernel::ActorState& actor, std::uint32_t caseAddress,
                                                      std::size_t slot, const Actors::CharacterStepContext& context)
{
    constexpr std::int32_t RingParticle = 0x600;
    constexpr std::int32_t RingBurstSubtype = 1;
    constexpr double RingHeight = 150.0; // 0x6b87ac
    const std::uint32_t address = caseAddress == 0x43a7fe ? 0x43a861 : 0x43abd9;
    if (context.particles == nullptr)
        return Core::Unexpected(std::format("{:#x}: falta el pool de partículas para 0x600/1", address));
    const auto target = std::bit_cast<std::int16_t>(actor.attackTarget);
    const auto actors = context.world.Actors();
    const Kernel::ActorState& ringed =
        target >= 0 && target < PoolSlots ? actors[static_cast<std::size_t>(target)] : context.world.Hero();
    const glm::vec3 position{ringed.position.x, ringed.position.y,
                             static_cast<float>(static_cast<double>(ringed.position.z) + RingHeight)};
    const auto created = context.particles->CreateChecked(
        {RingParticle, position, actor.angles, glm::vec3(1.0f), RingBurstSubtype, 1.0f}, context.worldClock,
        context.random);
    if (!created.HasValue())
    {
        return Core::Unexpected(std::format("{:#x}: la partícula 0x600/1 del lugar {} falla con error {}", address,
                                            slot, static_cast<unsigned>(created.Error())));
    }
    return {};
}

Core::Expected<void, std::string> StepTheKalimaSkillCase(Kernel::ActorState& actor, std::uint32_t caseAddress,
                                                         std::size_t slot, const Actors::CharacterStepContext& context)
{
    const std::uint8_t action = actor.animation.action;
    const std::uint8_t skill = ReadTheSkill(actor, context.random);
    if (auto stepped = StepTheKalimaSkill(actor, skill, slot, context); !stepped.HasValue())
        return Core::Unexpected(stepped.Error());
    // 0x43ab04..0x43ab6b: +0x381 is read after the switch. The 0x615 drops lightning on c
    // (Effects/KalimaMonsterEffects); with the table full, there is none.
    if (caseAddress == 0x43a872 && action == SecondAttack && actor.byte381 == FourteenthStep)
    {
        static_cast<void>(CreateKalimaEarthquake(actor, 1, context));
        if (auto created = Effects::CreateHighModelEffect({.type = Effects::ThunderEffect,
                                                           .position = actor.position,
                                                           .angles = actor.angles,
                                                           .light = actor.light,
                                                           .owner = &actor,
                                                           .byte88 = 1},
                                                          Effects::HighContextOf(context));
            !created.HasValue())
            return Core::Unexpected(std::format("0x43ab5f: {}", created.Error()));
        actor.byte381 = FifteenthStep;
        return {};
    }
    // 0x43b538..0x43b5d4
    if (caseAddress == 0x43b279 && action == FirstAttack)
    {
        constexpr std::uint8_t QuakeStep = 7;
        if (actor.byte381 == QuakeStep)
        {
            static_cast<void>(CreateKalimaEarthquake(actor, 0, context));
            return {};
        }
        if (actor.byte381 >= ThirteenthStep)
        {
            // 0x43b5ac, 0x43b5cc
            if (auto made = CreateOnTheActor(0xf6, 0, actor, &actor, context); !made.HasValue())
                return Core::Unexpected(made.Error());
            if (auto made = CreateOnTheActor(Effects::FlameJetEffect, 1, actor, &actor, context); !made.HasValue())
                return Core::Unexpected(made.Error());
            actor.byte381 = FifteenthStep;
        }
    }
    return {};
}

// 0x43b172..0x43b1fd: rand() % 200 − 100 added (fild and fadd) to the hero's x and y ([0x743a170]).
Core::Expected<void, std::string> RainTheKalimaFires(const Kernel::ActorState& actor, std::size_t slot,
                                                     const Actors::CharacterStepContext& context)
{
    constexpr int Fires = 3;
    constexpr int Spread = 200;
    constexpr int Centre = 100;
    constexpr std::int32_t FireSubtype = 7;
    constexpr std::uint16_t FireKey = 0;
    for (int fire = 0; fire < Fires; ++fire)
    {
        const auto around = [&context](float axis)
        {
            const int offset = context.random.Next() % Spread - Centre;
            return static_cast<float>(static_cast<double>(offset) + static_cast<double>(axis));
        };
        const Kernel::ActorState& hero = context.world.Hero();
        glm::vec3 point{};
        point.x = around(hero.position.x);
        point.y = around(hero.position.y);
        point.z = hero.position.z;
        if (auto created = CreateWizard(0x43b1f4,
                                        Effects::WizardArguments(Effects::FireEffect, point, actor.angles, MeteorLight,
                                                                 FireSubtype, nullptr, FireKey),
                                        actor, slot, context);
            !created.HasValue())
            return Core::Unexpected(created.Error());
    }
    return {};
}

// 0x43b045..0x43b156 (joints at 0x43b0ed, 0x43b11c, 0x43b14e): each turned z is stored before the next. No
// rand(); with the pool full, nothing.
Core::Expected<void, std::string> BoltTheKalimaTarget(const Kernel::ActorState& actor, std::int16_t target,
                                                      const Actors::CharacterStepContext& context)
{
    constexpr std::size_t BoltBone = 60;
    constexpr std::int32_t BoltJoint = 0x610, BoltSubtype = 6, BoltKey = 0x32;
    constexpr float BoltWidth = 30.0f;                       // 0x41f00000
    constexpr std::array<double, 3> Turns{0.0, -30.0, 15.0}; // 0x6b8858, 0x6b87bc
    constexpr std::array<std::uint32_t, 3> Sites{0x43b0ed, 0x43b11c, 0x43b14e};
    const glm::vec3 from = BonePoint(actor, BoltBone, glm::vec3(0.0f), context);
    Kernel::ActorState& victim = context.world.Actors()[static_cast<std::size_t>(target)];
    glm::vec3 angles = actor.angles;
    for (std::size_t bolt = 0; bolt < Sites.size(); ++bolt)
    {
        if (bolt > 0)
            angles.z = static_cast<float>(static_cast<double>(angles.z) + Turns[bolt]);
        if (auto made = CreateTheJoint(victim, context, Sites[bolt], BoltJoint, BoltSubtype, from, victim.position,
                                       angles, BoltWidth, BoltKey);
            !made.HasValue())
            return Core::Unexpected(made.Error());
    }
    return {};
}

Core::Expected<void, std::string> RainOrBoltOnTheKalimaTarget(Kernel::ActorState& actor, std::size_t slot,
                                                              const Actors::CharacterStepContext& context)
{
    constexpr std::uint8_t BurstSkill = Tables::PoisonSkill;
    const std::uint8_t skill = ReadTheSkill(actor, context.random);
    if (actor.byte381 != FourteenthStep)
        return {};
    if (skill == BurstSkill)
        return RainTheKalimaFires(actor, slot, context);
    const auto target = std::bit_cast<std::int16_t>(actor.attackTarget);
    if (skill == KindSkill && target >= 0 && target < PoolSlots)
        return BoltTheKalimaTarget(actor, target, context);
    return {};
}

// 0x43a7a0(c, target, c, target, model), with the +0x3a4 target in [0, 400) or 0 (0x4f5bdc..0x4f5c08). All its cases
// return 1.
Core::Expected<Helped, std::string> StepKalima(Kernel::ActorState& actor, const KindCase& found, std::size_t slot,
                                               const Actors::CharacterStepContext& context)
{
    const std::uint8_t action = actor.animation.action;
    switch (found.address)
    {
    case 0x43a7fe:
    case 0x43ab7a:
        if (actor.byte381 == FourteenthStep)
        {
            if (auto ringed = RingTheKalimaTarget(actor, found.address, slot, context); !ringed.HasValue())
                return Core::Unexpected(ringed.Error());
        }
        return Helped::Exit;
    case 0x43a872:
    case 0x43b279:
    case 0x43b5e4:
        if (auto stepped = StepTheKalimaSkillCase(actor, found.address, slot, context); !stepped.HasValue())
            return Core::Unexpected(stepped.Error());
        return Helped::Exit;
    case 0x43abea:
        // 0x43ac07..0x43ac29: the seamanFX on c (Effects/KalimaMonsterEffects; its creation overwrites the light). With
        // the table full, nothing.
        if (action == SecondAttack && actor.byte381 == FourteenthStep)
        {
            if (auto created = Effects::CreateHighModelEffect({.type = Effects::SeamanEffect,
                                                               .position = actor.position,
                                                               .angles = actor.angles,
                                                               .light = actor.light},
                                                              Effects::HighContextOf(context));
                !created.HasValue())
                return Core::Unexpected(std::format("0x43ac29: {}", created.Error()));
        }
        return Helped::Exit;
    case 0x43ac3a:
        if (ReadTheSkill(actor, context.random) == KindSkill && actor.byte381 == FourteenthStep)
            static_cast<void>(CreateKalimaEarthquake(actor, 1, context));
        return Helped::Exit;
    case 0x43ae56:
        if (auto struck = RainOrBoltOnTheKalimaTarget(actor, slot, context); !struck.HasValue())
            return Core::Unexpected(struck.Error());
        return Helped::Exit;
    case 0x43b208:
        if (action == FirstAttack && actor.byte381 >= ThirteenthStep)
        {
            // 0x43b241, 0x43b25e
            if (auto made = CreateOnTheActor(0xf6, 5, actor, &actor, context); !made.HasValue())
                return Core::Unexpected(made.Error());
            if (auto made = CreateOnTheActor(Effects::FlameJetEffect, 2, actor, &actor, context); !made.HasValue())
                return Core::Unexpected(made.Error());
            actor.byte381 = FifteenthStep;
        }
        return Helped::Exit;
    default:
        return Core::Unexpected(std::format("{:#x}: un caso de 0x43a7a0 sin rama", found.address));
    }
}

// 0x42dcf0 on map 30 (the 0x120 at 0x42dd23, the 0x68 at 0x42dd56). Exits with AL at 1 even with the table full.
Core::Expected<Helped, std::string> StepTheSiege(const Kernel::ActorState& actor, const KindCase& found,
                                                 const Actors::CharacterStepContext& context)
{
    constexpr std::int16_t PulseEffect = 0x61c, SpearmanEffect = 0x19f;
    const bool pulse = found.address == 0x42dd23;
    if (!pulse && actor.byte381 != FifthStep)
        return Helped::Exit;
    Kernel::ModelEffectArguments arguments{.type = pulse ? PulseEffect : SpearmanEffect,
                                           .position = actor.position,
                                           .angles = actor.angles,
                                           .light = actor.light};
    if (!pulse)
    {
        // 0x42dd6e..0x42dd92: z + 500 (0x6b8a98) on the x87 and its FSTP, before the creation.
        constexpr double SpearmanLift = 500.0;
        arguments.position.z = static_cast<float>(static_cast<double>(arguments.position.z) + SpearmanLift);
    }
    if (auto created = Effects::CreateHighModelEffect(arguments, Effects::HighContextOf(context)); !created.HasValue())
        return Core::Unexpected(created.Error());
    return Helped::Exit;
}

// 0x429110 on maps 33 and 54.
Core::Expected<Helped, std::string> StepTheDoppelganger(const Kernel::ActorState& actor, const KindCase& found,
                                                        std::size_t slot, const Actors::CharacterStepContext& context)
{
    const std::uint8_t action = actor.animation.action;
    if (actor.byte381 != TenthStep)
        return Helped::Exit;
    switch (found.address)
    {
    case 0x42914b:
        // 0x429152..0x4291a6: the five small twisters (0xcf/3 to /7).
        if (action == FirstAttack)
        {
            constexpr int Twisters = 5;
            constexpr std::int32_t FirstTwister = 3;
            for (int twister = 0; twister < Twisters; ++twister)
            {
                if (auto created =
                        CreateWizard(0x42919a,
                                     Effects::WizardArguments(Effects::StormEffect, actor.position, actor.angles,
                                                              glm::vec3(1.0f), FirstTwister + twister),
                                     actor, slot, context);
                    !created.HasValue())
                    return Core::Unexpected(created.Error());
            }
        }
        return Helped::Exit;
    default:
        // 0x4291ce..0x429202 (the 0x134) and 0x429226..0x42925a (the 0x130).
        if (action == SecondAttack)
        {
            constexpr std::int16_t FlashEffect = 0x141, PulseEffect = 0x61c;
            const bool flash = found.address == 0x4291b1;
            const Kernel::ModelEffectArguments arguments{.type = flash ? FlashEffect : PulseEffect,
                                                         .position = actor.position,
                                                         .angles = actor.angles,
                                                         .light = glm::vec3(1.0f),
                                                         .subtype = flash ? 0 : 1};
            if (auto created = Effects::CreateHighModelEffect(arguments, Effects::HighContextOf(context));
                !created.HasValue())
                return Core::Unexpected(std::format("{} (lugar {})", created.Error(), slot));
        }
        return Helped::Exit;
    }
}

Core::Expected<void, std::string> ScatterTheBurst(const Kernel::ActorState& actor, std::size_t slot,
                                                  const Actors::CharacterStepContext& context);

// 0x43257a and 0x42fd76 share the arguments and exit even if the pool is full.
Core::Expected<Helped, std::string> LaunchTheCrywolfArrow(Kernel::ActorState& actor,
                                                          const Actors::CharacterStepContext& context)
{
    constexpr std::int16_t CelestialArrow = 0xf8;
    constexpr std::int32_t CelestialSubtype = 1;
    const auto created = Effects::CreateTheArrowEffect({.type = CelestialArrow,
                                                        .position = actor.position,
                                                        .angles = actor.angles,
                                                        .light = actor.light,
                                                        .subtype = CelestialSubtype,
                                                        .owner = &actor,
                                                        .key = static_cast<std::uint16_t>(actor.word8a)},
                                                       context.world, context.random, &actor.angles);
    if (!created.HasValue())
        return Core::Unexpected(created.Error());
    return Helped::Exit;
}

// 0x4329a4..0x4329ea, 0x4f6749..0x4f678f: the z is i · 20 plus the actor's (FILD, FMUL and FADD).
Core::Expected<void, std::string> LaunchTheRadialVolley(const Kernel::ActorState& actor,
                                                        const Actors::CharacterStepContext& context)
{
    constexpr std::int16_t ShardEffect = 0xc1a;
    constexpr int Shards = 18;
    constexpr double DegreesPerShard = 20.0; // 0x6b86d0
    glm::vec3 angles = actor.angles;
    for (int shard = 0; shard < Shards; ++shard)
    {
        angles.z =
            static_cast<float>(static_cast<double>(shard) * DegreesPerShard + static_cast<double>(actor.angles.z));
        const Kernel::ModelEffectArguments arguments{
            .type = ShardEffect, .position = actor.position, .angles = angles, .light = actor.light};
        if (auto created = Effects::CreateHighModelEffect(arguments, Effects::HighContextOf(context));
            !created.HasValue())
            return Core::Unexpected(created.Error());
    }
    return {};
}

Core::Expected<Helped, std::string> LaunchTheCrywolfShot(Kernel::ActorState& actor, std::int16_t type,
                                                         const Actors::CharacterStepContext& context)
{
    const auto created = Effects::CreateTheArrowEffect({.type = type,
                                                        .position = actor.position,
                                                        .angles = actor.angles,
                                                        .light = actor.light,
                                                        .subtype = 1,
                                                        .owner = &actor,
                                                        .key = static_cast<std::uint16_t>(actor.word8a)},
                                                       context.world, context.random);
    if (!created.HasValue())
        return Core::Unexpected(created.Error());
    return Helped::Exit;
}

Core::Expected<Helped, std::string> FlameTheCrywolfHands(Kernel::ActorState& actor, std::size_t slot,
                                                         const Actors::CharacterStepContext& context)
{
    // 0x432a12..0x432a79: six times, 0x4ec110 with the hand bone (+0x2bd, the right one for the first three) and
    // the offset at [EBP − 0x30], which nothing writes, and rand() % 360; nobody reads the point.
    constexpr int Turns = 6;
    for (int turn = 0; turn < Turns; ++turn)
        static_cast<void>(context.random.Next());
    // 0x432a7b..0x432a8a
    if (actor.byte381 == FirstStep)
        RequestTheSound(context, RoarSound);
    // 0x432a92..0x432b21: two flames 0x5d9/0 at each hand, each after a rand() % 360 whose angle nobody reads. Without
    // an offset (Q-C1050), they burn at the hand's bone.
    constexpr std::size_t FlamesPerHand = 2;
    for (std::size_t flame = 0; flame < FlamesPerHand * 2; ++flame)
    {
        const std::size_t bone = actor.hands[flame / FlamesPerHand].bone;
        const glm::vec3 point = BonePoint(actor, bone, glm::vec3(0.0f), context);
        static_cast<void>(context.random.Next());
        if (auto lit = CreateTailParticle(actor, slot, context, Particles::FireParticle, point, actor.light, 0x432b15);
            !lit.HasValue())
            return Core::Unexpected(lit.Error());
    }
    return Helped::Continue;
}

// 0x4324c0 in Crywolf (map 34), by type. Except for the effects of those that hit at 14 and 15, it returns 0.
Core::Expected<Helped, std::string> StepCrywolf(Kernel::ActorState& actor, const KindCase& found, std::size_t slot,
                                                const Actors::CharacterStepContext& context)
{
    switch (found.address)
    {
    case 0x4324fb:
        if (actor.byte381 == FourteenthStep)
            return LaunchTheCrywolfShot(actor, 0xe1, context);
        return Helped::Continue;
    case 0x432543:
        if (actor.byte381 == FourteenthStep)
            return LaunchTheCrywolfArrow(actor, context);
        return Helped::Continue;
    case 0x43258b:
    {
        // 0x51fff0(c + 0x10, 0): the stones (0x51fe10, two rand() per 0x5c5) and eight 0xc8 or 0xc9.
        if (actor.byte381 == FirstStep)
        {
            if (auto burst = ScatterTheBurst(actor, slot, context); !burst.HasValue())
                return Core::Unexpected(burst.Error());
            return Helped::Continue;
        }
        // 0x4325a6..0x4329db
        constexpr std::uint16_t StoneKind = 0x3b;
        if (actor.byte381 == FourteenthStep && actor.word376 == StoneKind &&
            ReadTheSkill(actor, context.random) == CaseSkill)
        {
            if (auto volley = LaunchTheRadialVolley(actor, context); !volley.HasValue())
                return Core::Unexpected(volley.Error());
        }
        return Helped::Continue;
    }
    case 0x432a0c:
        return FlameTheCrywolfHands(actor, slot, context);
    default:
        // 0x432b30..0x432b63: the attempt exits with AL 1, even if 0x518cf0 finds the pool full.
        if (actor.byte381 == FifteenthStep)
            return LaunchTheCrywolfShot(actor, 0xed, context);
        return Helped::Continue;
    }
}

// 0x4f5ba3..0x4f5c78: the six helpers, each on its own (mutually exclusive) maps; the one that returns 1 exits.
Core::Expected<Helped, std::string> StepTheMapHelpers(Kernel::ActorState& actor, std::size_t slot,
                                                      const Actors::CharacterStepContext& context)
{
    const Maps::MapId map = context.world.CurrentMap();
    // 0x4f5ba3..0x4f5c0f: 0x43a7a0
    if ((map >= Maps::FirstKalimaMap && map <= Maps::LastKalimaMap) || map == Maps::SeventhKalimaMap)
    {
        if (const KindCase* found = CaseOf(KalimaCases, actor.word376))
            return StepKalima(actor, *found, slot, context);
    }
    // 0x4436f0 (0x4f5c22): map 31 (0x43ff10).
    if (map == Maps::LandOfTrialsMap && std::ranges::find(TrialsQuietKinds, actor.word376) != TrialsQuietKinds.end())
        return Helped::Exit;
    // 0x42dcf0 (0x4f5c35): map 30.
    if (map == Maps::CastleSiegeMap)
    {
        if (const KindCase* found = CaseOf(SiegeCases, actor.word376))
            return StepTheSiege(actor, *found, context);
    }
    // 0x429110 (0x4f5c48): maps 33 and 54 (0x425070).
    if (map == Maps::AidaMap || map == Maps::CharacterSelectMap)
    {
        if (const KindCase* found = CaseOf(DoppelgangerCases, actor.word376))
            return StepTheDoppelganger(actor, *found, slot, context);
    }
    // 0x42fce0 (0x4f5c5b): map 35 (0x42ee20), type 0x1ad (0x42fd43) or 0x1b2 (0x42fd04) at 14; otherwise AL at 0
    // (0x42fd82).
    if (map == Maps::SecondCrywolfMap && actor.byte381 == FourteenthStep)
    {
        if (const KindCase* found = CaseOf(FortressCases, actor.type))
        {
            if (found->address == 0x42fd04)
            {
                // 0x42fd04..0x42fd37: the same eleven arguments as the E1/1 of 0x43252d; no CRT of its own.
                const auto created = Effects::CreateTheArrowEffect({.type = 0xe1,
                                                                    .position = actor.position,
                                                                    .angles = actor.angles,
                                                                    .light = actor.light,
                                                                    .subtype = 1,
                                                                    .owner = &actor,
                                                                    .key = static_cast<std::uint16_t>(actor.word8a)},
                                                                   context.world, context.random);
                if (!created.HasValue())
                    return Core::Unexpected(created.Error());
                return Helped::Exit;
            }
            return LaunchTheCrywolfArrow(actor, context);
        }
    }
    // 0x4324c0 (0x4f5c6e): map 34 (0x4303c0).
    if (map == Maps::CrywolfMap)
    {
        if (const KindCase* found = CaseOf(CrywolfCases, actor.type))
            return StepCrywolf(actor, *found, slot, context);
    }
    return Helped::Continue;
}

// 0x4f6f53..0x4f6fc5 (and 0x4f70ee, 0x4f78be, 0x4f8063): rand() & 0x3ff is signed (0x800003ff); each axis goes through
// fild, fadd and fsub on the x87. The case requests the 0x42 sound that follows.
Core::Expected<void, std::string> ScatterTheFire(std::uint32_t address, const Kernel::ActorState& actor,
                                                 std::size_t slot, const Actors::CharacterStepContext& context)
{
    constexpr int Spread = 0x3ff;
    constexpr double Centre = 512.0; // 0x6ba16c
    const auto around = [&context](float axis)
    {
        const int offset = static_cast<int>(context.random.Next() & Spread);
        return static_cast<float>((static_cast<double>(offset) + static_cast<double>(axis)) - Centre);
    };
    glm::vec3 point{};
    point.x = around(actor.position.x);
    point.y = around(actor.position.y);
    point.z = actor.position.z;
    return CreateWizard(address, Effects::WizardArguments(Effects::FireEffect, point, actor.angles, actor.light, 0),
                        actor, slot, context);
}

// 0x4f6e51..0x4f6f40: each turned angle goes through fld, fsub or fadd and fstp.
Core::Expected<void, std::string> SpreadTheFires(const Kernel::ActorState& actor, std::size_t slot,
                                                 const Actors::CharacterStepContext& context)
{
    constexpr std::size_t FireBone = 11;
    constexpr std::int32_t FallingSubtype = 2;
    constexpr double Tilt = 20.0;  // 0x6b86d0
    constexpr double Steep = 30.0; // 0x6b8858
    const auto shifted = [](float axis, double by) { return static_cast<float>(static_cast<double>(axis) + by); };
    const glm::vec3 point = BonePoint(actor, FireBone, glm::vec3(0.0f), context);
    const glm::vec3& angles = actor.angles;
    const std::array<std::pair<std::uint32_t, glm::vec3>, 3> fires{
        std::pair{0x4f6ec5u, glm::vec3(shifted(angles.x, -Tilt), angles.y, shifted(angles.z, -Steep))},
        std::pair{0x4f6efeu, glm::vec3(shifted(angles.x, -Steep), angles.y, angles.z)},
        std::pair{0x4f6f40u, glm::vec3(shifted(angles.x, -Tilt), angles.y, shifted(angles.z, Steep))}};
    for (const auto& [address, turned] : fires)
    {
        if (auto created = CreateWizard(
                address, Effects::WizardArguments(Effects::FireEffect, point, turned, actor.light, FallingSubtype),
                actor, slot, context);
            !created.HasValue())
            return created;
    }
    return {};
}

// 0x51fff0: eight bursts around the monster, each with two stone attempts.
Core::Expected<void, std::string> ScatterTheBurst(const Kernel::ActorState& actor, std::size_t slot,
                                                  const Actors::CharacterStepContext& context)
{
    const auto burst = Effects::ScatterCombatBurstAt(actor.position, context);
    if (!burst.HasValue())
        return Core::Unexpected(std::format("{} (lugar {})", burst.Error(), slot));
    return {};
}

// 0x4f715a..0x4f721e (+0x376 0x2d): the offset's FILD is exact; the light (1, 1, 1) comes from 0x4f5bbb. With the pool
// full the particles draw no rand() but the offset ones still do.
Core::Expected<void, std::string> DripTheBlood(const Kernel::ActorState& actor, std::size_t slot,
                                               const Actors::CharacterStepContext& context)
{
    constexpr int Drips = 4;
    constexpr std::size_t DripBone = 2;
    constexpr int Spread = 31;
    constexpr int Center = 16;
    const auto offset = [&context]
    { return static_cast<float>(static_cast<std::int32_t>(context.random.Next() & Spread) - Center); };
    for (int drip = 0; drip < Drips; ++drip)
    {
        const float x = offset();
        const float y = offset();
        const float z = offset();
        const glm::vec3 point = BonePoint(actor, DripBone, glm::vec3(x, y, z), context);
        for (const auto& [type, address] :
             {std::pair{Particles::DropParticle, 0x4f71ed}, std::pair{Particles::BloodParticle, 0x4f7209}})
        {
            if (context.particles == nullptr)
            {
                return Core::Unexpected(std::format("{:#x}: falta el pool de partículas de la gota {:#x} del lugar {}",
                                                    address, type, slot));
            }
            const auto created = context.particles->CreateChecked({type, point, actor.angles, glm::vec3(1.0f), 0, 1.0f},
                                                                  context.worldClock, context.random, 0);
            if (!created.HasValue())
            {
                return Core::Unexpected(std::format("{:#x}: la gota {:#x}/0 del lugar {} falla con error {}", address,
                                                    type, slot, static_cast<unsigned>(created.Error())));
            }
        }
    }
    return {};
}

// 0x4f5c7e..0x4f80dd: the switch on +0x376. All go on to the tail (0x4f80e0) except those that cut.
Core::Expected<void, std::string> StepTheKindCase(Kernel::ActorState& actor, const KindCase& found, std::size_t slot,
                                                  const Actors::CharacterStepContext& context, glm::vec3& localLight)
{
    const std::uint8_t step = actor.byte381;
    const std::uint8_t action = actor.animation.action;
    switch (found.address)
    {
    case 0x4f5cb6:
    {
        // 0x4f5cb6..0x4f5d1e: the target is +0x3a4 (MOVSX, alive or not). The original does not bound the index:
        // outside [0, 400) it reads past the table, and MuRet cuts.
        if (step != FifthStep || actor.attackTarget == 0xffff)
            return {};
        const auto target = std::bit_cast<std::int16_t>(actor.attackTarget);
        if (target < 0 || target >= PoolSlots)
            return Core::Unexpected(
                std::format("0x4f5cd4: el blanco {} del lugar {} está fuera de la tabla de personajes", target, slot));
        const Kernel::ActorState& victim = context.world.Actors()[static_cast<std::size_t>(target)];
        constexpr int FallingStars = 20;
        constexpr std::int16_t FallingStar = 0x625;
        for (int star = 0; star < FallingStars; ++star)
        {
            if (auto created = Effects::CreateHighModelEffect(
                    {.type = FallingStar, .position = victim.position, .angles = victim.angles, .light = localLight},
                    Effects::HighContextOf(context));
                !created.HasValue())
                return Core::Unexpected("0x4f5d13: " + created.Error());
        }
        return {};
    }
    case 0x4f5d23:
    {
        constexpr std::uint16_t RockKind = 0x3f;
        if (actor.word376 != RockKind)
        {
            // 0x4f6121 (the 0x3d); 0x4f6145
            if (step == FirstStep)
                return CreateOnTheActor(0xf6, 0, actor, nullptr, context);
            return {};
        }
        if (step == FirstStep)
        {
            if (auto burst = ScatterTheBurst(actor, slot, context); !burst.HasValue())
                return burst;
            // 0x4f5d5a
            if (auto made = CreateOnTheActor(0xf6, 0, actor, nullptr, context); !made.HasValue())
                return made;
        }
        if (ReadTheSkill(actor, context.random) != CaseSkill)
            return {};
        // 0x4f6030..0x4f609d (0x6b87b0); the eighteen 0xc1a at 0x4f60a5.
        constexpr int Spread = 800;
        constexpr double Center = 400.0;
        const auto dx = static_cast<double>(context.random.Next() % Spread);
        const auto dy = static_cast<double>(context.random.Next() % Spread);
        const glm::vec3 point{static_cast<float>(dx + static_cast<double>(actor.position.x) - Center),
                              static_cast<float>(dy + static_cast<double>(actor.position.y) - Center),
                              actor.position.z};
        if (auto made = CreateTheBlastEffect(0xf5, 0, point, actor.angles, actor.light, nullptr, context);
            !made.HasValue())
            return made;
        if (actor.byte381 == FourteenthStep)
            return LaunchTheRadialVolley(actor, context);
        return {};
    }
    case 0x4f6152:
        // With the pool full, it goes on to the tail.
        if (ReadTheSkill(actor, context.random) == CaseSkill && actor.byte381 == FirstStep)
            return CreateOnTheActor(0xf6, 1, actor, nullptr, context); // 0x4f6422
        return {};
    case 0x4f6442:
    {
        constexpr std::uint16_t StoneKind = 0x3b;
        if (step == FirstStep)
            return ScatterTheBurst(actor, slot, context);
        if (step == FourteenthStep && actor.word376 == StoneKind && ReadTheSkill(actor, context.random) == CaseSkill)
            return LaunchTheRadialVolley(actor, context);
        return {};
    }
    case 0x4f67ad:
    {
        // 0x4f67ad..0x4f6800: the 0x5e9. 0x4f6803..0x4f6b5c: the local light (0.42, 0.84, 1.4) and nine 0x5e8.
        constexpr std::uint8_t Period = 5;
        constexpr std::size_t RayBone = 63;
        constexpr std::int16_t OrangeRay = 0x5e9, BlueRay = 0x5e8;
        if (step % Period == FirstStep)
        {
            if (auto made =
                    Effects::CreateHighModelEffect({.type = OrangeRay,
                                                    .position = BonePoint(actor, RayBone, glm::vec3(0.0f), context),
                                                    .angles = actor.angles,
                                                    .light = actor.light},
                                                   Effects::HighContextOf(context));
                !made.HasValue())
                return Core::Unexpected(std::format("{} (lugar {})", made.Error(), slot));
        }
        if (ReadTheSkill(actor, context.random) == CaseSkill && actor.byte381 == FirstStep)
        {
            localLight = Kind31TailLight;
            constexpr int Rays = 9;
            constexpr double RayLift = 50.0, RayTurn = 20.0, RaySpread = 40.0;
            const glm::vec3 point{actor.position.x, actor.position.y,
                                  static_cast<float>(static_cast<double>(actor.position.z) + RayLift)};
            glm::vec3 angles = actor.angles;
            angles.z = static_cast<float>(static_cast<double>(angles.z) + RayTurn);
            for (int ray = 0; ray < Rays; ++ray)
            {
                angles.z = static_cast<float>(static_cast<double>(angles.z) + RaySpread);
                if (auto made = Effects::CreateHighModelEffect(
                        {.type = BlueRay, .position = point, .angles = angles, .light = localLight},
                        Effects::HighContextOf(context));
                    !made.HasValue())
                    return Core::Unexpected(std::format("{} (lugar {})", made.Error(), slot));
            }
        }
        return {};
    }
    case 0x4f6b78:
        if (ReadTheSkill(actor, context.random) != CaseSkill)
            return {};
        if (actor.byte381 == FirstStep)
        {
            if (auto spread = SpreadTheFires(actor, slot, context); !spread.HasValue())
                return spread;
            RequestTheSound(context, HitSound);
        }
        if (auto effect = ScatterTheFire(0x4f6fc5, actor, slot, context); !effect.HasValue())
            return effect;
        RequestTheSound(context, HitSound);
        return {};
    case 0x4f6fea:
    {
        // 0x517630; 0x4f7010..0x4f706f
        if (ReadTheSkill(actor, context.random) != CaseSkill || actor.byte381 != FirstStep)
            return {};
        constexpr int Fires = 18;
        constexpr double FireTurn = 20.0; // 0x6b86d0
        for (int fire = 0; fire < Fires; ++fire)
        {
            const glm::vec3 angles{0.0f, 0.0f, static_cast<float>(static_cast<double>(fire) * FireTurn)};
            if (auto created = CreateWizard(
                    0x4f7050,
                    Effects::WizardArguments(Effects::FireEffect, actor.position, angles, actor.light, 1, &actor),
                    actor, slot, context);
                !created.HasValue())
                return created;
        }
        RequestTheSound(context, HitSound);
        return {};
    }
    case 0x4f7074:
        // 0x517630; 0x4f7096..0x4f70e9
        if (ReadTheSkill(actor, context.random) != CaseSkill)
            return {};
        if (actor.byte381 == FirstStep)
        {
            if (auto inner = CreateWizard(
                    0x4f70b8,
                    Effects::WizardArguments(Effects::InnerCircleEffect, actor.position, actor.angles, actor.light, 0),
                    actor, slot, context);
                !inner.HasValue())
                return inner;
            if (auto outer = CreateWizard(
                    0x4f70d6,
                    Effects::WizardArguments(Effects::OuterCircleEffect, actor.position, actor.angles, actor.light, 0),
                    actor, slot, context);
                !outer.HasValue())
                return outer;
            RequestTheSound(context, AngryRoarSound);
        }
        if (auto effect = ScatterTheFire(0x4f80cf, actor, slot, context); !effect.HasValue())
            return effect;
        RequestTheSound(context, HitSound);
        return {};
    case 0x4f715a:
        return DripTheBlood(actor, slot, context);
    case 0x4f7223:
        // 0x4f756a: each joint requests its 0x3e sound.
        if (ReadTheSkill(actor, context.random) == CaseSkill && actor.byte381 == FourteenthStep)
        {
            constexpr int JointCount = 36;
            constexpr float Width = 60.0f; // 0x42700000
            for (int joint = 0; joint < JointCount; ++joint)
                if (auto thrown = ThrowTheSpirit(actor, context, 0x4f756a, 1, Width); !thrown.HasValue())
                    return thrown;
        }
        return {};
    case 0x4f75b5:
    {
        if (ReadTheSkill(actor, context.random) != CaseSkill)
            return {};
        if ((context.random.Next() & 1) != 0)
        {
            if (auto effect = ScatterTheFire(0x4f7930, actor, slot, context); !effect.HasValue())
                return effect;
            RequestTheSound(context, HitSound);
        }
        else if (actor.byte381 == FirstStep)
            return CreateOnTheActor(0xf6, 1, actor, nullptr, context); // 0x4f789b
        return {};
    }
    case 0x4f793e:
        if ((action == FirstAttack || action == SecondAttack) && step == FifthStep)
        {
            if (auto burst = ScatterTheBurst(actor, slot, context); !burst.HasValue())
                return burst;
            return CreateOnTheActor(0xf6, 0, actor, nullptr, context); // 0x4f7980
        }
        return {};
    case 0x4f798d:
    {
        constexpr std::uint8_t RockStep = 11;
        constexpr std::size_t TrailBone = 11;
        if (action == FirstAttack)
        {
            if (step == RockStep)
            {
                localLight = TrailAttackLight;
                if (auto burst = ScatterTheBurst(actor, slot, context); !burst.HasValue())
                    return burst;
                if (auto made = CreateOnTheActor(0xf6, 0, actor, nullptr, context); !made.HasValue()) // 0x4f79d3
                    return made;
                return LaunchTheFiveStabs(actor, context);
            }
            return {};
        }
        // 0x4f7ab9..0x4f7b56: the point goes to +0x17c..+0x184; at 9, the same 0x4ec110 with (0, 0, 0), which nobody
        // reads.
        if (step == ThirteenthStep)
        {
            constexpr glm::vec3 TrailOffset{-50.0f, 100.0f, 0.0f};
            localLight = TrailAttackLight;
            actor.trailOrigin = BonePoint(actor, TrailBone, TrailOffset, context);
            // 0x4f7b56 → 0x4f80cf: the 0x106/1 from +0x17c.
            const glm::vec3 angles{static_cast<float>(static_cast<double>(actor.angles.x) + 45.0), actor.angles.y,
                                   actor.angles.z};
            if (auto made =
                    CreateTheBlastEffect(0x106, 1, actor.trailOrigin, angles, TrailAttackLight, &actor, context);
                !made.HasValue())
                return made;
            RequestTheSound(context, HitSound);
        }
        else if (step == NinthStep)
        {
            localLight = TrailAttackLight;
        }
        return {};
    }
    case 0x4f7bc8:
    {
        // 0x4f7f3c
        constexpr std::uint8_t SecondStep = 2;
        constexpr std::uint8_t SixthStep = 6;
        if (ReadTheSkill(actor, context.random) == CaseSkill &&
            (actor.byte381 == SecondStep || actor.byte381 == SixthStep))
        {
            constexpr int JointCount = 40;
            constexpr float Width = 50.0f; // 0x42480000
            for (int joint = 0; joint < JointCount; ++joint)
                if (auto thrown = ThrowTheSpirit(actor, context, 0x4f7f3c, 3, Width); !thrown.HasValue())
                    return thrown;
        }
        return {};
    }
    case 0x4f7f67:
        // 0x4ec110 with the right-hand bone (+0x2bd) and (60, −110, 0), then 0x518cf0(0xe2, owner c); the 0x39 makes
        // two more 0xe2.
        if (step == FirstStep)
        {
            const float originalYaw = actor.angles.z;
            std::array<glm::vec3, 3> arrowAngles{actor.angles, actor.angles, actor.angles};
            const std::size_t arrowCount = actor.word376 == ThreeAquagoldArrowsKind ? 3 : 1;
            if (arrowCount == 3)
            {
                arrowAngles[1].z = static_cast<float>(static_cast<double>(originalYaw) + 20.0);
                arrowAngles[2].z = static_cast<float>(static_cast<double>(arrowAngles[1].z) - 40.0);
            }
            for (std::size_t arrow = 0; arrow < arrowCount; ++arrow)
            {
                if (auto created = Effects::CreateAquagoldArrow(actor, arrowAngles[arrow], context);
                    !created.HasValue())
                    return created;
            }
            return {};
        }
        return {};
    case 0x4f804e:
        if (ReadTheSkill(actor, context.random) == CaseSkill)
        {
            if (auto effect = ScatterTheFire(0x4f80cf, actor, slot, context); !effect.HasValue())
                return effect;
            RequestTheSound(context, HitSound);
        }
        return {};
    default:
        return Core::Unexpected(std::format("{:#x}: un caso de 0x4f5b70 sin rama", found.address));
    }
}

// 0x4f8147: with 0x11 in +0x38e, the switch on +0x376 − 0x25. All its cases exit (RET or 0x4f903c).
Core::Expected<void, std::string> StepTheKindSkill(Kernel::ActorState& actor, Kernel::ActorState& target,
                                                   const KindCase& found, std::size_t slot,
                                                   const Actors::CharacterStepContext& context,
                                                   const glm::vec3& localLight, const MonstersState* monsters,
                                                   float leftoverSpeed)
{
    const std::uint8_t step = actor.byte381;
    const std::uint8_t action = actor.animation.action;
    switch (found.address)
    {
    case 0x4f814e:
    {
        // Right hand at +0x2b8. 0x4f816f: 0x53e2b0(c, c, c, 0, 0, 0), the arrow without skill or flag (0x53d9a0 with
        // c's hands).
        constexpr std::uint16_t MonsterBow = 0xa25;
        if (actor.hands[0].model == MonsterBow)
        {
            if (step == EighthStep)
                return Effects::FireTheArrow(actor, &actor, slot, 0, 0, 0, context);
            return {};
        }
        // 0x4f5b10, 0x4f81cc
        if (action == FirstAttack)
        {
            if (step == FifteenthStep)
            {
                constexpr glm::vec3 RayOffset{-20.0f, -90.0f, 100.0f};
                if (auto made = Effects::CreateHighModelEffect({.type = 0x5e8,
                                                                .position = Effects::PointAround(actor, RayOffset),
                                                                .angles = actor.angles,
                                                                .light = localLight,
                                                                .owner = &actor},
                                                               Effects::HighContextOf(context));
                    !made.HasValue())
                    return Core::Unexpected(std::format("{} (lugar {})", made.Error(), slot));
            }
            return {};
        }
        // The two 0xc2 at 0x4f8253..0x4f82aa.
        if (action == SecondAttack && step == EighthStep)
        {
            if ((context.random.Next() & 1) == 0)
            {
                // 0x4f8227, 0x4f8244: the +0x3a4 target is already in [0, 400).
                Kernel::ActorState& blasted =
                    context.world.Actors()[static_cast<std::size_t>(std::bit_cast<std::int16_t>(actor.attackTarget))];
                for (int blast = 0; blast < 2; ++blast)
                {
                    if (auto made =
                            CreateTheBlastEffect(0xf5, 0, blasted.position, actor.angles, actor.light, &actor, context);
                        !made.HasValue())
                        return made;
                }
                return {};
            }
            constexpr std::int32_t MeteorSubtype = 6;
            const auto targetSlot = static_cast<std::size_t>(std::bit_cast<std::int16_t>(actor.attackTarget));
            const Kernel::ActorState& victim = context.world.Actors()[targetSlot];
            for (const std::uint32_t address : {0x4f8287u, 0x4f82a5u})
            {
                if (auto created = CreateWizard(address,
                                                Effects::WizardArguments(Effects::FireEffect, victim.position,
                                                                         actor.angles, MeteorLight, MeteorSubtype),
                                                actor, slot, context);
                    !created.HasValue())
                    return created;
            }
        }
        return {};
    }
    case 0x4f82b4:
        if (step == FourteenthStep)
        {
            // 0x4f82c1..0x4f8326
            constexpr std::size_t ChestBone = 33;
            const glm::vec3 point = BonePoint(actor, ChestBone, glm::vec3(0.0f), context);
            if (auto made = CreateTheBlastEffect(0x106, 1, point, actor.angles, localLight, nullptr, context);
                !made.HasValue())
                return made;
            return CreateTheJoint(target, context, 0x4f834c, 0x614, 2, point, point, actor.angles, 50.0f);
        }
        return {};
    case 0x4f835b:
    {
        // 0x4f8368..0x4f83e5
        constexpr std::size_t FireBone = 6;
        constexpr glm::vec3 FireOffset{60.0f, 30.0f, 0.0f};
        constexpr std::int32_t BouncingSubtype = 5;
        if (step != ThirteenthStep)
            return {};
        return CreateWizard(0x4f83e5,
                            Effects::WizardArguments(Effects::FireEffect,
                                                     BonePoint(actor, FireBone, FireOffset, context), actor.angles,
                                                     actor.light, BouncingSubtype),
                            actor, slot, context);
    }
    case 0x4f83f4:
        if (step == FourteenthStep)
        {
            // 0x4f8401..0x4f845e: the matrix at 0x74374ec (MonstersState::phoenixBones[2]).
            constexpr std::size_t TailMatrix = 2;
            if (monsters == nullptr)
                return Core::Unexpected(
                    std::string("0x4f8401: no Monsters::MonstersState for the matrix at 0x74374ec"));
            const glm::vec3 point = MatrixPoint(actor, monsters->phoenixBones[TailMatrix], glm::vec3(0.0f), context);
            if (auto made = CreateTheBlastEffect(0x106, 1, point, actor.angles, localLight, nullptr, context);
                !made.HasValue())
                return made;
            return CreateTheJoint(target, context, 0x4f8484, 0x614, 2, point, point, actor.angles, 50.0f);
        }
        return {};
    case 0x4f8493:
        if (action == SecondAttack && step == ThirteenthStep)
        {
            // 0x4f84ad..0x4f852d
            constexpr std::size_t ArmBone = 11;
            constexpr glm::vec3 ArmOffset{-50.0f, 100.0f, 0.0f}; // 0xc2480000, 0x42c80000
            constexpr double Lift = 45.0;                        // 0x6b8848
            const glm::vec3 angles{static_cast<float>(static_cast<double>(actor.angles.x) + Lift), actor.angles.y,
                                   actor.angles.z};
            const glm::vec3 point = BonePoint(actor, ArmBone, ArmOffset, context);
            if (auto made = CreateTheBlastEffect(0x106, 1, point, angles, TrailAttackLight, nullptr, context);
                !made.HasValue())
                return made;
            return CreateTheJoint(target, context, 0x4f8553, 0x614, 2, point, target.position, angles, 50.0f);
        }
        return {};
    case 0x4f8562:
    {
        // At 1, four times two 0x60f/7 joints: the first from the actor's position, the second from and to [EBP−0x2c],
        // both with the angles at [EBP−0x20], two locals this path (no case in the first switch) does not write. They
        // keep what 0x4f9580 and 0x4fcd00 left there: the action's speed as the second angle and, for the point, a
        // saved ESI, a saved EBP and a return address, which as floats are 0 or nearly (Q-C1845).
        if (step != FirstStep)
            return {};
        constexpr int Pairs = 4;
        constexpr float Width = 50.0f; // 0x42480000
        constexpr glm::vec3 UnwrittenPoint{0.0f, 0.0f, 0.0f};
        const glm::vec3 angles{0.0f, leftoverSpeed, 0.0f};
        for (int pair = 0; pair < Pairs; ++pair)
        {
            if (auto made =
                    CreateTheJoint(target, context, 0x4f8592, Joints::JointFamilies::DropJoint,
                                   Joints::JointFamilies::WanderSubtype, actor.position, actor.position, angles, Width);
                !made.HasValue())
                return made;
            if (auto made =
                    CreateTheJoint(target, context, 0x4f85b8, Joints::JointFamilies::DropJoint,
                                   Joints::JointFamilies::WanderSubtype, UnwrittenPoint, UnwrittenPoint, angles, Width);
                !made.HasValue())
                return made;
        }
        return {};
    }
    case 0x4f85ca:
    {
        constexpr HandLightning Lightning{
            .subtype = 2, .count = 6, .wideAddress = 0x4f8654, .thinAddress = 0x4f8677, .thunderAddress = 0};
        if (auto cast = ThrowTheHandLightning(actor, target, slot, context, Lightning, glm::vec3(0.0f));
            !cast.HasValue())
            return cast;
        if (step == FirstStep)
            RequestTheSound(context, RoarSound);
        return ThrowTheHandBolts(actor, target, slot, context, 0x4f872d, 0x4f874f);
    }
    case 0x4f876e:
    {
        if (step == FirstStep)
            RequestTheSound(context, RoarSound);
        constexpr int Attempts = 4;
        constexpr int FirstHandAttempts = 2;
        for (int attempt = 0; attempt < Attempts; ++attempt)
        {
            const std::size_t bone = actor.hands[attempt < FirstHandAttempts ? 0 : 1].bone;
            const glm::vec3 point = BonePoint(actor, bone, glm::vec3(0.0f), context);
            const glm::vec3 angles(0.0f);
            if (auto made = CreateTheJoint(target, context, 0x4f87f8, 0x5bc, 1, point, target.position, angles, 50.0f);
                !made.HasValue())
                return made;
            if (auto made = CreateTheJoint(target, context, 0x4f881e, 0x5bc, 1, point, target.position, angles, 10.0f);
                !made.HasValue())
                return made;
        }
        return {};
    }
    case 0x4f8837:
        if (step == FirstStep)
            RequestTheSound(context, RoarSound);
        return ThrowTheHandBolts(actor, target, slot, context, 0x4f88d0, 0x4f88f2);
    case 0x4f890b:
        if (step == FirstStep)
            RequestTheSound(context, HowlSound);
        return TurnTheHandBolts(actor, target, slot, context, 0x4f8928, 0x4f89df, 0x4f8a01);
    default:
        return Core::Unexpected(std::format("{:#x}: un caso de 0x4f8147 sin rama", found.address));
    }
}

// 0x4f8a56: with 3 in +0x38e, the switch on +0x376 − 0x22. All its cases exit.
Core::Expected<void, std::string> StepTheBoneSkill(Kernel::ActorState& actor, Kernel::ActorState& target,
                                                   const KindCase& found, std::size_t slot,
                                                   const Actors::CharacterStepContext& context,
                                                   const glm::vec3& localLight, const MonstersState* monsters)
{
    const std::uint8_t step = actor.byte381;
    switch (found.address)
    {
    case 0x4f8a5d:
        if (step == FirstStep)
            RequestTheSound(context, HowlSound);
        return TurnTheHandBolts(actor, target, slot, context, 0x4f8a7a, 0x4f8b31, 0x4f8b53);
    case 0x4f8b78:
    {
        // From 8 (JB): 0x4ec110 with the matrix at 0x743748c (the first phoenix bone).
        if (step < EighthStep)
            return {};
        constexpr int Attempts = 4;
        constexpr float Width = 80.0f; // 0x42a00000
        if (monsters == nullptr)
            return Core::Unexpected(std::string("0x4f8b92: no Monsters::MonstersState for the matrix at 0x743748c"));
        const glm::vec3 point = MatrixPoint(actor, monsters->phoenixBones[0], glm::vec3(0.0f), context);
        for (int attempt = 0; attempt < Attempts; ++attempt)
        {
            const glm::vec3 angles = RandomTurn(context.random);
            if (auto made = CreateTheJoint(target, context, 0x4f8bfb, 0x614, 0, point, target.position, angles, Width);
                !made.HasValue())
                return made;
        }
        return {};
    }
    case 0x4f8c0d:
        if (step == FirstStep)
            RequestTheSound(context, RoarSound);
        return ThrowTheHandBolts(actor, target, slot, context, 0x4f8ca6, 0x4f8cc8);
    case 0x4f8ce1:
    {
        constexpr HandLightning Lightning{
            .subtype = 0, .count = 4, .wideAddress = 0x4f8d63, .thinAddress = 0x4f8d89, .thunderAddress = 0x4f8dab};
        return ThrowTheHandLightning(actor, target, slot, context, Lightning, localLight);
    }
    case 0x4f8dc4:
    {
        constexpr HandLightning Lightning{
            .subtype = 2, .count = 6, .wideAddress = 0x4f8e46, .thinAddress = 0x4f8e6c, .thunderAddress = 0};
        return ThrowTheHandLightning(actor, target, slot, context, Lightning, localLight);
    }
    case 0x4f8e85:
        return CastTheHandLightning(actor, target, slot, context, localLight, 0x4f8f07);
    default:
        return Core::Unexpected(std::format("{:#x}: un caso de 0x4f8a56 sin rama", found.address));
    }
}

// 0x4f80e0..0x4f903c: the tail, with the +0x3a4 target (MOVSX) in [0, 400).
Core::Expected<void, std::string> StepTheTail(Kernel::ActorState& actor, std::size_t slot,
                                              const Actors::CharacterStepContext& context, const glm::vec3& localLight,
                                              const MonstersState* monsters, float leftoverSpeed)
{
    const auto target = std::bit_cast<std::int16_t>(actor.attackTarget);
    if (target < 0 || target >= PoolSlots)
        return {};
    // ESI: the target, which owns the tail's joints.
    Kernel::ActorState& victim = context.world.Actors()[static_cast<std::size_t>(target)];
    // 0x4f811b: with 0x11, the switch on +0x376 − 0x25 (0x4f8147); those without a case, and the 0xffff, exit.
    if (ReadTheSkill(actor, context.random) == KindSkill)
    {
        if (const KindCase* found = CaseOf(KindSkillCases, actor.word376))
            return StepTheKindSkill(actor, victim, *found, slot, context, localLight, monsters, leftoverSpeed);
        return {};
    }
    // 0x4f8a2c: with 3, the switch on +0x376 − 0x22 (0x4f8a56); without a case, and the 0xffff, 0x4f8f5b (the +0x2bd
    // bone with 0x4ec110, two 0x614 joints and particle 0x5ca).
    if (ReadTheSkill(actor, context.random) == BoneSkill)
    {
        if (const KindCase* found = CaseOf(BoneSkillCases, actor.word376))
            return StepTheBoneSkill(actor, victim, *found, slot, context, localLight, monsters);
        std::size_t boneCount = 0;
        const Tables::ModelSlot model{actor.type};
        const Models::Skeleton* skeleton =
            Assets::FaunaModelsOrEmpty(context.faunaModels).SkeletonOf(Tables::ModelIdOf(model));
        if (model == Tables::PlayerSkeletonModel && context.playerSkeleton != nullptr)
            skeleton = context.playerSkeleton;
        if (skeleton == nullptr && context.models != nullptr)
            skeleton = context.models->SkeletonOf(Tables::ModelIdOf(model));
        if (skeleton != nullptr)
            boneCount = skeleton->bones.size();
        if (boneCount < actor.hands[0].bone)
            return {};
        return CastTheHandLightning(actor, victim, slot, context, localLight, 0x4f8fef);
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> StepTheAttackCases(Kernel::ActorState& actor, std::size_t slot,
                                                     const Actors::CharacterStepContext& context,
                                                     const MonstersState* monsters, float leftoverSpeed)
{
    auto helped = StepTheMapHelpers(actor, slot, context);
    if (!helped.HasValue())
        return Core::Unexpected(helped.Error());
    if (helped.Value() == Helped::Exit)
        return {};
    glm::vec3 localLight = InitialTailLight;
    // 0x4f5c7e..0x4f75ae
    if (const KindCase* found = CaseOf(AttackKindCases, actor.word376))
    {
        if (auto cased = StepTheKindCase(actor, *found, slot, context, localLight); !cased.HasValue())
            return cased;
    }
    return StepTheTail(actor, slot, context, localLight, monsters, leftoverSpeed);
}
} // namespace Client::Monsters
