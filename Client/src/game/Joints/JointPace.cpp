#include "Joints/JointPace.h"

#include "Effects/ModelEffects.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepChange.h"
#include "Kernel/StepTime.h"
#include "Particles/StepEmissions.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Client::Joints
{
namespace
{
// The tail's first stretch, which the step places around the joint's position (0x53553f), goes where the joint goes.
void MoveTheHead(Kernel::JointState& joint, const glm::vec3& offset)
{
    if (offset == glm::vec3(0.0f))
        return;
    for (glm::vec3& point : joint.points.front())
        point += offset;
}

// A sparkle turning on its circle stands where its life puts it (SparklePlace); on a mark with no time past it, where
// its own step left it. One whose life a draw counts does not follow the marks.
void TurnTheSparkle(Kernel::JointState& joint, const glm::vec3& stepped, float sinceTheMark)
{
    if (joint.madeByTheDraw)
        return;
    const std::optional<glm::vec2> turned = SparklePlace(joint, sinceTheMark);
    if (!turned.has_value())
        return;
    const glm::vec2 place = sinceTheMark > 0.0f ? *turned : glm::vec2(stepped);
    const glm::vec3 offset{place.x - joint.position.x, place.y - joint.position.y, 0.0f};
    joint.position.x = place.x;
    joint.position.y = place.y;
    MoveTheHead(joint, offset);
}

// The tail's last stretches, the last first; none past the canonical points.
std::array<std::array<glm::vec3, 4>, Kernel::MostStretchesAStepMovesOn> TheEnds(const Kernel::JointState& joint)
{
    std::array<std::array<glm::vec3, 4>, Kernel::MostStretchesAStepMovesOn> ends{};
    if (joint.count < 0 || static_cast<std::size_t>(joint.count) >= joint.points.size())
        return ends;
    const auto end = static_cast<std::size_t>(joint.count);
    for (std::size_t back = 0; back < ends.size() && back <= end; ++back)
        ends[back] = joint.points[end - back];
    return ends;
}

// How many stretches the own step moved the tail on by (0x53553f, as many times as the step appends; the helix's
// twelve, 0x53c3c6), with the tail it found behind them: the head it found stands that many stretches back, and the
// tail holds as many stretches as it did, or up to that many more. None when the step drew a new path.
std::int32_t StretchesMovedOn(const Kernel::JointState& joint, const JointBefore& was)
{
    if (joint.count < 1 || joint.count < was.count)
        return 0;
    const auto most = std::min(joint.count, static_cast<std::int32_t>(Kernel::MostStretchesAStepMovesOn));
    for (std::int32_t stretches = 1; stretches <= most; ++stretches)
        if (joint.points[static_cast<std::size_t>(stretches)] == was.head && joint.count <= was.count + stretches)
            return stretches;
    return 0;
}

// Whether the own step drew more than one stretch of the tail at once: a whole path, as a bolt's (0x539ccc..0x539f16),
// not one step along it.
bool DrewAPath(const Kernel::JointState& joint, const JointBefore& was)
{
    if (joint.count > was.count + 1)
        return true;
    return joint.count == was.count && joint.count >= 1 && joint.points[1] != was.head && joint.points[1] != was.second;
}

// What the draw shows of the tail at 60: a step that moved a tail on by one stretch flows, unless the joint draws its
// path; one that moved a tail of more than one stretch on by several flows them in; one that drew more than one
// stretch at once otherwise draws its path from then on. The stretches the step dropped off the end go with it.
void NoteTheTailsMove(Kernel::JointState& joint, const JointBefore& was)
{
    const std::int32_t movedOn = StretchesMovedOn(joint, was);
    const bool flowsIn = movedOn > 1 && was.count >= 1;
    joint.drawsItsPath = joint.drawsItsPath || (!flowsIn && DrewAPath(joint, was));
    joint.stretchesMovedOn = flowsIn || (movedOn == 1 && !joint.drawsItsPath) ? movedOn : 0;
    joint.stretchesDropped = joint.stretchesMovedOn > 0 ? was.count + joint.stretchesMovedOn - joint.count : 0;
    for (std::int32_t dropped = 0; dropped < joint.stretchesDropped; ++dropped)
        joint.droppedStretches[static_cast<std::size_t>(dropped)] =
            was.ends[static_cast<std::size_t>(joint.stretchesDropped - 1 - dropped)];
}

// 0x53c393..0x53c3ba: the life, as the end of the joint's own step counts it.
void CountTheLife(Kernel::JointState& joint)
{
    joint.life = std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(joint.life) - 1u);
    if (joint.life < 0)
        joint.alive = false;
}
} // namespace

