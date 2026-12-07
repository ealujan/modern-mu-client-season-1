# Frame rate and time: MU's three rhythms, and what a new engine should learn from them

**Written** 2026-12-05, at Emanuel's request, after the 60 FPS work of PR #712: a record of how the original `main.exe`
keeps time, what MuRet's 60 FPS mode runs at 60 for real and what it runs through a layer on top, and what other games
and engines teach for a future engine of our own (or a move to one such as Godot). It explains decisions that are
already taken; the decisions themselves are [ADR 0005](../adr/0005-ritmo-del-bucle.md) and
[ADR 0030](../adr/0030-sixty-fps-and-original-pace.md), and the work is the
[60 FPS plan](../superpowers/plans/2026-12-04-smooth-60-fps.md).

## In short

- **MU keeps time with three clocks at once.** The logic advances in 40 ms steps (25 per second). The draw runs on a
  46.875 ms frame (21.33 per second), and a lot of what you see is created, counted or rolled in the draw, once per
  frame. Some things read the wall clock directly. Nothing ties the three together, so they beat against each other.
- **Quake, Half-Life and modern engines write their effects in time** (seconds since birth, a speed per second, a death
  time), so any frame rate shows the same effect. MU writes them in steps and frames: "move 10 units", "fade 0.1",
  "one in four", "keep 20 tail points", "make a spark this frame". That is the whole reason 60 FPS is hard for MU and
  cheap for them.
- **MuRet's 60 FPS mode runs the world's logic at 60 for real.** Every per-step amount of the client is classified
  (rate, decay, chance, counter, stage, none) and converted by its class (`Kernel::StepTime`), so walking, turning,
  animation, the camera and the UI advance every 1/60 s at the original's speed in wall time.
- **The effects keep a step of their own on the 40 ms marks, spread in between.** Model effects, joints (MU's
  beams and tails), particles and the Dark Lord's raven run their original step 25 times per second, so their `rand()`
  draws and what they create keep their time, and what that step changed is shown a share at a time. This is the same
  technique as Doom's source ports and Godot's particles (`fixed_fps` with `interpolate`); it is not a hotfix. Its cost
  is the effects whose steps are not plain motion, and most of PR #712 is a catalog of those.
- **For a new engine:** one clock, simulation in seconds, a fixed logic tick with the draw interpolated, effects
  written as functions of time, a draw that never creates or rolls anything, and a separate random stream for
  cosmetics. Godot already works this way; the hard part of moving MU to it would be the content, not the engine.

## Words used here

| Word | Meaning |
| --- | --- |
| step | one run of the game logic. The original's is 40 ms; MuRet's 60 FPS step is 1/60 s. |
| mark | the instant a 40 ms original step would have run. At 60 FPS a mark falls on 5 of every 12 steps. |
| own step | an effect's original 40 ms step, run only on the marks in the 60 FPS mode. |
| spread | showing what an own step changed a share at a time over the steps up to the next mark. |
| drawn frame | one of the original's 46.875 ms draws. MU's draw creates and counts things once per drawn frame. |
| `k`, `kf` | 5/12 = 25/60, the share of an original step in a 60 FPS step; 16/45 = 21.33/60, the same for a drawn frame. |
| joint | MU's `JointState`: beams, rays, bolts, tails and sparkles, each a head plus a tail of points (stretches). |
| model effect | MU's `ModelEffect`: a model (a skill's ring, a laser, a stone) with its own step and life. |

## MU's three rhythms

### 1. The logic step: 40 ms, 25 per second

The main loop (`0x637700`) keeps a signed accumulator (`0x6d5ee4`) that starts at 40 and has no cap. Each frame adds
the milliseconds it measured and runs `while (accumulator >= 40) { step; accumulator -= 40; }`. A frame that takes 10
seconds runs 250 steps in a row. Everything in the world advances here: the characters' walk and animation keys, the
monsters, the model effects' step (`0x52d220`), the joints' step (`0x53c670`), the particles, the fauna, the events.
The packets the client sends are timed from it, and the server checks their timing with its own wall clock
(`GetTickCount`): the attack interval, the 300 ms brake between some packets, the walk.

