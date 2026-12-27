#pragma once

#include <cstdint>
#include <string_view>

#include "Core/Expected.h"
#include "Events/Crywolf/CrywolfView.h"
#include "GameApi.h"
#include "Ui/Widget.h"

#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Kernel
{
struct CrywolfInterface;
} // namespace Client::Kernel

namespace Client::Events
{
struct EventsState;
} // namespace Client::Events

// The Crywolf interface (CL9 milestone 11, phase 3; 06 § La interfaz de Crywolf): 0x4365c0, HUD child 21 (0x5a74d4),
// *static*, and the altar's contract, 0x436240, HUD child 26 (0x5a74ed). GS 0.97 has no Crywolf: they are filled by
// BD 00 and BD 02 to 09 (Events/In/EventPackets), with the client's ASM as oracle; what the VM has to confirm is in 08
// (P-C298).
namespace Client::Events::Crywolf
{
// The original's boxes of the pieces' buttons, what a document without a zone keeps. The game tests them without their
// edges.
inline constexpr Ui::Rect ResultsButtonBox{.x = 300, .y = 300, .width = 54, .height = 30};
inline constexpr Ui::Rect ContractRefuseBox{.x = 330, .y = 250, .width = 54, .height = 30};
inline constexpr Ui::Rect ContractAcceptBox{.x = 250, .y = 250, .width = 54, .height = 30};
inline constexpr Ui::Rect ContractConfirmBox{.x = 290, .y = 250, .width = 54, .height = 30};
// The zones' names in the documents: crywolf's button, and the contract's.
inline constexpr std::string_view ConfirmZone = "aceptar";
inline constexpr std::string_view RefuseZone = "no";
inline constexpr std::string_view AcceptZone = "si";

// Strictly inside, on every side.
[[nodiscard]] inline bool StrictlyInside(const Ui::Rect& box, int x, int y)
{
    return x > box.x && x < box.x + box.width && y > box.y && y < box.y + box.height;
}

// 0x4365c0: 0x620a00(1) and, in this order,
//   - with 0x723bf9 at 1, the results: titles 680, 681, 1973 and 1977 and the five rows (place, name, class and points,
//     without those with points at −1), text 2000 and 2001 (or 2009 and 2010) and the button, which with the mouse over
//     it and 0x723bdc at 5 closes the window;
//   - with the notice (0x6c73d1) at 0 or more, the banner 0x6b6 + 0x6c73dc entering, staying and leaving, and the rank
//     with its letter and the nine digits of the experience;
//   - with the stage at 3 or 4 in map 34, the state: the frame, the five altars, the Balgass bar, the clock
//     (0x6218f0), the light and the tips of 0x430180 (with stage 3); ends with 0x620980.
// Without the state it does not return to 0x620980 and the blend stays at normal. Writes into the world's
// Crywolf().ui: the banner, bar, clock and tip counts. What it read goes to the port of Events' state (CrywolfView).
// Stops only without a Text.bmd text or with one that does not fit the 300-byte stack buffer: then nothing is shown,
// and the writes made before stay.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheCrywolfInterface(Ui::GameHudContext& context,
                                                                                 EventsState& events);

// 0x436240: with the stage at 3 or 4 (0x435a00) in map 34 (0x4303c0) it leaves the text in 0xff1594ff over 0 for the
// rest of the HUD, and with 0x723a44 at 1 or 2 shows the altar contract window (0x436274..0x43656f, phase 4): the No
// and the Yes (with 1) or the OK (with 2), which with the mouse over them and their number in 0x723bdc (1, 2 or 3)
// close the window, and the two lines of 0x723a48 with 0x623690. 0x435b00 opens it (Events/Crywolf/CrywolfContract).
// Writes into the world's Crywolf().ui. No rand().
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheCrywolfContract(Ui::GameHudContext& context,
                                                                                EventsState& events);

// Whether the mouse, in the Hud canvas's units, is inside the results' button: its document's box once it drew them.
[[nodiscard]] GAME_API bool OverTheResultsButton(const Kernel::CrywolfInterface& ui, const EventsState& events,
                                                 std::int32_t x, std::int32_t y);

// The button's box: its document's once it drew the window as it last opened, otherwise `original`.
[[nodiscard]] GAME_API Ui::Rect DrawnBoxOr(const EventsState* events, CrywolfLayer layer, std::uint32_t openings,
                                           std::string_view zone, Ui::Rect original);
} // namespace Client::Events::Crywolf
