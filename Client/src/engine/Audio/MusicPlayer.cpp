#include "Audio/MusicPlayer.h"

#include "Audio/IMusicStream.h"

#include <string_view>

namespace Client::Audio
{
namespace
{
// wzAudioGetStreamOffsetRange's percent when the stream is at its end.
constexpr int TrackEnd = 100;
} // namespace

void MusicPlayer::Play(std::string_view relativePath)
{
    Start(relativePath, MusicRepeat::Forever);
}

void MusicPlayer::PlayOnce(std::string_view relativePath)
{
    Start(relativePath, MusicRepeat::Once);
}

void MusicPlayer::Start(std::string_view relativePath, MusicRepeat repeat)
{
    if (m_stream == nullptr || relativePath.empty() || m_blocked || !m_enabled || relativePath == m_current)
        return;
    m_stream->Play(relativePath, repeat);
    m_current.assign(relativePath);
}

void MusicPlayer::Stop(std::string_view relativePath)
{
    if (m_stream == nullptr || relativePath.empty() || !m_enabled || relativePath != m_current)
        return;
    m_stream->Stop();
    m_current = {};
}

bool MusicPlayer::ReachedTheEnd() const
{
    return m_stream != nullptr && m_stream->ProgressPercent() == TrackEnd;
}
} // namespace Client::Audio
