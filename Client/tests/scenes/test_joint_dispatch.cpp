#include "Joints/FaunaJointCreation.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/JointRequest.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace
{
using namespace Client;

constexpr std::int32_t LastType = 0x8ff;
constexpr std::int32_t FirstSubtype = -1;
constexpr std::int32_t LastSubtype = 40;
constexpr int Steps = 6;

// Every type and subtype, without an owner, through CreateFaunaJoint and six steps of StepJoints, folded into one
// number (FNV-1a). The number was taken on main at c734f8fc, before debt.1 cut the create and step chains: a cut that
// sends a joint to another branch, moves a rand() or loses a write changes it. The owned joints are the family tests'.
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
    void Add(const Kernel::JointState& joint)
    {
        Add(static_cast<std::uint32_t>(joint.alive));
        for (const std::int32_t value :
             {joint.count, joint.type, joint.subtype, joint.maximumCount, joint.life, joint.field9ec, joint.target})
            Add(value);
        for (const std::uint32_t value :
             {std::uint32_t{joint.drawEnabled}, std::uint32_t{joint.category}, std::uint32_t{joint.blend},
              std::uint32_t{joint.texture}, std::uint32_t{joint.repeatedTexture}, std::uint32_t{joint.orientation},
              std::uint32_t{joint.field9d4}, static_cast<std::uint32_t>(joint.key), std::uint32_t{joint.skill},
              std::uint32_t{joint.skillSerial}, std::uint32_t{joint.volley}, std::uint32_t{joint.tailEnabled},
              static_cast<std::uint32_t>(joint.ownerKind)})
            Add(value);
        for (const auto& stretch : joint.points)
            for (const glm::vec3& point : stretch)
                Add(point);
        for (const glm::vec3& value : {joint.light, joint.position, joint.angles, joint.bendAngles,
                                       joint.targetPosition, joint.velocity, joint.pathIncrement})
            Add(value);
        Add(joint.width);
        Add(joint.speed);
        Add(static_cast<std::uint32_t>(joint.icarusRotations.has_value()));
        if (joint.icarusRotations)
            for (const float rotation : *joint.icarusRotations)
                Add(rotation);
        for (const std::int32_t target : joint.chainTargets)
            Add(target);
    }
    [[nodiscard]] std::uint64_t Value() const
    {
        return m_hash;
    }

private:
    std::uint64_t m_hash = 0xcbf29ce484222325ull;
};

TEST(JointDispatchTest, EveryTypeAndSubtypeWithoutAnOwner)
{
    // On the heap: eight joints are about 20 KB, too much for MSVC Debug's stack once the test grows.
    const auto joints = std::make_unique<std::array<Kernel::JointState, 8>>();
    Fingerprint fingerprint;
    for (std::int32_t type = 0; type <= LastType; ++type)
    {
        for (std::int32_t subtype = FirstSubtype; subtype <= LastSubtype; ++subtype)
        {
            Crt::CrtRandom random(static_cast<std::uint32_t>(type * 64 + subtype + 5));
            glm::vec3 first{100.0f, 200.0f, 30.0f};
            glm::vec3 second{140.0f, 260.0f, 50.0f};
            glm::vec3 angles{10.0f, 20.0f, 30.0f};
            const Kernel::JointRequest request{type, first, second, angles, subtype, nullptr, 1.25f, 3, 2, 1, 4};
            const auto created = Joints::CreateFaunaJoint(*joints, request, random);
            if (!created.HasValue())
                fingerprint.Add(created.Error());
            else
                fingerprint.Add(created.Value() ? static_cast<std::uint32_t>(*created.Value()) : 0xffffffffu);
            for (int step = 0; step < Steps && created.HasValue() && created.Value(); ++step)
            {
                const auto stepped = Joints::StepJoints(*joints, random);
                for (const Kernel::JointState& joint : *joints)
                    if (joint.alive)
                        fingerprint.Add(joint);
                if (!stepped.HasValue())
                {
                    fingerprint.Add(stepped.Error());
                    break;
                }
            }
            for (Kernel::JointState& joint : *joints)
                joint.alive = false;
        }
    }
    EXPECT_EQ(fingerprint.Value(), 0x0919d61e9ab0da96ull);
}
} // namespace
