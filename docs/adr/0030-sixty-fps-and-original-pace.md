# 0030. Two paces: the original's and 60 FPS (experimental)

**Status** · Proposed on 2026-12-04 with the [60 FPS plan](../superpowers/plans/2026-12-04-smooth-60-fps.md). Emanuel
chose the logic at 60 too (2026-12-04 07:03Z, "Todo a 60, la lógica también") and the mode as experimental, with what
the server would have to change written down (07:04Z). It amends [ADR 0005](0005-ritmo-del-bucle.md): the logic is no
longer always at 25 steps per second.

**Amended by** [ADR 0032](0032-no-original-mode.md) (2026-12-08): the original pace is removed; 60 FPS is the only
pace and is no longer experimental.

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
   argument unchanged. A walk's snap onto its last cell, from within 20 units (`0x4ea711`), takes `k` too, so the
   last step of a walk is no longer, against the others, than the original's.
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
9. **What the draw makes, once per original frame.** At 60 every step draws, but what the original's draw creates,
   sounds, draws from `rand()` or counts on its 46.875 ms frames (the map objects' cases of `0x602ed0`, the ground
   marks, the blinks, the scans) runs only on a draw after a step that crossed one of those frames
   (`StepTime::DrawnFrame`). The map objects keep that frame's sprites and draw them again until the next one, so their
   flicker keeps the original's rate; the water of Lorencia's fountain, which scrolls with the clock, scrolls in every
   draw, and its breath, one drawn frame in two, is rolled in every draw by `StepTime::FrameChance` (`0x60303c`), so as
   many puffs a second come out evenly and not in bursts. What the draw advances takes `kf`.
10. **An own step on the 40 ms marks, spread.** Whatever has a step of its own whose `rand()` draws and creations must
    keep their time (a model effect, a joint, the Dark Lord's raven) runs it on the marks; what that step moved, turned
    and animated is kept a step's share at a time (`StepTime::Spread`) and goes on in the steps up to the next mark. A
    raven perched on the shoulder sits there in every step, and a jump is not spread. The monsters' type effects and the
    players' effects create, sound and roll random lights on the marks, while their lights and sprites go on every step;
    a strike whose window is one step at 25 takes one step at 60. The weapon trails grow and age on the marks, and their
    head follows the blade in between. A joint's tail moves on by one stretch on a mark, and its draw shows each stretch
    as far as the steps since that mark have taken it (`StepTime::SpreadSoFar`, `Joints::FlowingTail`), so a life or
    mana ray flows in every step. A joint whose step draws more than one stretch at once, a whole path (the monsters'
    hand bolts and lightning, `JointState::drawsItsPath`), stands as its steps drew it, head and all, until the next
    mark draws it again. One whose step moves a tail it already has on by several stretches at once (a helix's twelve
    whole steps, the Dark Lord's rising rays, a bolt that reaches on toward its target; `JointState::stretchesMovedOn`)
    shows its head going along what that step drew, as far as the steps since the mark have taken it, and its end going
    along the stretches it dropped, while every other stretch stays where a step drew it. A model effect's light spreads
    like its alpha, and one a joint's own step releases at its place to live until its next one (an Evil Spirit's laser,
    `JointState::releasedForAStep`) stays on the joint in every step. A model effect's life counts on the marks too, and
    a draw that grows or fades with it (the level-up ring, the arrival decal) shows it the same way
    (`Effects::LivesStillShown`). What a step places by its life alone on a circle (the full set's orbits and sparkles)
    stands at the life it has the share of a step past the mark (`StepTime::SinceTheMark`, `Particles::PlaceTheOrbit`,
    `Joints::SparklePlace`), so it turns on its circle the same arc in every step instead of chasing it.
11. **What lives a frame, in every draw.** What an own step on a mark leaves only for the next draw, its frame sprites
    and its dynamic lights (a Power Slash wave's glow, a bolt's light), is kept with the model effect, joint or
    particle that left it and left again in each step up to the next mark, moved as far as its emitter went
    (`Particles::StepEmissions`). The particles such a step makes (an Energy Ball's ball and sparks, a kill ray's
    sparkles) go along with their emitter the same way, so they keep their place beside it in every step. The joints a character's, a floor item's or a helper's draw makes in every draw (the
    Magic Gladiator's wing beams, the monsters' links) count their life on every step, so one set shows in each draw
    as in each frame of the original, never two or three piled up between the marks; the ones it makes only in the
    original's drawn frames or once (the full set's sparkles, the party's beams, the raven's attack, the monsters'
    attack beams, Kundun's rays; `JointState::madeInAnOriginalFrame`, `Kernel::MakingInAnOriginalFrame`) count it on
    their own steps. A light an object's step draws again in each step to flicker (a fire's, a lamp's or a torch's
    on the dynamic light; a window's or a bonfire's stored light) takes a new level fifteen times a second, between
    Quake's light styles (ten) and the original's 25, and glides to it (`StepTime::FlickerTurn`, `StepTime::FlickerSoFar`,
    `Particles::FlickeringIntensity`): a new level on every mark, crossed whole in 40 ms, shimmered at the display's
    rate on the ground and on the objects it lights. The light a character's model effects draw in each step (`s` of
    `0x506cac`: the smith's forge under Lorencia's blacksmith, the trader's and the monsters' glows) does the same,
    with its glow on the model (+0x68).
12. **What 60 changes on purpose.** Measured equal in wall time, two things still looked wrong once smooth, and 60 FPS
    changes them as its own behavior. The field birds and crows fly the original's paths at 60 % of its speed, their
    turns slowed alike (`StepTime::CalmRate`), while their wings, sounds and lives keep the original's time. A walker
    other than the hero (a monster, another player) is put on its last cell only from within the way it walks in a
    step (`StepTime::LastCellReach`), and its step on along the server's direction takes only what that snap left
    of the step (`StepTime::StrideLeft`): the last step of a walk is one step long, not three.

## Consequences

- **Gained:** one rhythm in 60 FPS, with the original's speeds in wall time and no interpolation layer, and the
  original's pace kept as a mode that compares side by side with `main.exe`.
- **Lost:** 60 FPS is not byte-faithful (its `rand()` sequence differs), and every per-step amount of the client needs
  its class, so a new one added later without its audit row fails the check.
- **Cleaned up (2026-12-07):** both paces stay. The decoupled path at 25 steps a second, which no pace ran after the
  flip, went with everything only it used (the clock-based original frame count, `Models::Interpolated` and the
  intermediate draws' copies), so every draw is one of the original's frames in both paces.
- **Pinned by:** `CommandLineTest.PacingTakesOriginalAndSmooth`, `CommandLineTest.PacingKeepsTheOldNames`,
  `CommandLineTest.TheHelpCallsSmoothExperimental` and `ConfigTest.PacingOriginalNeedsVSyncOff` from the first task;
  the plan names the tests of the loop, the time base, the audit and the equal-time comparisons of the later tasks.
- **Background:** [frame rate and time](../engine/2026-12-05-frame-rate-and-time.md) explains the original's three
  rhythms, what runs at 60 and what runs through the own steps, the effects each mechanism above answers, and what
  Doom, Quake, Half-Life and engines such as Godot teach for a future engine.
