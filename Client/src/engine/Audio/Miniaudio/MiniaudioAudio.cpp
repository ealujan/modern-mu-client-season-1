#include "Audio/Miniaudio/MiniaudioAudio.h"

#include "Audio/Environment.h"
#include "Audio/IMusicStream.h"
#include "Audio/ISoundCatalog.h"
#include "Audio/SoundDefinition.h"
#include "Audio/VoicePicker.h"
#include "Audio/Volumes.h"
#include "Core/Expected.h"
#include "Data/DataFile.h"
#include "Data/DataPath.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>
#include <extras/nodes/ma_reverb_node/ma_reverb_node.h>
#include <extras/nodes/ma_reverb_node/verblib.h>
#include <miniaudio.h>

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Client::Audio::Miniaudio
{
namespace
{
constexpr std::uint8_t MaxEffectsVolume = 9;
constexpr std::int32_t WorldSoundBegin = 0xA0;
constexpr std::int32_t WorldSoundEnd = 0x1C2;
constexpr std::array<int, 10> EffectsVolumeDecibels{-10000, -2000, -1397, -1045, -795, -602, -443, -309, -193, -91};
// The most copies a sound gets: the catalog's largest reservation, four buffers.
constexpr std::size_t MaxVoices = 4;

// A positional sound, in world units (a tile is 100): whole up to three tiles away, fading linearly to silence at
// twenty. Tuned by ear.
constexpr float MinHearingDistance = 300.0f;
constexpr float MaxHearingDistance = 2000.0f;
constexpr float HearingRolloff = 1.0f;
// MU's up is z, where miniaudio assumes y.
constexpr glm::vec3 WorldUp{0.0f, 0.0f, 1.0f};
constexpr ma_uint32 Listener = 0;

// The mix SDL plays: stereo floats, at the device's rate when SDL knows it.
constexpr int MixChannels = 2;
constexpr int FallbackSampleRate = 48000;
// Frames the audio thread mixes per pass while it fills what the device asks for.
constexpr std::size_t FeedFrames = 1024;
// The mixer works in blocks of this many frames (10 ms at 48 kHz), whatever a pass asks for. A node with several
// outputs (the splitter of the environments) keeps one block for all of them: with blocks larger than its cache, each
// output would read the sounds again and play them that many times faster.
constexpr ma_uint32 MixBlockFrames = 480;
constexpr int FrameBytes = MixChannels * static_cast<int>(sizeof(float));

constexpr ma_uint32 EffectFlags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
constexpr ma_uint32 MusicFlags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
// A track whose length is read from its bytes is read whole once; the game's longest Ogg is under 2 MB.
constexpr std::uintmax_t MaxMeasuredTrackBytes = 64ull * 1024 * 1024;

// A new track grows over this while the one before goes quiet over the same time.
constexpr ma_uint64 MusicFadeMilliseconds = 1000;

// The world's sounds (the effects and the ambience) leave a splitter three ways, and the environment opens the ones it
// uses with their volumes, which the audio thread reads atomically: as they are, through the low-pass, and the echo.
constexpr ma_uint32 DryWay = 0;
constexpr ma_uint32 FilteredWay = 1;
constexpr ma_uint32 EchoWay = 2;
constexpr ma_uint32 WorldWayCount = 3;
// Under water the world's sounds lose what is above this. Tuned by ear.
constexpr double UnderwaterCutoff = 800.0;
constexpr ma_uint32 UnderwaterFilterOrder = 2;
// A cave's echo: its share of the mix and how long it rings (verblib's room size, 0 to 1). Tuned by ear.
constexpr float CaveWet = 0.3f;
constexpr float CaveRoomSize = 0.7f;

// One volume group per SoundGroup and one for the music, all under the engine's master volume. miniaudio leaves a
// group unplaced, so a group's mix does not move with the listener.
constexpr std::size_t MusicGroup = 3;
constexpr std::size_t GroupCount = 4;

std::size_t GroupIndex(Audio::SoundGroup group)
{
    return static_cast<std::size_t>(group);
}

float PercentGain(std::uint8_t percent)
{
    return static_cast<float>(std::min(percent, MaxVolumePercent)) / static_cast<float>(MaxVolumePercent);
}

float EffectsGain(std::uint8_t level)
{
    if (level == 0)
    {
        return 0.0f;
    }
    return std::pow(10.0f, static_cast<float>(EffectsVolumeDecibels[level]) / 2000.0f);
}

bool IsWorldSound(std::int32_t id)
{
    return id >= WorldSoundBegin && id < WorldSoundEnd;
}

std::string SdlError(std::string_view action)
{
    return std::string(action) + ": " + SDL_GetError();
}

int DeviceSampleRate()
{
    SDL_AudioSpec spec{};
    int frames = 0;
    if (!SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &frames) || spec.freq <= 0)
    {
        return FallbackSampleRate;
    }
    return spec.freq;
}

// Windows opens a path with any character only through the wide-character call.
ma_result InitFromFile(ma_engine& engine, const std::filesystem::path& path, ma_uint32 flags, ma_sound_group& group,
                       ma_sound& sound)
{
#ifdef _WIN32
    return ma_sound_init_from_file_w(&engine, path.c_str(), flags, &group, nullptr, &sound);
#else
    return ma_sound_init_from_file(&engine, path.c_str(), flags, &group, nullptr, &sound);
#endif
}

// A track's length in whole seconds, 0 when unknown. A streamed Ogg Vorbis has none (stb_vorbis reads it page by page
// through miniaudio's callbacks), so a decoder of its own finds it in the file's bytes, where stb_vorbis can seek. Not
// from the path: miniaudio opens an Ogg by a wide path (Windows) only through those same callbacks.
std::int64_t TrackSeconds(ma_sound& stream, const std::filesystem::path& path)
{
    if (float length = 0.0f; ma_sound_get_length_in_seconds(&stream, &length) == MA_SUCCESS && length > 0.0f)
    {
        return static_cast<std::int64_t>(length);
    }
    const Core::Expected<std::vector<char>, std::error_code> bytes = Data::ReadDataFile(path, MaxMeasuredTrackBytes);
    ma_decoder decoder;
    if (!bytes.HasValue() || bytes.Value().empty() ||
        ma_decoder_init_memory(bytes.Value().data(), bytes.Value().size(), nullptr, &decoder) != MA_SUCCESS)
    {
        return 0;
    }
    ma_uint64 frames = 0;
    const bool known = ma_decoder_get_length_in_pcm_frames(&decoder, &frames) == MA_SUCCESS;
    const ma_uint32 sampleRate = decoder.outputSampleRate;
    ma_decoder_uninit(&decoder);
    return known && sampleRate > 0 ? static_cast<std::int64_t>(frames / sampleRate) : 0;
}

struct SoundDeleter
{
    void operator()(ma_sound* sound) const
    {
        ma_sound_uninit(sound);
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the pair of the new in LoadFile.
        delete sound;
    }
};

// miniaudio keeps the sound's address while the engine mixes it: it never moves.
using SoundHandle = std::unique_ptr<ma_sound, SoundDeleter>;

SoundHandle LoadFile(ma_engine& engine, const std::filesystem::path& path, ma_uint32 flags, ma_sound_group& group)
{
    auto sound = std::make_unique<ma_sound>();
    if (InitFromFile(engine, path, flags, group, *sound) != MA_SUCCESS)
    {
        return {};
    }
    return SoundHandle(sound.release());
}

// Shares the decoded samples of the first copy, which the resource manager counts.
SoundHandle CopySound(ma_engine& engine, const ma_sound& first, ma_sound_group& group)
{
    auto sound = std::make_unique<ma_sound>();
    if (ma_sound_init_copy(&engine, &first, EffectFlags, &group, sound.get()) != MA_SUCCESS)
    {
        return {};
    }
    return SoundHandle(sound.release());
}
} // namespace

