#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Input/InputState.h"

#include <cstdint>
#include <functional>
#include <string_view>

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

// The word a document knows the kind by.
[[nodiscard]] GAME_API std::string_view WordOf(CursorKind kind);

// 0x5ac7da in the login and the selection.
[[nodiscard]] GAME_API CursorView FrontEndCursorOf(const Input::InputState& input, Core::PixelSize screen);
} // namespace Client::Ui
