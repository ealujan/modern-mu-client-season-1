#include "Audio/ISoundCatalog.h"
#include "Maps/MapId.h"
#include "Sound/SoundCatalog.h"
#include "Audio/SoundDefinition.h"
#include "Audio/Sdl/SdlAudio.h"

#include <SDL3/SDL_hints.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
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
    }

    ~HintRestorer()
    {
        Restore(SDL_HINT_AUDIO_DRIVER, m_driver);
        Restore(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, m_output);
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
};

constexpr std::uint32_t TestWaveSampleRate = 22050;

void WriteTestWave(const std::filesystem::path& path, std::uint32_t samples = TestWaveSampleRate / 10)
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
        write16(file, 10000);
    }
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

template <typename Play>
std::vector<std::uint8_t> CaptureDiskOutput(const std::filesystem::path& root, const char* filename,
                                            const Client::Audio::ISoundCatalog& catalog, Play play)
{
    const auto outputPath = root / filename;
    if (!SDL_SetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, outputPath.string().c_str()))
    {
        ADD_FAILURE() << "no se pudo elegir el archivo de salida";
        return {};
    }
    auto playback = Client::Audio::Sdl::SdlAudio::Create(root, catalog);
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
    Client::Audio::Sdl::SdlAudio::Create(root, std::forward<Catalog>(catalog));
};

static_assert(CreatableWith<const RecordingCatalog&>);
static_assert(!CreatableWith<RecordingCatalog>, "a temporary catalog would dangle once Create returns");
} // namespace

TEST(SdlAudioTest, WritesLoopedSyntheticAudioToDiskDriver)
{
    HintRestorer restoreHints;
    const auto sound = Client::Sound::FindSound(25);
    ASSERT_TRUE(sound);
    const std::filesystem::path root = UniqueTemporaryRoot("muret-sdl-audio-");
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
                                [&](Client::Audio::Sdl::SdlAudio& audio)
                                {
                                    audio.SetEffectsVolume(5);
                                    audio.PlaySound(sound->id, std::nullopt, true);
                                });
    ASSERT_GT(looped.size(), 1024U);
    const auto tail = looped.end() - static_cast<std::ptrdiff_t>(looped.size() / 4);
    EXPECT_TRUE(std::any_of(tail, looped.end(), nonzero));

    const auto unregistered = capture("unregistered.raw", [&](Client::Audio::Sdl::SdlAudio& audio)
                                      { audio.PlaySound(mapSound.id, std::nullopt, false); });
    EXPECT_GT(unregistered.size(), 1024U);
    EXPECT_FALSE(std::ranges::any_of(unregistered, nonzero));

    const auto registered = capture("registered.raw",
                                    [&](Client::Audio::Sdl::SdlAudio& audio)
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
                                [&](Client::Audio::Sdl::SdlAudio& audio)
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
                                  [&](Client::Audio::Sdl::SdlAudio& audio)
                                  {
                                      audio.Play(MusicWave);
                                      std::this_thread::sleep_for(std::chrono::milliseconds(1800));
                                      EXPECT_EQ(audio.ProgressPercent(), 0);
                                  });
    EXPECT_GT(finished.size(), 1024U);
    EXPECT_TRUE(std::ranges::any_of(finished, nonzero));

    const auto disabled = Client::Audio::Sdl::SdlAudio::Create(root, Client::Sound::GameSoundCatalog(), false, false);
    ASSERT_TRUE(disabled.HasValue());
    EXPECT_TRUE(disabled.Value()->DriverName().empty());
    std::filesystem::remove_all(root);
}

TEST(SdlAudioTest, PlaysOnlySoundsTheInjectedCatalogKnows)
{
    HintRestorer restoreHints;
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const std::filesystem::path root = UniqueTemporaryRoot("muret-sdl-audio-catalog-");
    WriteTestWave(root / "fake/beep.wav");
    WriteTestWave(root / "fake/other.wav");
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "disk"));

    const auto known = CaptureDiskOutput(root, "known.raw", catalog,
                                         [](Client::Audio::Sdl::SdlAudio& audio)
                                         {
                                             audio.RegisterSound(7, "fake/beep.wav");
                                             audio.PlaySound(7, std::nullopt, false);
                                         });
    const auto unknown = CaptureDiskOutput(root, "unknown.raw", catalog,
                                           [](Client::Audio::Sdl::SdlAudio& audio)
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

TEST(SdlAudioTest, IgnoresRegistrationsWhileEffectsAreOff)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    audio.Value()->RegisterSound(7, "fake/beep.wav");

    EXPECT_TRUE(catalog.Lookups().empty());
}

namespace
{
// The options panel's switches (spec 2026-12-12, § 7): effects and music that started on, muted and heard again on the
// disk driver, with a catalog of one beep.
class SdlAudioSwitches : public ::testing::Test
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
        return Client::Audio::Sdl::SdlAudio::Create(m_root, m_catalog, effects, music);
    }

    HintRestorer m_restoreHints;
    const RecordingCatalog m_catalog{{7, "fake/beep.wav", 1, false}};
    const std::filesystem::path m_root = UniqueTemporaryRoot("muret-sdl-audio-switches-");
};

void PlayTheBeep(Client::Audio::Sdl::SdlAudio& audio)
{
    audio.PlaySound(7, std::nullopt, false);
}
} // namespace

TEST_F(SdlAudioSwitches, EffectsTurnedOffAreSilent)
{
    EXPECT_FALSE(Heard("effects-off.raw",
                       [](Client::Audio::Sdl::SdlAudio& audio)
                       {
                           audio.RegisterSound(7, "fake/beep.wav");
                           static_cast<void>(audio.SetEffectsOn(false));
                           PlayTheBeep(audio);
                       }));
}

