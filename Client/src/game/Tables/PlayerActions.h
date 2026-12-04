#pragma once

#include "GameApi.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// The reader does not write an action's speed (Q-C87): 0x60dbe0 sets it by hand at the end, after Shadow
// (0x60f335..0x60f754), in keys per 40 ms step (Client/docs/research/06-render-escenas-y-ui.md, "Cuánto avanza la
// animación").
namespace Client::Tables
{
// A character's action: a Player.bmd action number, one byte on the wire.
using PlayerAction = std::uint8_t;

// One write of 0x60dbe0: the same speed for actions `first` to `last`, a loop or a single instruction of the original.
struct ActionSpeedWrite
{
    std::uint8_t first = 0;
    std::uint8_t last = 0;
    float speed = 0.0f;
};

// The 181 writes, in the original's order and grouped as it writes them: 47 instructions. Later ones overwrite
// earlier ones.
[[nodiscard]] GAME_API std::span<const ActionSpeedWrite> PlayerActionSpeeds();

// std::nullopt if no write touches `action`: 57 of the 205 keep whatever was on the heap (Q-C87, P-C14 a).
[[nodiscard]] GAME_API std::optional<float> PlayerActionSpeed(std::size_t action);

// The ones that do not repeat and stay on the last key: 0x60dbe0 sets their +0 to 1 (0x60f54c..0x60f585), in this
// order.
inline constexpr std::array<PlayerAction, 4> PlayerActionsWithoutRepeat = {195, 196, 193, 68};

// The Player.bmd actions more than one function names. Windows are inclusive.
// 0x512a30 and 0x513100 do not stand the character (0x4f2250) inside either window (0x512ba1..0x512bcd,
// 0x5130cc..0x513124); 0x4f9e61 holds the 0x20a's frame inside the first.
inline constexpr PlayerAction FirstBusyAction = 0x22;
inline constexpr PlayerAction LastBusyAction = 0x97;
inline constexpr PlayerAction FirstEmoteAction = 0xc5;
inline constexpr PlayerAction LastEmoteAction = 0xcc;
// Walking and running: the footsteps (0x508668) and the objects a walking hero pushes (0x438ad0, 0x52f550).
inline constexpr PlayerAction FirstWalkAction = 0x0d;
inline constexpr PlayerAction LastWalkAction = 0x21;
// Flying, and flying with a bow in the right hand: no footstep, and the wings' fast keys.
inline constexpr PlayerAction FirstFlyingAction = 0x1e;
inline constexpr PlayerAction SecondFlyingAction = 0x1f;
// Riding the horse: its footsteps and its dust.
inline constexpr PlayerAction HorseWalkAction = 0x4b;
// A player hit back (0x4f53a0) or pushed by the wizard's skill (0x524b03).
inline constexpr PlayerAction ShockAction = 0xc2;
// Sitting down: the sitting flag (0x4f2416) and Crywolf's altar (0x4e11cc).
inline constexpr PlayerAction SittingAction = 0xca;
// Standing, from 1 to 12 (0x576a84..0x576a94); 3 with a one-handed weapon (0x4f2250).
inline constexpr PlayerAction FirstStandAction = 0x1;
inline constexpr PlayerAction OneHandedStandAction = 0x3;
inline constexpr PlayerAction LastStandAction = 0xc;
// 0x599ed0: the last action of most skills on foot; on a mount, the mount's own (0x594dee..0x599d45).
inline constexpr PlayerAction SkillOnFootAction = 0x3f;
// 0x50f828: the Dark Lord's two actions with effects.
inline constexpr PlayerAction DarkLordHighAction = 0x51;
inline constexpr PlayerAction DarkLordLowAction = 0x5b;
// The spin, trailed from its first frame (0x4fceea..0x4fcf04).
inline constexpr PlayerAction SpinAction = 0x8d;
// 0x4cee1d: 0x4ea030(striker, 0x96).
inline constexpr PlayerAction MagicAttackAction = 0x96;
// 0x4de145: 0x4ea030(character, 0xb8) after 0x513100.
inline constexpr PlayerAction ClassPrizeAction = 0xb8;
// The gestures with no elf's own (0x576a9d..0x576abc): the first ends a hostility (0x409669), the last starts a guild
// war (0x4d8467) and enters Blood Castle (0x5111a0).
inline constexpr PlayerAction FirstSharedGestureAction = 0xb7;
inline constexpr PlayerAction LastSharedGestureAction = 0xc0;
// Dying: the first of the actions that stay on their last key.
inline constexpr PlayerAction FirstDeathAction = 0xc3;
} // namespace Client::Tables