std::vector<JointBefore> BeforeTheOwnSteps(std::span<const Kernel::JointState> joints)
{
    std::vector<JointBefore> before;
    before.reserve(joints.size());
    for (const Kernel::JointState& joint : joints)
        before.push_back({joint.alive, joint.position, joint.angles, joint.light, joint.width, joint.count,
                          joint.points[0], joint.points[1], TheEnds(joint)});
    return before;
}

void SpreadTheOwnSteps(std::span<Kernel::JointState> joints, std::span<const JointBefore> before,
                       const Kernel::StepTime& time)
{
    for (std::size_t slot = 0; slot < joints.size() && slot < before.size(); ++slot)
    {
        Kernel::JointState& joint = joints[slot];
        Kernel::StepChange& change = joint.stepChange;
        const JointBefore& was = before[slot];
        if (!joint.alive || !was.alive)
        {
            change = {};
            joint.stretchesMovedOn = 0;
            continue;
        }
        NoteTheTailsMove(joint, was);
        const glm::vec3 placed = joint.position;
        const bool standsOnItsTail = joint.drawsItsPath || joint.stretchesMovedOn > 1;
        const glm::vec3 from = standsOnItsTail ? placed : was.position;
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            change.motion[axis] = placed[axis] - from[axis];
            joint.position[axis] = time.Spread(from[axis], placed[axis]); // 0x53c670
            change.turn[axis] = Kernel::TurnBetween(was.angles[axis], joint.angles[axis]);
            joint.angles[axis] = time.Spread(joint.angles[axis] - change.turn[axis], joint.angles[axis]); // 0x53c670
            change.fade[axis] = joint.light[axis] - was.light[axis];
            joint.light[axis] = time.Spread(was.light[axis], joint.light[axis]); // 0x53c670
        }
        change.growth = joint.width - was.width;
        joint.width = time.Spread(was.width, joint.width); // 0x53c670
        MoveTheHead(joint, joint.position - placed);
        TurnTheSparkle(joint, placed, time.SinceTheMark()); // 0x53b239
    }
}

void GoOnWithTheOwnSteps(std::span<Kernel::JointState> joints, const Kernel::StepTime& time)
{
    for (Kernel::JointState& joint : joints)
    {
        if (!joint.alive)
            continue;
        const Kernel::StepChange& change = joint.stepChange;
        glm::vec3 move{};
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            move[axis] = time.Rate(change.motion[axis]);                                             // 0x53c670
            joint.angles[axis] += time.Rate(change.turn[axis]);                                      // 0x53c670
            joint.light[axis] = Kernel::GoOnToZero(joint.light[axis], time.Rate(change.fade[axis])); // 0x53c670
        }
        joint.position += move;
        joint.width = Kernel::GoOnToZero(joint.width, time.Rate(change.growth)); // 0x53c670
        MoveTheHead(joint, move);
        TurnTheSparkle(joint, joint.position, time.SinceTheMark()); // 0x53b239
        if (joint.madeByTheDraw)
            CountTheLife(joint);
    }
}

void KeepWhatTheyReleasedOnThem(std::span<Kernel::JointState> joints, std::span<Effects::ModelEffect> effects,
                                const Kernel::StepTime& time)
{
    if (!time.ReferenceStep()) // 0x53c670
        return;
    for (Kernel::JointState& joint : joints)
    {
        const std::optional<std::size_t> released = std::exchange(joint.releasedForAStep, std::nullopt);
        if (!joint.alive || !released.has_value() || *released >= effects.size() || !effects[*released].alive)
            continue;
        Effects::ModelEffect& effect = effects[*released];
        const glm::vec3& motion = joint.stepChange.motion;
        for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
        {
            const float behindTheStep = time.Spread(0.0f, motion[axis]) - motion[axis]; // 0x539a48
            if (behindTheStep != 0.0f)
                effect.transform.position[axis] += behindTheStep;
        }
        effect.stepChange.motion = motion;
    }
}

