#include "Audio/Environment.h"
#include "Audio/IMusicStream.h"
#include "Audio/ISoundCatalog.h"
#include "Maps/MapId.h"
#include "Sound/SoundCatalog.h"
#include "Audio/SoundDefinition.h"
#include "Audio/Volumes.h"
#include "Audio/Miniaudio/MiniaudioAudio.h"

#include <SDL3/SDL_hints.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

namespace
{
class HintRestorer
{
public:
    HintRestorer()
    {
        if (const char* value = SDL_GetHint(SDL_HINT_AUDIO_DRIVER))
        {
            m_driver = value;
        }
        if (const char* value = SDL_GetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE))
        {
            m_output = value;
        }
        if (const char* value = SDL_GetHint(SDL_HINT_AUDIO_FORMAT))
        {
            m_format = value;
        }
        if (const char* value = SDL_GetHint(SDL_HINT_AUDIO_CHANNELS))
        {
            m_channels = value;
        }
        if (const char* value = SDL_GetHint(SDL_HINT_AUDIO_FREQUENCY))
        {
            m_frequency = value;
        }
    }

    ~HintRestorer()
    {
        Restore(SDL_HINT_AUDIO_DRIVER, m_driver);
        Restore(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, m_output);
        Restore(SDL_HINT_AUDIO_FORMAT, m_format);
        Restore(SDL_HINT_AUDIO_CHANNELS, m_channels);
        Restore(SDL_HINT_AUDIO_FREQUENCY, m_frequency);
    }

private:
    static void Restore(const char* hint, const std::optional<std::string>& value)
    {
        if (value)
        {
            SDL_SetHint(hint, value->c_str());
            return;
        }
        SDL_ResetHint(hint);
    }

    std::optional<std::string> m_driver;
    std::optional<std::string> m_output;
    std::optional<std::string> m_format;
    std::optional<std::string> m_channels;
    std::optional<std::string> m_frequency;
};

constexpr std::uint32_t TestWaveSampleRate = 22050;
// The backend's music fade (1,000 ms) and a margin.
constexpr std::chrono::milliseconds MusicFadeAndMore{1300};

// A 16-bit mono WAV of `samples` samples, each valueAt(its index).
template <typename ValueAt> void WriteWave(const std::filesystem::path& path, std::uint32_t samples, ValueAt valueAt)
{
    constexpr std::uint16_t Channels = 1;
    constexpr std::uint16_t BitsPerSample = 16;
    const std::uint32_t dataBytes = samples * Channels * BitsPerSample / 8;
    const auto write16 = [](std::ofstream& file, std::uint16_t value)
    {
        file.put(static_cast<char>(value & 0xff));
        file.put(static_cast<char>((value >> 8) & 0xff));
    };
    const auto write32 = [](std::ofstream& file, std::uint32_t value)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            file.put(static_cast<char>((value >> shift) & 0xff));
        }
    };
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write("RIFF", 4);
    write32(file, 36 + dataBytes);
    file.write("WAVEfmt ", 8);
    write32(file, 16);
    write16(file, 1);
    write16(file, Channels);
    write32(file, TestWaveSampleRate);
    write32(file, TestWaveSampleRate * Channels * BitsPerSample / 8);
    write16(file, Channels * BitsPerSample / 8);
    write16(file, BitsPerSample);
    file.write("data", 4);
    write32(file, dataBytes);
    for (std::uint32_t sample = 0; sample < samples; ++sample)
    {
        write16(file, valueAt(sample));
    }
}

void WriteTestWave(const std::filesystem::path& path, std::uint32_t samples = TestWaveSampleRate / 10)
{
    WriteWave(path, samples, [](std::uint32_t) { return std::uint16_t{10000}; });
}

// A tone at a quarter of the rate, 5,512.5 Hz: the samples +a, +a, -a, -a are a sine's.
void WriteHighToneWave(const std::filesystem::path& path, std::uint32_t samples = TestWaveSampleRate / 10)
{
    WriteWave(path, samples,
              [](std::uint32_t index) { return static_cast<std::uint16_t>(index % 4 < 2 ? 10000 : -10000); });
}

std::vector<std::uint8_t> ReadRawAudio(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::filesystem::path UniqueTemporaryRoot(std::string_view prefix)
{
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() / (std::string(prefix) + std::to_string(suffix));
}

// The output goes to root/filename and the sounds come from dataRoot, root unless given.
template <typename Play>
std::vector<std::uint8_t> CaptureDiskOutputFrom(const std::filesystem::path& dataRoot,
                                                const std::filesystem::path& root, const char* filename,
                                                const Client::Audio::ISoundCatalog& catalog, Play play)
{
    const auto outputPath = root / filename;
    if (!SDL_SetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, outputPath.string().c_str()))
    {
        ADD_FAILURE() << "no se pudo elegir el archivo de salida";
        return {};
    }
    auto playback = Client::Audio::Miniaudio::MiniaudioAudio::Create(dataRoot, catalog);
    if (!playback.HasValue())
    {
        ADD_FAILURE() << playback.Error();
        return {};
    }
    EXPECT_EQ(playback.Value()->DriverName(), "disk");
    play(*playback.Value());
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    playback.Value().reset();
    return ReadRawAudio(outputPath);
}