struct MiniaudioAudio::Impl
{
    struct Voice
    {
        SoundHandle sound;
        std::optional<glm::vec3> origin;
        // StopSound without a rewind pauses: the next PlaySound goes on from there.
        bool paused = false;
    };

    struct Sound
    {
        // Empty when the file failed: the ID stays reserved with nothing to play.
        std::vector<Voice> voices;
        // The catalog's 3D buffer: a request with an origin is placed by the listener.
        bool positional = false;
        // Where PickVoice starts looking for a free copy.
        std::size_t next = 0;
    };

    explicit Impl(const Audio::ISoundCatalog& soundCatalog) : catalog(soundCatalog) {}

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;

    const Audio::ISoundCatalog& catalog;
    std::filesystem::path dataRoot;
    ma_engine engine{};
    SDL_AudioStream* device = nullptr;
    std::array<float, FeedFrames * MixChannels> mixBuffer{};
    SoundHandle music;
    // The track before, fading out until its fade ends or the next change cuts it.
    SoundHandle fadingMusic;
    std::int64_t musicSeconds = 0;
    std::unordered_map<std::int32_t, Sound> sounds;
    // The groups' first groupsInitialized are live; a sound's group outlives it.
    std::array<ma_sound_group, GroupCount> groups{};
    std::size_t groupsInitialized = 0;
    ma_splitter_node worldSplitter{};
    ma_lpf_node underwaterFilter{};
    ma_reverb_node caveReverb{};
    bool splitterInitialized = false;
    bool filterInitialized = false;
    bool reverbInitialized = false;
    Audio::Environment environment = Audio::Environment::Open;
    Audio::Volumes volumes;
    std::uint8_t effectsVolume = 5;
    bool effectsEnabled = true;
    bool musicEnabled = true;
    // The options panel's switches: off mutes what started on.
    bool effectsMuted = false;
    bool musicMuted = false;
    bool audioInitialized = false;
    bool engineInitialized = false;

