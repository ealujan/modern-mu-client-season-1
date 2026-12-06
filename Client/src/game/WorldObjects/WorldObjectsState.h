#pragma once

#include "Kernel/WorldObject.h"
#include "Particles/Sprites.h"

#include <cstdint>
#include <vector>

namespace Client::WorldObjects
{
struct WorldObjectsState
{
    Kernel::ObjectModelStepState modelState{};
    // 0x5763538 (.bss 0): 0x6046a0's counter, which wraps from 1 to 41 at the start of each objects' drawing, in the
    // login, the selection and the game (0x6046be..0x6046ce). Only Crywolf's 0x29 reads it.
    std::int32_t drawCounter = 0;
    // 0x723c4c, .bss 0: the system time (timeGetTime) of Land of Trials' last 0x1ef ambience (0x44016b).
    std::uint32_t trialsAmbientTime = 0;
    // The sprites the last drawn frame's 0x602ed0 created, drawn again on the draws until the next one.
    std::vector<Particles::Sprite> sampledSprites;
};
} // namespace Client::WorldObjects
