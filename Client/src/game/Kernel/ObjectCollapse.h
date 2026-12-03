#pragma once

#include "Maps/MapId.h"

#include <cstdint>

// What the events' packets ask of 0x5ff960 (Events/ObjectCollapse.h), which the chaos box's price also reads.
namespace Client::Kernel
{
// 0x6c9dd8, 0x6c9dd4, 0x6c9ddc and 0x6c9de0 (.data −1, −1, −1 and −1.0f; 0x5ff910 resets them): the object collapse
// that 0x5ff930(map, type, count, delay) requests and 0x5ff960 performs on each live object of the step (0x606560),
// only with the three integers at 0 or more and the same current map. 0x606560 subtracts one from the count at the
// end of each step, also at −1.
struct ObjectCollapse
{
    Maps::MapId map = Maps::NoMap;
    std::int32_t type = -1;
    std::int32_t counter = -1;
    float delay = -1.0f;
};
} // namespace Client::Kernel