Every amount in those steps is written per step: a walk adds its speed once per step, an alpha fades 0.1 per step, a
chance is `rand() % n == 0` once per step, a counter counts steps, a tail keeps one point per step.

### 2. The drawn frame: 46.875 ms, 21.33 per second

After drawing, the original waits actively until 40 ms have passed, measured with `GetTickCount`. That clock does not
move by 1 ms but by Windows' timer tick, 15.625 ms (64 per second). Two ticks are 31.25 ms, less than 40, so the wait
ends on the third: **every frame lasts 46.875 ms, and the game draws 21.33 frames per second, not 25**
([research 02](../../Client/docs/research/02-arranque-y-ciclo-de-vida.md), "El ritmo"; measured in the character
selection and in Lorencia). The logic does not fall behind, because the accumulator adds the 46 or 47 ms it measured:
75 steps every 64 frames, with a frame of two steps every 5 or 6 frames.

That would be harmless if the draw only drew. It does not. Code written as "once per frame", most likely by people who
thought a frame was a step, lives inside the draw and runs on this second rhythm:

- the map objects' per-frame cases (`0x602ed0`): sprites, splashes, the fountain's drops, `rand()` draws;
- the cloth, the capes and the Dark Lord's hair, five equal sub-steps per drawn frame (`0x455190`);
- the joints a character's draw makes (the Magic Gladiator's wing beams, the full set's sparkles, the party's beams);
- the game camera, the pets, the scepter glow, the HUD's scrolling notice (`0x46a910`);
- anything that "spins 30 degrees" when drawn (the Twisting Slash item, `0x52d279`).

At the original pace the two rhythms beat: a body that moves on the 25 Hz step wears a cape that moves on the 21.33 Hz
frame, and the Magic Gladiator's wings blink in a 240 ms pattern because their beams are made per frame and die per
step. Nobody notices at 21 FPS. Any change of the frame rate exposes it.

### 3. The wall clock

A few things read a clock directly, whatever the step or the frame:

- the UI's timer (`0x459b60`, QueryPerformanceCounter or `timeGetTime`, capped at 200 ms per frame), which the window
  manager uses;
- the water of Lorencia's fountain, whose texture scrolls with the world clock (`0x603011`), and the Fenrir's ground
  decal (`0x14e`), animated with `timeGetTime`;
- the 300 ms brake of the skill packets (`GetTickCount`), Crywolf's timers and camera tour, the clock fields of the
  keepalive and login packets.

These are the easy ones: they already are in time, so they look right at any frame rate as long as they are evaluated
in every draw.

### What the three rhythms mean for any other frame rate

At the original pace the three are fixed, and the game looks the way it looks. At any other rate each needs its own
conversion: a per-step amount must scale by 25/FPS, a per-frame amount by 21.33/FPS, a clock-based one by nothing. A
port that converts everything by the same factor, or that runs the per-frame code once per new frame, gets the wrong
speed for one of the three. Before ADR 0030, MuRet's own decoupled mode showed this: the UI on every draw, the bodies on
the 25 Hz step and the cloth, wings and camera on 21.33 Hz frames, three visible rhythms in one picture.

## What MuRet runs at 60, and how

ADR 0030 gives the client two paces. **Original** reproduces the loop above byte for byte (25 steps, the 15.625 ms
clock, 21.33 draws). **60 FPS** is a new feature with its own behavior: one step of exactly 1/60 s, one draw per step,
VSync on. Fidelity is required only in the original pace.

### Natively at 60: the logic, converted by class

`Kernel::StepTime` turns each per-step amount of the original into the same amount per 1/60 s, by what kind of amount
it is. Every such amount in the client has a row in
[`step-scaling.tsv`](../../Client/docs/research/coverage/step-scaling.tsv) with its address, its class and the test
that pins it, and `check_step_scaling.py` fails a build that adds one without its row. On 2026-12-05 it has 367 rows:

