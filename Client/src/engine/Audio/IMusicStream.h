#pragma once

#include <cstdint>
#include <string_view>

namespace Client::Audio
{
// Whether a track starts again at its end. The original's played once (the 1 that 0x4acfd0 passes to wzAudioPlay,
// CL10), so a map's music went quiet until the next change; MuRet repeats the maps' (ADR 0037).
enum class MusicRepeat : std::uint8_t
{
    Once,
    Forever,
};

// What the client asks of wzAudio.dll while it runs: wzAudioPlay, wzAudioStop and wzAudioGetStreamOffsetRange.
class IMusicStream
{
public:
    virtual ~IMusicStream() = default;
    virtual void Play(std::string_view relativePath, MusicRepeat repeat) = 0;
    virtual void Stop() = 0;
    [[nodiscard]] virtual int ProgressPercent() const = 0;
};
} // namespace Client::Audio