    ~Impl()
    {
        // The device goes first: once it is closed, the audio thread no longer reads the engine.
        if (device != nullptr)
        {
            SDL_DestroyAudioStream(device);
        }
        music.reset();
        fadingMusic.reset();
        sounds.clear();
        for (std::size_t index = 0; index < groupsInitialized; ++index)
        {
            ma_sound_group_uninit(&groups[index]);
        }
        ReleaseTheWorldChain();
        if (engineInitialized)
        {
            ma_engine_uninit(&engine);
        }
        if (audioInitialized)
        {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
    }

    [[nodiscard]] Core::Expected<bool, std::string> Start()
    {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        {
            return Core::Unexpected(SdlError("SDL no pudo iniciar el audio"));
        }
        audioInitialized = true;
        const int sampleRate = DeviceSampleRate();
        ma_engine_config config = ma_engine_config_init();
        config.noDevice = MA_TRUE;
        config.channels = MixChannels;
        config.sampleRate = static_cast<ma_uint32>(sampleRate);
        config.periodSizeInFrames = MixBlockFrames;
        if (const ma_result result = ma_engine_init(&config, &engine); result != MA_SUCCESS)
        {
            return Core::Unexpected(std::string("miniaudio no pudo iniciar el mezclador: ") +
                                    ma_result_description(result));
        }
        engineInitialized = true;
        ma_engine_listener_set_world_up(&engine, Listener, WorldUp.x, WorldUp.y, WorldUp.z);
        for (ma_sound_group& group : groups)
        {
            if (const ma_result result = ma_sound_group_init(&engine, 0, nullptr, &group); result != MA_SUCCESS)
            {
                return Core::Unexpected(std::string("miniaudio no pudo crear los grupos de volumen: ") +
                                        ma_result_description(result));
            }
            ++groupsInitialized;
        }
        if (const ma_result result = BuildTheWorldChain(static_cast<ma_uint32>(sampleRate)); result != MA_SUCCESS)
        {
            return Core::Unexpected(std::string("miniaudio no pudo armar los ambientes: ") +
                                    ma_result_description(result));
        }
        ApplyVolumes();
        const SDL_AudioSpec spec{SDL_AUDIO_F32, MixChannels, sampleRate};
        device = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Impl::FeedTheDevice, this);
        if (device == nullptr || !SDL_ResumeAudioStreamDevice(device))
        {
            return Core::Unexpected(SdlError("SDL no pudo abrir el dispositivo de audio"));
        }
        return true;
    }

