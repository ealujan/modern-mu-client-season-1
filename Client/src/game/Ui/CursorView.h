#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Input/InputState.h"

#include <cstdint>
#include <functional>

// The game cursor as plain data (interface step 6, family 10): what 0x5ac2d0 draws, filled by Hud::FillTheGameCursor
// in the game and by FrontEndCursorOf in the login and the selection.
namespace Client::Ui
{
enum class CursorKind : std::uint8_t
{
    Normal,
    Pressed,
    DoNotMove,
    PickUp,
    Talk,
    Lean,
    Sit,
    Attack,
    SiegeAttack,
    Commands,
    Repair,
    RepairTurned,
    RepairUpright
};

struct CursorView
{
    CursorKind kind = CursorKind::Normal;
    // The quad's corner on the Projected canvas; the centre, with RepairTurned and RepairUpright.
    float left = 0.0f;
    float top = 0.0f;
    // 24 times Ui::CursorWidthScale; the height is always 24.
    float width = 24.0f;
    // 0 to 5, with Talk.
    std::int32_t talkFrame = 0;

    friend bool operator==(const CursorView&, const CursorView&) = default;
};

// What draws the game's cursor, which the HUD cannot name (game/Gui is above it). Without it, the ported drawing.
struct CursorPorts
{
    // The view at each of the frame's two cursors.
    std::function<void(const CursorView&)> show;
};

// 0x5ac7da in the login and the selection: the 24 × 24 cursor at (x − 2, y − 2) of 640 × 480, scaled in size and
// position, whole and without alpha; with the left button down (0x7d36874, which in login and selection only
// WM_LBUTTONDOWN and WM_LBUTTONUP write), the CursorPush (0x5ac76e). The other cursors (4 to 0xa, 0x65a and 0x68d) are
// the game's: chosen by 0x6c8e28 to 0x6c8e34, 0x78abb0c, 0x78abb20, 0x7d3a10c and 0x77f3b5c, which in login and
// selection are −1 or 0, and 0x659290(0x200) at 0x5ac61c, which is false in selection and unverified in login (08,
// P-C27 h). MuRet: `widthScale` (CursorWidthScale) narrows it so it stays square on any screen.
[[nodiscard]] GAME_API CursorView FrontEndCursorOf(const Input::InputState& input, Core::PixelSize screen);
} // namespace Client::Ui
