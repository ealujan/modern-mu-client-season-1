#pragma once

#include "Audio/Environment.h"
#include "Audio/IAudioSwitches.h"
#include "Audio/IMusicStream.h"
#include "Audio/ISoundCatalog.h"
#include "Audio/Playback.h"
#include "Audio/Volumes.h"
#include "AudioApi.h"
#include "Core/Expected.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <glm/ext/vector_float3.hpp>

namespace Client::Audio::Miniaudio
{
// miniaudio mixes the effects and the music, and SDL plays the mix on its default device (ADR 0037).
class AUDIO_API MiniaudioAudio final : public Audio::IPlayback, public Audio::IMusicStream, public Audio::IAudioSwitches
{
public:
    // The catalog must outlive the playback: RegisterSound looks sounds up in it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<MiniaudioAudio>, std::string>
    Create(const std::filesystem::path& dataRoot, std::reference_wrapper<const Audio::ISoundCatalog> catalog,
           bool effectsEnabled = true, bool musicEnabled = true);

    ~MiniaudioAudio() override;
    MiniaudioAudio(const MiniaudioAudio&) = delete;
    MiniaudioAudio& operator=(const MiniaudioAudio&) = delete;
    MiniaudioAudio(MiniaudioAudio&&) = delete;
    MiniaudioAudio& operator=(MiniaudioAudio&&) = delete;

    // SDL's audio driver, empty when the audio did not start.
    [[nodiscard]] std::string_view DriverName() const;
    void PlaySound(std::int32_t id, std::optional<glm::vec3> origin, bool loop) override;
    void StopSound(std::int32_t id, bool rewind) override;
    void SetEffectsVolume(std::uint8_t level) override;
    void SetListener(glm::vec3 position, glm::vec3 forward) override;
    void SetVolumes(const Audio::Volumes& volumes) override;
    void SetEnvironment(Audio::Environment environment) override;
    void RegisterSound(std::int32_t id, std::string_view path) override;
    void ReleaseWorldSounds() override;
    void Play(std::string_view relativePath, Audio::MusicRepeat repeat) override;
    void Stop() override;
    [[nodiscard]] int ProgressPercent() const override;
    // Off mutes them: the effects keep playing silent, and the music its track, so they are heard where they are when
    // turned on again.
    [[nodiscard]] bool SetEffectsOn(bool on) override;
    [[nodiscard]] bool SetMusicOn(bool on) override;
    [[nodiscard]] bool TakesEffectsNow(bool on) const override;
    [[nodiscard]] bool TakesMusicNow(bool on) const override;

private:
    struct Impl;
    explicit MiniaudioAudio(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};
} // namespace Client::Audio::Miniaudio