template <typename Play>
std::vector<std::uint8_t> CaptureDiskOutput(const std::filesystem::path& root, const char* filename,
                                            const Client::Audio::ISoundCatalog& catalog, Play play)
{
    return CaptureDiskOutputFrom(root, root, filename, catalog, play);
}

// The loudest sample of a capture in 32-bit floats (SDL_HINT_AUDIO_FORMAT "F32").
float PeakOfFloats(const std::vector<std::uint8_t>& output)
{
    float peak = 0.0f;
    for (std::size_t offset = 0; offset + sizeof(float) <= output.size(); offset += sizeof(float))
    {
        float sample = 0.0f;
        std::memcpy(&sample, output.data() + offset, sizeof(float));
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
}

// The loudest left and right samples of a stereo capture in 32-bit floats.
std::array<float, 2> PeaksPerChannel(const std::vector<std::uint8_t>& output)
{
    std::array<float, 2> peaks{};
    constexpr std::size_t FrameBytes = sizeof(float) * 2;
    for (std::size_t offset = 0; offset + FrameBytes <= output.size(); offset += FrameBytes)
    {
        for (std::size_t channel = 0; channel < peaks.size(); ++channel)
        {
            float sample = 0.0f;
            std::memcpy(&sample, output.data() + offset + (channel * sizeof(float)), sizeof(float));
            peaks[channel] = std::max(peaks[channel], std::abs(sample));
        }
    }
    return peaks;
}

// The disk driver writes stereo floats at CaptureRate, so a capture's channels and times can be told apart.
constexpr std::size_t CaptureRate = 48000;
constexpr std::size_t SamplesPerMillisecond = CaptureRate * 2 / 1000;

bool CaptureStereoFloats()
{
    return SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk") && SDL_SetHint(SDL_HINT_AUDIO_FORMAT, "F32") &&
           SDL_SetHint(SDL_HINT_AUDIO_CHANNELS, "2") &&
           SDL_SetHint(SDL_HINT_AUDIO_FREQUENCY, std::to_string(CaptureRate).c_str());
}

std::vector<float> SamplesOf(const std::vector<std::uint8_t>& output)
{
    std::vector<float> samples(output.size() / sizeof(float));
    std::memcpy(samples.data(), output.data(), samples.size() * sizeof(float));
    return samples;
}

// The mean of the squares: a quarter of it is half the RMS.
double PowerOf(const std::vector<float>& samples)
{
    double sum = 0.0;
    for (const float sample : samples)
    {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return samples.empty() ? 0.0 : sum / static_cast<double>(samples.size());
}

float PeakIn(std::span<const float> samples)
{
    float peak = 0.0f;
    for (const float sample : samples)
    {
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
}

// How long the samples after the last one at full volume spend between a tenth and nine tenths of it, in ms.
std::size_t FadingMilliseconds(const std::vector<float>& samples)
{
    const float full = PeakIn(samples);
    const auto lastFull = std::find_if(samples.rbegin(), samples.rend(),
                                       [full](float sample) { return std::abs(sample) >= 0.95f * full; });
    const auto fading = std::count_if(samples.rbegin(), lastFull, [full](float sample)
                                      { return std::abs(sample) > 0.1f * full && std::abs(sample) < 0.9f * full; });
    return static_cast<std::size_t>(fading) / SamplesPerMillisecond;
}

bool IsAudible(const std::vector<std::uint8_t>& output)
{
    return std::ranges::any_of(output, [](std::uint8_t byte) { return byte != 0; });
}

class RecordingCatalog final : public Client::Audio::ISoundCatalog
{
public:
    explicit RecordingCatalog(Client::Audio::SoundDefinition known) : m_known(known) {}

    [[nodiscard]] std::optional<Client::Audio::SoundDefinition> Find(std::int32_t id,
                                                                     std::string_view path) const override
    {
        m_lookups.push_back(id);
        if (id == m_known.id && path == m_known.path)
        {
            return m_known;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::span<const Client::Audio::SoundDefinition> StartupSounds() const override
    {
        return {};
    }

    [[nodiscard]] const std::vector<std::int32_t>& Lookups() const
    {
        return m_lookups;
    }

private:
    Client::Audio::SoundDefinition m_known;
    mutable std::vector<std::int32_t> m_lookups;
};

template <typename Catalog>
concept CreatableWith = requires(const std::filesystem::path& root, Catalog&& catalog) {
    Client::Audio::Miniaudio::MiniaudioAudio::Create(root, std::forward<Catalog>(catalog));
};

static_assert(CreatableWith<const RecordingCatalog&>);
static_assert(!CreatableWith<RecordingCatalog>, "a temporary catalog would dangle once Create returns");
} // namespace

TEST(MiniaudioAudioTest, WritesLoopedSyntheticAudioToDiskDriver)
{
    HintRestorer restoreHints;
    const auto sound = Client::Sound::FindSound(25);
    ASSERT_TRUE(sound);
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-");
    WriteTestWave(root / std::filesystem::path(sound->path));
    const auto mapSounds = Client::Sound::WorldSoundsForMap(Client::Maps::MapId{11});
    ASSERT_FALSE(mapSounds.empty());
    const auto mapSound = mapSounds.front();
    WriteTestWave(root / std::filesystem::path(mapSound.path));
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));
    const auto capture = [&](const char* filename, auto play)
    { return CaptureDiskOutput(root, filename, Client::Sound::GameSoundCatalog(), play); };
    const auto nonzero = [](std::uint8_t byte) { return byte != 0; };

    // The click belongs to the start and the loop keeps playing after the sample's 100 ms.
    const auto looped = capture("loop.raw",
                                [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                {
                                    audio.SetEffectsVolume(5);
                                    audio.PlaySound(sound->id, std::nullopt, true);
                                });
    ASSERT_GT(looped.size(), 1024U);
    const auto tail = looped.end() - static_cast<std::ptrdiff_t>(looped.size() / 4);
    EXPECT_TRUE(std::any_of(tail, looped.end(), nonzero));

    const auto unregistered = capture("unregistered.raw", [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                      { audio.PlaySound(mapSound.id, std::nullopt, false); });
    EXPECT_GT(unregistered.size(), 1024U);
    EXPECT_FALSE(std::ranges::any_of(unregistered, nonzero));

    const auto registered = capture("registered.raw",
                                    [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                    {
                                        audio.RegisterSound(mapSound.id, mapSound.path);
                                        audio.PlaySound(mapSound.id, std::nullopt, false);
                                    });
    EXPECT_GT(registered.size(), 1024U);
    EXPECT_TRUE(std::ranges::any_of(registered, nonzero));

    // The start reserved the whisper's ID though the WAV was missing. The second reservation does not change it.
    const auto missingSound = Client::Sound::FindSound(26);
    ASSERT_TRUE(missingSound);
    const auto failed = capture("failed.raw",
                                [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                {
                                    WriteTestWave(root / std::filesystem::path(missingSound->path));
                                    audio.RegisterSound(missingSound->id, missingSound->path);
                                    audio.PlaySound(missingSound->id, std::nullopt, false);
                                });
    EXPECT_GT(failed.size(), 1024U);
    EXPECT_FALSE(std::ranges::any_of(failed, nonzero));

    constexpr auto MusicWave = "Music/finite.wav";
    WriteTestWave(root / MusicWave, TestWaveSampleRate * 5 / 4);
    const auto finished = capture("finished.raw",
                                  [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                  {
                                      audio.Play(MusicWave, Client::Audio::MusicRepeat::Once);
                                      std::this_thread::sleep_for(std::chrono::milliseconds(1800));
                                      EXPECT_EQ(audio.ProgressPercent(), 0);
                                  });
    EXPECT_GT(finished.size(), 1024U);
    EXPECT_TRUE(std::ranges::any_of(finished, nonzero));

    const auto disabled =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(root, Client::Sound::GameSoundCatalog(), false, false);
    ASSERT_TRUE(disabled.HasValue());
    EXPECT_TRUE(disabled.Value()->DriverName().empty());
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, PlaysOnlySoundsTheInjectedCatalogKnows)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-catalog-");
    WriteTestWave(root / "fake/beep.wav");
    WriteTestWave(root / "fake/other.wav");
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));

    const auto known = CaptureDiskOutput(root, "known.raw", catalog,
                                         [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                         {
                                             audio.RegisterSound(7, "fake/beep.wav");
                                             audio.PlaySound(7, std::nullopt, false);
                                         });
    const auto unknown = CaptureDiskOutput(root, "unknown.raw", catalog,
                                           [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                           {
                                               audio.RegisterSound(8, "fake/other.wav");
                                               audio.PlaySound(8, std::nullopt, false);
                                           });

    EXPECT_TRUE(IsAudible(known));
    EXPECT_GT(unknown.size(), 1024U);
    EXPECT_FALSE(IsAudible(unknown));
    EXPECT_EQ(catalog.Lookups(), (std::vector<std::int32_t>{7, 8}));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, IgnoresRegistrationsWhileEffectsAreOff)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    audio.Value()->RegisterSound(7, "fake/beep.wav");

    EXPECT_TRUE(catalog.Lookups().empty());
}

TEST(MiniaudioAudioTest, AnUnknownDriverFailsWithoutCrashing)
{
    HintRestorer restoreHints;
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "nothing"));

    const auto audio = Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(),
                                                                        Client::Sound::GameSoundCatalog());

    ASSERT_FALSE(audio.HasValue());
    EXPECT_FALSE(audio.Error().empty());
}

TEST(MiniaudioAudioTest, ABrokenTrackLeavesTheNextOnePlaying)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-broken-");
    std::filesystem::create_directories(root / "Music");
    {
        std::ofstream broken(root / "Music/broken.mp3", std::ios::binary);
        broken << std::string(64, 'x');
    }
    WriteTestWave(root / "Music/next.wav", TestWaveSampleRate);
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));

    const auto output = CaptureDiskOutput(root, "broken.raw", catalog,
                                          [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.Play("Music/broken.mp3", Client::Audio::MusicRepeat::Once);
                                              EXPECT_EQ(audio.ProgressPercent(), 0);
                                              audio.Play("Music/next.wav", Client::Audio::MusicRepeat::Once);
                                          });

    EXPECT_TRUE(IsAudible(output));
    std::filesystem::remove_all(root);
}

