#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The event notices' fills (CL9 milestone 11, phase 2; interface step 6, family 8): each runs at its point of the 2D
// pass with its reads, writes and rand() in the original's order, and hands a view to EventsState::noticePorts.
namespace Client::Events
{
struct EventsState;

// Stage 11, the event object ([0x723c60]): 0x40bab0's 30-second countdown (+8 from 1 to 14), then its method +4:
// 0x40c2d0 (Blood Castle, maps 11 to 17, +0x10 at 1, 2 or 5) and 0x405090 (Chaos Castle, maps 18 to 23, +0x10 from 6
// to 8), with +0x18 (the time) at 1 or more: the points of +0x20 and +0x1c, 865 and the time (0x40bbf0). Chaos Castle
// then picks the trap area (0x6c634c) by +0x20. Devil Square (0x40bdb0) is a ret.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheEventObject(Ui::GameHudContext& context,
                                                                            EventsState& events);

// 0x5a7eb0, after the HUD even when hidden (0x637668): the F3 22 time with at most 10 minutes, centred on half the
// world's width (0x5bb8d0, with its rand()), and the F3 24 war outcome.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheEventTimeAndOutcome(Ui::GameHudContext& context,
                                                                                    EventsState& events);
} // namespace Client::Events
