#pragma once

#include "Tables/ModelSlot.h"

namespace Client::Assets
{
// Model 40 of Dungeon's objects (0x4fcbef, 0x61a136).
inline constexpr Tables::ModelSlot DungeonModel{0x28};
inline constexpr Tables::ModelSlot BirdModel{0xad};
inline constexpr Tables::ModelSlot ButterflyModel{0xae};
inline constexpr Tables::ModelSlot BatModel{0xaf};
inline constexpr Tables::ModelSlot RatModel{0xb0};
inline constexpr Tables::ModelSlot Bug01Model{0xb1};
inline constexpr Tables::ModelSlot Fish01Model{0xb2};
inline constexpr Tables::ModelSlot Bug02Model = Fish01Model;
inline constexpr Tables::ModelSlot Fish02Model{0xb3};
inline constexpr Tables::ModelSlot Fish04Model{0xb5};
inline constexpr Tables::ModelSlot Fish08Model{0xb9};
inline constexpr Tables::ModelSlot Fish09Model{0xba};
inline constexpr Tables::ModelSlot CrowModel{0xbc};
inline constexpr Tables::ModelSlot DarkHorseModel{0xbf};
inline constexpr Tables::ModelSlot DarkSpiritModel{0xc0};
inline constexpr Tables::ModelSlot RidingSpearModel{0x10f};
// The riders' helpers that 0x615700 loads from Skill\: Rider01.bmd (the Uniria's, 0x615eca), Rider02.bmd (the
// Dinorant's, 0x615f30) and the three Fenrir, fenril_black, fenril_red and fenril_blue (0x615f5c..0x615fc1).
inline constexpr Tables::ModelSlot Rider01Model{0xc6};
inline constexpr Tables::ModelSlot Rider02Model{0x110};
inline constexpr Tables::ModelSlot FirstFenrirModel{0x14a};
inline constexpr Tables::ModelSlot SecondFenrirModel{0x14b};
inline constexpr Tables::ModelSlot ThirdFenrirModel{0x14c};
inline constexpr Tables::ModelSlot ScorpionModel{0x148};
inline constexpr Tables::ModelSlot Monster32Model{0x171};
inline constexpr Tables::ModelSlot Monster34Model{0x173};
// 0x52cbf4..0x52cc04: the model effects whose model is in [0xad, 0x151) advance the common animation.
inline constexpr Tables::ModelSlot FirstAnimatedModel = BirdModel;
inline constexpr Tables::ModelSlot AnimatedModelsEnd{0x151};
} // namespace Client::Assets