// The repo's Crywolf track lasts 74 s: one second in, a track that knows its length is at 1 %. Crywolf waits for 100.
TEST(MiniaudioAudioTest, AnOggTrackKnowsItsLength)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-ogg-");
    std::filesystem::create_directories(root);
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));

    int progress = -1;
    const auto output =
        CaptureDiskOutputFrom(MU_CLIENT_REPO_DATA_DIR, root, "ogg.raw", catalog,
                              [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                              {
                                  audio.Play("Music/crywolf_before-01.ogg", Client::Audio::MusicRepeat::Once);
                                  std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                                  progress = audio.ProgressPercent();
                              });

    EXPECT_TRUE(IsAudible(output));
    EXPECT_EQ(progress, 1);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ReleasingWorldSoundsWhilePlayingKeepsTheRest)
{
    HintRestorer restoreHints;
    const auto startupSound = Client::Sound::FindSound(25);
    ASSERT_TRUE(startupSound);
    const auto mapSounds = Client::Sound::WorldSoundsForMap(Client::Maps::MapId{11});
    ASSERT_FALSE(mapSounds.empty());
    const auto worldSound = mapSounds.front();
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-release-");
    WriteTestWave(root / std::filesystem::path(startupSound->path));
    WriteTestWave(root / std::filesystem::path(worldSound.path));
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));

    const auto output = CaptureDiskOutput(root, "release.raw", Client::Sound::GameSoundCatalog(),
                                          [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.RegisterSound(worldSound.id, worldSound.path);
                                              audio.PlaySound(worldSound.id, std::nullopt, true);
                                              audio.PlaySound(startupSound->id, std::nullopt, true);
                                              std::this_thread::sleep_for(std::chrono::milliseconds(100));
                                              audio.ReleaseWorldSounds();
                                              audio.PlaySound(worldSound.id, std::nullopt, true);
                                          });

    ASSERT_GT(output.size(), 1024U);
    const auto tail = output.end() - static_cast<std::ptrdiff_t>(output.size() / 4);
    EXPECT_TRUE(std::any_of(tail, output.end(), [](std::uint8_t byte) { return byte != 0; }));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, PlaysFromANonAsciiFolder)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-folder-");
    const std::filesystem::path dataRoot = root / std::filesystem::path(u8"Luj\u00e1n");
    WriteTestWave(dataRoot / "fake/beep.wav");
    WriteTestWave(dataRoot / "Music/track.wav", TestWaveSampleRate);
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));

    const auto sound = CaptureDiskOutputFrom(dataRoot, root, "sound.raw", catalog,
                                             [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                             {
                                                 audio.RegisterSound(7, "fake/beep.wav");
                                                 audio.PlaySound(7, std::nullopt, false);
                                             });
    const auto music =
        CaptureDiskOutputFrom(dataRoot, root, "music.raw", catalog, [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                              { audio.Play("Music/track.wav", Client::Audio::MusicRepeat::Once); });

    EXPECT_TRUE(IsAudible(sound));
    EXPECT_TRUE(IsAudible(music));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, TwoPlacesSoundLouderThanOne)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 2, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-voices-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_FORMAT, "F32"));
    constexpr glm::vec3 Here{1000.0f, 1000.0f, 0.0f};
    constexpr glm::vec3 FarAway{1500.0f, 1000.0f, 0.0f};

    const auto one = CaptureDiskOutput(root, "one.raw", catalog,
                                       [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                       {
                                           audio.RegisterSound(7, "fake/beep.wav");
                                           audio.PlaySound(7, Here, false);
                                       });
    const auto two = CaptureDiskOutput(root, "two.raw", catalog,
                                       [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                       {
                                           audio.RegisterSound(7, "fake/beep.wav");
                                           audio.PlaySound(7, Here, false);
                                           audio.PlaySound(7, FarAway, false);
                                       });

    ASSERT_GT(PeakOfFloats(one), 0.0f);
    EXPECT_GE(PeakOfFloats(two), 1.8f * PeakOfFloats(one));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, TheSameSourceAskingAgainKeepsOneCopy)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 2, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-same-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_FORMAT, "F32"));
    constexpr glm::vec3 Here{1000.0f, 1000.0f, 0.0f};
    constexpr glm::vec3 AStepLater{1030.0f, 1000.0f, 0.0f};

    const auto one = CaptureDiskOutput(root, "one.raw", catalog,
                                       [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                       {
                                           audio.RegisterSound(7, "fake/beep.wav");
                                           audio.PlaySound(7, Here, false);
                                       });
    const auto again = CaptureDiskOutput(root, "again.raw", catalog,
                                         [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                         {
                                             audio.RegisterSound(7, "fake/beep.wav");
                                             audio.PlaySound(7, Here, false);
                                             audio.PlaySound(7, AStepLater, false);
                                         });

    ASSERT_GT(PeakOfFloats(one), 0.0f);
    EXPECT_LT(PeakOfFloats(again), 1.2f * PeakOfFloats(one));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ASoundToTheRightIsLouderOnTheRight)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, true});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-right-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(CaptureStereoFloats());

    const auto output = CaptureDiskOutput(root, "right.raw", catalog,
                                          [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.RegisterSound(7, "fake/beep.wav");
                                              audio.SetListener(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                                              audio.PlaySound(7, glm::vec3(500.0f, 0.0f, 0.0f), false);
                                          });

    const auto [left, right] = PeaksPerChannel(output);
    ASSERT_GT(right, 0.0f);
    EXPECT_GT(right, 2.0f * left);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, AFarSoundIsSilent)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, true});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-far-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(CaptureStereoFloats());

    const auto output = CaptureDiskOutput(root, "far.raw", catalog,
                                          [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.RegisterSound(7, "fake/beep.wav");
                                              audio.SetListener(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                                              audio.PlaySound(7, glm::vec3(2500.0f, 0.0f, 0.0f), false);
                                          });

    ASSERT_FALSE(output.empty());
    // A silenced sample can be -0.0, which IsAudible would count.
    EXPECT_EQ(PeakOfFloats(output), 0.0f);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ASoundWithoutAnOriginStaysInTheMiddle)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, true});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-middle-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(CaptureStereoFloats());

    const auto output = CaptureDiskOutput(root, "middle.raw", catalog,
                                          [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.RegisterSound(7, "fake/beep.wav");
                                              audio.SetListener(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                                              audio.PlaySound(7, std::nullopt, false);
                                          });

    const auto [left, right] = PeaksPerChannel(output);
    ASSERT_GT(left, 0.0f);
    EXPECT_FLOAT_EQ(left, right);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ASoundTheCatalogDoesNotPlaceStaysInTheMiddle)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-unplaced-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(CaptureStereoFloats());

    const auto output = CaptureDiskOutput(root, "unplaced.raw", catalog,
                                          [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.RegisterSound(7, "fake/beep.wav");
                                              audio.SetListener(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                                              audio.PlaySound(7, glm::vec3(2500.0f, 0.0f, 0.0f), false);
                                          });

    const auto [left, right] = PeaksPerChannel(output);
    ASSERT_GT(left, 0.0f);
    EXPECT_FLOAT_EQ(left, right);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, HalfTheMusicVolumeHalvesItsPeak)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-music-volume-");
    constexpr auto Track = "Music/steady.wav";
    WriteTestWave(root / Track, TestWaveSampleRate * 3);
    ASSERT_TRUE(CaptureStereoFloats());
    // Past the fade in, the track plays at its volume.
    const auto playWith = [&](const char* filename, Client::Audio::Volumes volumes)
    {
        return CaptureDiskOutput(root, filename, catalog,
                                 [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                 {
                                     audio.SetVolumes(volumes);
                                     audio.Play(Track, Client::Audio::MusicRepeat::Once);
                                     std::this_thread::sleep_for(MusicFadeAndMore);
                                 });
    };

    const auto whole = playWith("whole.raw", Client::Audio::Volumes{});
    const auto half = playWith("half.raw", Client::Audio::Volumes{.music = 50});

    ASSERT_GT(PeakOfFloats(whole), 0.0f);
    EXPECT_NEAR(PeakOfFloats(half), 0.5f * PeakOfFloats(whole), 0.01f);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, MasterZeroSilencesEverything)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-master-");
    constexpr auto Track = "Music/steady.wav";
    WriteTestWave(root / "fake/beep.wav");
    WriteTestWave(root / Track, TestWaveSampleRate / 2);
    ASSERT_TRUE(CaptureStereoFloats());

    const auto output = CaptureDiskOutput(root, "master.raw", catalog,
                                          [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.SetVolumes(Client::Audio::Volumes{.master = 0});
                                              audio.RegisterSound(7, "fake/beep.wav");
                                              audio.PlaySound(7, std::nullopt, false);
                                              audio.Play(Track, Client::Audio::MusicRepeat::Once);
                                          });

    ASSERT_FALSE(output.empty());
    EXPECT_EQ(PeakOfFloats(output), 0.0f);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ASoundFollowsOnlyItsGroupsVolume)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/wind.wav", 1, false, Client::Audio::SoundGroup::Ambience});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-groups-");
    WriteTestWave(root / "fake/wind.wav");
    ASSERT_TRUE(CaptureStereoFloats());
    const auto playWith = [&](const char* filename, Client::Audio::Volumes volumes)
    {
        return CaptureDiskOutput(root, filename, catalog,
                                 [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                 {
                                     audio.SetVolumes(volumes);
                                     audio.RegisterSound(7, "fake/wind.wav");
                                     audio.PlaySound(7, std::nullopt, false);
                                 });
    };

    const auto ambienceOff = playWith("ambience-off.raw", Client::Audio::Volumes{.ambience = 0});
    const auto interfaceOff = playWith("interface-off.raw", Client::Audio::Volumes{.interfaceSounds = 0});

    ASSERT_FALSE(ambienceOff.empty());
    EXPECT_EQ(PeakOfFloats(ambienceOff), 0.0f);
    EXPECT_GT(PeakOfFloats(interfaceOff), 0.0f);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, AFarListenerLeavesUnplacedSoundsWhole)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-far-listener-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(CaptureStereoFloats());
    const auto playFrom = [&](const char* filename, glm::vec3 listener)
    {
        return CaptureDiskOutput(root, filename, catalog,
                                 [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                 {
                                     audio.SetListener(listener, glm::vec3(0.0f, 1.0f, 0.0f));
                                     audio.RegisterSound(7, "fake/beep.wav");
                                     audio.PlaySound(7, glm::vec3(0.0f), false);
                                 });
    };

    // The groups the sounds go through are not placed: a hero far from the map's origin hears them whole.
    const auto near = playFrom("near.raw", glm::vec3(0.0f));
    const auto far = playFrom("far.raw", glm::vec3(12000.0f, 12000.0f, 0.0f));

    ASSERT_GT(PeakOfFloats(near), 0.0f);
    EXPECT_FLOAT_EQ(PeakOfFloats(far), PeakOfFloats(near));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ARepeatedTrackIsStillAudibleAfterItsLength)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-repeat-");
    constexpr auto Track = "Music/short.wav";
    WriteTestWave(root / Track, TestWaveSampleRate / 4);
    ASSERT_TRUE(CaptureStereoFloats());
    const auto tailPeak = [&](const char* filename, Client::Audio::MusicRepeat repeat)
    {
        const auto output = CaptureDiskOutput(root, filename, catalog,
                                              [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                              {
                                                  audio.Play(Track, repeat);
                                                  std::this_thread::sleep_for(MusicFadeAndMore);
                                              });
        const std::vector<float> samples = SamplesOf(output);
        return PeakIn(std::span<const float>(samples).last(samples.size() / 4));
    };

    EXPECT_GT(tailPeak("forever.raw", Client::Audio::MusicRepeat::Forever), 0.0f);
    EXPECT_EQ(tailPeak("once.raw", Client::Audio::MusicRepeat::Once), 0.0f);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ANewTrackStartsQuietAndGrows)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-fade-in-");
    constexpr auto Track = "Music/steady.wav";
    WriteTestWave(root / Track, TestWaveSampleRate * 3);
    ASSERT_TRUE(CaptureStereoFloats());

    const auto output = CaptureDiskOutput(root, "fade-in.raw", catalog,
                                          [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                          {
                                              audio.Play(Track, Client::Audio::MusicRepeat::Forever);
                                              std::this_thread::sleep_for(MusicFadeAndMore);
                                          });

    const std::vector<float> samples = SamplesOf(output);
    const auto first = std::ranges::find_if(samples, [](float sample) { return sample != 0.0f; });
    ASSERT_NE(first, samples.end());
    const auto start = static_cast<std::size_t>(first - samples.begin());
    constexpr std::size_t Window = 50 * SamplesPerMillisecond;
    constexpr std::size_t Later = 1200 * SamplesPerMillisecond;
    ASSERT_GT(samples.size(), start + Later + Window);
    const std::span<const float> all(samples);
    EXPECT_LT(PeakIn(all.subspan(start, Window)), 0.5f * PeakIn(all.subspan(start + Later, Window)));
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, TheTrackBeforeFadesOut)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-fade-out-");
    constexpr auto Track = "Music/steady.wav";
    WriteTestWave(root / Track, TestWaveSampleRate * 4);
    ASSERT_TRUE(CaptureStereoFloats());
    const auto playThen = [&](const char* filename, auto change)
    {
        return SamplesOf(CaptureDiskOutput(root, filename, catalog,
                                           [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                           {
                                               audio.Play(Track, Client::Audio::MusicRepeat::Forever);
                                               std::this_thread::sleep_for(MusicFadeAndMore);
                                               change(audio);
                                               std::this_thread::sleep_for(MusicFadeAndMore);
                                           }));
    };

    // A track that does not load leaves only the one before to hear; Stop fades it too.
    const auto next = playThen("next.raw", [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                               { audio.Play("Music/missing.wav", Client::Audio::MusicRepeat::Forever); });
    const auto stopped = playThen("stop.raw", [](Client::Audio::Miniaudio::MiniaudioAudio& audio) { audio.Stop(); });

    for (const std::vector<float>& samples : {next, stopped})
    {
        ASSERT_GT(samples.size(), 100 * SamplesPerMillisecond);
        EXPECT_GT(FadingMilliseconds(samples), 500U);
        EXPECT_EQ(PeakIn(std::span<const float>(samples).last(100 * SamplesPerMillisecond)), 0.0f);
    }
    std::filesystem::remove_all(root);
}

// The world's sounds leave the splitter three ways from one read: a 100 ms sound still lasts 100 ms, not a third.
TEST(MiniaudioAudioTest, AWorldSoundKeepsItsLength)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-length-");
    WriteTestWave(root / "fake/beep.wav");
    ASSERT_TRUE(CaptureStereoFloats());

    const auto samples = SamplesOf(CaptureDiskOutput(root, "length.raw", catalog,
                                                     [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                                     {
                                                         audio.RegisterSound(7, "fake/beep.wav");
                                                         audio.PlaySound(7, std::nullopt, false);
                                                     }));
    const auto heard = std::count_if(samples.begin(), samples.end(), [](float sample) { return sample != 0.0f; });

    // Room for the device's rate: SDL's disk driver may open it at 44.1 kHz.
    EXPECT_GE(static_cast<std::size_t>(heard), 80 * SamplesPerMillisecond);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, UnderwaterDullsAHighTone)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/tone.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-underwater-");
    WriteHighToneWave(root / "fake/tone.wav");
    ASSERT_TRUE(CaptureStereoFloats());
    const auto powerIn = [&](const char* filename, Client::Audio::Environment environment)
    {
        return PowerOf(SamplesOf(CaptureDiskOutput(root, filename, catalog,
                                                   [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                                   {
                                                       audio.SetEnvironment(environment);
                                                       audio.RegisterSound(7, "fake/tone.wav");
                                                       audio.PlaySound(7, std::nullopt, false);
                                                   })));
    };

    const double open = powerIn("open.raw", Client::Audio::Environment::Open);
    const double underwater = powerIn("underwater.raw", Client::Audio::Environment::Underwater);

    ASSERT_GT(open, 0.0);
    EXPECT_LT(underwater, 0.25 * open);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, TheInterfaceIsNotMuffled)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/tone.wav", 1, false, Client::Audio::SoundGroup::Interface});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-interface-water-");
    WriteHighToneWave(root / "fake/tone.wav");
    ASSERT_TRUE(CaptureStereoFloats());
    const auto powerIn = [&](const char* filename, Client::Audio::Environment environment)
    {
        return PowerOf(SamplesOf(CaptureDiskOutput(root, filename, catalog,
                                                   [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                                   {
                                                       audio.SetEnvironment(environment);
                                                       audio.RegisterSound(7, "fake/tone.wav");
                                                       audio.PlaySound(7, std::nullopt, false);
                                                   })));
    };

    const double open = powerIn("open.raw", Client::Audio::Environment::Open);
    const double underwater = powerIn("underwater.raw", Client::Audio::Environment::Underwater);

    ASSERT_GT(open, 0.0);
    EXPECT_GT(underwater, 0.9 * open);
    std::filesystem::remove_all(root);
}

