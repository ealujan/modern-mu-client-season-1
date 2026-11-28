#include "Events/Crywolf/CrywolfMusic.h"

#include "Audio/MusicPlayer.h"
#include "Maps/MapId.h"
#include "Music/Tracks.h"
#include "Protocol/Events/Events.h"
#include "Kernel/WorldRuntime.h"
#include "Audio/SoundId.h"

#include <cstdint>

namespace Client::Events::Crywolf
{
namespace
{
namespace Events = Protocol::Events;

// 0x430250: the map it tests, the four tracks it plays and stops, the failure banner it looks for in 0x6c73dc and
// the two sounds of the result (CW_win.wav and CW_lose.wav).
using Maps::CrywolfMap;
constexpr Music::Track MapTrack = Music::Track::Crywolf1st;
constexpr Music::Track SecondNoticeTrack = Music::Track::CrywolfBefore;
constexpr Music::Track ReadyTrack = Music::Track::CrywolfReady;
constexpr Music::Track StartTrack = Music::Track::CrywolfBack;
constexpr std::int32_t FailureBanner = 0xa;
constexpr std::int32_t WinSound = 0x244;
constexpr std::int32_t LoseSound = 0x245;

// The progress is read after the play, as the original's frame does.
void PlayToItsEnd(Audio::MusicPlayer& music, Music::Track track)
{
    Music::Play(music, track);
    if (music.ReachedTheEnd())
        Music::Stop(music, track);
}

// A stage with a track of its own stops only the track of the stage before it.
void StepTheStageTrack(Audio::MusicPlayer& music, std::uint8_t stage)
{
    switch (stage)
    {
    case Events::CrywolfSecondNoticeStage:
        Music::Stop(music, MapTrack);
        PlayToItsEnd(music, SecondNoticeTrack);
        break;
    case Events::CrywolfReadyStage:
        Music::Stop(music, SecondNoticeTrack);
        PlayToItsEnd(music, ReadyTrack);
        break;
    case Events::CrywolfStartStage:
        Music::Stop(music, ReadyTrack);
        PlayToItsEnd(music, StartTrack);
        break;
    case Events::CrywolfEndStage:
        Music::Stop(music, ReadyTrack);
        Music::Stop(music, StartTrack);
        break;
    default:
        PlayToItsEnd(music, MapTrack);
        break;
    }
}
} // namespace

void StepTheCrywolfMusic(Kernel::WorldRuntime& runtime)
{
    if (runtime.map == CrywolfMap)
    {
        StepTheStageTrack(runtime.music, runtime.crywolf.stage);
        if (runtime.crywolf.stage == Events::CrywolfEndStage)
            runtime.RequestSound(
                Audio::SoundId{runtime.crywolf.ui.dword6c73dc == FailureBanner ? LoseSound : WinSound});
    }
    else
    {
        Music::Stop(runtime.music, MapTrack);
    }
}
} // namespace Client::Events::Crywolf
