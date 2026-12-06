#pragma once

#include "Core/Expected.h"
#include "Effects/ModelEffects.h"
#include "GameApi.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepTime.h"
#include "Particles/StepEmissions.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

#include <span>
#include <string>
#include <utility>
#include <vector>

// ADR 0030: the joints' step (0x53c670) at the world's pace. Each joint's own step, with its tail's new point, runs on
// the original's 40 ms marks, so its life, its rand() draws, what it creates and the time its tail spans are the
// original's; what that step moved, turned, faded and widened spreads over every step, and the tail's first stretch
// goes with the joint.
namespace Client::Joints
{
// A joint as its own step found it.
struct JointBefore
{
    bool alive = false;
    glm::vec3 position{};
    glm::vec3 angles{};
    glm::vec3 light{};
    float width = 0.0f;
    std::int32_t count = 0;
    // The tail's first and second stretches, and its last ones, the last first.
    std::array<glm::vec3, 4> head{};
    std::array<glm::vec3, 4> second{};
    std::array<std::array<glm::vec3, 4>, Kernel::MostStretchesAStepMovesOn> ends{};
};

[[nodiscard]] GAME_API std::vector<JointBefore> BeforeTheOwnSteps(std::span<const Kernel::JointState> joints);
// After the own steps: each joint keeps this step's share of what it changed and remembers the whole change. One whose
// step drew a whole path at once (a bolt, JointState::drawsItsPath), or moved its tail on by several stretches at once
// (a helix, JointState::stretchesMovedOn), stands where its steps drew it, with its head on that path. At 25 it keeps
// the step's values as they are.
GAME_API void SpreadTheOwnSteps(std::span<Kernel::JointState> joints, std::span<const JointBefore> before,
                                const Kernel::StepTime& time);
// Between two marks: each joint goes on with this step's share of its last change, and one an actor's draw made counts
// its life.
GAME_API void GoOnWithTheOwnSteps(std::span<Kernel::JointState> joints, const Kernel::StepTime& time);
// After the joints' step, on a mark: a model effect a joint's own step released at its place to live until its next one
// (an Evil Spirit's laser, JointState::releasedForAStep), which the original draws on the joint in every step, stands
// where the joint is drawn and goes on with it up to the next mark. At 25 it stays where it was made.
GAME_API void KeepWhatTheyReleasedOnThem(std::span<Kernel::JointState> joints, std::span<Effects::ModelEffect> effects,
                                         const Kernel::StepTime& time);

// What an actor's draw makes (the wings' beams, the monsters' links), it makes in every draw at 60, as the original
// makes it in every frame: each one counts its life on every step, so it lives as many draws as it lives frames in the
// original, and the sets never pile up between two marks. What it makes only in the original's drawn frames or once
// (the full set's sparkles, Kernel::MakingInAnOriginalFrame) it makes as often as the original, and counts its life on
// its own steps. At 25 every step is a mark and nothing changes.
[[nodiscard]] GAME_API std::vector<bool> AliveBeforeTheDraw(std::span<const Kernel::JointState> joints);
GAME_API void MarkWhatTheDrawMade(std::span<Kernel::JointState> joints, const std::vector<bool>& aliveBefore);

template <typename Draw> auto DrawMakingJoints(std::span<Kernel::JointState> joints, Draw&& draw)
{
    const std::vector<bool> aliveBefore = AliveBeforeTheDraw(joints);
    auto drawn = std::forward<Draw>(draw)();
    MarkWhatTheDrawMade(joints, aliveBefore);
    return drawn;
}

// What the draw shows of a joint's tail at 60. A joint's own step on a mark moves its tail on by one stretch; while a
// FlowingTail lives, each stretch the last one moved on stands that step's spread share of the way from where it was
// toward where that step put it, as the head goes, so the whole tail flows between the marks. One whose step moves it
// on by several stretches at once (a helix's twelve) shows that share of them come in, head first, and the share of
// the ones that step dropped go out at its end. At 25 it changes nothing.
class GAME_API FlowingTail
{
public:
    FlowingTail(Kernel::JointState& joint, const Kernel::StepTime* time);
    ~FlowingTail();
    FlowingTail(const FlowingTail&) = delete;
    FlowingTail& operator=(const FlowingTail&) = delete;
    FlowingTail(FlowingTail&&) = delete;
    FlowingTail& operator=(FlowingTail&&) = delete;

private:
    // A stretch of the tail the own step left; past its end, the ones it dropped, and past those, the last one.
    [[nodiscard]] const std::array<glm::vec3, 4>& StretchAt(std::size_t stretch) const;
    void FlowIn(const Kernel::StepTime& time);

    Kernel::JointState& m_joint;
    bool m_flowing = false;
    decltype(Kernel::JointState::points) m_tail{};
};

// What each joint's own step leaves for the draw (Particles/StepEmissions.h), by slot; whoever steps the joints keeps
// them from one step to the next.
using JointEmissions = std::vector<Particles::StepEmissions>;
// After the own steps, before their share is spread: where each joint made its particles.
GAME_API void NoteWhereTheParticlesWereMade(std::span<const Kernel::JointState> joints, JointEmissions& emissions);
// After the spread: where each living joint left them, and its particles go along with it; a dead one's are dropped.
GAME_API void KeepTheEmissions(std::span<const Kernel::JointState> joints, JointEmissions& emissions,
                               const Particles::EmissionTables& tables);
// Between two marks: each living joint's again, where it went since, and its particles go along with it; a dead one's
// are dropped.
GAME_API void EmitWhatTheOwnStepsLeft(std::span<const Kernel::JointState> joints, JointEmissions& emissions,
                                      const Particles::EmissionTables& tables);

// `ownSteps` takes the emissions to record each joint's in.
template <typename OwnSteps>
Core::Expected<void, std::string>
StepJointsAtTheWorldsPace(std::span<Kernel::JointState> joints, const Kernel::StepTime& time, JointEmissions& emissions,
                          const Particles::EmissionTables& tables, OwnSteps&& ownSteps)
{
    emissions.resize(joints.size());
    if (!time.ReferenceStep()) // 0x53c670
    {
        GoOnWithTheOwnSteps(joints, time);
        EmitWhatTheOwnStepsLeft(joints, emissions, tables);
        return {};
    }
    const std::vector<JointBefore> before = BeforeTheOwnSteps(joints);
    auto stepped = std::forward<OwnSteps>(ownSteps)(std::span<Particles::StepEmissions>(emissions));
    if (stepped.HasValue())
    {
        NoteWhereTheParticlesWereMade(joints, emissions);
        SpreadTheOwnSteps(joints, before, time);
        KeepTheEmissions(joints, emissions, tables);
    }
    return stepped;
}
} // namespace Client::Joints