TEST(MiniaudioAudioTest, ACaveLeavesATail)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/click.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-miniaudio-cave-");
    WriteTestWave(root / "fake/click.wav");
    ASSERT_TRUE(CaptureStereoFloats());
    // The peak of the 50 ms that start 200 ms after the 100 ms click ends.
    const auto tailPeak = [&](const char* filename, Client::Audio::Environment environment)
    {
        const std::vector<float> samples =
            SamplesOf(CaptureDiskOutput(root, filename, catalog,
                                        [&](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                                        {
                                            audio.SetEnvironment(environment);
                                            audio.RegisterSound(7, "fake/click.wav");
                                            audio.PlaySound(7, std::nullopt, false);
                                            std::this_thread::sleep_for(std::chrono::milliseconds(400));
                                        }));
        const float full = PeakIn(samples);
        const auto lastLoud = std::find_if(samples.rbegin(), samples.rend(),
                                           [full](float sample) { return std::abs(sample) >= 0.5f * full; });
        const auto clickEnd = static_cast<std::size_t>(samples.rend() - lastLoud);
        const std::size_t start = clickEnd + (200 * SamplesPerMillisecond);
        constexpr std::size_t Window = 50 * SamplesPerMillisecond;
        EXPECT_GT(full, 0.0f);
        EXPECT_GE(samples.size(), start + Window);
        return samples.size() >= start + Window ? PeakIn(std::span<const float>(samples).subspan(start, Window))
                                                : -1.0f;
    };

    EXPECT_GT(tailPeak("cave.raw", Client::Audio::Environment::Cave), 0.0f);
    EXPECT_EQ(tailPeak("open.raw", Client::Audio::Environment::Open), 0.0f);
    std::filesystem::remove_all(root);
}

