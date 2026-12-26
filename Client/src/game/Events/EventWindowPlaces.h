#pragma once

#include "Render/ReferenceScreen.h"
#include "Tables/ItemCode.h"

#include <array>
#include <cstddef>
#include <cstdint>

// The numbers of the event NPC windows (0x5f58f0) and of the chips' window (0x5f6550) that their fills and their
// steps share: places, sizes, levels and limits.
// The event NPC windows (0x5f58f0). The corner of the right-hand NPC windows (0x78aba28 and 0x78aba2c).
namespace Client::Events::EventNpcPlaces
{
inline constexpr std::int32_t WindowLeft = 0x104;
inline constexpr std::int32_t WindowTop = 0;
// The buttons: Interface\... 0xf0, 140 wide (0x6b8ca8) from x + 25 (0x6b8808).
inline constexpr double ButtonLeft = 25.0;
inline constexpr float ButtonWidth = 140.0f;
// Devil Square: from y + 187 (0x6ba638), in steps of 40 (0x6b8bf4), 35 high (0x6b8974); six.
inline constexpr double SquareTop = 187.0;
inline constexpr double SquareStep = 40.0;
inline constexpr float SquareHeight = 35.0f;
inline constexpr std::size_t SquareCount = 6;
// Blood Castle: from y + 170 (0x6b899c), in steps of 35, 30 high (0x41f00000 and 0x6b8858); seven.
inline constexpr double BridgeTop = 170.0;
inline constexpr double BridgeStep = 35.0;
inline constexpr float BridgeHeight = 30.0f;
inline constexpr std::size_t BridgeCount = 7;
using LevelRange = std::array<std::int32_t, 2>;
// 0x6ba528: the seven bridges and, seven later, those of the Magic Gladiator and the Dark Lord.
inline constexpr std::array<LevelRange, BridgeCount * 2> BridgeLevels{{{15, 80},
                                                                       {81, 130},
                                                                       {131, 180},
                                                                       {181, 230},
                                                                       {231, 280},
                                                                       {281, 330},
                                                                       {331, 400},
                                                                       {10, 60},
                                                                       {61, 110},
                                                                       {111, 160},
                                                                       {161, 210},
                                                                       {211, 260},
                                                                       {261, 310},
                                                                       {311, 400}}};
// The 0x554180 boxes in 640 × 480: the Devil Square lines (0x74), the titles and the Blood Castle lines (0x78) and the
// bottom texts (0x82).
inline constexpr std::uint32_t SquareBox = 0x74;
inline constexpr std::uint32_t TitleBox = 0x78;
inline constexpr std::uint32_t StoryBox = 0x82;
} // namespace Client::Events::EventNpcPlaces

// The chips' window (0x5f6550).
namespace Client::Events::EventChipPlaces
{
// The window's corner (0x5f658d), the inventory's: the fill writes it to 0x78a5a14 and 0x78a5a10.
inline constexpr std::int32_t WindowLeft = 0x1c2;
inline constexpr std::int32_t WindowTop = 0;
inline constexpr std::int32_t WindowRight = Render::ReferenceWidth;
inline constexpr std::int32_t WindowBottom = 0x1b1;
// The buttons: Interface\... 0xf0, 120 wide (0x42f00000) from x = 485 (0x6ba6a4 in the drawing, 0x1e5 in the step).
inline constexpr std::int32_t ButtonLeft = 0x1e5;
inline constexpr std::int32_t ButtonWidth = 0x78;
// Window 4's at y 220 (0x6ba69c), 24 high; the others' at 231 (0x6ba694), 22 high.
inline constexpr std::int32_t MutoButtonTop = 0xdc;
inline constexpr std::int32_t MutoButtonHeight = 0x18;
inline constexpr std::int32_t ChipButtonTop = 0xe7;
inline constexpr std::int32_t ChipButtonHeight = 0x16;
// The serial number entry: it starts at 450 (0x43e10000) + 35 (0x6b8974) and the corner's y + 250 (0x6b8920); the
// confirm button stands at the y + 290 the step looks at (0x6ba63c).
inline constexpr float SerialLeft = 450.0f;
inline constexpr float SerialShift = 35.0f;
inline constexpr float SerialTop = 250.0f;
inline constexpr float ConfirmStepTop = 290.0f;
// 0x5e72ac and 0x5e74af: the close button (0x19, 0x18b from the inventory's corner, 24 × 24).
inline constexpr std::int32_t CloseLeft = 0x19;
inline constexpr std::int32_t CloseTop = 0x18b;
inline constexpr std::int32_t CloseSize = 0x18;
// 0x5f7131 and 0x5f7150: the two 3D items at (540, 298) and (540, 333).
inline constexpr std::int32_t ItemLeft = 540;
inline constexpr std::array<std::int32_t, 2> ItemTops{298, 333};
// The longest serial number: the EDIT's limit and what the step reads of it.
inline constexpr std::size_t SerialLimit = 0xc;
// The Rena and the stone (14/21, level 0 and 1) that windows 1 and 2 count and register.
inline constexpr Tables::ItemCode ChipItem = Tables::ItemCodes::Rena;
inline constexpr std::int32_t StoneLevel = 1;
} // namespace Client::Events::EventChipPlaces
