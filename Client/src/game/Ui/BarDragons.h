#pragma once

#include <cstdint>

// [Video] BarDragons (ADR 0031): the bottom bar's two Menu04 dragons (0xe9, 0x5a9290), which stand on the bar's ends.
// Its own header because the config and the Options' row read it, and neither needs the rest of the UI.
namespace Client::Ui
{
enum class BarDragons : std::uint8_t
{
    // Drawn when the bar fills the screen's width: at the original's sizes, and anchored at 4:3 or narrower.
    Auto,
    Shown,
    Hidden,
};

// The Options' row: auto, shown, hidden and back to auto.
[[nodiscard]] constexpr BarDragons NextBarDragons(BarDragons dragons) noexcept
{
    switch (dragons)
    {
    case BarDragons::Auto:
        return BarDragons::Shown;
    case BarDragons::Shown:
        return BarDragons::Hidden;
    case BarDragons::Hidden:
        break;
    }
    return BarDragons::Auto;
}
} // namespace Client::Ui
