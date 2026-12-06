# 0030. Two paces: the original's and 60 FPS (experimental)

**Status** · Proposed on 2026-12-04 with the [60 FPS plan](../superpowers/plans/2026-12-04-smooth-60-fps.md). Emanuel
chose the logic at 60 too (2026-12-04 07:03Z, "Todo a 60, la lógica también") and the mode as experimental, with what
the server would have to change written down (07:04Z). It amends [ADR 0005](0005-ritmo-del-bucle.md): the logic is no
longer always at 25 steps per second.

## Context

ADR 0005 runs the logic at 25 steps per second in every mode and, by default (`decoupled`), draws as fast as the
display lets it. In practice that default runs three rhythms at once: the UI on every draw, the bodies, effects and
camera target on the 25 Hz step, and the cloth, pets, wings, scepter glow, game camera and what the draw creates on
21.33 Hz original frames, which beat against the 25 Hz step. The Magic Gladiator's wings blink in a 240 ms pattern and
the Dark Lord's hair hops because of that beat. Emanuel asked for one rhythm, with nothing capped: either the original's
pace or the whole game, logic included, at 60.

Other clients chose two families. MuMain runs its logic once per drawn frame and scales each per-frame amount by
`25 / FPS`; its bugs (a creation value scaled, a rebuilt value scaled, a decay scaled linearly, counters and tails left
at 25, random gates scaled twice, a byte count that overflows) are listed in the plan. The decompiled ports (sm64ex,
Doom's source ports) keep the logic at its rate and interpolate the draw. Emanuel chose the first family.

## Decision

1. **Two paces.** `original` (the old `faithful`) reproduces the original's loop byte for byte: 25 steps, the 15.625 ms
   clock, 21.33 draws per second. `smooth` (the old `decoupled`) is 60 FPS, experimental. Both old names stay as
   aliases of the command line (`--pacing`) and the config (`[Video] Pacing`). After the plan's last task the default is
   `original`, because an experimental mode is not the default.
2. **Experimental everywhere.** The Options window's `60 FPS (experimental)` checkbox, below the volume, switches the
   pace at once in any scene; the help text says "60 FPS, experimental", and the log writes one Warning at start and at
   each switch.
3. **The logic runs at 60 in smooth.** A fixed step of exactly 1/60 s (nanoseconds × 60 against 10⁹, no drift), one
   draw per step, VSync on, and a frame within 0.5 ms of the display's interval counts as one interval. A hitch runs at
   most one second of steps, as ADR 0005 decided.
4. **One time base.** `Kernel::StepTime` converts each per-step amount of the original into the same amount per 1/60 s
   by its class: a rate takes `k = 5/12`, a decay `f^k`, a chance `p·k` (so the events per second and the mean wait
   are the original's), a hidden counter counts reference steps, a visible counter loses `k` per step, a tail keeps
   `N·12/5` points, and a value set at creation or rebuilt each step takes nothing. The drawn-frame work uses `kf = 16/45`. In the original pace every conversion returns its
   argument unchanged.
5. **Stored state keeps the original's units.** The factor applies only where a step advances a value, so a switch
   converts nothing and nothing is scaled twice.
6. **An audit lists every per-step amount** of the client with its class, and a check fails when one is missing.
7. **The wall time is the original's.** Speeds, durations and packet timing match the original pace; the `rand()`
   sequence and the finer step may differ. No packet leaves earlier than one 60 Hz step before the original pace's
   instant.
8. **No server change is foreseen.** The GameServer measures wall time (`GetTickCount`): the client's clock (C1 0E,
   `0x415140`), the attack interval (`0x4254d0`, `0x425f60`, `0x426db0`), 300 ms between some packets (`0x4140c0`), the
   attack range (`0x47c790`) and the walk (`0x459e80`). If a check trips, the client is fixed first; only if it cannot
   match the original would `commonserver.cfg`'s `[GameServerInfo]` keys change, and the plan's § The server lists
   them.

## Consequences

- **Gained:** one rhythm in 60 FPS, with the original's speeds in wall time and no interpolation layer, and the
  original's pace kept as a mode that compares side by side with `main.exe`.
- **Lost:** 60 FPS is not byte-faithful (its `rand()` sequence differs), and every per-step amount of the client needs
  its class, so a new one added later without its audit row fails the check.
- **Pinned by:** `CommandLineTest.PacingTakesOriginalAndSmooth`, `CommandLineTest.PacingKeepsTheOldNames`,
  `CommandLineTest.TheHelpCallsSmoothExperimental` and `ConfigTest.PacingOriginalNeedsVSyncOff` from the first task;
  the plan names the tests of the loop, the time base, the audit and the equal-time comparisons of the later tasks.