namespace
{
// The options panel's switches (spec 2026-12-12, § 7): effects and music that started on, muted and heard again on the
// disk driver, with a catalog of one beep.
class MiniaudioAudioSwitches : public ::testing::Test
{
protected:
    static constexpr const char* MusicWave = "Music/theme.wav";

    void SetUp() override
    {
        WriteTestWave(m_root / "fake/beep.wav");
        WriteTestWave(m_root / MusicWave);
        ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));
    }

    void TearDown() override
    {
        std::filesystem::remove_all(m_root);
    }

    template <typename Play> [[nodiscard]] bool Heard(const char* filename, Play play)
    {
        const auto output = CaptureDiskOutput(m_root, filename, m_catalog, play);
        EXPECT_GT(output.size(), 1024U);
        return IsAudible(output);
    }

    [[nodiscard]] auto StartedWith(bool effects, bool music) const
    {
        EXPECT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, (m_root / "started-with.raw").string().c_str()));
        return Client::Audio::Miniaudio::MiniaudioAudio::Create(m_root, m_catalog, effects, music);
    }

    HintRestorer m_restoreHints;
    const RecordingCatalog m_catalog{{7, "fake/beep.wav", 1, false}};
    const std::filesystem::path m_root = UniqueTemporaryRoot("muret-miniaudio-switches-");
};

