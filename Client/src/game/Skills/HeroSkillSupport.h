#pragma once

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Combat/ActorCombat.h"
#include "Models/LogicalAccess.h"
#include "Skills/HeroSkills.h"
#include "Tables/ModelSlot.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Kernel
{
class WorldState;
struct ActorState;
} // namespace Client::Kernel

// What the class branches of 0x57cfc0 and 0x55cbc0 do inline, with no address of their own, when sending (06, "Usar
// una skill"). All with UseTheHeroSkill's context.
namespace Client::Skills
{

// The "webzen" strings (0x6c91ac..0x6c9254 in 0x57cfc0 and 0x6c8fb0..0x6c8fc0 in 0x55cbc0): the inline strstr on the
// published hero's name (+0x1d9, with the strlen that runs on into +0x1e3). With the name, the branch does not send and
// continues with what comes after the send.
[[nodiscard]] bool HasTheSilentName(const Kernel::WorldState& world);

// The inline turning D3 (0x55d4ef.., like a step's SendMove): C1 06 D3 X Y (heading << 4), with the XOR32 and no C3
// (SendTheSkillPacket, no rand()), the heading of `angle` as DirectionFromAngle. An angle that cannot be written cuts
// with `where`.
[[nodiscard]] Core::Expected<void, std::string> SendTheTurn(std::uint8_t x, std::uint8_t y, float angle,
                                                            const HeroSkillContext& context, std::string_view where);

// What 0x4f5290, 0x4f3f80 and 0x4ea030 read from the branches: the world, the rand(), Player.bmd and Item.bmd
// (without the model library, like 0x5650c0's context from MoveHero).
[[nodiscard]] Combat::ActorCombatContext CombatContextOf(const HeroSkillContext& context);

// An access to the own record, and one to the entry of `skill` in Skill.bmd's table.
[[nodiscard]] Models::LogicalAccess OwnAccess(const HeroSkillContext& context);
[[nodiscard]] Models::LogicalAccess EntryAccess(const HeroSkillContext& context, std::uint8_t skill);

// 0x561c50 (Items::CheckTheArrows) with the context's services, or without them.
[[nodiscard]] Core::Expected<bool, std::string> TheQuiverHasArrows(const HeroSkillContext& context);

// The mount of +0x318 outside the safe zone (+0x3e2).
[[nodiscard]] bool Riding(const Kernel::ActorState& actor, Tables::ModelSlot mount);

// `actor`'s pool slot (0x743a16c), or the pool size if it is not one of its characters (0x558eb0 compares it with the
// published hero).
[[nodiscard]] std::size_t SlotOf(const Kernel::WorldState& world, const Kernel::ActorState& actor);

// 0x69fd3c's low byte, or nothing where ftol leaves the portable profile.
[[nodiscard]] std::optional<std::uint8_t> LowByteOf(double value);

struct SkillCell
{
    std::uint8_t x = 0;
    std::uint8_t y = 0;
};

// The hero's logical cell for the 1E and the path: Y (+0x420) before X (+0x41c), 4 + 4 rand().
[[nodiscard]] SkillCell ReadTheHeroCell(Kernel::ActorState& hero, const HeroSkillContext& context);

// 0x4eac00(X, Y, x, y, +0x3e8, distance) from the hero's cell: Y and X opened and closed first (8 rand()). With a
// path, +0x378 at 1; `withType` also sets +0x379 to 5 (the arrival's 0x55cbc0, 0x5650c0). Without a path, nothing.
// With the goal outside 0..255, which PathFinding2 takes as a linear index (the next row, or past the 65536 WORDs),
// MuRet drops the path after the reads of the hero's cell, as with no path (08, P-C256).
[[nodiscard]] Core::Expected<void, std::string> WalkToward(Kernel::ActorState& hero, std::int32_t goalX,
                                                           std::int32_t goalY, float distance, bool withType,
                                                           const HeroSkillContext& context, std::string_view where);

// The published hero's X (+0x41c) and Y (+0x420), each opened and closed, and the turning D3 with its angle: 0x55d4a9..
// 0x55d4e4 (and 0x55e150.., 0x55f409..) in 0x55cbc0, 0x55fac2..0x55ffcf in 0x55faa0.
[[nodiscard]] Core::Expected<void, std::string> TurnThePublishedHero(const HeroSkillContext& context,
                                                                     std::string_view where);

// The inline C1 06 19 of 0x55cbc0 (0x55cd47..0x55d499, 0x55d9da..0x55e133) and 0x55faa0 (0x56018f.., 0x5608fd.. and
// 0x56109a..): without "webzen" in the published hero and with the brake (which with 0x28 does not brake), with the
// target's key.
[[nodiscard]] Core::Expected<void, std::string> StrikeTheTarget(std::uint8_t skill, const Kernel::ActorState& target,
                                                                const HeroSkillContext& context,
                                                                std::string_view where);

// The skill of the own record's `slot`, with the record opened and closed (0x55cbe4..0x55cc9a, 0x55ffd6..0x560080).
[[nodiscard]] std::uint8_t ReadTheSlotSkill(const HeroSkillContext& context, std::size_t slot);

// 0x69fd3c's low dword, or an error where ftol leaves the portable profile.
[[nodiscard]] Core::Expected<std::int32_t, std::string> Ftol(double value, std::string_view where);

// 0x5ae300(x, y, targetX, targetY), also inline at 0x58314f..0x58319c: the target's cell minus (x, y) in 32 bits, each
// axis between −8 and 7; X + 8 on top and Y − 8 below with the AND. The caller keeps the low byte.
[[nodiscard]] std::uint8_t TowardsTheTarget(std::int32_t x, std::int32_t y, std::int32_t targetX, std::int32_t targetY);
} // namespace Client::Skills