TEST_F(SdlAudioSwitches, EffectsTurnedOnAgainAreHeard)
{
    EXPECT_TRUE(Heard("effects-on-again.raw",
                      [](Client::Audio::Sdl::SdlAudio& audio)
                      {
                          audio.RegisterSound(7, "fake/beep.wav");
                          static_cast<void>(audio.SetEffectsOn(false));
                          static_cast<void>(audio.SetEffectsOn(true));
                          PlayTheBeep(audio);
                      }));
}

TEST_F(SdlAudioSwitches, ASoundLoadedWhileTheEffectsAreOffIsSilent)
{
    EXPECT_FALSE(Heard("loaded-off.raw",
                       [](Client::Audio::Sdl::SdlAudio& audio)
                       {
                           static_cast<void>(audio.SetEffectsOn(false));
                           audio.RegisterSound(7, "fake/beep.wav");
                           PlayTheBeep(audio);
                       }));
}

TEST_F(SdlAudioSwitches, TheVolumeSetWhileTheEffectsAreOffKeepsThemSilent)
{
    EXPECT_FALSE(Heard("volume-off.raw",
                       [](Client::Audio::Sdl::SdlAudio& audio)
                       {
                           audio.RegisterSound(7, "fake/beep.wav");
                           static_cast<void>(audio.SetEffectsOn(false));
                           audio.SetEffectsVolume(9);
                           PlayTheBeep(audio);
                       }));
}

TEST_F(SdlAudioSwitches, MusicTurnedOffIsSilent)
{
    EXPECT_FALSE(Heard("music-off.raw",
                       [](Client::Audio::Sdl::SdlAudio& audio)
                       {
                           static_cast<void>(audio.SetMusicOn(false));
                           audio.Play(MusicWave);
                       }));
}

TEST_F(SdlAudioSwitches, MusicTurnedOnAgainIsHeard)
{
    EXPECT_TRUE(Heard("music-on-again.raw",
                      [](Client::Audio::Sdl::SdlAudio& audio)
                      {
                          static_cast<void>(audio.SetMusicOn(false));
                          static_cast<void>(audio.SetMusicOn(true));
                          audio.Play(MusicWave);
                      }));
}

TEST_F(SdlAudioSwitches, EffectsThatStartedOnChangeAtOnce)
{
    static_cast<void>(Heard("effects-at-once.raw",
                            [](Client::Audio::Sdl::SdlAudio& audio) { EXPECT_TRUE(audio.SetEffectsOn(false)); }));
}

TEST_F(SdlAudioSwitches, MusicThatStartedOnChangesAtOnce)
{
    static_cast<void>(
        Heard("music-at-once.raw", [](Client::Audio::Sdl::SdlAudio& audio) { EXPECT_TRUE(audio.SetMusicOn(false)); }));
}

TEST_F(SdlAudioSwitches, EffectsThatStartedOnCanStartNow)
{
    static_cast<void>(Heard("effects-take-now.raw", [](const Client::Audio::Sdl::SdlAudio& audio)
                            { EXPECT_TRUE(audio.TakesEffectsNow(true)); }));
}

TEST_F(SdlAudioSwitches, MusicThatStartedOnCanStartNow)
{
    static_cast<void>(Heard("music-take-now.raw",
                            [](const Client::Audio::Sdl::SdlAudio& audio) { EXPECT_TRUE(audio.TakesMusicNow(true)); }));
}

// Each query reads its own state: with only one of them started, the other still cannot start (the disk driver
// stands in for a device).
TEST_F(SdlAudioSwitches, MusicThatStartedOffCannotStartNowWithEffectsOn)
{
    const auto audio = StartedWith(true, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesMusicNow(true));
}

TEST_F(SdlAudioSwitches, EffectsThatStartedOnCanStartNowWithMusicOff)
{
    const auto audio = StartedWith(true, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->TakesEffectsNow(true));
}

TEST_F(SdlAudioSwitches, EffectsThatStartedOffCannotStartNowWithMusicOn)
{
    const auto audio = StartedWith(false, true);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesEffectsNow(true));
}

TEST_F(SdlAudioSwitches, MusicThatStartedOnCanStartNowWithEffectsOff)
{
    const auto audio = StartedWith(false, true);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->TakesMusicNow(true));
}

// Without them no sound was loaded and no music track made: turned on, they wait for the next start.
TEST(SdlAudioSwitchesOff, EffectsThatStartedOffWaitForTheNextStart)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->SetEffectsOn(true));
}

TEST(SdlAudioSwitchesOff, MusicThatStartedOffWaitsForTheNextStart)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->SetMusicOn(true));
}

// What the options panel asks before Aceptar: what SetEffectsOn and SetMusicOn would answer.
TEST(SdlAudioSwitchesOff, EffectsThatStartedOffCannotStartNow)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesEffectsNow(true));
}

TEST(SdlAudioSwitchesOff, MusicThatStartedOffCannotStartNow)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_FALSE(audio.Value()->TakesMusicNow(true));
}

TEST(SdlAudioSwitchesOff, WhatStartedOffCanStopNow)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->TakesEffectsNow(false));
    EXPECT_TRUE(audio.Value()->TakesMusicNow(false));
}

// Off is what they already are.
TEST(SdlAudioSwitchesOff, WhatStartedOffIsOffAtOnce)
{
    const RecordingCatalog catalog({7, "fake/beep.wav", 1, false});
    const auto audio =
        Client::Audio::Sdl::SdlAudio::Create(std::filesystem::temp_directory_path(), catalog, false, false);
    ASSERT_TRUE(audio.HasValue());

    EXPECT_TRUE(audio.Value()->SetEffectsOn(false));
    EXPECT_TRUE(audio.Value()->SetMusicOn(false));
}