    // Before the device starts: the splitter's three ways to the engine and the world's groups into it.
    ma_result BuildTheWorldChain(ma_uint32 sampleRate)
    {
        ma_node_graph* graph = ma_engine_get_node_graph(&engine);
        ma_splitter_node_config splitter = ma_splitter_node_config_init(MixChannels);
        splitter.outputBusCount = WorldWayCount;
        ma_result result = ma_splitter_node_init(graph, &splitter, nullptr, &worldSplitter);
        splitterInitialized = result == MA_SUCCESS;
        const ma_lpf_node_config filter =
            ma_lpf_node_config_init(MixChannels, sampleRate, UnderwaterCutoff, UnderwaterFilterOrder);
        if (result == MA_SUCCESS)
        {
            result = ma_lpf_node_init(graph, &filter, nullptr, &underwaterFilter);
            filterInitialized = result == MA_SUCCESS;
        }
        const ma_reverb_node_config reverb = ma_reverb_node_config_init(MixChannels, sampleRate);
        if (result == MA_SUCCESS)
        {
            result = ma_reverb_node_init(graph, &reverb, nullptr, &caveReverb);
            reverbInitialized = result == MA_SUCCESS;
        }
        if (result != MA_SUCCESS)
        {
            return result;
        }
        // Only the echo: the dry way carries the sound itself.
        verblib_set_dry(&caveReverb.reverb, 0.0f);
        verblib_set_room_size(&caveReverb.reverb, CaveRoomSize);
        ma_node* endpoint = ma_engine_get_endpoint(&engine);
        ma_node_attach_output_bus(&worldSplitter, DryWay, endpoint, 0);
        ma_node_attach_output_bus(&worldSplitter, FilteredWay, &underwaterFilter, 0);
        ma_node_attach_output_bus(&underwaterFilter, 0, endpoint, 0);
        ma_node_attach_output_bus(&worldSplitter, EchoWay, &caveReverb, 0);
        ma_node_attach_output_bus(&caveReverb, 0, endpoint, 0);
        for (const Audio::SoundGroup group : {Audio::SoundGroup::Effects, Audio::SoundGroup::Ambience})
        {
            ma_node_attach_output_bus(&groups[GroupIndex(group)], 0, &worldSplitter, 0);
        }
        ApplyEnvironment();
        return MA_SUCCESS;
    }

    // After the groups, which feed the splitter.
    void ReleaseTheWorldChain()
    {
        if (reverbInitialized)
        {
            ma_reverb_node_uninit(&caveReverb, nullptr);
        }
        if (filterInitialized)
        {
            ma_lpf_node_uninit(&underwaterFilter, nullptr);
        }
        if (splitterInitialized)
        {
            ma_splitter_node_uninit(&worldSplitter, nullptr);
        }
    }

    void ApplyEnvironment()
    {
        const bool underwater = environment == Audio::Environment::Underwater;
        ma_node_set_output_bus_volume(&worldSplitter, DryWay, underwater ? 0.0f : 1.0f);
        ma_node_set_output_bus_volume(&worldSplitter, FilteredWay, underwater ? 1.0f : 0.0f);
        ma_node_set_output_bus_volume(&caveReverb, 0, environment == Audio::Environment::Cave ? CaveWet : 0.0f);
    }

    // On SDL's audio thread, with the stream locked: mixes at least what the device asked for.
    static void SDLCALL FeedTheDevice(void* userdata, SDL_AudioStream* stream, int additionalAmount,
                                      int /*totalAmount*/)
    {
        static_cast<Impl*>(userdata)->Feed(stream, additionalAmount);
    }

    void Feed(SDL_AudioStream* stream, int bytes)
    {
        auto pendingFrames = static_cast<std::size_t>((bytes + FrameBytes - 1) / FrameBytes);
        while (pendingFrames > 0)
        {
            const std::size_t chunk = std::min(pendingFrames, FeedFrames);
            ma_uint64 read = 0;
            if (ma_engine_read_pcm_frames(&engine, mixBuffer.data(), chunk, &read) != MA_SUCCESS || read == 0)
            {
                return;
            }
            SDL_PutAudioStreamData(stream, mixBuffer.data(), static_cast<int>(read) * FrameBytes);
            pendingFrames -= static_cast<std::size_t>(read);
        }
    }

