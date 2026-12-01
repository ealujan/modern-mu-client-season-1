#include "MapScripts/CastleSiege/CastleSiegeObjectState.h"

#include "Kernel/WorldObject.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace Client::MapScripts::CastleSiege
{
CastleStateGroup CastleStateGroupOf(std::int16_t type)
{
    // 0x42b480: the signed16 selection comes before the getter and is not re-evaluated after it.
    constexpr std::array<std::int16_t, 20> VisibleWhenNonzero{4,  11, 37, 41, 43, 44, 45, 46, 47, 48,
                                                              67, 68, 69, 71, 72, 73, 74, 75, 76, 88};
    constexpr std::array<std::int16_t, 16> HiddenWhenNonzero{16, 38, 39, 40, 50, 58, 59, 78,
                                                             80, 81, 82, 83, 84, 85, 86, 87};
    if (std::find(VisibleWhenNonzero.begin(), VisibleWhenNonzero.end(), type) != VisibleWhenNonzero.end())
    {
        return CastleStateGroup::VisibleWhenNonzero;
    }
    if (std::find(HiddenWhenNonzero.begin(), HiddenWhenNonzero.end(), type) != HiddenWhenNonzero.end())
    {
        return CastleStateGroup::HiddenWhenNonzero;
    }
    return CastleStateGroup::None;
}

void ApplyCastlePredicate(Kernel::WorldObject& object, std::uint8_t state, bool hideWhenNonzero)
{
    const bool hidden = hideWhenNonzero ? state != 0 : state == 0;
    constexpr std::int16_t NoHiddenMesh = -1;
    object.state.hiddenMesh = hidden ? Kernel::HiddenObject : NoHiddenMesh;
}

void ApplyCastleSiegeObjectState(Kernel::WorldObject& object, std::uint8_t siegeState)
{
    const CastleStateGroup group = CastleStateGroupOf(object.type);
    if (group == CastleStateGroup::None)
    {
        return;
    }
    // 0x42b480's native DWORD store happens AFTER the getter and overwrites the previous value.
    ApplyCastlePredicate(object, siegeState, group == CastleStateGroup::HiddenWhenNonzero);
}
} // namespace Client::MapScripts::CastleSiege
