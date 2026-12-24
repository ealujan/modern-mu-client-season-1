# Audio with miniaudio Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The client's audio moves from SDL3_mixer to miniaudio played through SDL's device, and then gains what a
modern MU sounds like: several copies of a sound, effects placed left, right and far, volume per group, music that
fades and repeats, and the sound of caves and water.

**Architecture:** Task 1 swaps the backend behind `Audio::IPlayback` and `Audio::IMusicStream` with the same audible
result: `ma_engine` without a device of its own, fed to an `SDL_AudioStream` on SDL's default device. Tasks 2 to 6
each add one thing the player hears, with its contract in `engine/Audio/`, its backend code in
`engine/Audio/Miniaudio/` and its game side in the same task.

**Tech Stack:** C++20, miniaudio 0.11.26 (`ma_engine`, sound groups, spatializer, `ma_lpf_node`, the `extras` reverb
node), stb_vorbis, SDL3 3.4.18 audio, GoogleTest with SDL's `disk` driver.

**Spec:** [ADR 0037](../../adr/0037-audio-miniaudio.md) and the research doc "Un mejor sistema de audio para el
cliente" (2026-12-12); the requests and reservations it keeps are [ADR 0021](../../adr/0021-audio-sdl3.md) and
`Client/docs/research/2026-11-18-cl10-audio.md`.

## Global Constraints

- What the server sees does not change: no packet, no timing. The game's requests (ID, origin, loop), the catalog
  and the reservations stay as the research pins them; the tests that pin them keep passing unchanged.
- The game sees only `engine/Audio/` contracts. No miniaudio or SDL type outside `engine/Audio/Miniaudio/`; only
  `MiniaudioImplementation.cpp` defines `MINIAUDIO_IMPLEMENTATION`, and no header includes `miniaudio.h`.
- No allocation, file access or lock taken by the game thread inside the SDL audio callback: it only calls
  `ma_engine_read_pcm_frames` and `SDL_PutAudioStreamData`.
- A machine without an audio device, or with sound and music off, goes on silent with the warning it logs today.
- Units: positions are world units (one tile = 100). MU is Z-up; miniaudio's listener gets world up (0, 0, 1).
- Repo rules: `docs/CODING_RULES.md` (functions of 60 lines or fewer, named values, English comments, Spanish logs and
  errors), clang-format-18, misc-include-cleaner on every touched file, `check_comment_language.py`,
  `check_layers.py` with `Client/modules.tsv`. One concept per PR; each task on its own branch, stacked:
  `claude/audio-miniaudio-swap` (base `claude/project-thread-x525wt`, this plan), `claude/audio-voices`,
  `claude/audio-positional`, `claude/audio-volumes`, `claude/audio-music-fades`, `claude/audio-environments`. Only
  Emanuel merges.
- Look up current API documentation (miniaudio, SDL3 audio) with Context7 or the header before writing code that uses
  it.
- Builds and tests: `cmake --preset linux-x64-debug`, `ctest --preset linux-x64-debug -R 'MiniaudioAudioTest|...'`.
  A cloud session cannot run vcpkg: a local kit builds `Audio`'s sources and their tests against SDL3 3.4.18 from its
  release, `miniaudio.h` 0.11.26 and `stb_vorbis.c` from raw.githubusercontent; CI on the top PR is the final gate.
- PR #88 (`claude/skins-t12-options-wiring`) adds `Audio::IAudioSwitches` (`SetEffectsOn`, `SetMusicOn`) to
  `SdlAudio`. Whichever of the two stacks lands second ports it: effects off sets the effects, ambience and interface
  groups' gain to 0 (after Task 4; before it, every effect sound's), music off the music's.

## Review Focus

1. **No audio device** (CI, a PC without sound, a broken driver): `Create` fails with a Spanish message and the game
   goes on silent (Task 1, `AnUnknownDriverFailsWithoutCrashing`).
2. **A missing or broken file** (91 of the catalog's WAV paths are missing from the lab's `Data`; a corrupt MP3): that
   sound or track is silent, nothing hangs, and the next track plays (Task 1, `ABrokenTrackLeavesTheNextOnePlaying`).
3. **A map change while sounds play**: `ReleaseWorldSounds` frees sounds the audio thread may be mixing; nothing
   crashes and the rest keeps playing (Task 1, `ReleasingWorldSoundsWhilePlayingKeepsTheRest`).
4. **A crowded fight** (dozens of requests of one sound in a step, from many places): at most the catalog's voices
   play, and a source asking every step does not stack copies of itself (Task 2, `AFloodPlaysAtMostTheVoices`,
   `ASourceAskingEveryStepKeepsOneCopy`).
