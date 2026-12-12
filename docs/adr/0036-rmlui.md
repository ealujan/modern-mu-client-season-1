# 0036. RmlUi in the Engine library

**Status** · Accepted as the first step of [the interface as data and skins](../superpowers/specs/2026-12-12-interface-data-and-skins-design.md)
(2026-12-12). It amends [ADR 0028](0028-shared-library-modules.md): one more outside library with one owner, `Engine`.
Nothing here draws yet; the base that draws is the plan's Step 2.

## Context

- **What the client has.** Every window is C++ that places its own rectangles and tests its own clicks: moving a button
  means changing code, and no window can be skinned. A spike on the branch `claude/project-thread-kbpaki` (a renderer
  and a recorder under `app/Spike`) drew 70 recorded RmlUi documents with the real art, which showed that RmlUi can
  reproduce the ported drawing. None of that code is merged by this ADR.
- **What the spec asks.** The game fills a view model per window and serves its actions; a skin is a folder of `.rml`,
  `.rcss` and art (the spec's § Approaches). What the server sees does not change.
- **Constraints.** One owner per outside library (ADR 0028): no other binary defines RmlUi's symbols and no header of it
  leaves `Engine`. The pinned vcpkg baseline (`9a5dfef5`) has the `rmlui` port at 6.3, MIT.

## Decision

1. **RmlUi 6.3, MIT, from the pinned baseline, default features.** The port's default feature is `freetype`, which
   depends on `freetype` without its default features: the same entry as our `vcpkg.json`'s, so `Render/Text` and RmlUi
   share one FreeType build. Its own dependencies (itlib, robin-hood-hashing) are header only. Rejected, as the spec's
   § Approaches says:
   - **Keep the recorded copy** (make the spike's 70 documents editable): places and clicks stay in C++.
   - **Lua drives the interface:** what the server sees would move into scripts; kept for later, for skin logic only.
   - **Our own JSON format and layout engine:** RmlUi already does layout, styles and events.
2. **One owner: `Engine`.** `Client/CMakeLists.txt` links `RmlUi::RmlUi` PRIVATE to `Engine`, so no library that links
   `Engine` sees RmlUi's headers. Only `src/engine/Gui/` (the module `engine/Gui`, layer 5) includes them; `game/Gui`
   will bind through `engine/Gui`'s own types. CI's step "Who owns each outside library" checks RmlUi's symbols the same
   way it checks FreeType's: on Linux the port is static, so they must be defined by `libEngine.so` alone.
3. **The version is a function of `Engine`.** `Gui::RmlUiVersion()` returns `Rml::GetVersion()`; its test pins the
   baseline's `6.3`, so a baseline bump that changes RmlUi shows up as a failing test, not as a rendering surprise.
4. **Windows.** The `x64-windows` triplet is dynamic, so `rmlui.dll` is a vcpkg DLL like FreeType's and libjpeg-turbo's.
   Nothing explicit is added: vcpkg's applocal step copies it beside the binaries, and `Client/tools/windows/build.ps1`
   packages every DLL that `main.exe` and `crashpad_handler.exe` import, transitively, from `bin\` and the triplet.

## Consequences

- **Gained:** layout, styles, events and data binding for every window, without a UI engine of our own, and a first
  piece (the version) that proves the dependency builds and links on both systems before any window depends on it.
- **Lost:** a dependency that is large next to the rest of `Engine`, a second FreeType user whose glyphs are not
  `Render/Text`'s, and a library whose API we only see through `engine/Gui`.
- **Not decided here:** how RmlUi's output is drawn on each backend, and the skins' folder, embedding and development
  tools (the plan's Steps 2 and 3).

## The measured costs

Linux local build, Release, `libEngine.so` before and after this change, with RmlUi shared at `/opt/muret-deps` (the
local one is the shared build of 6.3; CI's static Linux triplet adds roughly the size of `librmlui.so` to `libEngine.so`):

| | Size |
| --- | --- |
| `libEngine.so` before | 865,448 bytes |
| `libEngine.so` after (links `librmlui.so`, one new object) | 865,608 bytes |
| `librmlui.so` (the shared RmlUi 6.3 core) | 3,721,152 bytes |

- vcpkg builds rmlui in about 1 to 1.2 min on x64-linux-shared-sdl (static) and 48 s to 1.1 min on x64-windows
  (rmlui.dll), then restores it from the binary cache in milliseconds (PR #76's first CI run).
- Frame cost of a document: `GuiHost::Update()` plus `GuiHost::Render()` of the test document `plain.rml` (a 100 × 50
  dp panel and a 20 × 20 dp button, two commands) take a median of 0.41 µs a frame when nothing changes (p99 0.56 µs)
  and 1.9 µs when the mouse moves on and off the button every frame; its first frame, which lays it out and builds its
  geometry, 8 to 46 µs. Measured in a test binary run locally (Release, GCC 13, a 2.3 GHz Xeon): the median over
  20,000 frames after 100 of warm-up, on the Center canvas at 640 × 480 and at 1920 × 1080 (the same at both), with a
  fake texture store and the draw list's commands cleared between frames, so it is the host and RmlUi without the
  backend's draw.
