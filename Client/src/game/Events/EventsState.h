#pragma once

#include "Events/EventMapObject.h"
#include "Events/EventNoticeView.h"
#include "Events/EventWindowView.h"
#include "Kernel/BattleScores.h"
#include "Ui/DialogZones.h"
#include "Ui/WindowZones.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// The globals of Devil Square, Blood Castle and Chaos Castle (CL9 milestone 11) that only the events and the modules
// after them read. They start like the original's .data and .bss.
namespace Client::Events::Crywolf
{
struct CrywolfPorts;
} // namespace Client::Events::Crywolf

namespace Client::Events
{
struct EventsState
{
    // DAT_00723c60, the event object 0x447d70 builds. Empty like the .bss; only 0x447d70 frees it (0x447eb0), and only
    // to build another: leaving the event for a common map, it stays alive (Q-C320).
    std::optional<EventMapObject> eventObject{};
    // 0x6c634c (.data 0xff): the Chaos Castle area that 0x404e20 and 0x405e00 read (Q-C229); 0x404d60 sets it back to
    // 0xff.
    std::uint8_t chaosCastleArea = 0xff;
    // 0x6c634d (.data 1): the Chaos Castle trap armed. 0x4055b0 spends it on the first 3 seen; only Chaos Castle's 9B
    // (0x404e45, CL9 milestone 11) arms it again.
    std::uint8_t chaosCastleTrapArmed = 1;
    // 0x6c9328 (dword) and 0x6c932c (word), .data all 0xff: the three Muto numbers of 94 with type 0 and of 96
    // (0x4dd8f0, 0x4e4a22), read by the window of 0x78abb00.
    std::array<std::uint16_t, 3> mutoNumbers{0xffff, 0xffff, 0xffff};
    // 0x78ab078 (.bss 0): the 0x40 bytes of 9D (0x4e4ab9), which 0x94 with type 2 empties (0x4dd8f5).
    std::array<std::byte, 0x40> serial{};
    // 0x78ab9cc (.bss 0): the levels of Devil Square's six squares, {minimum, maximum}, written by its window's drawing
    // (0x5f5a3f, with the Magic Gladiator and Dark Lord table by the own record's class) and read by its step when one
    // is chosen (0x5e5a8b, Q-C1336).
    std::array<std::array<std::int32_t, 2>, 6> devilSquareLevels{};
    // The event windows' documents, without which their ported drawing draws, and each one's zones (in the order of
    // EventWindowLayer).
    const EventWindowPorts* windowPorts = nullptr;
    std::array<Ui::OpenWindowZones, 3> windowZones{};
    // Crywolf's documents and their zones, one for each CrywolfLayer.
    const Crywolf::CrywolfPorts* crywolfPorts = nullptr;
    std::array<Ui::OpenWindowZones, 2> crywolfZones{};
    // The opening of each window that its document drew last.
    std::array<std::uint32_t, 2> crywolfDrawnOpenings{};
    // The event notices' documents, without which nothing of them is drawn, and the war outcome's button's zones.
    const NoticePorts* noticePorts = nullptr;
    Ui::DialogZones noticeZones{};
    std::int32_t storm = 0;
    Kernel::BattleScores battleScores{};
};
} // namespace Client::Events