5. **A data folder under a non-ASCII path** (a Windows user folder with "á" or "ñ"): sounds and music load (Task 1,
   `PlaysFromANonAsciiFolder`; on Windows the backend opens files with `ma_sound_init_from_file_w`).

---

### Task 1: miniaudio behind the same contracts

**Files:**
- Create: `cmake/ports/miniaudio/vcpkg.json`, `cmake/ports/miniaudio/portfile.cmake` (vcpkg's own 0.11.26 port)
- Create: `Client/src/engine/Audio/Miniaudio/MiniaudioAudio.h`, `MiniaudioAudio.cpp`, `MiniaudioImplementation.cpp`
- Delete: `Client/src/engine/Audio/Sdl/SdlAudio.h`, `SdlAudio.cpp`
- Modify: `vcpkg.json` (drop `sdl3-mixer` and its override; add `miniaudio` and `stb`; its `vcpkg-configuration`
  names the overlay, `overlay-ports` = `./cmake/ports`; SDL3 keeps its features, ADR 0037 point 5),
  `Client/CMakeLists.txt` (no SDL3_mixer; `Audio` globs `Audio/Miniaudio/`; `MiniaudioImplementation.cpp` without the
  precompiled header and without warnings), `Client/modules.tsv` and `Client/README.md` (the `engine/Audio/Miniaudio`
  row), `docs/CODING_RULES.md` (§ The engine's libraries), `.github/workflows/ci.yml` (the "Who owns each outside
  library" check names miniaudio's `ma_engine_init`), `docs/adr/README.md` (0037), `Client/src/app/Main/AudioDevice.*`
- Move: `Client/tests/platform/test_sdl_audio.cpp` to `test_miniaudio_audio.cpp` (suite `MiniaudioAudioTest`)

**Interfaces:**
- Produces: `class AUDIO_API Client::Audio::Miniaudio::MiniaudioAudio final : public IPlayback, public IMusicStream`
  with `SdlAudio`'s public members unchanged: `static Core::Expected<std::unique_ptr<MiniaudioAudio>, std::string>
  Create(const std::filesystem::path& dataRoot, std::reference_wrapper<const ISoundCatalog>, bool effectsEnabled =
  true, bool musicEnabled = true)`, `std::string_view DriverName() const` (SDL's driver), and the overrides.

- [ ] **Step 1: Move the test and add the Review Focus cases.** `git mv` the test, rename the suite and the type, and
  add: `AnUnknownDriverFailsWithoutCrashing` (`SDL_HINT_AUDIO_DRIVER` = `"nothing"`: `Create` has no value, its error
  is not empty); `ABrokenTrackLeavesTheNextOnePlaying` (`Music/broken.mp3` holds 64 bytes of garbage: `Play` of it,
  then of a 1 s WAV track, is audible); `ReleasingWorldSoundsWhilePlayingKeepsTheRest` (a looped world sound and a
  looped startup sound play; `ReleaseWorldSounds` mid-capture; the capture's tail is audible);
  `PlaysFromANonAsciiFolder` (the root has a folder named `Luján`); and `AnOggTrackKnowsItsLength` (the repo's
  `Music/crywolf_before-01.ogg`, 74 s: 1,500 ms in, `ProgressPercent` is 1).
- [ ] **Step 2: Run it:** it fails to compile (`MiniaudioAudio` does not exist). Write `MiniaudioAudio`:
  - Engine: `ma_engine_config` with `noDevice = MA_TRUE`, 2 channels, the device's rate from `SDL_GetAudioDeviceFormat
    (SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK)` (48,000 if it gives none). Device: `SDL_OpenAudioDeviceStream` with
    `SDL_AUDIO_F32`, the same channels and rate, and a get callback that reads `additional_amount / 8` frames from the
    engine into a fixed buffer and puts them; `SDL_ResumeAudioStreamDevice`. The destructor destroys the stream
    first, then the sounds, then the engine.
  - Effects: `MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION`, gain `10^(dB / 2000)` from today's table
    (level 0 silent). The rules of `PlaySound` and `StopSound` stay: a paused sound resumes, a playing one only
    changes its loop, a stopped one restarts from 0; `StopSound(rewind)` stops and seeks to 0, otherwise pauses.
    A reservation keeps its ID when the file fails, as today.
  - Music: `MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION`, played once; `ProgressPercent` is the truncated
    cursor over the length in whole seconds, 0 when it is not playing. A streamed Ogg Vorbis does not know its length
    (stb_vorbis reads it through callbacks), so `Play` finds it with an `ma_decoder` of its own on the file.
  - Files: `Data::ResolveDataPath` as today; on Windows the `_w` loaders with `path.c_str()`.
- [ ] **Step 3: Build the kit and run** `MiniaudioAudioTest.*` and the game's audio tests
  (`MusicPlayer|MapMusic|SoundCatalog|SoundRequests|Crywolf`): all pass.
- [ ] **Step 4: CMake, vcpkg, docs and CI** as listed in Files; `check_layers.py`, the comment and format checks pass.
- [ ] **Step 5: Commit** `feat(audio): play through miniaudio on SDL's device instead of SDL3_mixer (audio 1/6)`.

### Task 2: several copies of a sound

**Files:**
- Create: `Client/src/engine/Audio/VoicePicker.h`, `VoicePicker.cpp` (Engine, no audio types); test
  `Client/tests/engine/test_voice_picker.cpp`
- Modify: `MiniaudioAudio.cpp` (a sound holds `voices` copies: the first loaded, the rest `ma_sound_init_copy`)

**Interfaces:**
- Produces: `struct VoiceState { bool playing; std::optional<glm::vec3> origin; };`
  `[[nodiscard]] ENGINE_API std::optional<std::size_t> PickVoice(std::span<const VoiceState> voices,
  std::optional<glm::vec3> origin, bool loop, std::size_t next)`: the voice to (re)start, or none to only change the
  loop of voice 0 as today. The rule: no origin, a loop or one voice: voice 0 (today's rules). An origin within
  `SameSourceDistance` = 100 units (one tile) of a playing copy's origin: none (the same source asking again). Else the
  first voice not playing from `next` on, or none when all play.

- [ ] **Step 1: Tests** `NoOriginUsesTheFirstVoice`, `ALoopUsesTheFirstVoice`, `TwoPlacesGetTwoVoices`,
  `ASourceAskingEveryStepKeepsOneCopy` (origins 30 units apart: none), `AFloodPlaysAtMostTheVoices` (all playing:
  none), `ItRotatesFromNext`; and in `MiniaudioAudioTest`, `TwoPlacesSoundLouderThanOne` (peak of two copies of the
  constant WAV at least 1.8 times one copy's, `SDL_HINT_AUDIO_FORMAT` = `F32`).
- [ ] **Step 2: Implement** `PickVoice` and the copies; the backend keeps each copy's origin. Run, pass, commit
  `feat(audio): a sound plays up to its catalog's voices from different places (audio 2/6)`. The PR body says that the
  original's `0x41ed10` never moves past a sound's first buffer, so this is new, not a fix.

### Task 3: effects placed left, right and far

**Files:**
- Modify: `Client/src/engine/Audio/Playback.h` (`SetListener(glm::vec3 position, glm::vec3 forward)`),
  `MiniaudioAudio.cpp`, the test doubles that implement `IPlayback`, and the game's frame that knows the hero and the
  camera (`GameScene`'s step: the hero's position and the camera's forward flattened to the ground)
- Test: `MiniaudioAudioTest`, and the game test of the scene that calls it

**Interfaces:**
- Produces: `IPlayback::SetListener(glm::vec3 position, glm::vec3 forward)`. In the backend: listener world up
  (0, 0, 1); a sound whose catalog entry is `positional` and whose request has an origin is spatialized,
  `ma_attenuation_model_linear`, `MinHearingDistance` = 300 and `MaxHearingDistance` = 2,000 units, rolloff 1; any
  other plays in the middle, as today. Tuned by ear after Emanuel listens.

- [ ] **Step 1: Tests** `ASoundToTheRightIsLouderOnTheRight` (listener at 0 facing +Y, sound at (+500, 0, 0): right
  channel's peak above the left's), `AFarSoundIsSilent` (2,500 units: silent), `ASoundWithoutAnOriginStaysInTheMiddle`
  (equal channels), and the scene test that the hero's position reaches `SetListener` each frame.
- [ ] **Step 2: Implement, run, pass, commit** `feat(audio): place positional effects by the hero and the camera
  (audio 3/6)`.

### Task 4: volume per group

**Files:**
- Modify: `Client/src/engine/Audio/SoundDefinition.h` (`SoundGroup group`), `Client/src/game/Sound/SoundCatalog.cpp`
  (the group of each record), `Client/src/engine/Audio/Playback.h` (`SetVolumes`), `MiniaudioAudio.cpp` (one
  `ma_sound_group` each for effects, ambience, interface and music; master on the engine), `Client/src/app/App/
  Config.{h,cpp}` and `Client/src/app/Main/AudioDevice.cpp`
- Test: `test_sound_catalog.cpp`, `test_config.cpp`, `MiniaudioAudioTest`

**Interfaces:**
- Produces: `enum class SoundGroup : std::uint8_t { Effects, Ambience, Interface };` `struct Volumes { std::uint8_t
  master = 100, music = 100, ambience = 100, interface = 100; };` (percent), `IPlayback::SetVolumes(const Volumes&)`.
  The game's 0 to 9 slider stays the effects level. Config `[Audio] MasterVolume`, `MusicVolume`, `AmbienceVolume`,
  `InterfaceVolume` (0 to 100, default 100; out of range is clamped and logged). The group of a record: its file name
  (after the last `/`) starting with a lowercase `a`, containing `Ambi`, or `desert.wav` is ambience; starting with a
  lowercase `i`, interface; the rest effects.
- [ ] **Step 1: Tests** `AmbienceAndInterfaceFollowTheFileName` (aWind, aBird1, desert, RanAmbi1, iDuelWindow,
  eSwingWeapon1), the config keys (default, a value, clamped), `HalfTheMusicVolumeHalvesItsPeak`,
  `MasterZeroSilencesEverything`.
- [ ] **Step 2: Implement, run, pass, commit** `feat(audio): master, music, ambience and interface volumes (audio
  4/6)`. The options panel's rows for them go with the panel's stack once #88 and this are on main.

### Task 5: music that fades and repeats

**Files:**
- Modify: `Client/src/engine/Audio/IMusicStream.h` (`Play(std::string_view, MusicRepeat)`),
  `Client/src/engine/Audio/MusicPlayer.{h,cpp}` (`Play` repeats, `PlayOnce` does not),
  `Client/src/game/Events/Crywolf/CrywolfMusic.cpp` (its tracks to their end use `PlayOnce`), `MiniaudioAudio.cpp`
- Test: `test_music_player.cpp`, `test_crywolf_*` (unchanged expectations), `MiniaudioAudioTest`

**Interfaces:**
- Produces: `enum class MusicRepeat : std::uint8_t { Once, Forever };` A new track fades in over `MusicFade` =
  1,000 ms while the one before fades out over the same time (kept as the outgoing sound until its fade ends or the
  next change); `Stop` fades out. `ProgressPercent` keeps its rule for `Once` tracks (Crywolf reads it).
- [ ] **Step 1: Tests** `MapTracksRepeat`, `CrywolfTracksPlayOnce`, `ARepeatedTrackIsStillAudibleAfterItsLength`,
  `ANewTrackStartsQuietAndGrows` (the first 50 ms' peak below half the peak after 1.2 s),
  `TheTrackBeforeFadesOut`.
- [ ] **Step 2: Implement, run, pass, commit** `feat(audio): music fades between tracks and repeats in the maps
  (audio 5/6)`.

### Task 6: caves and water

**Files:**
- Create: `Client/src/game/Sound/MapEnvironment.{h,cpp}`; test `test_map_environment.cpp`
- Modify: `Client/src/engine/Audio/Playback.h` (`SetEnvironment`), `MiniaudioAudio.cpp` and
  `MiniaudioImplementation.cpp` (the reverb node), `cmake/ports/miniaudio/portfile.cmake` (installs
  `extras/nodes/ma_reverb_node/` into `include/extras/nodes/ma_reverb_node/`, where its `../../../miniaudio.h` still
  finds the header), `Client/src/game/Session/MapLoad.cpp` (sets it with the map)

**Interfaces:**
- Produces: `enum class Environment : std::uint8_t { Open, Cave, Underwater };` `IPlayback::SetEnvironment
  (Environment)`; `[[nodiscard]] Audio::Environment MapEnvironment(Maps::MapId)`: Dungeon and Lost Tower are `Cave`,
  Atlans `Underwater`, the rest `Open`. In the backend the effects and ambience groups go through a low-pass
  (`ma_lpf_node`, 20,000 Hz open, `UnderwaterCutoff` = 800 Hz) and a reverb send (`ma_reverb_node`, wet 0 open,
  `CaveWet` = 0.3); interface and music skip both.
- [ ] **Step 1: Tests** `DungeonAndLostTowerAreCaves`, `AtlansIsUnderwater`, `LorenciaIsOpen`,
  `UnderwaterDullsAHighTone` (a 5 kHz WAV's RMS under `Underwater` below half the `Open` one),
  `ACaveLeavesATail` (200 ms after a 100 ms click ends: audible in `Cave`, silent in `Open`).
- [ ] **Step 2: Implement, run, pass, commit** `feat(audio): reverb in caves and a muffled sound under water (audio
  6/6)`.
