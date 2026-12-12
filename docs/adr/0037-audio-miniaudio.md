# 0037. Audio with miniaudio, played through SDL's audio device

**Status** · Accepted, the route chosen by Emanuel on 2026-12-12 on a card ("miniaudio sobre SDL3"), after the research
"Un mejor sistema de audio para el cliente". It replaces [ADR 0021](0021-audio-sdl3.md)'s library (SDL3_mixer) and keeps
its requests, catalog and reservations. It amends [ADR 0028](0028-shared-library-modules.md): `Audio` owns miniaudio and
stb_vorbis instead of SDL3_mixer. The work is [the plan](../superpowers/plans/2026-12-12-audio-miniaudio.md).

## Context

- **What the client had.** SDL3_mixer 3.x behind `Audio::IPlayback` (effects) and `Audio::IMusicStream` (music), one
  file (`engine/Audio/Sdl/SdlAudio.cpp`). The game asks for 557 WAV effects by ID, with an origin and a loop, and for
  22 MP3 and Ogg tracks.
- **What it did with it.** One track per sound ID, so two hits of one sound sound as one; the origin and
  `SetListener` ignored, so everything plays in the middle at one volume; the music on or off, without a volume; a
  hard cut between maps, and a track that never repeats. Those were the original's rules (its 3D flag `0x7238f7` is
  off, and `0x41ed10` never moves past a sound's first buffer), and [ADR 0032](0032-no-original-mode.md) dropped the
  original mode.
- **What SDL3_mixer could give.** Several tracks per sound, a "good enough" 3D (its own words: the listener fixed at
  the origin, no distance models, no rolloff), gains per tag, fades. No reverb and no filters: only a callback per
  group to process the samples by hand.
- **What MuMain uses.** miniaudio 0.11.25's high-level engine (`ma_engine`), effects decoded at load, music
  streamed, with a patch of its own for a stream load that could hang after a failure. MuMain has no license: it is a
  reference for behavior, not code to copy.
- **Other ports.** First-person ports that need real 3D use OpenAL Soft (OpenMW, GZDoom, dhewm3, OTClient); isometric
  and 2D ones use SDL_mixer or miniaudio. MU's high isometric camera needs left, right and distance, not HRTF or
  doppler.

## Decision

1. **miniaudio mixes, SDL plays.** The engine is `ma_engine` created without a device of its own (`noDevice`). SDL
   opens the default playback device with `SDL_OpenAudioDeviceStream` (32-bit float, stereo, the device's rate), and
   the stream's callback fills what the device asks for with `ma_engine_read_pcm_frames`. SDL keeps choosing the driver
   (WASAPI on Windows, the drivers its build has on Linux), moves to a new default device by itself (headphones plugged
   in), and its `disk` driver still records what the tests hear. miniaudio 0.11 has no PipeWire backend of its own,
   which is one reason not to let it open the device as MuMain does.
2. **The version: miniaudio 0.11.26**, through an overlay port in `cmake/ports/miniaudio/` (named by the manifest's
   own `vcpkg-configuration`): vcpkg's builtin baseline has 0.11.25, and 0.11.26 (2026-10-31) fixes the resource
   manager's crashes and races after a failed load, the bug MuMain patches. The overlay installs `miniaudio.h`; the
   ambience task adds the reverb node of its `extras`. Vorbis comes from stb_vorbis (vcpkg's `stb`). One translation
   unit, `MiniaudioImplementation.cpp`, compiles both.
3. **The same contracts.** `Audio::IPlayback` and `Audio::IMusicStream` stay the seam: the swap changes no file of the
   game. The later tasks add to them (a facing for the listener, volume groups, a repeat flag for music, an
   environment), each with its game side in the same task.
4. **What the player hears changes, what the server sees does not.** The audio touches no packet and no timing the
   server controls. Several voices per sound, positional effects, volume groups, music fades and repeats, and
   environments are modern choices, not fidelity fixes; the research's evidence for the original stays the reference of
   the tests that pin requests, reservations and the catalog.
5. **Linux keeps SDL's ALSA driver for now.** vcpkg's SDL3 port at the manifest's baseline (3.4.18) turns PipeWire and
   PulseAudio off and has no feature to turn them on. Its 3.4.22 port has `pipewire` and `pulseaudio` features, which
   build both libraries from source; they come with the baseline update that brings that port, as a change of their
   own. Meanwhile nothing is silent: PipeWire and PulseAudio play ALSA clients through their ALSA plugins.

## Consequences

- `engine/Audio/Sdl/` becomes `engine/Audio/Miniaudio/` (`MiniaudioAudio`); the library is still `Audio`, still the only
  one that calls SDL's audio. SDL3_mixer, mpg123 and libvorbis leave the manifest; mpg123 was the one LGPL library in
  the client's audio, and miniaudio (public domain or MIT-0) and stb_vorbis (public domain or MIT) replace them.
- miniaudio is a header of about 95,000 lines: only `MiniaudioImplementation.cpp` compiles its implementation, without
  the precompiled header, and no header of the library includes `miniaudio.h`.
- The SDL audio callback runs on SDL's audio thread and calls into miniaudio's node graph, which is built for that:
  the game thread starts, stops and moves sounds while the audio thread mixes.
- The backend tests keep SDL's `disk` driver, so they hear the same samples as before the swap.