| Class | Rows | Conversion at 60 | Example |
| --- | --- | --- | --- |
| rate | 124 | × 5/12 (`Rate`), × 16/45 per drawn frame (`FrameRate`) | a walk, a turn, animation keys, the banner's scroll |
| hidden counter | 82 | counts the 40 ms marks (`ReferenceStep`) | a cooldown, a life the player does not see |
| none | 63 | nothing: a value set at creation or rebuilt each step | a spawn position, a pose recomputed per step |
| stage | 57 | the stage runs on the marks (an own step, below) | a model effect's or a joint's step |
| chance | 27 | `p · 5/12` per step (`Chance`), the same events per second | a monster's head turning (`0x5068fd`) |
| decay | 14 | `f^(5/12)` (`Decay`), `1 − (1 − s)^(5/12)` for a share of a gap (`Approach`) | a fade, an easing |

A visible counter loses `k` per step, and a tail of `N` points keeps `N · 12/5`. A distance a step is measured
against can be a rate too: a walk snaps onto its last cell from within 20 units (`0x4ea711`), a step and a half of the
original's walk but four of the 60 FPS step's, so at 60 the radius takes `k` and the last step is no longer, against
the others, than the original's (within 20 the walker still snaps once the cell falls 45° off its heading, so it never
turns back for it). Stored state keeps the original's
units, so switching the pace converts nothing and nothing is scaled twice. The cloth's five sub-steps per frame become
the same five, each shortened to 16/45 of a frame (`EvenFrameSteps`). What the original's draw creates or rolls once
per drawn frame runs only on a draw after a step that crossed a 46.875 ms mark (`StepTime::DrawnFrame`), so it keeps
its 21.33 per second.

This is what "native" means here: the simulation advances every 1/60 s, at the original's speeds in wall time. It is
not a draw interpolating between 25 Hz states; the hero really is somewhere new in each step.

### Through the layer: an own step on the marks, spread

The effects (model effects, joints, particles, the raven) are different. Each one's step is a little script: it moves,
but it also rolls `rand()`, creates other effects, kills itself at a life, shifts a tail, re-rolls a lightning. Their
times matter (a ring that lives 20 steps must live 800 ms) and their scripts number in the hundreds. Converting each
case by class would mean rewriting every effect family by hand, and would change what they create and when.

So in the 60 FPS mode each one runs its original step on the marks only (5 of every 12 steps) and its draw is spread:

1. `BeforeTheOwnStep` records what the effect is before its step.
2. The original step runs, untouched.
3. `SpreadTheOwnStep` keeps 5/12 of what the step changed (`StepTime::Spread`) and remembers the whole change.
4. Each step until the next mark adds another 5/12 (`GoOnWithTheOwnStep`, `StepTime::Rate`), so the effect arrives at
   the step's result as the next mark comes.

The step's rhythm stays at 25 Hz, which keeps its creations and random draws on time; the motion between marks is the
step's own motion, shared evenly. This is the Doom source ports' technique, applied only to the effects, and it is the
same thing Godot does to its particles: a `GPUParticles3D` runs at `fixed_fps` (30 by default) with `interpolate` on, so
its motion is smooth at any refresh rate.

### Where spreading is not enough: the catalog

Spreading assumes an own step is plain motion from one state to the next. MU's effects often are not, and each kind
that is not needed its own answer. This is the list as of PR #712.