    // The master on the engine, the music and the ambience and interface groups; the effects group stays whole and the
    // effects level sets each sound's.
    void ApplyVolumes()
    {
        ma_engine_set_volume(&engine, PercentGain(volumes.master));
        ma_sound_group_set_volume(&groups[GroupIndex(Audio::SoundGroup::Ambience)], PercentGain(volumes.ambience));
        ma_sound_group_set_volume(&groups[GroupIndex(Audio::SoundGroup::Interface)],
                                  PercentGain(volumes.interfaceSounds));
        ma_sound_group_set_volume(&groups[MusicGroup], PercentGain(volumes.music));
    }

    // The playing track becomes the one fading out, and the one that was still fading is cut.
    void FadeOutTheMusic()
    {
        fadingMusic = std::move(music);
        if (fadingMusic)
        {
            ma_sound_stop_with_fade_in_milliseconds(fadingMusic.get(), MusicFadeMilliseconds);
        }
    }

    void LoadSound(Sound& sound, std::string_view relativePath, std::size_t voiceCount, Audio::SoundGroup soundGroup)
    {
        std::error_code error;
        const auto path = Data::ResolveDataPath(dataRoot, relativePath, error);
        if (!path)
        {
            return;
        }
        ma_sound_group& group = groups[GroupIndex(soundGroup)];
        SoundHandle first = LoadFile(engine, *path, EffectFlags, group);
        if (!first)
        {
            return;
        }
        sound.voices.reserve(voiceCount);
        sound.voices.push_back(Voice{std::move(first), std::nullopt, false});
        while (sound.voices.size() < voiceCount)
        {
            SoundHandle copy = CopySound(engine, *sound.voices.front().sound, group);
            if (!copy)
            {
                break;
            }
            sound.voices.push_back(Voice{std::move(copy), std::nullopt, false});
        }
        const float gain = EffectsVolumeNow();
        for (Voice& voice : sound.voices)
        {
            ma_sound_set_volume(voice.sound.get(), gain);
            ma_sound_set_attenuation_model(voice.sound.get(), ma_attenuation_model_linear);
            ma_sound_set_min_distance(voice.sound.get(), MinHearingDistance);
            ma_sound_set_max_distance(voice.sound.get(), MaxHearingDistance);
            ma_sound_set_rolloff(voice.sound.get(), HearingRolloff);
        }
    }

    // A positional sound with an origin is placed around the listener; any other plays in the middle, as before.
    static void PlaceVoice(Voice& voice, bool positional, std::optional<glm::vec3> origin)
    {
        ma_sound* sound = voice.sound.get();
        const bool placed = positional && origin.has_value();
        ma_sound_set_spatialization_enabled(sound, placed ? MA_TRUE : MA_FALSE);
        if (placed)
        {
            ma_sound_set_position(sound, origin->x, origin->y, origin->z);
        }
    }

    // A paused copy resumes, a playing one only changes its loop and a stopped one starts again from the beginning.
    static void PlayVoice(Voice& voice, std::optional<glm::vec3> origin, bool loop)
    {
        ma_sound* sound = voice.sound.get();
        ma_sound_set_looping(sound, loop ? MA_TRUE : MA_FALSE);
        voice.origin = origin;
        if (voice.paused)
        {
            voice.paused = false;
            ma_sound_start(sound);
            return;
        }
        if (ma_sound_is_playing(sound) == MA_TRUE)
        {
            return;
        }
        ma_sound_seek_to_pcm_frame(sound, 0);
        ma_sound_start(sound);
    }

    static void StopVoice(Voice& voice, bool rewind)
    {
        ma_sound* sound = voice.sound.get();
        if (rewind)
        {
            ma_sound_stop(sound);
            ma_sound_seek_to_pcm_frame(sound, 0);
            voice.paused = false;
        }
        else if (ma_sound_is_playing(sound) == MA_TRUE)
        {
            ma_sound_stop(sound);
            voice.paused = true;
        }
    }

    [[nodiscard]] float EffectsVolumeNow() const
    {
        return effectsMuted ? 0.0f : EffectsGain(effectsVolume);
    }

    void ApplyEffectsVolume()
    {
        const float gain = EffectsVolumeNow();
        for (auto& [id, sound] : sounds)
        {
            (void)id;
            for (Voice& voice : sound.voices)
            {
                ma_sound_set_volume(voice.sound.get(), gain);
            }
        }
    }

