# 0032. No original mode: the client is modern by default and only

**Status** · Accepted. Emanuel decided it on 2026-12-08 at 18:22Z, on a card in the thread that modernizes the client
("Sacar el modo original": "lo moderno es el único camino: se van el ritmo de 21 FPS, la interfaz vieja y la regla de
byte a byte"), and said what stays at 18:23Z: "del original quedan las trazas y los ports que faltan [...] quedan las
trazas del VM y algún que otro cambio chico". It replaces the rule of 2026-12-04 (memory `sixty-fps-own-behavior`)
that fidelity binds the original mode, and it amends [ADR 0005](0005-ritmo-del-bucle.md),
[ADR 0030](0030-sixty-fps-and-original-pace.md) and [ADR 0031](0031-screen-layouts.md).

## Context

Until now MuRet's rule was "modernizar sin sacrificar fidelidad" (`Client/README.md`): every modern feature was
opt-in, and turning them all off gave the original `main.exe` byte for byte. On `main` at `e4b5ed1` that original
mode is:

| Piece | Where | What it keeps |
| --- | --- | --- |
| The original pace | `Kernel::PacingMode::Original` (the default), `Kernel::FaithfulPacer`, `[Video] Pacing`, `--pacing`, the Options row (`PacingControl`); `app/App/GameLoop.cpp` runs `RunFaithful` or `RunSixty` | 25 logic steps and 21.33 draws per second, the 15.625 ms clock, the uncapped catch-up (ADR 0005, 0030) |
| The original layout | `Render::LayoutKind::Original` at the original's five window sizes (`engine/Render/ScreenLayout.cpp`, `Render/Text/FontSet.cpp`, `Terrain/TerrainCulling.cpp`, `app/Main/Window.cpp`) | The 2D stretched per axis, the letter step of the real width, the culling width of `0x5bb8d0` (ADR 0031) |
| The ported interface | `game/Ui`, `Hud`, `FrontEnd`, `Tooltips` and the windows of the feature modules, with the one-bit text of `Render/Text/FreeTypeRasterizer` | The original's 2D, drawn quad by quad |
| The crash handler | `Diagnostics::CrashHandler` | `MuError.dmp` in the original's own x86 record and its log line |
| GL names in the batch | `ModelDrawState::rawTextureName`, set by the NEG32 selectors and Kalima's surface decal | Whatever texture the driver gave GL name `N` |
| The "off" of each new feature | 60 FPS, the wide screens' Original layout, and in the 2026-12-07 designs the `original` interface, the free camera's off and the map's off | The original's bytes when the feature is off |

Two things look like the original mode but are not, because the server or the reference needs them:

- **The wire.** The packets, their order and their bytes, the FoxAnti layer the lab GameServer asks for, and the tick
  count the keepalive and the login carry (`Kernel::TickCountMs`, read by `Session/Connection.cpp`,
  `Session/SessionContexts.cpp`, `FrontEnd/Out/SessionRequests.cpp` and `FrontEnd/In/LoginReplies.cpp`). The 1.02
  GameServer also checks attack intervals, the walk and the 300 ms brake by its own clock, so those timings hold in
  wall time (ADR 0030's `StepTime` already does this at 60 FPS).
- **The reference.** The research (`Client/docs/research`, the research repository's ASM) and the traces captured on
  the VM, which the behavior tests and goldens compare the logic against. They drive the logic in 40 ms steps
  themselves, and they need the same bits as the original where they compare (the CRT `rand()` stream, the retained
  math of ADR 0027).

What is left to port is small. The coverage table (`Client/docs/research/coverage/mainexe-roadmap.tsv`) is out of
date, but measured on 2026-12-08 the client's code cites by address 89.5 % of the bytes of the functions it classes as
game code; the 912 it never cites hold 10.5 % of those bytes, many of them probably dead code.

## Decision

1. **The client has one mode, the modern one.** No setting, key or command-line option brings back the original's
   pace, layout or interface. A removed key gets its own config error that says why, as `[Server] Obfuscation`'s
   does (`app/App/Config.cpp`), so an old `muret-client.ini` tells the player what to delete.
2. **The pace is 60 FPS** (ADR 0030's `smooth`), no longer experimental. `FaithfulPacer`, `PacingMode`, the Options
   row and `--pacing` go; `StepTime`, the step scaling audit and the effects' own 25 Hz steps stay, because the 60 FPS
   pace is built on them. Rewriting the effects in time (the note on frame rate and time, § Recommendations) becomes
   possible, each family in its own PR.
3. **Every window size is anchored** (ADR 0031's Anchored layout): the five sizes lose their stretch.
4. **The interface becomes the RmlUi one** of the HD interface design, piece by piece; each ported piece's drawing is
   deleted when its document is merged, and its one-bit text with the last of them. No `[Video] Interface` setting is
   needed, because each family's documents replace its ported drawing when its PR merges (Emanuel's card,
   2026-12-09). The parity suite of that design stays the gate of each move: the same click sends the same
   packet.
5. **Crashpad replaces the `MuError.dmp` port** (the engine upgrade design, P2).
6. **The batch names textures, never GL names:** the two `rawTextureName` sites resolve, through the texture store,
   the texture the VM traces show for that name (or none).
7. **What stays:** the wire and the timings the server checks; the research and the VM traces as the reference; the
   behavior tests and goldens that compare the logic with them (rewritten to drive the logic themselves where they
   went through the removed pacer); the `rand()` emulation and the retained math while those tests need them; the
   ported game content itself; and the remaining ports, listed by the audit of
   [the plan that removes the original mode](../superpowers/plans/2026-12-08-no-original-mode.md) (Task 1).
8. **The rule changes.** "Modernizar sin sacrificar fidelidad" becomes "modern, with the server's contract intact".
   A deliberate difference from the original no longer needs an ADR unless it changes what the server sees or a
   global decision. `CLAUDE.md`, `AGENTS.md` and `Client/README.md` say so; the specs of 2026-12-04 and 2026-12-07
   are not rewritten, and where they keep an original path, this ADR overrides them.

## Consequences

- **Gained:** one code path for the pace and the layout instead of two; free hands for GPU skinning, new lighting and
  the modern interface as the only one; fewer tests of loop quirks (the faithful pacer's 24.8-day hang, the tick
  grid) that no player can reach; the new graphics backend no longer has to match the original's pixels.
- **Lost:** the side-by-side comparison with the original in the running client. The VM traces and the research keep
  the comparison in the tests and in the documents; a bug found in play is checked against them, not against a mode.
- **Removed in their own PRs, in this order:** the pace (with `test_faithful_pacer.cpp`, the faithful cases of
  `test_game_loop.cpp`, `test_config.cpp`, `test_command_line.cpp` and `test_game_client.cpp`, and CI's
  `--pacing faithful` run), then the layout, then the raw GL names, then the crash handler with P2; the interface
  goes with the HD interface's milestones. Each PR keeps every behavior test and golden green, adapting only how a test
  steps the logic.
- **Tests that fix this ADR:** a config test that `[Video] Pacing` gets the removed-key error; a layout test that
  640 × 480 and 1,024 × 768 are anchored; and the wire's tests, unchanged.
