#pragma once

#include "GameApi.h"

#include <cstdint>
#include <vector>
#include <cstdlib>
#include <string>
#include <string_view>

// Spike (never merged): with MURET_SPIKE_RMLUI set, the ported bar and chat lines are not drawn when the RmlUi spike
// (src/app/Spike/) shows their replacement. The variable is a comma list of documents: bar, inventory, chat, tooltip,
// login (the account window, the server list and the version line) and selection (the selection bar).
namespace Client::Ui
{
// Which of the ported windows the spike replaced were open in the frame just drawn: the ported Draw sets its flag when
// the switch is on and returns; SceneRuns reads and clears them before the swap.
struct SpikeSeen
{
    bool account = false;
    bool serverList = false;
    bool selectionBar = false;
};

// The bottom bar's values as its ported drawing computes them (GameHud.cpp), for the RmlUi bar that draws in its place
// with the same art, at the same points of the 2D (SpriteBatch::Mark). Filled each frame the switch "bar" is on.
// A help box (0x554340) of the bar, recorded instead of drawn: its layer (the marker it draws at), its place and text.
struct SpikeHelp
{
    std::uint8_t layer = 0;
    int x = 0;
    int y = 0;
    std::string text;
};

struct SpikeBar
{
    // 20. The bottom bar (0x5a9290): the dragons, before the three strips.
    bool dragons = false;
    // 23. The experience (0x5abcd0): the fill's width in reference units and the phase digit, with a level.
    bool experience = false;
    float experienceWidth = 0.0f;
    int experienceDigit = 0;
    // 24. The AG (0x5a8cc0): the fill's height (0 to 36) and the number.
    int agHeight = 0;
    int ag = 0;
    // 29. The main bar (0x5a9630): the orbs' missing parts, the poison's green orb, the buttons pressed, the numbers.
    float missingLife = 0.0f;
    float missingMana = 0.0f;
    bool poisoned = false;
    bool partyOpen = false;
    bool characterOpen = false;
    bool inventoryOpen = false;
    bool commandsOpen = false;
    bool guildOpen = false;
    int cellX = 0;
    int cellY = 0;
    int life = 0;
    int mana = 0;
    int quickSlots[3] = {0, 0, 0};
    // The helps of the frame, in drawing order (emptied at the bar's first marker).
    std::vector<SpikeHelp> helps;
};

// The RmlUi layers of the bar, in drawing order: under (dragons and strips), middle (experience and AG), over (orbs,
// buttons and numbers).
inline constexpr std::uint8_t SpikeBarUnder = 1;
inline constexpr std::uint8_t SpikeBarMiddle = 2;
inline constexpr std::uint8_t SpikeBarOver = 3;
// After the friends' icons: the commands and guild buttons pressed, and their helps.
inline constexpr std::uint8_t SpikeBarButtons = 4;
// After the skill icon: the numbers.
inline constexpr std::uint8_t SpikeBarNumbers = 5;

[[nodiscard]] GAME_API SpikeBar& SpikeBarNow();

// One instance, in Game: an inline function's static would be one per binary (Game is a shared library with hidden
// inlines), and SceneRuns, in main, would read a copy the ported windows never set.
[[nodiscard]] GAME_API SpikeSeen& SpikeSeenNow();

// MURET_SPIKE_STILL (the comparison's captures): the world under the 2D painted black and the help banner, whose
// message rand() picks at a moment that depends on the frame count, left out, so nothing but the interface changes a
// pixel.
[[nodiscard]] inline bool SpikeStill()
{
    static const bool still = std::getenv("MURET_SPIKE_STILL") != nullptr;
    return still;
}

[[nodiscard]] inline bool SpikeShows(std::string_view document)
{
    static const std::string list = []
    {
        const char* value = std::getenv("MURET_SPIKE_RMLUI");
        return value != nullptr ? std::string(value) : std::string();
    }();
    std::size_t start = 0;
    while (start <= list.size())
    {
        std::size_t end = list.find(',', start);
        if (end == std::string::npos)
            end = list.size();
        if (std::string_view(list).substr(start, end - start) == document)
            return true;
        start = end + 1;
    }
    return false;
}
} // namespace Client::Ui
