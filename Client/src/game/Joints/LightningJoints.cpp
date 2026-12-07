#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Math/OriginalAngles.h"
#include "Math/OriginalRotation.h"
#include "Kernel/ActorState.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/DrawTailState.h"
#include "Joints/JointFamilies.h"
#include "Joints/JointKernels.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerBones.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Kernel/JointRequest.h"
#include "Effects/ModelEffects.h"
#include "Particles/Particles.h"
#include "Particles/Sprites.h"
#include "Terrain/DynamicWorldLight.h"
#include "Kernel/WorldObject.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

// The 0x614: creation (0x5309d6, after the first segment of 0x530afa) and step (0x53683e..0x537278).
namespace Client::Joints::JointFamilies
{
namespace
{
using Crt::CrtRandom;
using JointKernels::AppendJointTail;
using Math::D;
using Math::F32;

constexpr float SharedSpeed = 50;         // 0x5309d9
constexpr std::int32_t SharedPoints = 50; // 0x5309ec
constexpr std::int32_t MostPoints = 50;   // 0x534cb9

// 0x531676: (rand() % 10) · 0.06666667f (0x6ba1e0) + 0.1f (0x6b87b8), stored once in the three lights.
glm::vec3 RandomGray(CrtRandom& random)
{
    constexpr int GraySpan = 10;
    constexpr double GrayStep = static_cast<double>(std::bit_cast<float>(0x3d888889u));
    constexpr double GrayBase = static_cast<double>(std::bit_cast<float>(0x3dcccccdu));
    return glm::vec3(F32(static_cast<double>(random.Next() % GraySpan) * GrayStep + GrayBase));
}

// 0x5313fe..0x53145b: the /2 aims at bone 33 (0x630) of the owner character, (0, −150, 0) with the player model.
Core::Expected<void, std::string> AimAtTheOwnerBone(Kernel::JointState& joint,
                                                    const JointKernels::CreationServices* services)
{
    constexpr std::size_t HandBone = static_cast<std::size_t>(Tables::PlayerRightHandBone);
    constexpr glm::vec3 BelowTheBone{0.0f, -150.0f, 0.0f}; // 0xc3160000
    const Kernel::ActorState* owner = JointKernels::ActorOwner(joint);
    if (owner == nullptr)
        return Core::Unexpected(std::string("0x531412: falta el personaje dueño del joint 0x614/2"));
    if (services == nullptr || !services->playerBonePoint)
        return Core::Unexpected(std::string("0x531456: falta el modelo del jugador para el joint 0x614/2 (0x4ec110)"));
    joint.targetPosition = services->playerBonePoint(*owner, HandBone, BelowTheBone);
    return {};
}
} // namespace

namespace
{
// 0x531907..0x5319e5: the /0xf is not drawn (+0x11 at 0), lives 80 and has no points. It walks the 400 characters and
// stores in +0x9f4 the slots of those at 400 or less on the plane (with NaN too), alive, without +0x389, of class 2
// (+0x88), visible (+0x16c) and not the owner, up to six. +0x9eb is the count · 15 (in a byte), +0x9ec goes back to 0
// and +0x24 is the second point 150 higher.
Core::Expected<void, std::string> CreateTheChain(Kernel::JointState& joint, const Kernel::JointRequest& request,
                                                 const JointKernels::CreationServices* services)
{
    if (services == nullptr || services->actors.empty())
        return Core::Unexpected(std::string("0x531922: faltan los personajes del joint 0x614/0xf"));
    joint.drawEnabled = 0;
    constexpr std::int32_t ChainLife = 80; // 0x50
    joint.life = ChainLife;
    joint.maximumCount = 0;
    joint.field9ec = 0;
    constexpr double Reach = 400.0; // 0x6b87b0
    using Kernel::MonsterKind;
    constexpr std::int32_t MostLinks = 6;
    for (std::size_t slot = 0; slot < services->actors.size(); ++slot)
    {
        const Kernel::ActorState& actor = services->actors[slot];
        const double dx = D(joint.position.x) - D(actor.position.x);
        const double dy = D(joint.position.y) - D(actor.position.y);
        const double distance = std::sqrt(dy * dy + dx * dx);
        if (!(distance > Reach) && actor.alive && actor.dying == 0 && actor.kind == MonsterKind && actor.seen &&
            static_cast<const void*>(&actor) != request.ownerContext)
        {
            const auto link = static_cast<std::size_t>(joint.field9ec);
            joint.chainTargets[link] = static_cast<std::int32_t>(slot);
            if (link + 1 == joint.chainTargets.size())
                joint.skillSerial = static_cast<std::uint8_t>(slot); // the DWORD at +0xa08
            ++joint.field9ec;
        }
        if (joint.field9ec >= MostLinks)
            break;
    }
    constexpr std::uint8_t LinkSteps = 15;
    joint.volley = static_cast<std::uint8_t>(static_cast<std::uint8_t>(joint.field9ec) * LinkSteps);
    joint.field9ec = 0;
    constexpr double Lift = 150.0; // 0x6b87ac
    joint.pathIncrement = {request.secondPosition.x, request.secondPosition.y, F32(D(request.secondPosition.z) + Lift)};
    return {};
}
} // namespace

Core::Expected<void, std::string> CreateLightningJoint(Kernel::JointState& joint, const Kernel::JointRequest& request,
                                                       CrtRandom& random,
                                                       const JointKernels::CreationServices* services)
{
    // 0x5309d6..0x5309ec.
    joint.speed = SharedSpeed;
    joint.width = request.scale;
    joint.maximumCount = SharedPoints;
    const glm::vec3 halfBlue{0.5f, 0.5f, 1.0f}; // 0x3f000000 and 0x3f800000
    switch (request.subtype)
    {
    case 0xc: // 0x531356..0x531371: red; its step places itself in the owner's shared model (0x536adf).
        joint.light = {1.0f, std::bit_cast<float>(0x3dcccccdu), std::bit_cast<float>(0x3dcccccdu)};
        joint.life = 10;
        break;
    case 0xf:
        if (auto chained = CreateTheChain(joint, request, services); !chained.HasValue())
            return chained;
        break;
    case 0: // 0x5313b1
        joint.life = 2;
        break;
    case 1: // 0x5313c0..0x5313f3
        joint.speed = F32(static_cast<double>(random.Next() % 10) + 20.0);
        joint.life = random.Next() % 8 + 8;
        break;
    case 2: // 0x5313fe..0x53145b
        joint.light = {1.0f, std::bit_cast<float>(0x3dcccccdu), 0.0f};
        joint.life = 2;
        if (auto aimed = AimAtTheOwnerBone(joint, services); !aimed.HasValue())
            return aimed;
        break;
    case 3: // 0x531460..0x53148f and 0x533236: life to the key, the points and the speed to the skill.
        joint.life = static_cast<std::int16_t>(request.key);
        joint.maximumCount = request.skill & 0xff;
        joint.speed = static_cast<float>(request.skill & 0xff);
        joint.key = -1;
        joint.light = halfBlue;
        joint.pathIncrement = joint.position;
        break;
    case 4: // 0x531494..0x5314e8 and 0x53463b
    case 5: // 0x5314ed..0x53155e: backward, with the target 600 higher.
        joint.speed = request.subtype == 4 ? 60.0f : -60.0f;
        joint.velocity = {};
        joint.light = halfBlue;
        joint.life = 20;
        joint.maximumCount = 10;
        joint.targetPosition = request.secondPosition;
        joint.pathIncrement = joint.position;
        if (request.subtype == 5)
            joint.targetPosition.z = F32(D(joint.targetPosition.z) + 600.0);
        break;
    case 6: // 0x531563..0x53168c and 0x53463b: no common tail.
        joint.tailEnabled = false;
        joint.life = random.Next() % 20 + 6;
        joint.speed = F32(static_cast<double>(random.Next() % 10) + 15.0);
        joint.light = RandomGray(random);
        joint.pathIncrement = joint.position;
        break;
    case 7: // 0x5315b7..0x531613: repeated texture, three points and life 1, already turned toward the target.
        joint.repeatedTexture = true;
        joint.speed = 5.0f;
        joint.light = halfBlue;
        joint.pathIncrement = joint.position;
        joint.maximumCount = 3;
        joint.life = 1;
        static_cast<void>(Math::MoveToward(joint.position, joint.angles, joint.targetPosition, 360.0f));
        break;
    case 8: // 0x531618..0x531635 and 0x53204c..0x532073
        joint.width = 5.0f;
        joint.speed = static_cast<float>(random.Next() % 10 + 6);
        joint.life = random.Next() % 8 + 8;
        joint.maximumCount = 2;
        joint.light = glm::vec3(1.0f);
        break;
    case 9: // 0x53163a..0x53168c and 0x53463b
        joint.life = 30;
        joint.speed = F32(static_cast<double>(random.Next() % 20) + 80.0);
        joint.light = RandomGray(random);
        joint.pathIncrement = joint.position;
        break;
    case 0xb: // 0x53139d..0x5313bb
        joint.light = {1.0f, 0.5f, std::bit_cast<float>(0x3dcccccdu)};
        joint.life = 2;
        break;
    case 0xd: // 0x531376..0x531398: created like the /0xb.
        joint.light = {1.0f, std::bit_cast<float>(0x3dcccccdu), std::bit_cast<float>(0x3dcccccdu)};
        joint.life = 2;
        joint.subtype = 0xb;
        break;
    case 0x10: // 0x531318..0x53134b
        joint.speed = F32(static_cast<double>(random.Next() % 10) + 20.0);
        joint.life = random.Next() % 2 + 2;
        break;
    case 0x11: // 0x530a00..0x530a1f: life is the divisor (10).
        joint.life = 10;
        joint.speed = F32(static_cast<double>(random.Next() % 10) + 20.0);
        break;
    default: // 0x5309f3: no case, life stays the previous use's.
        break;
    }
    if (joint.maximumCount > MostPoints)
        joint.maximumCount = MostPoints;
    return {};
}

namespace
{
// 0x536982: the /0, /1, /2 and /0x10 aim 80 over their owner's position (+0x10), whatever it is: a character, or the
// storm 0xcf/0 of its two bolts (0x522e69 and 0x522ebf). Without an owner they aim at what they already had.
Core::Expected<void, std::string> FollowTheOwner(Kernel::JointState& joint)
{
    if (joint.ownerContext == nullptr)
        return {};
    const glm::vec3* position = nullptr;
    if (joint.ownerKind == Kernel::JointOwnerKind::ModelEffect)
        position = &static_cast<const Effects::ModelEffect*>(joint.ownerContext)->transform.position;
    else if (const Kernel::ActorState* owner = JointKernels::ActorOwner(joint))
        position = &owner->position;
    if (position == nullptr)
        return Core::Unexpected(
            std::format("0x536989: el dueño del joint 0x614/{:#x} no es un personaje ni un efecto", joint.subtype));
    joint.targetPosition = {position->x, position->y, F32(D(position->z) + 80.0)};
    return {};
}

// 0x536a15..0x536a93: the /6 aims 2050 to 2250 to the side of the owner object and 10000 lower.
Core::Expected<float, std::string> TurnFromTheObject(Kernel::JointState& joint, CrtRandom& random)
{
    const auto* owner = joint.ownerKind == Kernel::JointOwnerKind::ByType
                            ? static_cast<const Kernel::WorldObject*>(joint.ownerContext)
                            : nullptr;
    if (owner == nullptr)
        return Core::Unexpected(std::string("0x536a15: falta el objeto dueño del joint 0x614/6"));
    constexpr double Offset = 2050.0; // 0x6ba308
    constexpr double Depth = 10000.0; // 0x6ba304
    joint.targetPosition = owner->transform.position;
    joint.targetPosition.x = F32((static_cast<double>(random.Next() % 200) + Offset) + D(joint.targetPosition.x));
    joint.targetPosition.y = F32((static_cast<double>(random.Next() % 200) + Offset) + D(joint.targetPosition.y));
    joint.targetPosition.z = F32(D(joint.targetPosition.z) - Depth);
    const auto turn = static_cast<float>(random.Next() % 100 + 50);
    return F32(Math::MoveToward(joint.position, joint.angles, joint.targetPosition, turn));
}

// 0x53695e..0x536b3a: where each subtype turns; returns what is left (the float of 0x536b3a). `services` can be
// missing on the paths without rand().
Core::Expected<float, std::string> Turn(Kernel::JointState& joint, const glm::vec3& scratch, CrtRandom& random,
                                        const JointKernels::StepServices* services)
{
    using Math::MoveToward;
    switch (joint.subtype)
    {
    case 0:
    case 1:
    case 2:
    case 0x10:
        if (auto followed = FollowTheOwner(joint); !followed.HasValue())
            return Core::Unexpected(followed.Error());
        return F32(MoveToward(joint.position, joint.angles, joint.targetPosition, 50.0f));
    case 3: // 0x5369b3
        return F32(MoveToward(joint.position, joint.angles, joint.targetPosition, 50.0f));
    case 4: // 0x5369bd: toward 300 below the target, turning −10.
    {
        const glm::vec3 below{joint.targetPosition.x, joint.targetPosition.y, F32(D(joint.targetPosition.z) - 300.0)};
        return F32(MoveToward(joint.position, joint.angles, below, -10.0f));
    }
    case 5: // 0x5369e7: from 600 above the target toward the position, turning −10.
    {
        const glm::vec3 above{joint.targetPosition.x, joint.targetPosition.y, F32(D(joint.targetPosition.z) + 600.0)};
        return F32(MoveToward(above, joint.angles, joint.position, -10.0f));
    }
    case 6:
        return TurnFromTheObject(joint, random);
    case 7: // 0x536a98
    {
        const auto turn = static_cast<float>(random.Next() % 100 + 50);
        return F32(MoveToward(joint.position, joint.angles, joint.targetPosition, turn));
    }
    case 0xc:
    {
        // 0x536adf..0x536b1d: 0x4ec110(the model of the owner's type, 0x743751c, (0, −100, 0), +0x18, 1). In c32bbd5f
        // nobody writes 0x743751c (0x50c232..0x50c281 write the three matrices before it, 0x74374ec, 0x743748c and
        // 0x74374bc): the BSS one stays, at zero, and the point is whatever position the shared model has. The path
        // skips 0x4e9810: what is left is the [ebp+8] of 0x53586c, the position's y minus the target's at the start of
        // the step.
        const Kernel::ActorState* owner =
            joint.ownerKind == Kernel::JointOwnerKind::Actor ? JointKernels::ActorOwner(joint) : nullptr;
        if (owner == nullptr)
            return Core::Unexpected(std::string("0x536adf: el dueño del joint 0x614/0xc no es un personaje"));
        if (services == nullptr || services->world == nullptr)
            return Core::Unexpected(std::string("0x536b1d: faltan los modelos compartidos del joint 0x614/0xc"));
        constexpr glm::vec3 Below{0.0f, -100.0f, 0.0f}; // 0x536b0f, 0xc2c80000
        const auto placement = services->world->ModelPlacement(Tables::ModelSlot{owner->type});
        joint.position =
            Math::OriginalTransformPosition(Math::OriginalMatrix{}, Below, placement.scale, placement.origin);
        return services->startDeltaY;
    }
    case 9: // 0x536abc: toward the point drawn before the loop.
    {
        const auto turn = F32(static_cast<double>(random.Next() % 80) + 60.0);
        return F32(MoveToward(joint.position, joint.angles, scratch, turn));
    }
    default: // 0x536b24
        return F32(MoveToward(joint.position, joint.angles, joint.targetPosition, 25.0f));
    }
}

// 0x536b40..0x536cfb: each subtype's shake in vx and vz.
void Jitter(Kernel::JointState& joint, CrtRandom& random)
{
    const auto centered = [&random](int mask, int center) { return (random.Next() & mask) - center; };
    switch (joint.subtype)
    {
    case 1:
        joint.velocity.x = static_cast<float>(centered(0xff, 0x80));
        joint.velocity.z = static_cast<float>(centered(0xff, 0x80));
        return;
    case 4:
        joint.velocity.x = static_cast<float>(centered(0x3f, 0x20));
        return;
    case 5:
        joint.velocity.x = static_cast<float>(centered(0x1f, 0x10));
        return;
    case 6:
    case 7:
        joint.velocity.x = static_cast<float>(random.Next() % 100 + 20);
        joint.velocity.z = static_cast<float>(random.Next() % 100 + 20);
        return;
    case 0xb: // 0x536c60: · 0.7f (0x6b8a5c) before dividing by the width.
    {
        constexpr double Softer = static_cast<double>(std::bit_cast<float>(0x3f333333u));
        joint.velocity.x = F32(static_cast<double>(centered(0x3ff, 0x200)) * Softer / D(joint.width));
        joint.velocity.z = F32(static_cast<double>(centered(0x3ff, 0x200)) * Softer / D(joint.width));
        return;
    }
    default:
        joint.velocity.x = F32(static_cast<double>(centered(0x3ff, 0x200)) / D(joint.width));
        joint.velocity.z = F32(static_cast<double>(centered(0x3ff, 0x200)) / D(joint.width));
        return;
    }
}

// 0x536d8e..0x536e32: with the width at 50 or more, the radius-2 dynamic light of the /0, /0xb and /2.
Core::Expected<void, std::string> Glow(const Kernel::JointState& joint, CrtRandom& random,
                                       Terrain::TerrainLighting* lighting)
{
    if (!(joint.width >= 50.0f))
        return {};
    const std::int32_t subtype = joint.subtype;
    if (subtype != 0 && subtype != 0xb && subtype != 2)
        return {};
    constexpr double Step = static_cast<double>(std::bit_cast<float>(0x3d23d70au)); // 0x6b8aec, 0.04f
    constexpr double Tenth = Math::TenthAsDouble;                                   // 0x6b87b8
    constexpr double Red = static_cast<double>(std::bit_cast<float>(0x3ecccccdu));  // 0x6b87b4, 0.4f
    const double value = static_cast<double>((random.Next() & 3) + 4) * Step;
    const glm::vec3 color = subtype == 2 ? glm::vec3(F32(value * Red), F32(value * Tenth), F32(value * Tenth))
                                         : glm::vec3(F32(value * Tenth), F32(value * Tenth), F32(value * 0.5));
    return Terrain::AddDynamicLight(lighting, joint.position, color, 2, "0x536e2d");
}

Core::Expected<void, std::string> Particle(const Kernel::JointState& joint, std::int32_t type,
                                           const JointKernels::StepServices& services, std::string_view address)
{
    if (services.particles == nullptr)
        return Core::Unexpected(std::format("{}: faltan las partículas del joint 0x614/{:#x}", address, joint.subtype));
    const auto created = services.particles->CreateChecked({type, joint.position, joint.angles, joint.light, 0, 1.0f},
                                                           services.worldClock, *services.random);
    if (!created.HasValue())
        return Core::Unexpected(std::format("{}: falló la partícula {:#x} del joint 0x614/{:#x} ({})", address, type,
                                            joint.subtype, static_cast<int>(created.Error())));
    return {};
}

// 0x536e95..0x537042: on arrival, only with the width at exactly 50 (0x536e9c: with another width it jumps to 0x537045,
// the /0 too), the 0x5ca and once every eight the 0x5f2 (three rand() for a point nobody reads); the /0, in the first
// half of each second, once every sixteen, releases a /1 toward the target.
Core::Expected<void, std::string> Arrive(Kernel::JointState& joint, const JointKernels::StepServices& services)
{
    CrtRandom& random = *services.random;
    constexpr std::uint32_t ArrivalWidthBits = 0x42480000u; // 50.0f, the immediate of 0x536e95.
    if (std::bit_cast<std::uint32_t>(joint.width) != ArrivalWidthBits)
        return {};
    if (auto made = Particle(joint, Particles::ThunderParticle, services, "0x536eb9"); !made.HasValue())
        return made;
    if (random.Next() % 8 == 0)
    {
        for (int axis = 0; axis < 3; ++axis)
            static_cast<void>(random.Next());
        if (auto made = Particle(joint, Particles::BreathParticle, services, "0x536f58"); !made.HasValue())
            return made;
    }
    if (joint.subtype != 0)
        return {};
    const auto clock = Math::OriginalFtolLow(services.worldClock);
    if (!clock)
        return Core::Unexpected(std::string("0x536f71: el reloj del joint 0x614/0 excede ftol"));
    if (*clock % 1000 >= 500 || random.Next() % 16 != 0)
        return {};
    const auto x = random.Next() % 100 - 50;
    const auto y = random.Next() % 100 - 50;
    const auto z = random.Next() % 120 - 60;
    glm::vec3 from{F32(static_cast<double>(x) + D(joint.targetPosition.x)),
                   F32(static_cast<double>(y) + D(joint.targetPosition.y)),
                   F32(static_cast<double>(z) + D(joint.targetPosition.z))};
    const float scale = F32(static_cast<double>(random.Next() % 8) + 6.0);
    glm::vec3 to = joint.targetPosition;
    glm::vec3 angles = joint.angles;
    const Kernel::JointRequest branch{.type = LightningJoint,
                                      .firstPosition = from,
                                      .secondPosition = to,
                                      .angles = angles,
                                      .subtype = 1,
                                      .ownerContext = joint.ownerContext,
                                      .scale = scale,
                                      .key = -1,
                                      .skill = 0,
                                      .skillSerial = 0,
                                      .target = -1};
    const auto kind = joint.ownerKind;
    if (auto created = CreateFaunaJoint(services.joints, branch, random, kind); !created.HasValue())
        return Core::Unexpected(std::format("0x53703d: {}", created.Error()));
    return {};
}
// The first rand() of each subtype in the turn (0x536a2c, 0x536a98, 0x536abc) and in the shake (0x536b48..0x536cb3).
std::uint32_t FirstTurnRandom(std::int32_t subtype)
{
    switch (subtype)
    {
    case 6:
        return 0x536a2c;
    case 7:
        return 0x536a98;
    case 9:
        return 0x536abc;
    default:
        return 0;
    }
}

std::uint32_t FirstJitterRandom(std::int32_t subtype)
{
    switch (subtype)
    {
    case 1:
        return 0x536b48;
    case 4:
        return 0x536b94;
    case 5:
        return 0x536bbe;
    case 0xb:
        return 0x536c60;
    default:
        return 0x536cb3;
    }
}

// Without MuRet's RNG: does what the step does before the first rand() and stops there (the original always has it).
Core::Expected<void, std::string> StepWithoutRandom(Kernel::JointState& joint)
{
    const std::int32_t subtype = joint.subtype;
    const auto cut = [subtype](std::uint32_t address)
    { return Core::Unexpected(std::format("{:#x}: falta el RNG del joint 0x614/{:#x}", address, subtype)); };
    if (subtype == 4)
    {
        joint.position = joint.targetPosition;
        return cut(0x5368a2);
    }
    if (subtype == 9)
        return cut(0x5368f6);
    if (subtype == 5)
        joint.position = joint.targetPosition;
    else if (subtype == 6 || subtype == 7)
        joint.position = joint.pathIncrement;
    if (joint.maximumCount <= 0)
    {
        if (subtype == 7)
            joint.position = joint.targetPosition;
        return {};
    }
    if (const std::uint32_t address = FirstTurnRandom(subtype); address != 0)
        return cut(address);
    CrtRandom unused(0); // Estos giros no sacan rand().
    if (auto turned = Turn(joint, glm::vec3(0.0f), unused, nullptr); !turned.HasValue())
        return Core::Unexpected(turned.Error());
    return cut(FirstJitterRandom(subtype));
}
} // namespace

namespace
{
// 0x53706d..0x5370e8: the /0xf, with even life, releases two ownerless 0x614/0 of width 50 and 10 from the position to
// +0x24 with its angles; then the 0x5ca/0 particle with the light of [ebp−0x18], which this path does not write: it is
// not undefined, it is the last one written by the step of an earlier joint of the same 0x53c670 loop (e.g. 0x539cb6 of
// the 0x613/0; with none before, whatever is on the stack) (Q-C1622), and it stops. What follows (0x5370ed..0x537278:
// the joints toward the +0x9f4 characters every 15 of +0x9ec, which grows by one with even life up to +0x9eb) is
// documented in 06.
Core::Expected<void, std::string> StepTheChain(Kernel::JointState& joint, const JointKernels::StepServices& services)
{
    if (joint.life % 2 != 0)
        return {};
    if (services.random == nullptr)
        return Core::Unexpected(std::string("0x5370a8: falta el RNG del joint 0x614/0xf"));
    for (const float width : {50.0f, 10.0f}) // 0x42480000 (0x5370a8) and 0x41200000 (0x5370c9)
    {
        const Kernel::JointRequest strike{.type = LightningJoint,
                                          .firstPosition = joint.position,
                                          .secondPosition = joint.pathIncrement,
                                          .angles = joint.angles,
                                          .subtype = 0,
                                          .ownerContext = nullptr,
                                          .scale = width,
                                          .key = -1,
                                          .skill = 0,
                                          .skillSerial = 0,
                                          .target = -1};
        if (auto created = CreateFaunaJoint(services.joints, strike, *services.random); !created.HasValue())
            return Core::Unexpected(std::format("{:#x}: {}", width > 10.0f ? 0x5370a8 : 0x5370c9, created.Error()));
    }
    return Core::Unexpected(std::string("0x5370e8: la luz de la partícula 0x5ca del joint 0x614/0xf es la que dejó el "
                                        "joint anterior en [ebp-0x18] (indefinido, Q-C1622)"));
}

// Where the bolt starts and the point it turns toward first.
Core::Expected<glm::vec3, std::string> StartTheBolt(Kernel::JointState& joint,
                                                    const JointKernels::StepServices& services, CrtRandom& random)
{
    glm::vec3 scratch{}; // [ebp−0xc]: the point of the /4 and /9, and then each segment's advance.
    switch (joint.subtype)
    {
    case 4: // 0x53686f..0x5368f1: at the target, with the 0x5fd sprite 30 higher.
    {
        joint.position = joint.targetPosition;
        scratch = {joint.targetPosition.x, joint.targetPosition.y, F32(D(joint.targetPosition.z) + 30.0)};
        const auto rotation = static_cast<float>(random.Next() % 360);
        const auto scale = F32(static_cast<double>((random.Next() & 7) + 8) * D(std::bit_cast<float>(0x3e4ccccdu)));
        if (services.sprites == nullptr)
            return Core::Unexpected(std::string("0x5368ec: faltan los sprites del joint 0x614/4"));
        static_cast<void>(services.sprites->Create(0x5fd, scratch, scale, joint.light, rotation, 0));
        break;
    }
    case 5: // 0x53686f
        joint.position = joint.targetPosition;
        break;
    case 9: // 0x5368f6..0x536936: a point at ±100 from the target in x and y.
        scratch.x = F32((static_cast<double>(random.Next() % 200) + D(joint.targetPosition.x)) - 100.0);
        scratch.y = F32((static_cast<double>(random.Next() % 200) + D(joint.targetPosition.y)) - 100.0);
        scratch.z = joint.targetPosition.z;
        joint.position = joint.pathIncrement;
        break;
    case 6:
    case 7: // 0x536939: from the start.
        joint.position = joint.pathIncrement;
        break;
    default:
        break;
    }
    return scratch;
}

Core::Expected<void, std::string> DrawTheSegments(Kernel::JointState& joint, const JointKernels::StepServices& services,
                                                  CrtRandom& random, glm::vec3 scratch)
{
    const std::int32_t subtype = joint.subtype;
    // 0x53694a..0x536e8a: one segment per point, unless it arrives.
    for (std::int32_t iteration = 0; iteration < joint.maximumCount; ++iteration)
    {
        const auto distance = Turn(joint, scratch, random, &services);
        if (!distance.HasValue())
            return Core::Unexpected(distance.Error());
        Jitter(joint, random);
        const glm::vec3 shaken{F32(D(joint.angles.x) + D(joint.velocity.x)),
                               F32(D(joint.velocity.y) + D(joint.angles.y)),
                               F32(D(joint.velocity.z) + D(joint.angles.z))};
        const auto matrix = Math::OriginalAngleMatrix(shaken);
        if (auto appended = AppendJointTail(joint, matrix); !appended.HasValue())
            return appended;
        if (subtype == 3)
        {
            // 0x536d4d: far (over 150; not with NaN) life goes to 0, but it does not arrive.
            if (distance.Value() > 150.0f)
                joint.life = 0;
        }
        else if (D(joint.speed) * 1.5 > D(distance.Value()) && subtype != 6 && subtype != 9 && subtype != 7)
        {
            if (auto arrived = Arrive(joint, services); !arrived.HasValue())
                return arrived;
            break;
        }
        if (auto lit = Glow(joint, random, services.lighting); !lit.HasValue())
            return lit;
        // 0x536e35..0x536e56: the advance (0, −speed, 0) is built in [ebp−0xc], the same local as the /9's point: from
        // the second segment the /9 turns toward that advance and not toward the drawn point.
        scratch = {0.0f, -joint.speed, 0.0f};
        const auto moved = Math::OriginalVectorRotate(scratch, matrix);
        for (int axis = 0; axis < 3; ++axis)
            joint.position[axis] = F32(D(moved[axis]) + D(joint.position[axis]));
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> StepLightningJoint(Kernel::JointState& joint,
                                                     const JointKernels::StepServices& services)
{
    const std::int32_t subtype = joint.subtype;
    // 0x536956/0x536964: the /0xf does not turn (no points and with its jump) and goes to 0x537064.
    if (subtype == 0xf)
        return StepTheChain(joint, services);
    // 0x536841..0x536856: the /6 is rebuilt only with life at 4 or less; the /8 has no case.
    if ((subtype == 6 && joint.life > 4) || subtype == 8)
        return {};
    if (services.random == nullptr)
        return StepWithoutRandom(joint);
    CrtRandom& random = *services.random;
    const auto scratch = StartTheBolt(joint, services, random);
    if (!scratch.HasValue())
        return Core::Unexpected(scratch.Error());
    if (auto drawn = DrawTheSegments(joint, services, random, scratch.Value()); !drawn.HasValue())
        return drawn;
    // 0x537045..0x53705f: the /7 ends at the target.
    if (subtype == 7)
        joint.position = joint.targetPosition;
    return {};
}
} // namespace Client::Joints::JointFamilies
