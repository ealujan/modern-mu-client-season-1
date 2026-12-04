#pragma once

#include <cstdint>

// The Skill.bmd rows (SkillTable.h) that several modules compare a skill with, named as the file names them.
namespace Client::Tables
{
inline constexpr std::uint8_t PoisonSkill = 0x1;
inline constexpr std::uint8_t EnergyBallSkill = 0x11;
inline constexpr std::uint8_t TripleShotSkill = 0x18;
// Items 0x180b and 0x1a1d name the skill this one plus their level.
inline constexpr std::uint8_t SummonGoblinSkill = 0x1e;
inline constexpr std::uint8_t NovaSkill = 0x28;
inline constexpr std::uint8_t FlameOfEvilSkill = 0x32;
inline constexpr std::uint8_t PenetrationSkill = 0x34;
inline constexpr std::uint8_t FireSlashSkill = 0x37;
// 0x3a and 0x3b have no name in the file: the Nova while it charges (0x57d179), and the other skill whose kill pushes
// the body as the Nova's does (0x4fbc1e, 0x4d0ab3).
inline constexpr std::uint8_t NovaChargeSkill = 0x3a;
inline constexpr std::uint8_t SecondPushSkill = 0x3b;
inline constexpr std::uint8_t EarthshakeSkill = 0x3e;
// 0x43 to 0x48: the siege skills, from the stun to the dispel (their names are Korean in the file).
inline constexpr std::uint8_t StunSkill = 0x43;
inline constexpr std::uint8_t FirstSiegeSkill = StunSkill;
inline constexpr std::uint8_t LastSiegeSkill = 0x48;
inline constexpr std::uint8_t ThunderBlastSkill = 0x4c;
// A skill byte that holds no skill.
inline constexpr std::uint8_t NoSkill = 0xff;
} // namespace Client::Tables