| What the step does | Seen as | MuRet's answer |
| --- | --- | --- |
| Moves, turns, grows, fades, lights or animates | (the general case) | spread (`ModelEffectPace`, `JointPace`, `ParticlePace`); light spreads like alpha (`0x5208a0`) |
| Grows or fades with its life (the level-up ring `0x61e`, the arrival decal) | the ring grew in 40 ms jumps | the draw shows the lives the steps since the mark have taken (`Effects::LivesStillShown`, `0x52cd97`) |
| Places itself on a circle by its life (the full set's orbit and sparkles, `0x5471bd`, `0x53b239`) | spreading cut the chord and chased the circle | evaluate the original's placement at the fractional life (`StepTime::SinceTheMark`, `Particles::PlaceTheOrbit`, `Joints::SparklePlace`) |
| Shifts its tail one stretch (life and mana rays) | the tail moved in 40 ms jumps behind a smooth head | each stretch is drawn as far as the steps since the mark have taken it (`Joints::FlowingTail`, `StepTime::SpreadSoFar`) |
| Shifts its tail several stretches (a helix's twelve whole steps until `life % 12 == 0` at `0x53c3c6`, the three rounds of `0x536526`, a bolt reaching on) | the helix stood still for 40 ms, then jumped | the steps since the mark reveal that share of the new stretches, head first, and let that share of the dropped ones go (`JointState::stretchesMovedOn`, `FlowingTail::FlowIn`) |
| Draws a whole path at once (the Atlans monsters' hand bolts, `0x4f876e`, `0x4f8dc4`) | spreading dragged the bolt back to the hand and past the target | the joint stands as its step drew it until the next mark (`JointState::drawsItsPath`) |
| Re-rolls a lightning every step (`0x614/3`; `0x614/4` restarts at its target) | a new random shape every 40 ms | kept: it is redrawn every 40 ms, as in the original; there is nothing between two random shapes to show |
| Is made by a character's draw in every draw (the wing beams `0x614/14`, `0x613/4`; the monsters' links) | 1 to 3 sets piled up between marks, a flicker | they count their life in every step, so one set shows per draw (`JointState::madeByTheDraw`) |
| Is made by the draw once per drawn frame or once (the set's sparkles, the party's beams `0x50fa1c`, Kundun's rays `0x43f1a6`) | they lived 2.4 times less | they count their life on their own steps (`Kernel::MakingInAnOriginalFrame`) |
| Leaves sprites or a ground light for one frame (Power Slash's glow, `0x522bd2`) or makes particles (the Energy Ball, `0x52ac16`) | they showed in 25 of 60 draws, a blink | the effect keeps what its step left and leaves it again in each step, moved with it (`Particles::StepEmissions`) |
| Rolls a new light intensity every step (the bridge's fires, `0x52f4ad`; street lamps, windows, torches; the characters' model lights, `0x506cac`, such as the blacksmith's forge) | a 60 Hz flicker on the ground and the flags; glided toward a new level on each mark, it still shimmered | fifteen new levels a second, between Quake's light styles (ten) and the original's 25, glided toward (`StepTime::FlickerTurn`, `Particles::FlickeringIntensity`) |
| Mutates something in the draw ("spin 30 degrees", `0x52d279`) | spun 2.8 times faster | the per-draw amount takes `kf` (`StepTime::FrameRate`) |
| Scrolls with a clock (the fountain's water, `0x603011`) | scrolled only on drawn frames | evaluated in every draw |
| Is born by a `rand()` roll once per drawn frame (the fountain's breath, `0x60303c`) | the puffs came out in bursts, 21 times a second | rolled in every draw with the chance scaled to it, the same puffs a second (`StepTime::FrameChance`) |
| Lives one step and is made again by its joint each step (Evil Spirit's laser `0xd0`, released at the joint's place, `0x539a48`) | the beam stood where its mark left it while its spirit flew on | it stands where the joint is drawn and goes on with it up to the next mark (`JointState::releasedForAStep`, `Joints::KeepWhatTheyReleasedOnThem`) |

Three lessons come out of the table. First, every row is a place where MU's content wrote time as a count of steps or
frames; none would exist if the effect stored its birth time and was drawn as a function of its age. Second, the rows
are not rare: most came from playing at 60, and the rest from a probe that casts every skill of every class and
compares what each effect does at both paces. Third, a few effects cannot be made smooth at all without changing them (a re-rolled lightning has
no in-between), and the honest answer is to keep their original rhythm.

## What other games and engines do

### Doom and its source ports

Doom's logic runs at 35 tics per second, and the original draws at most once per tic. Source ports (PrBoom+, Crispy
Doom, GZDoom) offer an uncapped frame rate by keeping the 35 Hz tics and interpolating the draw between the last two
tics' positions and angles. The logic is untouched, so demos stay in sync. The price is the moves that are not motion:
a teleport must not be interpolated, or the player would sweep across the map for one frame, so the ports special-case
it. Doom has almost no "effects" in MU's sense: its particles are actors (puffs, blood) that live in the same 35 Hz
logic, so interpolating the actors covers them.

**Lesson:** a fixed tick plus interpolation is cheap when everything visible is an object with a position. It is what
MuRet's layer does for the effects; the special cases (teleports for Doom; bolts, helices and re-rolls for MU) are where
the state jumps instead of moving.

### Quake (1996), QuakeWorld and Quake 3

Quake's single-player host runs the server's physics once per host frame with that frame's duration, capped at 72
frames per second; the client interpolates the entities between the last two server messages. Its effects are written
in time: a particle stores its death time (`die = cl.time + 5`) and moves by `velocity · frametime`; its color ramp
advances by `frametime · 5, 10, 15`; gravity is `frametime · sv_gravity · 0.05`; a dynamic light stores a death time
and a decay in units per second. Changing the frame rate changes how finely those are sampled, not how fast they go.

Quake 3 separates the two clocks further: the server runs at `sv_fps` (20 by default) and sends snapshots, the client
interpolates entities between snapshots and predicts its own player. Its player movement still depended on the frame
rate (the famous higher jump at 125 FPS, from rounding per frame), which `pmove_fixed` addressed by moving the player in
fixed steps.

**Lesson:** effects written in time cost nothing at any frame rate. Player physics written per frame still leak the
frame rate, even in a dt-based engine; a fixed step for anything that must be exact is the fix.

### Half-Life (GoldSrc) and Source

Half-Life inherits Quake's model. Its client effects (temporary entities, beams, particles) advance by the frame's time
like Quake's. Its player movement runs once per client frame on a user command whose duration is a whole number of
milliseconds (a byte), so the frame rate changes the movement and its rounding, and the engine caps it (`fps_max`).

Source fixes that with a fixed tick (15 ms, 66.67 per second, in many of its games): movement and game logic run on
ticks, the client interpolates other entities about 100 ms in the past (`cl_interp`) and predicts its own player. An
entity that teleports sets a flag (`EF_NOINTERP`) so the next draw does not interpolate it.

**Lesson:** the mature design is a fixed logic tick, time-based effects, interpolation for what the tick moves, and an
explicit "do not interpolate this jump".

### "Fix Your Timestep!"

Glenn Fiedler's article (2004) is the reference for that design: an accumulator of real time runs the simulation in
fixed `dt` steps, and the draw blends the previous and current states by `alpha = accumulator / dt`. MU's loop already
has the accumulator; what it lacks is the blend, and MU's content mixes in work done per drawn frame.

### Modern engines: Godot, Unity, Unreal

- **Godot** runs `_physics_process` at `physics_ticks_per_second` (60 by default, at most `max_physics_steps_per_frame`
  = 8 per drawn frame) and `_process(delta)` once per drawn frame. With physics interpolation on, the logic moves nodes
  in physics ticks and the engine interpolates their transforms between ticks; the docs ask to call
  `reset_physics_interpolation()` after a teleport. Its GPU particles have their own `fixed_fps` (30 by default) with
  `interpolate` on.
- **Unity** runs `FixedUpdate` on a fixed timestep (0.02 s, 50 per second, by default) and `Update` once per frame with
  `Time.deltaTime`; a Rigidbody can interpolate or extrapolate between physics updates (off by default).
- **Unreal** ticks actors once per frame with the frame's `DeltaSeconds`; the content is written in time from the start.

**Lesson:** all three separate a fixed simulation tick from a variable draw and write visuals in seconds. Godot's
defaults are the closest to what MuRet ended up with: logic at 60, visuals interpolated, particles on a slower fixed
rate interpolated.

### MU clients

- **MuMain** (a later season's client) runs its logic once per drawn frame and multiplies each per-frame amount by
  `25 / FPS` (`FPS_ANIMATION_FACTOR`), counts integer counters with `REFERENCE_FRAME_STEP` and scales chances with
  `rand_fps_check`. Its known bugs are the ones a single factor invites: a creation value scaled, a rebuilt value
  scaled, a decay scaled linearly instead of by a power, counters and tails left at 25, random gates scaled twice
  ([the 60 FPS plan](../superpowers/plans/2026-12-04-smooth-60-fps.md) lists them; MUnique's write-up "More than 25
  frames per second" describes some).
- **A 1.04d client mod** (OpenMU, L-G-g PR 11) keeps the logic at 25 steps per second and interpolates the draw, the
  Doom way; extra frames never advance state.
- **MuRet** takes MuMain's family for the logic (real 60, converted) but by class instead of one factor, with an audit
  row per amount, and the Doom family for the effects (an own step at 25, spread).

## Why it is cheap for Quake and expensive for MU

| | Quake, Half-Life, modern engines | MU 1.02 |
| --- | --- | --- |
| Clocks | one game time, sampled per frame or per fixed tick | a 40 ms step, a 46.875 ms drawn frame and the wall clock, unrelated |
| How effects store time | birth or death time, speeds per second | lives counted in steps, speeds per step, decays per step |
| Where effects are created | in the simulation | in the step and in the draw, per frame |
| Randomness | per system, often outside the simulation | one C runtime `rand()` shared by logic, effects and the draw |
| Tails and trails | points with times, or sampled from a function | an array of points shifted once per step, sometimes 3 or 12 times |
| A draw | reads the state | reads it, creates joints and particles, rolls `rand()`, mutates angles |

A frame-rate change in the first column changes only how finely time is sampled. In the second it changes how many
times each script runs, so every count of steps or frames has to be found and converted, one family at a time.

## Recommendations for a future engine

1. **One clock.** Game time in seconds (or in fixed ticks of a known length), advanced by one accumulator. No code reads
   the wall clock or counts draws to decide what happens.
2. **A fixed tick for what must be exact**, the draw interpolated. Logic, movement, collisions, packets and anything
   the server checks run on the tick; the draw blends the last two ticks (Fiedler; Godot's physics interpolation). 60
   is a good tick for a client; the server keeps its own.
3. **An explicit "jump" flag.** A teleport, a respawn, a map change, a bolt drawn whole, a re-rolled lightning: the
   state says "do not interpolate this", as Source's `EF_NOINTERP` and Godot's `reset_physics_interpolation()` do.
4. **Effects written in time.** An effect stores its birth time and lifetime; its position, scale, alpha and light are
   functions of its age (or are integrated with `dt`). A parametric effect (an orbit, a helix, a ring) is evaluated
   at the draw's time and needs no interpolation at all.
5. **A draw that only draws.** No creation, no `rand()`, no mutation in the draw. Anything "per frame" in MU's content
   becomes "per tick" or "per second" when it is ported.
6. **Random streams by purpose.** Gameplay random (what the server must agree with, replays) apart from cosmetic random
   (sparks, flicker). Then smoothing an effect never changes gameplay, and a cosmetic change never desyncs a test.
7. **Trails with times.** A tail stores timestamped points; the draw takes the emitter's drawn position as its head and
   samples the points by time. A step that adds 12 points at once, or redraws the whole path, is then just data.
8. **Flicker as a function of time.** A light's intensity from noise over time, not a new roll per frame. Quake's
   light styles step their pattern ten times a second (`cl.time * 10`), Doom's fire flicker takes a new level every 4
   of its 35 tics, and MuRet at 60 takes fifteen levels a second and glides between them (`StepTime::FlickerTurn`).
9. **State in per-second units.** Speeds per second, decays per second (`f^(dt / step)`), chances per second
   (`1 − (1 − p)^(dt / step)`). MuRet's conversion classes are the recipe for porting each of MU's per-step amounts to
   these units: the class says which formula applies.
10. **Keep the audit.** Whatever the engine, a table of every time-dependent amount with its class, its source address
    and its test (MuRet's `step-scaling.tsv` and its checker) is what makes a frame-rate change safe.

## If MuRet moved to Godot or a similar engine

An earlier analysis (2026-11-08, in the project's thread) recommended keeping MuRet's own loop and swapping only the
render backend (`Render/Gl`, with SDL3 GPU or bgfx) if a modern API is ever needed. That still holds for the client as
it is, for three reasons the 60 FPS work confirmed:

- **The original pace must stay byte for byte.** It needs the original's loop: the uncapped catch-up of the
  accumulator, the 15.625 ms clock, the 21.33 draws, the shared `rand()` sequence. An engine that owns the loop (Godot
  simulates at most 8 ticks per drawn frame) would have to be bypassed for that mode.
- **The content is the cost, not the engine.** Godot would give the 60 FPS mode its clock and its interpolation for
  free, but MU's effects would still count steps and frames. Running them in Godot means either the same layer
  (an own step at 25, spread) or rewriting each family in time, which is the work the catalog above describes.
- **The server fixes the wall-time behavior.** Attack intervals, the 300 ms brake and the walk are checked by the
  GameServer's clock, so any engine must reproduce the original's timing in wall time, as `StepTime` does.

For a new game built on MU's data, or a client that drops the original pace, Godot's model (a 60 Hz physics tick with
interpolation, `_process(delta)` for visuals, particles at a fixed rate with interpolation) is the right shape, and
the recommendations above are how MU's effects would be rewritten for it.

## References

- [ADR 0005](../adr/0005-ritmo-del-bucle.md): the loop, the accumulator and the decoupled draw (amended by ADR 0030).
- [ADR 0030](../adr/0030-sixty-fps-and-original-pace.md): the two paces, `StepTime`, the own steps and the catalog's
  mechanisms.
- [The 60 FPS plan](../superpowers/plans/2026-12-04-smooth-60-fps.md): the conversion classes, MuMain's bugs, the
  server's checks.
- [Research 02](../../Client/docs/research/02-arranque-y-ciclo-de-vida.md), "El ritmo": the original's loop measured
  and simulated.
- [`step-scaling.tsv`](../../Client/docs/research/coverage/step-scaling.tsv) and
  `Client/tools/architecture/check_step_scaling.py`: every per-step amount with its class and test.
- Code: `Client/src/game/Kernel/StepTime.h`, `Client/src/game/Effects/ModelEffectPace.h`,
  `Client/src/game/Joints/JointPace.h`, `Client/src/game/Particles/ParticlePace.h`,
  `Client/src/game/Particles/StepEmissions.h`.
- Glenn Fiedler, "Fix Your Timestep!" (2004), gafferongames.com.
- Godot: [Physics interpolation](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/index.html),
  [`physics_ticks_per_second`](https://docs.godotengine.org/en/stable/classes/class_projectsettings.html#class-projectsettings-property-physics-common-physics-ticks-per-second),
  [`GPUParticles3D.fixed_fps`](https://docs.godotengine.org/en/stable/classes/class_gpuparticles3d.html#class-gpuparticles3d-property-fixed-fps).
- Unity: [Fixed updates](https://docs.unity.com/en-us/engine/6000.6/manual/scripting/managing-time-and-frame-rate/fixed-updates),
  [Rigidbody interpolation](https://docs.unity.com/en-us/engine/6000.6/manual/physics-section/physics-overview/rigidbody/rigidbody-interpolation).
- MUnique, "More than 25 frames per second" (munique.net), on MuMain's factor.
