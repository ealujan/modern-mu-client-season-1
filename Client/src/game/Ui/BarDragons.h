#pragma once

#include <cstdint>

// [Video] BarDragons (ADR 0031): the bottom bar's two Menu04 dragons (0xe9, 0x5a9290), which stand on the bar's ends.
// Its own header because the config and the options panel read it, and neither needs the rest of the UI.
namespace Client::Ui
{
enum class BarDragons : std::uint8_t
{
    // Drawn when the bar fills the screen's width: at 4:3 or narrower.
    Auto,
    Shown,
    Hidden,
};
} // namespace Client::Ui
