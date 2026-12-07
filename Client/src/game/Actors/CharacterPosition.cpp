#include "Actors/CharacterPosition.h"

#include "Kernel/StepTime.h"
#include "Maps/MapId.h"
#include "Math/OriginalRotation.h"
#include "Math/RoundedMath.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <functional>

namespace Client::Actors
{
namespace
{
// 0x508a80; FP profile of ADR 0012.
constexpr Tables::ModelSlot FloatingItem = Tables::ItemModels::HornOfDinorant;
constexpr std::uint16_t BobbingType = 0x0154;
constexpr Maps::MapId NoMap = Maps::NoMap;
constexpr Maps::MapId FirstHighMap = Maps::TarkanMap;
constexpr Maps::MapId SecondHighMap = Maps::IcarusMap;
constexpr double FloatingOffset = 30.0;
constexpr double HighFloatingOffset = 90.0;
constexpr double BobbingAmplitude = 70.0;
constexpr float PhaseIncrement = std::bit_cast<float>(0x3e19999au);

double HeightOffset(CharacterPositionState state)
{
    // The map is a snapshot taken after accumulating XYZ; the other two filters short-circuit.
    const Maps::MapId map = state.map.get();
    if (map == NoMap || Tables::ModelSlot{state.item.get()} != FloatingItem || state.safeZone.get() != 0)
    {
        return 0.0;
    }
    return map == FirstHighMap || map == SecondHighMap ? HighFloatingOffset : FloatingOffset;
}
} // namespace

bool TryUpdateCharacterPosition(CharacterPositionState state, const std::function<double()>& speed,
                                const std::function<double(float, float)>& height, const Kernel::StepTime& time,
                                float snapped)
{
    const auto matrix = Math::OriginalAngleMatrix(state.angles);
    assert(speed);
    const float stride = time.Rate(static_cast<float>(speed())); // 0x508a80
    const float forward = -time.StrideLeft(stride, snapped);     // 0x508a80
    const glm::vec3 delta = Math::OriginalVectorRotate({0.0f, forward, 0.0f}, matrix);
    const auto x = static_cast<float>(static_cast<double>(delta.x) + static_cast<double>(state.position.x));
    state.position.x = x;
    const auto y = static_cast<float>(static_cast<double>(delta.y) + static_cast<double>(state.position.y));
    state.position.y = y;
    state.position.z = static_cast<float>(static_cast<double>(delta.z) + static_cast<double>(state.position.z));
    const double offset = HeightOffset(state);
    if (!height)
    {
        return false;
    }
    const double terrainHeight = height(x, y);
    // The type CMP comes before the height store: the query can modify it through an alias.
    const bool bobbing = state.type.get() == BobbingType;
    state.position.z = static_cast<float>(offset == 0.0 ? terrainHeight : terrainHeight + offset);
    if (bobbing)
    {
        const auto sine = static_cast<float>(Math::RoundedSin(static_cast<double>(state.phase)));
        const double product = std::fabs(static_cast<double>(sine)) * BobbingAmplitude;
        state.position.z = static_cast<float>((static_cast<double>(state.position.z) - product) + BobbingAmplitude);
    }
    const float phaseIncrement = time.Rate(PhaseIncrement); // 0x508a80
    state.phase = static_cast<float>(static_cast<double>(state.phase) + static_cast<double>(phaseIncrement));
    return true;
}

void UpdateCharacterPosition(CharacterPositionState state, const std::function<double()>& speed,
                             const std::function<double(float, float)>& height, const Kernel::StepTime& time)
{
    assert(height);
    static_cast<void>(TryUpdateCharacterPosition(state, speed, height, time));
}
} // namespace Client::Actors
