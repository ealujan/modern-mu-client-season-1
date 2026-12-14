#pragma once

namespace Client::Audio
{
// The sound effects and the music turned off and on while the game runs (the options panel), where the audio started
// with them: what started off loaded nothing, and waits for the next start.
class IAudioSwitches
{
public:
    virtual ~IAudioSwitches() = default;
    // Whether the effects are as asked from now on: false when they are asked on and started off.
    [[nodiscard]] virtual bool SetEffectsOn(bool on) = 0;
    // Whether the music is as asked from now on: false when it is asked on and started off.
    [[nodiscard]] virtual bool SetMusicOn(bool on) = 0;
    // What SetEffectsOn and SetMusicOn would answer, changing nothing.
    [[nodiscard]] virtual bool TakesEffectsNow(bool on) const = 0;
    [[nodiscard]] virtual bool TakesMusicNow(bool on) const = 0;
};
} // namespace Client::Audio
