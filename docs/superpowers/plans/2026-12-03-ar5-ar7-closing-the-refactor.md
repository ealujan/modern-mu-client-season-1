# AR5, AR6 and AR7: closing the client refactor

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the three epics the master plan leaves after AR4.6, measured against `main` at 904748f3 (2026-12-03): the
scenes become the ordered lists of their frames (AR5), what is written twice is written once (AR6), and the checks that
keep the result run without a baseline (AR7).

**Architecture:** AR5 gives every scene the same shape: a table of stages in the original's order, each a function with
its address, run over a struct that holds what the stages share. The table is data, so a test reads it and compares it
with the research's order. AR6 removes repetition with the behavior golden as the proof, and passes each module its
state instead of the `WorldRuntime` bag. AR7 turns the layer and named-value checks strict, adds a function-size ratchet
and the last comments pass.

**Tech Stack:** C++20, CMake, GoogleTest, Python 3 (standard library, `unittest`), clang-tidy 18 (include cleaner), the
behavior golden (`Client/tests/characterization`).

**Spec:** [`2026-11-20-client-architecture-design.md`](../specs/2026-11-20-client-architecture-design.md), "Scenes as
frame scripts", "Repetition" and "Non-negotiable: fidelity". Master plan:
[`2026-11-20-client-architecture-refactor.md`](2026-11-20-client-architecture-refactor.md), "Epic AR5" to "Epic AR7".
AR5's `main` part continues Task 5 of [`2026-11-24-thin-main.md`](2026-11-24-thin-main.md). AR6's state parameters are
the amendment of [ADR 0029](../../adr/0029-game-module-boundaries.md) that AR4.4 recorded.

## Global Constraints

- **Same behavior.** Every PR leaves the five characterization goldens byte for byte identical, and every test green on
  Linux and Windows, Debug and `math-release`. A refactor step only needs the same behavior: a fidelity bug found on the
  way is listed in the PR and fixed in a separate `fix(client)` PR, never inside the refactor (Emanuel, 2026-11-30).
- **The order is the contract.** No stage changes place, no `rand()` moves, no read of a global moves before or after
  another write. Where a stage's body moves to a module, it moves whole, with its comments.
- **One PR per milestone,** titled `refactor(ARn.m): …` for a design, `docs(ARn.m): …` for a comments pass,
  `test(ARn.m): …` for test support. A design PR does not rename or delete-and-recreate a file (CI's
  `check_pure_move.py`): code that leaves a file goes to a new file at its final path, and the old file shrinks.
- **Layers.** `check_layers.py` stays at zero violations and zero cycles. A new file gets its row in
  `Client/docs/research/coverage/module-map.tsv` and `Client/modules.tsv` if it opens a module.
- **Names and comments.** English, CODING_RULES §9: the `0x` citation stays, any other comment only if strictly
  necessary. A file a PR creates is reviewed as new code: repeated literals get a name, the moved code gets a test if it
  had none (memory: Emanuel reads moved code as new).
- **Checks before each push:** the stub build and its tests (`ctest`), the include cleaner on every changed file,
  clang-format 18 on the whole tree, `check_layers.py`, `check_named_values.py`, `check_rounded_math.py`,
  `dispatcher_cases.py check`, and `test_characterization` with the data folder.
