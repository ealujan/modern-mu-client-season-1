#include "Effects/ModelEffectPace.h"

#include "Effects/ModelEffects.h"
#include "Kernel/StepChange.h"
#include "Kernel/StepTime.h"
#include "Models/Animation.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Particles/StepEmissions.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cstdint>

namespace Client::Effects
{

ModelEffectBefore BeforeTheOwnStep(const ModelEffect& effect)
{
    return {.position = effect.transform.position,
            .angles = effect.transform.angles,
            .scale = effect.transform.scale,
            .alpha = effect.alpha,
            .light = effect.light,
            .animation = effect.animation,
            .life = effect.life};
}

void SpreadTheOwnStep(ModelEffect& effect, const ModelEffectBefore& before, const Kernel::StepTime& time)
{
    ModelEffectStepChange& change = effect.stepChange;
    if (!effect.alive)
    {
        change = {};
        return;
    }
    glm::vec3& position = effect.transform.position;
    glm::vec3& angles = effect.transform.angles;
    for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
    {
        change.motion[axis] = position[axis] - before.position[axis];
        position[axis] = time.Spread(before.position[axis], position[axis]); // 0x51fc80
        change.turn[axis] = Kernel::TurnBetween(before.angles[axis], angles[axis]);
        angles[axis] = time.Spread(angles[axis] - change.turn[axis], angles[axis]); // 0x5208a0
        change.shade[axis] = effect.light[axis] - before.light[axis];
        effect.light[axis] = time.Spread(before.light[axis], effect.light[axis]); // 0x5208a0
    }
    change.growth = effect.transform.scale - before.scale;
    effect.transform.scale = time.Spread(before.scale, effect.transform.scale); // 0x5208a0
    change.fade = effect.alpha - before.alpha;
    effect.alpha = time.Spread(before.alpha, effect.alpha); // 0x5208a0
    const Models::AnimationState& animation = effect.animation;
    const bool advanced = animation.action == before.animation.action && animation.action != EndedEffectAction &&
                          animation.frame >= before.animation.frame;
    change.keys = advanced ? animation.frame - before.animation.frame : 0.0f;
    if (advanced)
        effect.animation.frame = time.Spread(before.animation.frame, animation.frame); // 0x52cc04
    change.lives = std::max(0.0f, static_cast<float>(std::int64_t{before.life} - effect.life));
}

double LivesStillShown(const ModelEffect& effect, const Kernel::StepTime& time)
{
    return static_cast<double>(time.SpreadSoFar(effect.stepChange.lives, 0.0f)); // 0x52cd97
}

void GoOnWithTheOwnStep(ModelEffect& effect, const Models::Skeleton* skeleton, const Kernel::StepTime& time)
{
    if (!effect.alive)
        return;
    const ModelEffectStepChange& change = effect.stepChange;
    glm::vec3& position = effect.transform.position;
    effect.previousPosition = position;
    for (glm::vec3::length_type axis = 0; axis < glm::vec3::length(); ++axis)
    {
        position[axis] += time.Rate(change.motion[axis]);                                           // 0x51fc80
        effect.transform.angles[axis] += time.Rate(change.turn[axis]);                              // 0x5208a0
        effect.light[axis] = Kernel::GoOnToZero(effect.light[axis], time.Rate(change.shade[axis])); // 0x5208a0
    }
    effect.transform.scale = Kernel::GoOnToZero(effect.transform.scale, time.Rate(change.growth)); // 0x5208a0
    effect.alpha = Kernel::GoOnToZero(effect.alpha, time.Rate(change.fade));                       // 0x5208a0
    Models::AnimationState& animation = effect.animation;
    if (change.keys <= 0.0f || skeleton == nullptr || animation.action == EndedEffectAction ||
        animation.action >= skeleton->actions.size())
        return;
    const Models::ActionInfo& action = skeleton->actions[animation.action];
    if (Models::AdvanceAnimation(animation, action, time.Rate(change.keys), Models::AnimationScene::Other)) // 0x52cc04
    {
        animation.frame = static_cast<float>(action.keyCount);
        animation.action = EndedEffectAction;
    }
}

void EmitWhatTheOwnStepLeft(ModelEffect& effect, const Particles::EmissionTables& tables)
{
    if (!effect.alive)
        return;
    Particles::EmitAgain(effect.emissions, effect.transform.position - effect.emissions.origin, tables);
    Particles::BringTheParticlesAlong(effect.emissions, effect.transform.position, tables.particles);
}
} // namespace Client::Effects