void PlayTheBeep(Client::Audio::Miniaudio::MiniaudioAudio& audio)
{
    audio.PlaySound(7, std::nullopt, false);
}
} // namespace

TEST_F(MiniaudioAudioSwitches, EffectsTurnedOffAreSilent)
{
    EXPECT_FALSE(Heard("effects-off.raw",
                       [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                       {
                           audio.RegisterSound(7, "fake/beep.wav");
                           static_cast<void>(audio.SetEffectsOn(false));
                           PlayTheBeep(audio);
                       }));
}

TEST_F(MiniaudioAudioSwitches, EffectsTurnedOnAgainAreHeard)
{
    EXPECT_TRUE(Heard("effects-on-again.raw",
                      [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                      {
                          audio.RegisterSound(7, "fake/beep.wav");
                          static_cast<void>(audio.SetEffectsOn(false));
                          static_cast<void>(audio.SetEffectsOn(true));
                          PlayTheBeep(audio);
                      }));
}

TEST_F(MiniaudioAudioSwitches, ASoundLoadedWhileTheEffectsAreOffIsSilent)
{
    EXPECT_FALSE(Heard("loaded-off.raw",
                       [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                       {
                           static_cast<void>(audio.SetEffectsOn(false));
                           audio.RegisterSound(7, "fake/beep.wav");
                           PlayTheBeep(audio);
                       }));
}

TEST_F(MiniaudioAudioSwitches, TheVolumeSetWhileTheEffectsAreOffKeepsThemSilent)
{
    EXPECT_FALSE(Heard("volume-off.raw",
                       [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                       {
                           audio.RegisterSound(7, "fake/beep.wav");
                           static_cast<void>(audio.SetEffectsOn(false));
                           audio.SetEffectsVolume(9);
                           PlayTheBeep(audio);
                       }));
}

TEST_F(MiniaudioAudioSwitches, MusicTurnedOffIsSilent)
{
    EXPECT_FALSE(Heard("music-off.raw",
                       [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                       {
                           static_cast<void>(audio.SetMusicOn(false));
                           audio.Play(MusicWave, Client::Audio::MusicRepeat::Once);
                       }));
}

TEST_F(MiniaudioAudioSwitches, MusicTurnedOnAgainIsHeard)
{
    EXPECT_TRUE(Heard("music-on-again.raw",
                      [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                      {
                          static_cast<void>(audio.SetMusicOn(false));
                          static_cast<void>(audio.SetMusicOn(true));
                          audio.Play(MusicWave, Client::Audio::MusicRepeat::Once);
                      }));
}

TEST_F(MiniaudioAudioSwitches, EffectsThatStartedOnChangeAtOnce)
{
    static_cast<void>(Heard("effects-at-once.raw", [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                            { EXPECT_TRUE(audio.SetEffectsOn(false)); }));
}

TEST_F(MiniaudioAudioSwitches, MusicThatStartedOnChangesAtOnce)
{
    static_cast<void>(Heard("music-at-once.raw", [](Client::Audio::Miniaudio::MiniaudioAudio& audio)
                            { EXPECT_TRUE(audio.SetMusicOn(false)); }));
}

TEST_F(MiniaudioAudioSwitches, EffectsThatStartedOnCanStartNow)
{
    static_cast<void>(Heard("effects-take-now.raw", [](const Client::Audio::Miniaudio::MiniaudioAudio& audio)
                            { EXPECT_TRUE(audio.TakesEffectsNow(true)); }));
}

TEST_F(MiniaudioAudioSwitches, MusicThatStartedOnCanStartNow)
{
    static_cast<void>(Heard("music-take-now.raw", [](const Client::Audio::Miniaudio::MiniaudioAudio& audio)
                            { EXPECT_TRUE(audio.TakesMusicNow(true)); }));
}

// Each query reads its own state: with only one of them started, the other still cannot start (the disk driver
// stands in for a device).
TEST_F(MiniaudioAudioSwitches, MusicThatStartedOffCannotStartNowWithEffectsOn)
{
    const auto audio = StartedWith(true, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesMusicNow(true));
}

TEST_F(MiniaudioAudioSwitches, EffectsThatStartedOnCanStartNowWithMusicOff)
{
    const auto audio = StartedWith(true, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->TakesEffectsNow(true));
}

TEST_F(MiniaudioAudioSwitches, EffectsThatStartedOffCannotStartNowWithMusicOn)
{
    const auto audio = StartedWith(false, true);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesEffectsNow(true));
}

TEST_F(MiniaudioAudioSwitches, MusicThatStartedOnCanStartNowWithEffectsOff)
{
    const auto audio = StartedWith(false, true);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->TakesMusicNow(true));
}

// Without them no sound was loaded and no music track made: turned on, they wait for the next start.
TEST(MiniaudioAudioSwitchesOff, EffectsThatStartedOffWaitForTheNextStart)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->SetEffectsOn(true));
}

TEST(MiniaudioAudioSwitchesOff, MusicThatStartedOffWaitsForTheNextStart)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->SetMusicOn(true));
}

// What the options panel asks before Aceptar: what SetEffectsOn and SetMusicOn would answer.
TEST(MiniaudioAudioSwitchesOff, EffectsThatStartedOffCannotStartNow)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesEffectsNow(true));
}

TEST(MiniaudioAudioSwitchesOff, MusicThatStartedOffCannotStartNow)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesMusicNow(true));
}

TEST(MiniaudioAudioSwitchesOff, WhatStartedOffCanStopNow)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->TakesEffectsNow(false));
    EXPECT_TRUE(audio.Value()->TakesMusicNow(false));
}

// Off is what they already are.
TEST(MiniaudioAudioSwitchesOff, WhatStartedOffIsOffAtOnce)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Miniaudio::MiniaudioAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->SetEffectsOn(false));
    EXPECT_TRUE(audio.Value()->SetMusicOn(false));
}