    [[nodiscard]] bool MusicStarted() const
    {
        return musicEnabled && engineInitialized;
    }
};

MiniaudioAudio::MiniaudioAudio(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

Core::Expected<std::unique_ptr<MiniaudioAudio>, std::string>
MiniaudioAudio::Create(const std::filesystem::path& dataRoot,
                       std::reference_wrapper<const Audio::ISoundCatalog> catalog, bool effectsEnabled,
                       bool musicEnabled)
{
    auto impl = std::make_unique<Impl>(catalog.get());
    impl->dataRoot = dataRoot;
    impl->effectsEnabled = effectsEnabled;
    impl->musicEnabled = musicEnabled;
    if (!effectsEnabled && !musicEnabled)
    {
        return std::unique_ptr<MiniaudioAudio>(new MiniaudioAudio(std::move(impl)));
    }
    // Impl owns what started from here, also when the start fails half way.
    if (auto started = impl->Start(); !started.HasValue())
    {
        return Core::Unexpected(std::move(started).Error());
    }
    auto audio = std::unique_ptr<MiniaudioAudio>(new MiniaudioAudio(std::move(impl)));
    if (effectsEnabled)
    {
        for (const Audio::SoundDefinition& sound : catalog.get().StartupSounds())
        {
            audio->RegisterSound(sound.id, sound.path);
        }
    }
    return audio;
}

MiniaudioAudio::~MiniaudioAudio() = default;

std::string_view MiniaudioAudio::DriverName() const
{
    const char* driver = m_impl->audioInitialized ? SDL_GetCurrentAudioDriver() : nullptr;
    return driver != nullptr ? std::string_view(driver) : std::string_view{};
}

void MiniaudioAudio::PlaySound(std::int32_t id, std::optional<glm::vec3> origin, bool loop)
{
    const auto it = m_impl->sounds.find(id);
    if (it == m_impl->sounds.end() || it->second.voices.empty())
    {
        return;
    }
    Impl::Sound& sound = it->second;
    std::array<VoiceState, MaxVoices> states{};
    const std::size_t count = std::min(sound.voices.size(), MaxVoices);
    for (std::size_t index = 0; index < count; ++index)
    {
        const Impl::Voice& voice = sound.voices[index];
        states[index] = VoiceState{ma_sound_is_playing(voice.sound.get()) == MA_TRUE, voice.origin};
    }
    // 0x41ed10 never moved past a sound's first buffer: the other copies are new.
    const auto picked = PickVoice(std::span<const VoiceState>(states.data(), count), origin, loop, sound.next);
    if (!picked)
    {
        return;
    }
    Impl::PlaceVoice(sound.voices[*picked], sound.positional, origin);
    Impl::PlayVoice(sound.voices[*picked], origin, loop);
    sound.next = (*picked + 1) % count;
}

void MiniaudioAudio::StopSound(std::int32_t id, bool rewind)
{
    const auto it = m_impl->sounds.find(id);
    if (it == m_impl->sounds.end())
    {
        return;
    }
    for (Impl::Voice& voice : it->second.voices)
    {
        Impl::StopVoice(voice, rewind);
    }
}

void MiniaudioAudio::Play(std::string_view relativePath, Audio::MusicRepeat repeat)
{
    if (!m_impl->musicEnabled || !m_impl->engineInitialized)
    {
        return;
    }
    m_impl->FadeOutTheMusic();
    std::error_code error;
    const auto path = Data::ResolveDataPath(m_impl->dataRoot, relativePath, error);
    if (!path)
    {
        return;
    }
    m_impl->music = LoadFile(m_impl->engine, *path, MusicFlags, m_impl->groups[MusicGroup]);
    if (!m_impl->music)
    {
        return;
    }
    m_impl->musicSeconds = TrackSeconds(*m_impl->music, *path);
    ma_sound* music = m_impl->music.get();
    ma_sound_set_volume(music, m_impl->musicMuted ? 0.0f : 1.0f);
    // Once is the original's: the 1 that 0x4acfd0 passes to wzAudioPlay does not repeat the track (CL10).
    ma_sound_set_looping(music, repeat == Audio::MusicRepeat::Forever ? MA_TRUE : MA_FALSE);
    ma_sound_set_fade_in_milliseconds(music, 0.0f, 1.0f, MusicFadeMilliseconds);
    ma_sound_start(music);
}

void MiniaudioAudio::Stop()
{
    m_impl->FadeOutTheMusic();
}

void MiniaudioAudio::SetEffectsVolume(std::uint8_t level)
{
    m_impl->effectsVolume = std::min(level, MaxEffectsVolume);
    m_impl->ApplyEffectsVolume();
}

void MiniaudioAudio::SetVolumes(const Audio::Volumes& volumes)
{
    m_impl->volumes = volumes;
    if (m_impl->groupsInitialized == GroupCount)
    {
        m_impl->ApplyVolumes();
    }
}

void MiniaudioAudio::SetEnvironment(Audio::Environment environment)
{
    m_impl->environment = environment;
    if (m_impl->reverbInitialized)
    {
        m_impl->ApplyEnvironment();
    }
}

void MiniaudioAudio::SetListener(glm::vec3 position, glm::vec3 forward)
{
    if (!m_impl->engineInitialized)
    {
        return;
    }
    ma_engine_listener_set_position(&m_impl->engine, Listener, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&m_impl->engine, Listener, forward.x, forward.y, forward.z);
}

void MiniaudioAudio::RegisterSound(std::int32_t id, std::string_view path)
{
    if (!m_impl->effectsEnabled || !m_impl->engineInitialized || id < 0)
    {
        return;
    }
    const auto definition = m_impl->catalog.Find(id, path);
    if (!definition || definition->voices == 0)
    {
        return;
    }
    // 0x41eac0 reserves the ID before opening the WAV. A failure keeps the ID with no sound.
    if (const auto [sound, inserted] = m_impl->sounds.try_emplace(id); inserted)
    {
        sound->second.positional = definition->positional;
        m_impl->LoadSound(sound->second, definition->path, std::min<std::size_t>(definition->voices, MaxVoices),
                          definition->group);
    }
}

void MiniaudioAudio::ReleaseWorldSounds()
{
    for (auto it = m_impl->sounds.begin(); it != m_impl->sounds.end();)
    {
        it = IsWorldSound(it->first) ? m_impl->sounds.erase(it) : std::next(it);
    }
}

bool MiniaudioAudio::SetEffectsOn(bool on)
{
    if (!m_impl->effectsEnabled)
    {
        return !on;
    }
    m_impl->effectsMuted = !on;
    m_impl->ApplyEffectsVolume();
    return true;
}

bool MiniaudioAudio::SetMusicOn(bool on)
{
    if (!m_impl->MusicStarted())
    {
        return !on;
    }
    m_impl->musicMuted = !on;
    // The track going quiet too: off is heard at once.
    for (const SoundHandle* track : {&m_impl->music, &m_impl->fadingMusic})
    {
        if (*track)
        {
            ma_sound_set_volume(track->get(), on ? 1.0f : 0.0f);
        }
    }
    return true;
}

bool MiniaudioAudio::TakesEffectsNow(bool on) const
{
    return m_impl->effectsEnabled || !on;
}

bool MiniaudioAudio::TakesMusicNow(bool on) const
{
    return m_impl->MusicStarted() || !on;
}

int MiniaudioAudio::ProgressPercent() const
{
    ma_sound* music = m_impl->music.get();
    // wzAudio.dll 0x10002292 resets the progress when it ends; a stopped track has none either.
    if (music == nullptr || ma_sound_is_playing(music) != MA_TRUE)
    {
        return 0;
    }
    float cursor = 0.0f;
    const std::int64_t lengthSeconds = m_impl->musicSeconds;
    if (lengthSeconds <= 0 || ma_sound_get_cursor_in_seconds(music, &cursor) != MA_SUCCESS)
    {
        return 0;
    }
    const auto cursorSeconds = static_cast<std::int64_t>(cursor);
    // 0x1000489a..0x100048c6 publishes the truncated percentage, even above 100.
    return static_cast<int>(
        std::min<std::int64_t>(100 * cursorSeconds / lengthSeconds, std::numeric_limits<int>::max()));
}
} // namespace Client::Audio::Miniaudio
