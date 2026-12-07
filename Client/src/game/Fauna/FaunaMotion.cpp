#include "Fauna/FaunaMotion.h"

#include "Assets/ModelIds.h"
#include "Math/Angles.h"
#include "Math/X87.h"
#include "Models/Animation.h"
#include "Math/OriginalRetainedMath.h"
#include "Models/Pose.h"
#include "Models/Skeleton.h"
#include "Fauna/FaunaObject.h"
#include "Fauna/FaunaStep.h"
#include "Math/Ftol.h"
#include "Effects/ObjectAlpha.h"
#include "Kernel/StepTime.h"
#include "Tables/ModelSlot.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/WorldTerrain.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace Client::Fauna
{
namespace
{
using Math::FullTurn;
constexpr float FlockDistance = 400;
constexpr float SeparationDistance = 80;
using Math::F32;
std::int32_t TargetAngle(float fromX, float fromY, float targetX, float targetY)
{
    // 0x4e97a0 uses a division and atan, not atan2; a zero/unordered dx takes the zero quotient.
    const double dx = static_cast<double>(targetX) - fromX;
    const double quotient = dx != 0 && !std::isnan(dx) ? (static_cast<double>(fromY) - targetY) / dx : 0;
    std::int32_t angle = Math::FtolLow(Math::Detail::AtanDegreesProductPC53(quotient));
    if (!(targetX >= fromX))
        angle += FullTurn / 2;
    if (angle < 0)
        angle += FullTurn;
    return (FullTurn - angle) % FullTurn;
}
} // namespace

const Kernel::StepTime& FaunaTime(const FaunaStepContext& context)
{
    return context.time != nullptr ? *context.time : Kernel::OriginalStepTime();
}
double FaunaHeight(const FaunaStepContext& context, float x, float y)
{
    return Terrain::TerrainHeightAt(*context.terrain.heights, *context.terrain.attributes, x, y, context.fixedHeight);
}
float FaunaSine(float phase)
{
    // The same retained64→R53 projection as the particles. The binding limits the finite argument.
    const auto product = Math::Detail::SineProductPC53(static_cast<double>(phase), 1.0f);
    return product ? F32(*product) : std::numeric_limits<float>::quiet_NaN();
}
double FaunaWave(float sine)
{
    return sine >= 0 ? static_cast<double>(sine) : -static_cast<double>(sine);
}
float TurnFaunaAngle(float from, std::int32_t target, float step)
{
    // 0x4e94c0: the callers hand in bounded angles. Equality keeps the odd EAX=from.
    constexpr auto Turn = static_cast<float>(FullTurn);
    const auto to = static_cast<float>(target);
    const float distance = std::abs(from - to);
    const float turn = std::min(step, distance);
    float delta = from;
    if (from > to)
        delta = distance < std::abs(to - from + Turn) ? -turn : turn;
    if (from < to)
        delta = distance < std::abs(from - to + Turn) ? turn : -turn;
    return std::fmod(from + delta + Turn, Turn);
}
bool FliesCalmly(Tables::ModelSlot model)
{
    return model == Assets::BirdModel || model == Assets::CrowModel;
}
void SteerFauna(FaunaObject& object, std::size_t index, std::span<FaunaObject> pool, const Kernel::StepTime& time)
{
    double sumX = 0, sumY = 0;
    std::size_t count = 0;
    for (std::size_t i = 0; i < pool.size(); ++i)
    {
        const auto& neighbor = pool[i];
        if (neighbor.active == 0 || i == index)
            continue;
        const double dx = static_cast<double>(object.position.x) - neighbor.position.x;
        const double dy = static_cast<double>(object.position.y) - neighbor.position.y;
        const double distance = std::sqrt(dx * dx + dy * dy);
        const float savedDistance = F32(distance);
        if (distance >= FlockDistance)
            continue;
        double x = static_cast<double>(neighbor.aheadX) - neighbor.position.x;
        const float yDirection = F32(static_cast<double>(neighbor.aheadY) - neighbor.position.y);
        const double targetX = static_cast<double>(neighbor.aheadX) - object.position.x;
        const double targetY = static_cast<double>(neighbor.aheadY) - object.position.y;
        const bool separate = !(savedDistance >= SeparationDistance);
        x = separate ? x - targetX : x + targetX;
        const float y =
            F32(separate ? static_cast<double>(yDirection) - targetY : static_cast<double>(yDirection) + targetY);
        const float norm = F32(std::sqrt(x * x + static_cast<double>(y) * y));
        sumX += x / norm;
        sumY += static_cast<double>(y) / norm;
        ++count;
    }
    if (count == 0)
        return;
    const float savedY = F32(sumY);
    const float denominator = static_cast<float>(count);
    const float targetX = F32(sumX / denominator + object.position.x);
    const float targetY = F32(static_cast<double>(savedY) / denominator + object.position.y);
    const auto target = TargetAngle(object.position.x, object.position.y, targetX, targetY);
    const auto turnRate = static_cast<float>(Math::FtolLow(object.turnRate));
    const float turn =
        FliesCalmly(Tables::ModelSlot{object.model}) ? time.CalmRate(turnRate) : time.Rate(turnRate); // 0x4e9b5f
    const float from = time.Whole(object.angles.z);                                                   // 0x4e9b5f
    object.angles.z = TurnFaunaAngle(from, target, turn);
}
void SetFaunaAction(FaunaObject& object, const Models::Skeleton& skeleton, std::uint8_t action)
{
    if (action >= skeleton.actions.size() || action == object.action)
        return;
    // 0x4ea030 stores the whole frame, unlike 0x4ec200's integer crossing.
    object.previousAction = object.action;
    object.previousFrame = object.frame;
    object.action = action;
    object.frame = 0;
}
void AdvanceFaunaAnimation(FaunaObject& object, const Models::Skeleton& skeleton, float speed)
{
    if (object.action >= skeleton.actions.size())
        return;
    Models::AnimationState animation{object.action, object.frame, object.previousAction,
                                     static_cast<std::int16_t>(Math::FtolLow(object.previousFrame))};
    const auto before = Math::FtolLow(object.frame);
    const auto& action = skeleton.actions[object.action];
    if (action.keyCount > 1 && Math::FtolLow(static_cast<double>(object.frame) + speed) != before)
        object.previousFrame = static_cast<float>(before);
    static_cast<void>(Models::AdvanceAnimation(animation, action, speed, Models::AnimationScene::Other));
    object.frame = animation.frame;
    object.previousAction = animation.previousAction;
}
void FinalizeFauna(FaunaObject& object, const Kernel::StepTime& time)
{
    Effects::StepObjectAlpha(object.alphaTarget, object.alpha, object.ceiling, object.alphaMode, time);
}
} // namespace Client::Fauna
