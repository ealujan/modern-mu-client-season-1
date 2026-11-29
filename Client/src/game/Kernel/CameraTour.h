#pragma once

#include <array>
#include <cstdint>

#include <glm/ext/vector_float3.hpp>

// The data of Crywolf's camera tour, which the monsters' viewport, the HUD and the scene read. Its steps are
// Events/Crywolf/CameraTour.h.
namespace Client::Kernel
{
// The camera tour (CCameraMove, the 0x6e57a8 object in [0x6e5904]) that 0x403250 builds among the static
// initializers, with the values of 0x403300 (which also turn the selection around, 0x4c26f2, and stage 3). The fields
// follow the object's order (Events/Crywolf/CameraTour.h).
struct CameraTour
{
    // +0x4: where the tour camera is (0x4034e0), the one the game camera looks at while the tour runs (0x4034b0, from
    // 0x635ead).
    glm::vec3 position{};
    // +0x10: where the leg starts: the hero in the first (0x403430) and then the previous one's target (0x40357c).
    glm::vec3 start{};
    // +0x1c: where it goes (0x403d90, the cell's center: · 100 + 50).
    glm::vec3 target{};
    // +0x28: the heading, target − start, which 0x4034e0 normalizes (0x5fc800) every step.
    glm::vec3 direction{};
    // +0x34 (1): the new leg, which 0x403430 measures and 0x4034e0 clears.
    bool begin = true;
    // +0x35: the camera on its way (0x403d90); meanwhile the script does not run.
    bool moving = false;
    // +0x36 (1): arrived; the stage script runs with it and clears it when done (and 0x403d90 moves to the next leg).
    bool arrived = true;
    // +0x37 (1), +0x148 and +0x140: the clock of 0x404c90 (starts again on the call after the one that fires).
    // +0x140 is also the stage script's step: 0x404c90 advances it when it fires, 0x4039f0 and 0x403900 with their flag
    // and the script when a leg ends; 0x403d90 resets it to 0.
    bool timerRestart = true;
    // +0x38: per script character (key − 10000), whether it still turns toward its cell (0x403760); 0x403300 sets them
    // to 1.
    std::array<bool, 50> turning = []
    {
        std::array<bool, 50> all{};
        all.fill(true);
        return all;
    }();
    // +0x6a (1): the wait before starting, which 0x4033f0 clears after 5000 ms of timeGetTime with stage 2.
    bool waiting = true;
    // +0x6c: how far the camera has gone in the leg, by +0x74 per step; +0x70: the leg's length.
    float travelled = 0.0f;
    float distance = 0.0f;
    // +0x74 (100): the distance per step, from 0x403d90.
    float speed = 100.0f;
    // +0x78: per script character (key − 10000), how many times 0x403900 changed its action.
    std::array<std::int32_t, 50> actionCounts{};
    std::int32_t step = 0;
    // +0x144: the script stage (0x4035f0: 0 to 5), which 0x403d90 increments.
    std::int32_t scriptStage = 0;
    std::uint32_t timerStart = 0;
    // +0x14c (10000): the key of the next script character; 0x403d60 deletes from 10000 to this − 1 (0x510ff0).
    std::int32_t nextActorKey = 10000;
    // +0x150: what 0x403d40 adds up to 4 (stage 1 of the script); the game camera copies it to 0x7d3a0ec (0x635ed8).
    std::int32_t level = 0;
    // +0x154: the Crywolf stage that BD 00 leaves with 0x4033b0 (pkt[5]) after 0x42fe80.
    std::int32_t stage = 0;
    // +0x158: the tour cut short (Esc, 0x623edc) or finished (0x404bc6).
    bool skipped = false;
};
} // namespace Client::Kernel
