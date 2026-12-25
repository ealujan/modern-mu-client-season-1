#pragma once

#include "Core/Expected.h"
#include "Events/EventWindowView.h"
#include "GameApi.h"
#include "Render/ReferenceScreen.h"
#include "Tables/ItemCode.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The places of the event NPC windows (0x5f58f0), which their fills, their ported drawing and their steps share. The
// corner of the right-hand NPC windows (0x78aba28 and 0x78aba2c).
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
// The rows' texts from their button's corner.
inline constexpr std::int32_t SquareTextLeft = 0xc;
inline constexpr std::int32_t BridgeTextLeft = 0xa;
inline constexpr std::int32_t RowTextTop = 0xc;
// The title and the bottom texts, from the window's corner.
inline constexpr std::int32_t TitleLeft = 0x23;
inline constexpr std::int32_t TitleTop = 0xc;
inline constexpr std::int32_t StoryLeft = 0x1e;
inline constexpr std::int32_t SquareStoryTop = 0x41;
inline constexpr std::int32_t BridgeStoryTop = 0x40;
inline constexpr std::int32_t StoryStep = 0x14;
// The 0x554180 boxes in 640 × 480: the Devil Square lines (0x74), the titles and the Blood Castle lines (0x78) and the
// bottom texts (0x82).
inline constexpr std::uint32_t SquareBox = 0x74;
inline constexpr std::uint32_t TitleBox = 0x78;
inline constexpr std::uint32_t StoryBox = 0x82;
} // namespace Client::Events::EventNpcPlaces

// The places of the chips' window (0x5f6550), which its fill, its ported drawing and its step share.
namespace Client::Events::EventChipPlaces
{
// The window's corner (0x5f658d), the inventory's: the drawing writes it to 0x78a5a14 and 0x78a5a10.
inline constexpr std::int32_t WindowLeft = 0x1c2;
inline constexpr std::int32_t WindowTop = 0;
inline constexpr std::int32_t WindowRight = Render::ReferenceWidth;
inline constexpr std::int32_t WindowBottom = 0x1b1;
inline constexpr std::int32_t TitleLeft = 0x23;
inline constexpr std::int32_t TitleTop = 0xc;
// The buttons: Interface\... 0xf0, 120 wide (0x42f00000) from x = 485 (0x6ba6a4 in the drawing, 0x1e5 in the step).
inline constexpr std::int32_t ButtonLeft = 0x1e5;
inline constexpr std::int32_t ButtonWidth = 0x78;
// Window 4's at y 220 (0x6ba69c), 24 high; the others' at 231 (0x6ba694), 22 high.
inline constexpr std::int32_t MutoButtonTop = 0xdc;
inline constexpr std::int32_t MutoButtonHeight = 0x18;
inline constexpr std::int32_t ChipButtonTop = 0xe7;
inline constexpr std::int32_t ChipButtonHeight = 0x16;
// The serial number entry: the drawing starts at 450 (0x43e10000) + 35 (0x6b8974) and the corner's y + 250
// (0x6b8920); the confirm button goes 40 (0x6b8bf4) lower, at the y + 290 the step looks at (0x6ba63c).
inline constexpr float SerialLeft = 450.0f;
inline constexpr float SerialShift = 35.0f;
inline constexpr float SerialTop = 250.0f;
inline constexpr float ConfirmBelow = 40.0f;
inline constexpr float ConfirmStepTop = 290.0f;
// 0x5f6895: the texts centered at x + 56.5 (0x6ba68c).
inline constexpr float SerialTextShift = 56.5f;
// 0x5f68a4..0x5f68fb: 893, 916, 917 and 894 this far above the entry's top.
inline constexpr std::array<std::int32_t, 4> SerialTextAbove{0x28, 0xf, 5, 0x19};
// 0x5f6b1f..0x5f6b42: the confirm button's text at (x + 60, y + 5).
inline constexpr float ConfirmTextLeft = 60.0f;
inline constexpr float ConfirmTextTop = 5.0f;
// 0x5f6b3c..0x5f6b4a: the top buttons' text, centered at x 0x221 and at y 0xe1 (window 4) or 0xec.
inline constexpr std::int32_t ButtonTextLeft = 0x221;
inline constexpr std::int32_t MutoButtonTextTop = 0xe1;
inline constexpr std::int32_t ChipButtonTextTop = 0xec;
// 0x5f6c6c..0x5f6c93: each type's texts, centered at x + 95 (0x6b87e4) from y + 100 (0x6b86b4), in steps of 15; with
// 3 and 4 from y + 70 (0x6ba1b0). The 9D result, 0x104 lower (and a shadow at x + 1, y + 0x105).
inline constexpr float TypeTextLeft = 95.0f;
inline constexpr float TypeTextTop = 100.0f;
inline constexpr float LowTypeTextTop = 70.0f;
inline constexpr std::int32_t TypeTextStep = 0xf;
inline constexpr std::size_t TypeTextCount = 4;
inline constexpr std::int32_t SerialResultBelow = 0x104;
// 0x5f6ef4 and 0x5f6f72: the labels at x 0x1e5 (y 0x122 and 0x145) and the counts at x 0x230 (y 300 or 335; with 5,
// 290 and 325, 0x6ba63c and 0x6b8978).
inline constexpr std::int32_t LabelLeft = 0x1e5;
inline constexpr std::array<std::int32_t, 2> LabelTops{0x122, 0x145};
inline constexpr std::int32_t CountLeft = 0x230;
inline constexpr std::array<float, 2> CountTops{300.0f, 335.0f};
inline constexpr std::array<float, 2> FifthCountTops{290.0f, 325.0f};
// 0x5e72ac and 0x5e74af: the close button (0x19, 0x18b from the inventory's corner, 24 × 24).
inline constexpr std::int32_t CloseLeft = 0x19;
inline constexpr std::int32_t CloseTop = 0x18b;
inline constexpr std::int32_t CloseSize = 0x18;
// The longest serial number: the EDIT's limit and what the step reads of it.
inline constexpr std::size_t SerialLimit = 0xc;
// The Rena and the stone (14/21, level 0 and 1) that windows 1 and 2 count and register.
inline constexpr Tables::ItemCode ChipItem = Tables::ItemCodes::Rena;
inline constexpr std::int32_t StoneLevel = 1;
} // namespace Client::Events::EventChipPlaces

namespace Client::Events
{
struct EventsState;
} // namespace Client::Events

namespace Client::Tables
{
struct TablesState;
} // namespace Client::Tables

namespace Client::Events
{
// What the windows' turn reads and writes of the game, in its order and with its rand(), into the view; they draw
// nothing. A failed fill keeps the writes made before it.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheDevilSquare(Ui::GameHudContext& context,
                                                                            EventsState& events, EventNpcView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheBloodCastle(Ui::GameHudContext& context,
                                                                            EventNpcView& view);
// With 0x78abb00 other than 0. The title is the name `tables` gives NPC 236; without them, the context's.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheChips(Ui::GameHudContext& context, EventsState& events,
                                                                      EventChipView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheChips(Ui::GameHudContext& context,
                                                                      const EventsState& events,
                                                                      const Tables::TablesState& tables,
                                                                      EventChipView& view);
} // namespace Client::Events