- **Stacks.** Each milestone on its own branch `refactor/ar5.*`, `refactor/ar6.*` or `refactor/ar7.*`, stacked on the
  previous one (Emanuel's tap of 2026-12-03 06:32Z). Only the top of a stack builds in CI; before merging part of a
  stack, its top gets the `full-ci` label. Nothing merges to `main` without Emanuel.

## Review Focus

- The stage tables against the research's tables (06, "El paso del juego", "El dibujo del juego", the login's and the
  selection's): same addresses, same order, nothing dropped.
- The stages that leave a scene for a module: same body, same parameters in the same order, no new copy of a value
  the original reads twice.
- AR6's unifications: the two copies give the same result (a test pins it), or the PR stops and the difference opens a
  fix.
- AR7's strict checks: nothing is silenced by an exception that is not a transcribed `switch`.

## Where `main` stands (904748f3)

| What | Today | Goal |
| --- | --- | --- |
| `GameScene` | 8 files, 4,075 lines in `Scenes/GameScene*.cpp`; 19 member functions of 30 lines or more, 6 of 150 or more (`DrawTheInterface` 319, `DrawTheWorldPass` 295, `StepTheObjects` 226, `StepTheModelEffects` 214, `DrawTheTail` 157, `StepTheHero` 108) | step and draw as stage tables; no stage over ~60 lines |
| `LoginScene` | 2,276 lines, 90 functions (`DrawTheModels` 174, `Render` 133, `StepTheWorld` 94) | the same shape |
| `CharacterSelectScene` | 1,972 lines, 68 functions (`DrawTheWorldAndTheCharacters` 148, `DrawTheCharacters` 136, `StepTheScene` 122) | the same shape |
| `SceneManager` | 7 `std::function` in its constructor | one interface the app implements |
| `main.cpp` | 747 lines, 24 functions, `main()` 85 | `main()` alone, about 80 lines |
| Functions defined twice for one original address | 73 addresses (a script's count, before reading them: many are thin wrappers) | the real copies, one each |
| Test helpers copied by hand | `LetterMeasure` in 42 files, `IModelLibrary` fakes in 57, `GameHudContext` built by hand 42 times | one each in `tests/support` |
| `WorldRuntime.h` | 398 lines of references; included by 220 source files and 193 test files; 1,160 `.Runtime()` uses | gone: each module gets its state |
| Maps | `std::int32_t` constants in `Maps/MapId.h` | `enum class MapId : std::int32_t {}` |
| `layers-baseline.tsv` | empty (header only) | deleted, no baseline option |
| `named-values-baseline.tsv` | 524 rows (231 `text`, 82 `map`, 68 `player-action`) | no rows for the `home-only` spaces |
| Functions over 60 lines in `Client/src` | 386 (115 over 100, 18 over 200) | a ratchet: none new, none grows |
| Comment lines still in Spanish | about 1,085 in about 150 files (`ServerSession.h` 96) | none, and CI rejects new ones |

## The frame script

The spec asks for the order of each frame to live in one place. The form, for every scene:

```cpp
// Scenes/FrameScript.h
namespace Client::Scenes
{
// What a stage tells the script: go on, or end this step or draw here without an error (the original's early return,
// like 0x636dbc without the world loaded).
enum class FrameFlow : std::uint8_t
{
    Next,
    EndHere,
};

template <class Frame>
struct FrameStage
{
    std::string_view name;
    // The call in the original's frame, as the research's table cites it.
    std::uint32_t address = 0;
    Core::Expected<FrameFlow, std::string> (*run)(Frame&) = nullptr;
};

// Runs the stages in order until one ends the table or fails; the error is the stage's own text, which the tests pin.
template <class Frame>
[[nodiscard]] Core::Expected<void, std::string> RunTheStages(std::span<const FrameStage<Frame>> stages, Frame& frame);
} // namespace Client::Scenes
```

- A scene keeps its state in one struct (`GameFrame`, `LoginFrame`, `SelectionFrame`), which the scene owns and the
  stages receive. What the stages pass to each other inside a frame (the camera, the trapezoid, the projection) is a
  field of that struct, reset where the original resets it.
- The tables are `constexpr std::array<FrameStage<…>, N>` in the scene's `.cpp`, one per step and one per draw, in the
  research's order, each row with its address.
- A stage is a free function. If its body only reaches one module's parts, it lives in that module and the scene's
  stage is one line that hands it those parts; if it reaches several, it stays in `Scenes/` in a file named for what it
  does (`GameWorldPass.cpp`, `GameInterfacePass.cpp`), split under ~60 lines per function.
- A test per table (`test_game_frame_script.cpp` and the others) checks the addresses against the research's table,
  written in the test with its section cited: a stage added, dropped or moved fails it.

Rejected: a virtual `IStage` per stage (a heap object per call site and no `constexpr` order), and keeping the order
as calls in a function body (the order is then only checked by the golden's hash, which says that something moved but
not what).

## AR5: scenes as frame scripts

### AR5.1 (design): the game's step as a script

**Branch** `refactor/ar5.1-game-step`. **Files:** create `Scenes/FrameScript.h`, `Scenes/GameFrame.{h,cpp}`,
`Scenes/GameStages.h` (the stages and the parts they share), `Scenes/GameStepStages.{h,cpp}` (the tables) and
`Scenes/GameObjectStep.cpp`; modify `Scenes/GameScene.{h,cpp}`, `GameSceneLogic.cpp`, `GameSceneMovement.cpp`,
`GameSceneUi.cpp`; tests `tests/scenes/test_frame_script.cpp` and `test_game_frame_script.cpp`. The bodies stay in
`Scenes/`: each one reaches several modules (the objects' step reaches MapScripts, Events, Effects and Joints).

- [x] Move `GameScene`'s members into `GameFrame`; the scene keeps its public interface and owns one `GameFrame`.
- [x] `GameScene::Step` becomes `RunTheStages(GameStepStages(), *m_frame)`: the frame start (`0x4eb620`), the lost
      connection (`0x638640`), the dialogs (`0x623e70`), the entry (`0x6362b2..0x63693a`), the world (`0x636da3` to
      `0x63717f` as 06's table lists them, in a table of its own that its first stage ends), then the cloth and the
      cursor requests. What only MuRet does (the fauna's sounds, the world clock once per step, the cursor requests,
      the chat rooms' orders) is a row with address 0.
- [x] `StepTheObjects` (226 lines), `StepTheModelEffects` (214), `StepTheEffects`, `StepTheHero` (108) split at the
      original's own sub-calls: the preludes of `0x6061c0`, one effect of `0x52d220` by its type, `0x637114` to
      `0x637138` one stage each.
- [x] `ChatContext`, `InventoryContext` and `ArrowContext` stay in `Scenes/`: they bind the session (layer 10),
      which `Chat`, `Items` and `Effects` (layer 9) may not include.
- [x] The table tests, the goldens, the step's existing tests (`test_game_scene*`, `test_game_step*`).

### AR5.2 (design): the game's draw as a script

**Branch** `refactor/ar5.2-game-draw`, on AR5.1. **Files:** create `Scenes/GameDrawStages.{h,cpp}` (the draw's own
stages, the camera and the trapezoid, and the tables), `Scenes/GameWorldPass.cpp` (`0x63741d..0x6374dd` and the fog
off), `Scenes/GameInterfacePass.cpp` (the picking and the 2D pass) and `Scenes/SceneUiRequests.{h,cpp}` (what the UI
step and the old windows' draw both send); modify `GameScene.cpp`, `GameSceneTail.cpp` (the floor items, the fish, the
helpers and the tail as stages), `GameSceneUi.cpp`, `GameFrame.{h,cpp}`, `GameStages.h`; test
`test_game_frame_script.cpp`. `GameTailPasses.cpp` stays the one stage of the tail (`0x63750d..0x6375e5`): it already
orders the eye passes around the Kalima query. `GameSceneFrameProjection`, `LoadTheObjectModels` and `UploadTheTiles`
stay in `Scenes/`: all three read and write `GameFrame`.

- [x] `GameScene::Render` becomes `RunTheStages(GameDrawStages(), *m_frame)`: the original frames, the item glow's
      pulse (`0x639482`), the loaded map, the camera (`0x637241`), the trapezoid (`0x637366`), the world pass
      (`0x637410`, a table of its own: the fog, the mouse ray, the terrain, the objects, the ground effects, the birds,
      the characters, the floor items, the fish, the helpers, the tail and the fog off), the picking (`0x637641`), the
      map banner and the 2D pass (`0x637646`, a table of its own over `GameInterface`, `0x63764b..0x6376e1` call by
      call). `PrepareFrame`'s hold stays outside the table: it decides whether the frame is drawn and presented.
- [x] `DrawTheWorldPass` (295 lines), `DrawTheInterface` (319) and `DrawTheTail` (157) split into stages; what one stage
      leaves for the next (the frames, the trapezoid, the pass, an intermediate draw's chosen ones) is in `GameFrame`.
- [x] The table tests for the draw, the world pass and the 2D pass; the goldens and the draw's GL tests.

### AR5.3 (design): the login, the selection and the loading scenes as scripts

**Branch** `refactor/ar5.3-front-scripts`, on AR5.2. **Files:** `Scenes/LoginScene.{h,cpp}`,
`Scenes/CharacterSelectScene.{h,cpp}`, `Scenes/FrameScript.h` (`OnTheScene`); tests `test_front_frame_script.cpp`,
`test_frame_script.cpp` and `tests/support/FrameStageRows.h` (the row helpers the game's table test had). The stages
stay in the scenes' own files, as private members over a frame (`LoginScene::StepFrame`, `DrawFrame`, `EnterFrame`):
unlike the game, whose state is in `GameFrame`, they read the scene's private state, which only that file uses, so
`LoginFrame.h`, `LoginStages.cpp`, `SelectionFrame.h` and `SelectionStages.cpp` are not created.

- [x] The login (`0x6349a0` on entering, its step `0x634c60`, its draw `0x6350b0`) and the selection (`0x6342c0` and
      its draw `0x634680`) as tables, with the research's tables (06, "El login, el dibujo", "La selección de
      personaje"): each scene's frame (the new UI `0x63778c`, the scene, the cloth's wind `0x637cec`), the scene's own
      rows, the world step, the draw and its 3D pass. Two orders follow the original now: the login's entry places the
      models (`0x634a36`) before the 120 empty messages (`0x634b45`), and both draws place the camera (`0x635101`,
      `0x6346ca`) before the backgrounds; each pair is independent.
- [x] `LoginScene::DrawTheModels` (174), `Render` (133), `StepTheWorld` (94), `Enter` (74); `CharacterSelectScene`'s
      `DrawTheWorldAndTheCharacters` (148), `DrawTheCharacters` (136), `StepTheScene` (122), `Render` (103),
      `StepCharacters` (95) split into stages; the longest new function is 49 lines.
- [x] The loading scenes keep their size (171 and 131 lines): their `Step` and `Render` are one stage each, and a table
      would make them longer.

### AR5.4 (design): the frame around every scene

**Branch** `refactor/ar5.4-scene-hooks`, on AR5.3. **Files:** `Scenes/SceneManager.{h,cpp}`, a new
`Scenes/ISceneFrameHooks.h`, `App/GameClient.{h,cpp}`, the tests that build a `SceneManager`.

- [x] The seven `std::function` (`pollNetwork`, `takeSceneOrder`, `beforeSceneFrame`, `afterSceneFrame`,
      `afterSceneStep`, `beforeSceneDraw`, `afterSceneDraw`) become one interface with the same seven calls and their
      addresses (`0x4e1d50`, `0x63945d`, `0x637cf3`, `0x6381bb..0x63835a`, `0x638586..0x6385da`); `GameClient`
      implements it, as its private hooks already do; the tests get one fake in `tests/support`.

Done as planned: `Scenes/ISceneFrameHooks.h`, which `SceneManager` takes by reference where `pollNetwork` was;
`GameClient` inherits it privately, so its public calls do not change; `tests/support/FakeSceneFrameHooks.h` runs a
function per call when the test gives one, and otherwise does what an empty `std::function` did (nothing, success, no
order). The 16 `SceneManager` of the tests take it. The factory stays a `std::function`: it builds a scene and runs
nowhere around the frame.

### AR5.5 (design): `main` by phases

**Branch** `refactor/ar5.5-main-phases`, on AR5.4. **Files:** `App/Startup.{h,cpp}` (`ReadStartup`,
`ReadServerStartup`, `ParseArguments`), `App/SceneStartup.{h,cpp}` (`ReadSceneStartup`, `FontFactory`),
`App/ExitCode.{h,cpp}`, `App/LogOutputs.{h,cpp}`; the executable's own files in a new `src/app/Main/` (the window,
the window loop, the text input follower, the audio device), excluded from `ClientLib` and added to `Main` in
`Client/CMakeLists.txt`; tests in `tests/app/`.

- [x] What thin-main Task 5 lists: each phase of `WinMain` one call in `main()`, with its address; every file in
      `app/App` with a test; `main.cpp` only `main()`, about 80 lines.
- [ ] CI's run of `Main` with the data folder (300 frames) stays green.

Done with these shapes: `main.cpp` is 106 lines and `main()` 57. `App/Startup` takes the executable's folder and the
environment as parameters, and `App/SceneStartup` the system font search, so both are tested without SDL;
`PrintTheEarlyExit` and `LogPathOf` are there too. `App/ExitCode` takes the message box as a function. `App/LogOutputs`
owns the file, the tee and the `Log`, and lends the path to the crash handler. `src/app/Main/` holds `GameWindow`
(SDL, its log and the window, owned in the order they close), the window loop, the text input follower, the audio
device, the host's devices, the platform's font search and the two runs (the game and the test scene). Thin-main's
"no function in `app/` over 60 lines" also split `Config.cpp`'s `Store`, `ParseConfig` and `Resolve` and took two
steps out of `GameClient`'s constructor (`AttachTheAudio`, `KeepTheTables`), with the same checks in the same order.

**AR5 is done when** the five goldens are identical, each scene's step and draw are tables with their test,
`SceneManager` has no `std::function` hook (only its factory), and `main.cpp` holds only `main()`.

## AR6: deduplication and tests

### AR6.1 (design): one port per original function

**Branch** `refactor/ar6.1-one-port`. **Files:** a script `Client/tools/architecture/find_double_ports.py` (with its
`unittest`) that lists the original's entry addresses defined by more than one MuRet function; the copies it confirms.

- [x] Run the script and read each of its 73 addresses: a thin wrapper that calls the shared function is not a copy;
      a second body that redoes the work is. Write the table into the PR. (The script found 81 on the branch's base;
      72 are left, all wrappers, parts of one function, call sites or deliberate variants.)
- [x] For each real copy, a test runs both on the same inputs (the item glow plan's way, #428); equal results, one
      goes. A difference stops that row: it becomes a `fix(client)` PR of its own. (Bodies equal token for token went
      without a test; the cloth's matrices, the warehouse's atoi and the item clock's ftol ran against the shared port
      on millions of inputs with no difference.)
- [x] The clones the original itself has, factored where behavior does not change: `Skill55cbc0` and `Skill55faa0`,
      Kalima's particle kernels, the selection and the trials, the two blocks of `Cloth.cpp`. (The kernels share the
      particle's move, light scale and countdown; each kernel's own step stays, as its constants and order differ.)

### AR6.2 (test): the shared test support

**Branch** `refactor/ar6.2-test-support`, on AR6.1. **Files:** `tests/support/LetterMeasure.h`,
`tests/support/FakeModelLibraries.h` (the null and the triangle library), `tests/support/GameHudContexts.h`; the
test files that copied them.

- [x] Each copy is replaced by the shared one only where it is identical; a copy that differs keeps its own name and
      says why in one line. Done: 30 files take `LetterMeasure` from the support header, 8 take `NoModels` or
      `TriangleModels` and 17 builders start from `HudContextOf`. The 10 measures that differ became
      `SettableLetterMeasure`, `TwoPixelMeasure`, `ThreePixelMeasure` and `DrawerMeasure`; the libraries with
      materials or a floor, and the two HUD builders that read their own hero, stay in their files.
- [x] The number of test executables and their results do not change. Done: the same binaries pass, and the goldens
      are unchanged.

### AR6.3 (design): `MapId` and the float constants

**Branch** `refactor/ar6.3-map-id`, on AR6.2.

- [x] The inventory of every map representation and the operation at each boundary (master plan, Epic AR6): the
      signed runtime map, the packet's byte, the banner's 16 bits, the folder numbers and the byte comparisons a type
      does not catch.
- [x] `enum class MapId : std::int32_t {}` with the same names; tests keep the original's literal values.
- [x] The float constants still named by their number take `Math/FloatConstants.h`'s names where type and initializer
      are token-identical; `named-values.tsv` matches by type (named-values plan, Task 9).

### AR6.4 (design): each module its state

**Branches** `refactor/ar6.4a-…` to `refactor/ar6.4k-…`, one per group of modules, on AR6.3.

- [x] The states every module reads (the UI's, the mouse's, the panels', the dialogs', the chat input's, the old
      windows', the HUD's, the mouse selectors, the chosen NPC and the sound requests) are read through `WorldState`.
- [x] So are the states whose types the Kernel defines, because several modules read them (Crywolf's globals, the
      NPC windows' grids, the pets' stats, the party, the trade, the duel, the personal shops, the guild directory, the
      characters' shared lists and the scenes' and the sound's globals); their types leave `WorldRuntime.h`.
- [x] Per module, its functions take its own state (and the other modules' states they read) as parameters instead of
      `Kernel::WorldRuntime&`; the composition root (`Session` and `App`) hands them over.
- [x] When no file includes `Kernel/WorldRuntime.h`, it is deleted (ADR 0029's amendment).
- [x] This is AR6's largest part: 1,160 uses in 220 source files. Its PRs go by layer 9's order (Particles and Player
      first, Hud last), so each one leaves `main` complete.

The groups, fixed when AR6.4 started (files that name `WorldRuntime` today in parentheses):

| Group | Modules | What moves |
| --- | --- | --- |
| AR6.4a | Kernel | the plain fields (`map`, `hero`, `heroSlot`, `heroCellLayer`, `ownRecordDepth`, `skillDepths` and the cursor's item, as `Kernel::CursorItem`) go to `GameContext`, read through `WorldState`; a context built from the world captures the map as `Maps::MapId map` |
| AR6.4b | all | the shared states: `world.GameUi()`, `Mouse()`, `Panels()`, `Dialogs()`, `DialogBox()`, `ChatInput()`, `OldWindows()`, `Hud()`, `SelectedTargets()`, `ChosenNpc()` and `world.RequestSound()`, `StopSound()`, `SetSoundVolume()` |
| AR6.4c | all | the Kernel's states: `world.Crywolf()`, `NpcGrids()`, `PetStats()`, `Party()`, `Trade()`, `Duel()`, `PersonalShop()`, `GuildDirectory()`, `CastleFlags()` and the rest of `WorldRuntime`'s own fields; `CrywolfGlobals`, `HudState`, `PetStats`, `NamedBone` and `QueuedHealthBar` get their own headers |
| AR6.4d | Player (4), Party (3), PetTrainer (3), Movement (3), MapScripts (3), Fauna (2), Assets (2), Hero, Maps, Tables, Warehouse, WorldObjects | the leaves |
| AR6.4e | Chat (9), Guild (8), Social (6), PersonalShop (5), Messenger (5) | the social modules |
| AR6.4f | Items (11), Pets (11), Quests (7), Npc (6), ChaosMix (5) | the items and the NPC windows |
| AR6.4g | Skills (18), Effects (9), Combat (6) | the attacks |
| AR6.4h | Actors (30), Monsters (18) | the characters |
| AR6.4i | Events (17), CastleSiege (24) | the events |
| AR6.4j | Hud (18), Tooltips (12), Ui (7), FrontEnd (6) | the drawing |
| AR6.4k | Session (17), Scenes (22), App, Kernel (11) | `GameContext` owns the states; `WorldRuntime.h` is deleted |

- [x] AR6.4a: the kernel's plain fields.
- [x] AR6.4b: the shared states, through the world.
- [x] AR6.4c: the Kernel's states, through the world.
- [x] AR6.4d: the leaves. Movement's contexts carry its `GameMovementState` (and the floor item a walk picks up), and
      the hero's arrival takes it from them; the pet trainer takes the inventory's state and the castle's taxes, the
      warehouse keypad the NPC windows' state, and the fauna asks the world for its sounds. A caller in a later group
      passes `world.Runtime().<state>` until its own group. The wait's thresholds move next to the counter they
      compare (`Movement::WaitDrawThreshold`, `Movement::WorldLoadingWait`).
- [x] AR6.4e: the social modules. The chat's, the guild's and the messenger's contexts carry the chat state (and the
      guild's its `GuildState` and the battle scores); the guild windows' owner, the chat bubbles, the messages and the
      personal shop's steps take theirs as parameters. The castle's hooks answer the panels' dialog through
      `Session::AnswerThePanelDialog`, which hands `Guild::AnswerThePanelDialog` the world's guild. The appliers that
      take the whole bag (`WorldEntryResources`) still reach their states through it until AR6.4k.
- [x] AR6.4f: the items and the NPC windows. `InventoryMoveContext` carries the inventory's `ItemsState`; the quest
      window, the chaos box, the jewel mix and its bundle list, the NPC windows' steps and drawings and the pet window
      take their states as parameters, and the quest, pet and NPC panels get theirs when they are built (the NPC ones
      as `Npc::NpcWindowStates`). The short 22 and 23 and the quests' 9F reach the inventory's and the quests' states
      through new routed parts. Two reads wait for their groups: the UI item's set selection (the actors' render
      state, AR6.4j) and the hero's stop context (AR6.4h).
- [x] AR6.4g: the attacks. `HeroSkillContext` carries the hero's walk, the inventory, the guild and MonsterSkill.bmd
      (and the hero's arrival the inventory and the guild for it); `ActorCombatContext` carries MonsterSkill.bmd. The
      attackable checks (`IsAttackable`, `IsAttackableActor`, `ChosenKeyOf`) take the guild, the attack step its
      `AttackStates` (the skills' threshold and the guild), which the session's step hooks hand over, and the death
      reply the events' state, through a new routed part. The skill reach reads only Skill.bmd and the entry's access,
      so the attack step's 0x4c loop no longer builds a partial skill context.
- [x] AR6.4h: the characters. `ActorStopContext` carries the world, which answers the Fenrir latch, the sounds and the
      models' sound tables, and `ActorMotionContext` only Fenrir's speed, which the world now hands out
      (`WorldState::MovementSpeed`). The castle objects' step and the characters' drawing take the siege flags, the NPC
      chatter the chat state, and the step hooks refresh the siege panel from the world they are given; the login actor
      is built from the world. Two reads wait for the bag (AR6.4k): the emotes an action reply adds and the NPC names
      the monster creation reads.
- [x] AR6.4i: the events and the castle. `CastleReceiveContext` carries the castle's `CastleSiegeState` and the chat
      state, and the castle panels get both when they are built (`CastleSiege::CastleStates`); the siege's steps,
      drawings, clock and panel refresh take the castle's state as a parameter. `EventPacketContext` carries the
      events', the chat's and the chaos box's states and the tables, `ObjectCollapseContext` the world and the events'
      state, and the event NPC panels get the events' state and the tables when they are built. The guild hands the
      castle's owners of the panels' dialog to the castle with its `CastleData`; its own cancels only see the guild's.
- [x] AR6.4j: the drawing. The HUD's steps and drawings take the other modules' states as one `Hud::ModuleStates`
      (the chat, the chaos box, the inventory, the castle, the guild, the NPC windows, the events, the confirmation
      box, the quests, the pet window, the walk and the tables), which `Session::HudModuleStatesOf` builds from the
      world and `HudPanels` gets when it is built; the hover, the friends window and the old windows' hooks take the
      chat state, the slides and the options the chat state, the move window the tables and the commands window the
      guild. `GameHudContext` carries the tables, the castle's taxes and the inventory's state for the tooltips (without
      one, the tooltip that reads it stops). The panels' owners and the actors' item render state, which every drawing
      of an item reads, go through the world (`WorldState::PanelTable`, `WorldState::ItemRender`); the selection's world
      takes the objects' and the events' states, the selection state the guild's and the selection's inventory reset
      the chaos box's.
- [x] AR6.4k: the session. `Kernel::GameContext` owns the modules' states (`Session::RuntimeStates`, out of
      `Session/HeldModules.cpp` into `Session/RuntimeStates.h`) and `WorldState::States` hands them whole to the
      composition root and the tests; `WorldRuntime` and `RuntimeModules` are deleted with `Kernel/WorldRuntime.h`. The
      bag's appliers read their states through `Kernel::ChatOf`, `ItemsOf`, `MovementOf`, `NpcWindowsOf`, `ChaosMixOf`,
      `CastleSiegeOf`, `QuestOf` and `TablesOf`, which Session defines; the hero's walk carries the inventory's
      `ItemsState`, and the tests reset the states with `Tests::ResetStates`.

**AR6 is done when** every real double port is one, the copied test helpers are shared, `MapId` is opaque and
`WorldRuntime.h` is gone (if Decision 2 keeps it in).

## AR7: wrap-up

### AR7.1 (design): the strict checks

**Branch** `refactor/ar7.1-strict-checks`.

- [x] `check_layers.py` without `--baseline`: the empty `layers-baseline.tsv` is deleted, and so is the option, with
      its tests. `--clean-root` goes with it, since every violation now fails; the four unused `may_use` entries
      (ChaosMix, PetTrainer and Tooltips to CastleSiege, Guild to Events) are dropped.
- [x] `check_named_values.py` without a baseline for the `home-only` spaces: each remaining row is fixed or its space
      stops being `home-only` with a reason in `named-values.tsv`. No row was left; a baseline row of a `home-only`
      space is now invalid and `--write-baseline` never writes one.
- [x] A function-size ratchet (Decision 4): `Client/tools/architecture/check_function_size.py`, with today's functions
      over 60 lines as a baseline that may only shrink, the transcribed `switch`es as listed exceptions; in CI next to
      the layers check. 330 functions in `function-size-baseline.tsv`, 43 switches and the opcode table in
      `function-size-exceptions.tsv`; `--shrink-baseline` writes the smaller sizes and never adds a row, and `move.py`
      keeps both files' paths. A comments PR may lower or drop rows, since shorter comments shorten functions
      (`check_comments_only.py`). The 60 lines are the C++ Core Guidelines' screen (F.3).
- [x] `Client/README.md` with the module map; ADR 0023 becomes accepted.

### AR7.2 (comments): the last comments

**Branches** `docs/ar7.2-comments`, on AR7.1, and `refactor/ar7.2-comment-check` on it. A `docs(AR7.2): …` title lets
only comments change (`check_comments_only.py`), so the check and its CI step go in the second PR.

- [x] Every comment no move touched, tests included, in English and on one line where it can be (CODING_RULES §9):
      184 files, every cited address kept. A research title with a comma or a colon goes in « » or quotes
      (`04 § «Castle Siege, la batalla»`).
- [x] A CI step that rejects a `Client/` comment with Spanish characters (`ñ`, accented vowels, `ü`, `¿`, `¡`),
      except inside a cited research title (Decision 3): `Client/tools/architecture/check_comment_language.py`, on
      `Client/src` and `Client/tests`. A title is the text in « » or quotes, or after `§` up to the next comma,
      semicolon, colon, period or parenthesis, and it may wrap onto the next `//` line.

**AR7 is done when** the layer and named-value checks run without a baseline, the size ratchet runs in CI, no comment
is in Spanish, and ADR 0023 is accepted.

## Order

```text
AR5.1 ─► AR5.2 ─► AR5.3 ─► AR5.4 ─► AR5.5 ─► AR6.1 ─► AR6.2 ─► AR6.3 ─► AR6.4a … AR6.4k ─► AR7.1 ─► AR7.2
```

AR6.2 and AR7.2 touch only tests and comments and can run beside another milestone if a stack waits for review.

## Decisions

1. **The script's form.** Recommended: the stage tables above. Alternative: plain functions with one call per line and
   the order checked only by the golden.
2. **`WorldRuntime` in AR6.** ADR 0029's amendment (Emanuel's tap of 2026-11-28, "Session guarda los estados") put the
   state parameters in AR6. Measured today it is the largest part of the three epics, larger than the master plan's
   estimate for all of AR6 (~15k lines). Recommended: keep it, as AR6.4, last and in groups. Alternative: AR6 without
   it, and `WorldRuntime` stays as the kernel's view of the states.
3. **Spanish characters in comments.** 712 comment lines cite a research section by its Spanish title (`06 § El paso
   del juego`, `«La entrada al mundo»`). Recommended: the check ignores the text inside `«…»` and after `§` up to the
   next punctuation. Alternative: cite sections by their ASCII anchor.
4. **The size check.** Recommended: the Python ratchet, which works on the same parse as the other architecture
   checks and needs no build. Alternative: clang-tidy's `readability-function-size` (it needs the compile database
   and reports whole files, not changes).
5. **How a module reaches the states it reads (AR6.4).** Recommended: the states every module reads go through
   `WorldState` accessors and each module's own state is a parameter. Alternatives: every state as a parameter (mouse
   and UI alone are 540 uses, so most signatures grow by several references), or every state as a `WorldState`
   accessor (two mechanical PRs, but any module still reaches any state). A state whose type the Kernel defines is
   shared: the Kernel holds it because several modules read it.

## Self-review

- **Coverage of the master plan:** AR5's four bullets (game scene, `SceneManager`, `main.cpp`, the order test) are
  AR5.1 to AR5.5; AR6's five bullets (double ports, clones, test support, `MapId`, float constants) are AR6.1 to AR6.3,
  and ADR 0029's state parameters are AR6.4; AR7's five bullets are AR7.1 and AR7.2.
- **Numbers that are counts:** the table under "Where `main` stands", from scripts run on 904748f3. The function counts
  come from a brace parser of Allman-style bodies (the same one the size ratchet will use), so a lambda inside a
  function counts with it.
- **Numbers that are estimates:** the "about 80 lines" of `main()`, and the split of AR6.4 into groups, which is fixed
  when AR6.4 starts.