FlowingTail::FlowingTail(Kernel::JointState& joint, const Kernel::StepTime* time) : m_joint(joint)
{
    const auto end = static_cast<std::size_t>(joint.count);
    if (time == nullptr || joint.stretchesMovedOn < 1 || joint.count < 1 || end >= joint.points.size())
        return;
    m_flowing = true;
    m_tail = joint.points;
    if (joint.stretchesMovedOn > 1)
    {
        FlowIn(*time);
        return;
    }
    for (std::size_t stretch = 1; stretch <= end; ++stretch)
    {
        // Where the stretch was before the own step: the one behind it now, or the one that step dropped.
        const std::array<glm::vec3, 4>& was =
            stretch < end ? m_tail[stretch + 1]
                          : (joint.stretchesDropped > 0 ? joint.droppedStretches[0] : m_tail[end]);
        for (std::size_t corner = 0; corner < was.size(); ++corner)
            for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
                joint.points[stretch][corner][axis] =
                    time->SpreadSoFar(was[corner][axis], m_tail[stretch][corner][axis]); // 0x53c670
    }
}

const std::array<glm::vec3, 4>& FlowingTail::StretchAt(std::size_t stretch) const
{
    const auto end = static_cast<std::size_t>(m_joint.count);
    if (stretch <= end)
        return m_tail[stretch];
    const auto dropped = static_cast<std::size_t>(m_joint.stretchesDropped);
    if (dropped == 0)
        return m_tail[end];
    return m_joint.droppedStretches[std::min(stretch - end, dropped) - 1];
}

void FlowingTail::FlowIn(const Kernel::StepTime& time)
{
    // The head stands back along what the own step drew by what the steps since the mark have not yet taken of it, and
    // each stretch behind it is one that step left, so what it drew does not slide.
    const float movedOn = static_cast<float>(m_joint.stretchesMovedOn);
    const float back = std::clamp(movedOn - time.SpreadSoFar(0.0f, movedOn), 0.0f, movedOn); // 0x53c3c6
    const float whole = std::floor(back);
    const auto behind = static_cast<std::size_t>(whole);
    const std::array<glm::vec3, 4>& near = StretchAt(behind);
    const std::array<glm::vec3, 4>& far = StretchAt(behind + 1);
    for (std::size_t corner = 0; corner < near.size(); ++corner)
        m_joint.points[0][corner] = near[corner] + (far[corner] - near[corner]) * (back - whole);
    const auto end = static_cast<std::size_t>(m_joint.count);
    for (std::size_t stretch = 1; stretch <= end; ++stretch)
        m_joint.points[stretch] = StretchAt(behind + stretch);
}

FlowingTail::~FlowingTail()
{
    if (m_flowing)
        m_joint.points = m_tail;
}

std::vector<bool> AliveBeforeTheDraw(std::span<const Kernel::JointState> joints)
{
    std::vector<bool> alive;
    alive.reserve(joints.size());
    for (const Kernel::JointState& joint : joints)
        alive.push_back(joint.alive);
    return alive;
}

void MarkWhatTheDrawMade(std::span<Kernel::JointState> joints, const std::vector<bool>& aliveBefore)
{
    for (std::size_t slot = 0; slot < joints.size() && slot < aliveBefore.size(); ++slot)
        if (joints[slot].alive && !aliveBefore[slot] && !joints[slot].madeInAnOriginalFrame)
            joints[slot].madeByTheDraw = true;
}

void NoteWhereTheParticlesWereMade(std::span<const Kernel::JointState> joints, JointEmissions& emissions)
{
    for (std::size_t slot = 0; slot < joints.size() && slot < emissions.size(); ++slot)
        emissions[slot].particlesAt = joints[slot].position;
}

void KeepTheEmissions(std::span<const Kernel::JointState> joints, JointEmissions& emissions,
                      const Particles::EmissionTables& tables)
{
    for (std::size_t slot = 0; slot < joints.size() && slot < emissions.size(); ++slot)
    {
        if (!joints[slot].alive)
        {
            emissions[slot] = {};
            continue;
        }
        emissions[slot].origin = joints[slot].position;
        Particles::BringTheParticlesAlong(emissions[slot], joints[slot].position, tables.particles);
    }
}

void EmitWhatTheOwnStepsLeft(std::span<const Kernel::JointState> joints, JointEmissions& emissions,
                             const Particles::EmissionTables& tables)
{
    for (std::size_t slot = 0; slot < joints.size() && slot < emissions.size(); ++slot)
    {
        Particles::StepEmissions& emitted = emissions[slot];
        if (!joints[slot].alive)
        {
            emitted = {};
            continue;
        }
        Particles::EmitAgain(emitted, joints[slot].position - emitted.origin, tables);
        Particles::BringTheParticlesAlong(emitted, joints[slot].position, tables.particles);
    }
}
} // namespace Client::Joints
