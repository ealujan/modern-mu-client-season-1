#pragma once

#include <cstdint>

namespace Client::Assets
{
// Model 40 of Dungeon's objects (0x4fcbef, 0x61a136).
inline constexpr std::uint16_t DungeonModel = 0x28;
inline constexpr std::uint16_t BirdModel = 0xad;
inline constexpr std::uint16_t ButterflyModel = 0xae;
inline constexpr std::uint16_t BatModel = 0xaf;
inline constexpr std::uint16_t RatModel = 0xb0;
inline constexpr std::uint16_t Bug01Model = 0xb1;
inline constexpr std::uint16_t Fish01Model = 0xb2;
inline constexpr std::uint16_t Bug02Model = Fish01Model;
inline constexpr std::uint16_t Fish02Model = 0xb3;
inline constexpr std::uint16_t Fish04Model = 0xb5;
inline constexpr std::uint16_t Fish08Model = 0xb9;
inline constexpr std::uint16_t Fish09Model = 0xba;
inline constexpr std::uint16_t CrowModel = 0xbc;
inline constexpr std::uint16_t DarkHorseModel = 0xbf;
inline constexpr std::uint16_t DarkSpiritModel = 0xc0;
inline constexpr std::uint16_t RidingSpearModel = 0x10f;
inline constexpr std::uint16_t ScorpionModel = 0x148;
inline constexpr std::uint16_t Monster32Model = 0x171;
inline constexpr std::uint16_t Monster34Model = 0x173;
// 0x52cbf4..0x52cc04: the model effects whose model is in [0xad, 0x151) advance the common animation.
inline constexpr std::uint16_t FirstAnimatedModel = BirdModel;
inline constexpr std::uint16_t AnimatedModelsEnd = 0x151;
} // namespace Client::Assets
