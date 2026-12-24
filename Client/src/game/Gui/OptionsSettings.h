#pragma once

#include "GameApi.h"

#include <cstdint>

// The game options the old options windows of the login, the selection (+0x7e8, vtable 0x6ba988) and the game (dialog
// 0x93) kept, which the options panel changes now (CL8, milestone 8; 06 § Las opciones): the globals 0x6446e0 read
// when building them and 0x644730 wrote.
namespace Client::GameGui
{
struct OptionsSettings
{
    // 0x6c8e3c (text 386).
    bool autoAttack = true;
    // 0x77f3b78: the sound of the filter's notices (text 387).
    bool noticeSound = false;
    // 0x6c7a8c: the Slide.bmd banners (text 919).
    bool slidesOn = true;
    // 0x7d3a118: 0 to 9 (text 389).
    int volume = 5;
    // 0x6c9dcc: the items' glow detail, 0 to 4 (text 1840, which shows 2 · d + 5).
    std::uint8_t glowDetail = 4;

    friend bool operator==(const OptionsSettings&, const OptionsSettings&) = default;
};

// The old sliders' tops: 0x6468e0(9) and 0x6468e0(4).
inline constexpr int VolumeMax = 9;
inline constexpr int GlowMax = 4;

// One option changed.
struct OptionsEvent
{
    enum class Kind : std::uint8_t
    {
        AutoAttack,
        NoticeSound,
        SlidesOn,
        // And 0x632d80 with the new volume (the DirectSound of 0x41eed0), from CL10.
        Volume,
        GlowDetail,
    };

    Kind kind = Kind::AutoAttack;
    // The new value: 0 or 1 for the checkboxes, the slider's for the other two.
    int value = 0;

    friend bool operator==(const OptionsEvent&, const OptionsEvent&) = default;
};

// Applies `event` to `settings`.
GAME_API void ApplyOption(OptionsSettings& settings, const OptionsEvent& event);
} // namespace Client::GameGui
