#include "Models/Animation.h"

#include "Core/IClock.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"

#include <cmath>
#include <cstdint>
#include <limits>

namespace Client::Models
{
namespace
{
// The floats of 0x4ec200: 0 (0x6b86a0), 1 (0x6b87d4), the selection's + 2 (0x6b8818) and the 0.01 of a
// non-repeating action (0x6b88d4).
constexpr float Zero = 0.0f;
constexpr float One = 1.0f;
constexpr float SelectionLookAhead = 2.0f;
constexpr float HoldBeforeTheEnd = 0.01f;

// The original's __ftol truncates towards 0. Outside the int range the original gives the low 32 bits of its 64-bit
// integer (FISTP qword); here, the smallest int. A frame never gets there.
int Truncate(float value)
{
    const float whole = std::trunc(value);
    if (!(whole > static_cast<float>(std::numeric_limits<int>::min()) &&
          whole < static_cast<float>(std::numeric_limits<int>::max())))
    {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(whole);
}
} // namespace

bool AdvanceAnimation(AnimationState& state, const ActionInfo& action, float speed, AnimationScene scene)
{
    if (action.keyCount <= 1)
    {
        return false;
    }
    const int before = Truncate(state.frame);
    state.frame += speed;
    if (Truncate(state.frame) != before)
    {
        state.previousAction = state.action;
        state.previousKey = static_cast<std::int16_t>(before);
    }
    if (state.frame <= Zero)
    {
        state.frame = (static_cast<float>(action.keyCount) - One) + state.frame;
    }

    if (!action.repeats)
    {
        if (static_cast<float>(action.keyCount) <= state.frame)
        {
            state.frame = static_cast<float>(action.keyCount) - HoldBeforeTheEnd;
            return true;
        }
        return false;
    }
    const int keys = action.lockPositions ? action.keyCount - 1 : action.keyCount;
    const float decided = scene == AnimationScene::CharacterSelect ? state.frame + SelectionLookAhead : state.frame;
    if (static_cast<float>(keys) <= decided)
    {
        const int whole = Truncate(state.frame);
        state.frame = (state.frame - static_cast<float>(whole)) + static_cast<float>(whole % keys);
        return true;
    }
    return false;
}

void SetAction(AnimationState& state, const Skeleton& skeleton, std::uint8_t action)
{
    if (action >= skeleton.actions.size() || action == state.action)
    {
        return;
    }
    state.previousAction = state.action;
    state.previousKey = static_cast<std::int16_t>(Truncate(state.frame));
    state.action = action;
    state.frame = Zero;
}

void AdvanceByTime(TimedAnimation& animation, const ActionInfo& action, float keysPerOriginalFrame,
                   Core::Duration elapsed)
{
    if (elapsed > Core::Duration::zero())
    {
        animation.carry += elapsed;
    }
    while (animation.carry >= OriginalFrameTime)
    {
        animation.carry -= OriginalFrameTime;
        (void)AdvanceAnimation(animation.state, action, keysPerOriginalFrame, AnimationScene::Other);
    }
}
} // namespace Client::Models
