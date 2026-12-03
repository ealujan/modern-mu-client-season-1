# The refactor's recorded debt: long functions and repeated values

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** empty the two baselines AR7 left, module by module: the 330 functions over 60 lines in
`function-size-baseline.tsv` and the 430 rows of `named-values-baseline.tsv`. At the end both files and their options
are gone, as `layers-baseline.tsv` went in AR7.1.

**Architecture:** each task takes one group of modules. Its first step deletes the group's rows, so the check fails on
exactly that group (red). The task then cuts the functions or gives the values their homes until the check passes
without those rows (green). The five characterization goldens prove that behavior stayed the same. Long functions are
cut along the original's own blocks, with a fixed recipe for each shape. A repeated value gets one home, and a role
takes its value from the home's name. A space that mixes numberings is matched by a type, not by a name suffix.

**Tech Stack:** C++20, CMake, GoogleTest, Python 3 (`unittest`), clang-format 18, clang-tidy 18 (include cleaner), the
behavior golden (`Client/tests/characterization`).

**Spec:** [`2026-11-20-client-architecture-design.md`](../specs/2026-11-20-client-architecture-design.md), "Repetition"
and "Non-negotiable: fidelity". This plan continues AR7.1 of
[`2026-12-03-ar5-ar7-closing-the-refactor.md`](2026-12-03-ar5-ar7-closing-the-refactor.md) and Tasks 8 and 9 of
[`2026-11-23-named-values.md`](2026-11-23-named-values.md). Task debt.6 is Task 9 of
[`2026-11-23-item-vocabulary.md`](2026-11-23-item-vocabulary.md) (Decision 2).

## Global Constraints

- **Same behavior.** Every PR leaves the five characterization goldens identical byte for byte. Every test stays green
  on Linux and Windows, in Debug and in `math-release`. A fidelity bug found on the way is listed in the PR and fixed in
  its own `fix(client)` PR, never inside the cut (Emanuel, 2026-11-30).
- **The order is the contract.** No `rand()` draw moves. No read of a global moves before or after another write. An
  extracted function runs at the exact place where its block ran.
- **Types do not change.** A float stays a float and an `int` stays an `int`. A parameter keeps the declared type its
  variable had, and a constant keeps its declared type when it takes a home's name. This is what keeps x87 and
  `math-release` identical.
- **No moves.** A cut function stays in its file, in the anonymous namespace. It may go to a new file of the same
  module when the file gains a group that reads as one thing, such as `ParticleKernelTable.cpp`. A new file gets its
  row in `Client/docs/research/coverage/module-map.tsv` and is reviewed as new code: it gets a test if it had none.
  Nothing is renamed or deleted and recreated (`check_pure_move.py`).
- **Comments.** English, CODING_RULES §9. Each extracted function cites the address range of the block it carries
  (`0x5457a5..0x545982`). No other comment is added unless it is strictly necessary.
- **Three PRs, not one per task** (Emanuel, 2026-12-03). Each task is a commit, or a few, inside its PR:
  - PR A, debt.1 and debt.2: `refactor(debt.1-2): cut the long functions of Particles, Joints and Effects`, on
    `refactor/debt.1-particles-joints`.
  - PR B, debt.3 to debt.6: `refactor(debt.3-6): one home for every named value; no named-value baseline`, on
    `refactor/debt.3-named-values`.
  - PR C, debt.7 to debt.13: `refactor(debt.7-13): cut the other long functions; no size baseline`, on
    `refactor/debt.7-function-sizes`.

  Each branch starts from `main`, not stacked. Nothing merges to `main` without Emanuel.
- **Checks before each push:**
  - the stub build and `ctest`;
  - the include cleaner on every changed file, and clang-format 18 on the whole tree;
  - `check_layers.py`, `check_named_values.py`, `check_function_size.py`, `check_rounded_math.py` and
    `check_comment_language.py`;
  - `dispatcher_cases.py check`;
  - `test_characterization` with the data folder.

## Review Focus

- **x87 and float types.** A helper that returns a `float` where the original kept the value on the FPU stack can make
  `math-release` drift. So can a `float` that turns into `double`, or a sum split into two statements. Expected: every
  intermediate keeps its type and its statement. The goldens and `math-release` run in each task's last step.
- **The order of `rand()`.** A cut can reorder draws, or put two draws in the arguments of one call, where the order of
  evaluation is unspecified. Expected: one draw per statement, in the original's order. Each task's review lists every
  draw its cut functions make.
- **Control flow that leaves a block.** A `continue`, `break` or `return` inside an extracted block must reach the
  caller. Expected: the helper returns an outcome and the caller acts on it. A missed early return would run the rest
  of the loop body. Each kernel table gets a test that one (type, subtype) reaches one entry (debt.1, debt.2).
- **Lambdas that write what they capture.** A lambda that becomes a named function gets every local it wrote as a
  reference parameter. Expected: the same writes, seen by the same later reads.
- **Same number, another meaning.** Text line 1002 is `CloseHelpText` in five modules and `JewelCancelText` in `Hud`.
  `0x1c15` is both an item code and an item model. Expected: the home names what the line or the id is. A site that
  uses the value in another role keeps its local name and takes the home's name as its value. Each named-value task's
  first test pins the home's values.

## Where `main` stands (c734f8fc)

**Long functions.** `function-size-baseline.tsv` holds 330 functions with 29,914 lines in all, of which 10,114 are over
the limit. 78 functions are over 100 lines, 7 over 200 and 1 over 400. `function-size-exceptions.tsv` holds 44
transcribed switches and tables.

| Task | Modules | Functions | Lines over 60 | Over 100 | Longest |
| --- | --- | --- | --- | --- | --- |
| debt.1 | Particles, Joints | 32 | 1,553 | 8 | `Particles::CreateImpl` 430, `StepParticlesImpl` 372, `CreateCase` 249, `StepJointsChecked` 211 |
| debt.2 | Effects | 40 | 1,387 | 9 | `StepGameModelEffect` 280, `BeginTheCase` 193, `StepBlastModelEffect` 174, `DrawPlainModelEffect` 161 |
| debt.7 | Ui | 32 | 1,181 | 10 | `PanelRegistry::Open` 226, `CreateTheOldWindow` 200, `MakeTheLetterKind` 157 |
| debt.8 | Hud | 30 | 1,160 | 13 | `StepTheKeysAndButtons` 208, `HoverTheGridItem` 153, `DrawTheHud` 143 |
| debt.9 | Actors, Monsters | 48 | 1,474 | 12 | `StepKalima` 171, `ApplyEffectFlags` 168, `StepTheEffects` 158 |
| debt.10 | Skills, Chat, Items, Tooltips | 48 | 1,468 | 15 | `UseTheHeroSkill` 139, `DrawThePetTooltip` 139, `SetAngles` 138 |
| debt.11 | Pets, WorldObjects, Npc, Guild, Events, Quests, Messenger, CastleSiege, PersonalShop, ChaosMix, Warehouse, PetTrainer, Party, Social | 54 | 1,211 | 7 | `DrawGameWorldObjects` 181, `DrawTheStats` 169, `ApplyRoomPacket` 132 |
| debt.12 | `editor/Project`, `engine/{Crt,Input,Models,Platform,Render}`, `game/{Assets,Combat,Fauna,FrontEnd,Hero,MapScripts,Movement,Scenes,Session,Tables,Terrain}` | 46 | 680 | 4 | `LoadGameData` 119, `ProcessInput` 108, `Cloth::BuildTheGrid` 106 |

**Repeated values.** `named-values-baseline.tsv` holds 430 rows, all in `watch` spaces, which do not fail.

| Task | Space | Rows | Values | What the rows are |
| --- | --- | --- | --- | --- |
| debt.3 | `text` | 231 | 97 | 34 values repeat inside one module (`Tooltips` 21, `Ui` 6, `Events` 3…) and 63 across modules (1002 in 7 places) |
| debt.4 | `skill`, `model`, `texture`, `sound` | 69 | 34 | skills by role (`FirstSiegeSkill`, `DarkLordSkill` twice); `FirstAnimatedModel`/`LastAnimatedModel` in two `Effects` files; 24 texture slots in `FrontEnd` |
| debt.5 | `player-action`, `character-class` | 70 | 23 | three numberings under one suffix: the player's actions, a model's own actions (`ModelBody`'s `OpeningAction`, `HelperTable`'s Fenrir) and other "actions" (`LetterWindows`' `NextAction`); the two class rows are the actor's kind byte at `+0x88`, not a class |
| debt.6 | `item-code`, `item-model` | 60 | 18 | item codes and item models, such as `0x1c15` (Rena, and the Horn of Dinorant's model) |

## The cutting recipe

Each long function has one of four shapes, and each shape has one cut. A task applies these to its rows.

1. **A kernel chain.** This is MuRet's own dispatch over a type, a chain of `if (IsX(type, subtype)) { X(...);
   continue; }`, as in `CreateImpl`, `StepParticlesImpl` and `StepGameModelEffect`.
   - The parameters the kernels share go into one context struct, such as `ParticleStepContext`.
   - Each kernel gets a wrapper with one signature, `Core::Expected<void, ParticleError>(Particle&, const
     ParticleStepContext&)`.
   - The chain becomes a `constexpr` table of `{matches, run}` entries in the chain's order, and a short loop walks it.
   - The table's test checks every type and subtype `0..255`: at most one entry matches each, or the pairs that match
     two are listed in the test with the entry that wins.
2. **The original's switch with case bodies.** Each body of more than a few lines becomes a function named after what
   the case does, citing its address range. The switch keeps one call per case. If it is still over 60 lines, it goes
   to `function-size-exceptions.tsv` with the address of the original's switch.
3. **A straight sequence,** such as drawing a window or a tooltip. It is cut at the original's own blocks (the address
   ranges its comments already cite), and each block becomes a function named after what it draws or steps.
4. **A loop body that leaves early.** The body becomes a function that returns `enum class Next : std::uint8_t {
   Continue, Break }` (or `Core::Expected<Next, E>` when the body can fail). The loop keeps the `continue` and the
   `break`.

The same rules hold in every shape:
- A lambda over 10 lines becomes a named function.
- More than five parameters become a struct in the anonymous namespace.
- A function under 60 lines is only cut where it is cut for a shape above.
- No function is cut below what reads as one step of the original.

## Named-value moves

- **One home per meaning.** A value that two files of one module print goes in `<Module>/<Module>Texts.h`. A value
  that several modules print goes in the space's home. For texts, that home is `Tables/TextIndex.h`, namespace
  `Client::Tables::Texts`, type `std::size_t` (the type `TextTable::Text` takes).
- **A role takes the home's name.** For example, `constexpr std::size_t JewelCancelText = Tables::Texts::Close;`. The
  check counts only literal initializers, so a role costs no row, and its declared type stays as it was.
- **Names say what the line or the id is.** A text's home name is what the line says in `Data/Local/Text.bmd`
  (`mutools get Client/assets/Data/Local/Text.bmd /texts/1002`), not where it is printed.
- **A space that mixes numberings is matched by type** (Decision 3). Its home declares an alias with the same
  underlying type the constants have today. The constants of that numbering are declared with the alias. The other
  numberings leave the space without being renamed.
- **A cleared space turns `single-definition`** in `named-values.tsv`, so a new repeated literal fails CI.

---

### debt.1 (design): Particles and Joints

**Branch** `refactor/debt.1-particles-joints`. **Files:**
- Modify: `game/Particles/Particles.cpp` and the kernel files `EffectParticleKernels.cpp`, `KalimaParticleKernels.cpp`,
  `MissileFireParticleKernels.cpp`, `NoriaParticleKernels.cpp` (13 rows); `game/Joints/FaunaJointCreation.cpp`,
  `StormJoints.cpp`, `WanderingJoints.cpp`, `InfernoJoints.cpp`, `AuraJoints.cpp`, `SpiralJoints.cpp`,
  `SpiritJoints.cpp`, `BeamJoints.cpp`, `HelixJoints.cpp`, `LightningJoints.cpp` (19 rows); the two baseline files.
- Create, if the chains become tables: `game/Particles/ParticleKernelTable.{h,cpp}` and its module-map row.
- Test: `Client/tests/world/test_particle_kernel_table.cpp`; the joints' table test in
  `Client/tests/world/test_fauna_joint_creation.cpp` if `CreateCase` becomes a table.

**Interfaces:** produces `ParticleCreateContext` and `ParticleStepContext` (the parameters of today's `CreateImpl` and
`StepParticlesImpl`, by reference and in that order), and `ParticleKernels()`, which returns `std::span<const
ParticleKernel>`. `Particles`' public API does not change.

- [ ] **Step 1: Red.** Delete the 32 rows of `game/Particles/` and `game/Joints/` from `function-size-baseline.tsv`.
  Run `python3 -I Client/tools/architecture/check_function_size.py --src Client/src --baseline
  Client/tools/architecture/function-size-baseline.tsv --exceptions
  Client/tools/architecture/function-size-exceptions.tsv`. Expected: exit 1 and `32 grown or new`.
- [ ] **Step 2: The table test, failing.** `ParticleKernelTableTest.OneKernelPerTypeAndSubtype` asserts, for every type
  in the particles' range and every subtype `0..255`, that at most one entry of `ParticleKernels()` matches, except for
  the listed pairs. It fails to build until the table exists.
- [ ] **Step 3: Cut `CreateImpl` and `StepParticlesImpl`** with shape 1. `CreateImpl` becomes three parts: the free
  slot, the rejections (owner, terrain height, binding, in today's order), and the table. Then cut the other 30 rows
  with the shape each one has. `StepTheFire` and `SelectBranch` stay in the exceptions.
- [ ] **Step 4: Green.** Run the check again. Expected: exit 0 and `0 grown or new`. Run `ctest --preset
  linux-x64-debug -R 'Particle|Joint'`, then the whole suite and `test_characterization`. Expected: all pass, and the
  goldens are unchanged.
- [ ] **Step 5: Commit** `refactor(debt.1): cut the long functions of Particles and Joints`. PR A's body lists each
  cut, with its shape and the address ranges.

### debt.2 (design): Effects

**Branch** `refactor/debt.2-effects`. **Files:**
- Modify: the 40 rows of `game/Effects/`. These are `GameModelEffects.cpp` (8), `BlastModelEffects.cpp` (6),
  `ArrowEffects.cpp` (6), `WizardModelEffects.cpp` (6), `GameModelEffectDrawing.cpp` (3), `HighModelEffects.cpp` (3),
  `ModelEffects.cpp` (2), and one each in `CastleWeaponBodies.cpp`, `CharacterEffectSteps.cpp`,
  `KundunFallEffects.cpp`, `ModelEffectDrawing.cpp`, `SiegeStoneStep.cpp` and `WizardEffects.cpp`.
- Test: the table test next to the existing effect tests, if `StepGameModelEffect` or `StepBlastModelEffect` becomes a
  table.

- [ ] **Step 1: Red.** Delete the 40 rows. Expected: `40 grown or new`.
- [ ] **Step 2: Cut.** `StepGameModelEffect` and `StepBlastModelEffect` take shape 1, and `BeginTheCase` takes shape 2.
  `WizardEffectServicesOf` (139) is a lambda bag and takes the lambda rule. The arrows (`BeginTheArrow`,
  `HitWithTheMarkedArrow`…) take shape 3, at the blocks of the arrow cases that their comments already cite.
- [ ] **Step 3: Green.** Expected: `0 grown or new`, `ctest -R 'Effect|Arrow'`, the suite and the goldens.
- [ ] **Step 4: Commit** `refactor(debt.2): cut the long functions of Effects`.

### debt.3 (design): the texts

**Branch** `refactor/debt.3-texts`. **Files:**
- Create: `game/Tables/TextIndex.h` and its module-map row.
- Create: one `<Module>/<Module>Texts.h` per module that repeats a line inside itself (`Tooltips`, `Ui`, `Events`…).
- Modify: the files of the 231 `text` rows; `named-values.tsv` (`text` turns `single-definition`);
  `named-values-baseline.tsv`.
- Test: `Client/tests/data/test_text_index.cpp`.

**Interfaces:** produces `Client::Tables::Texts::<Name>` as `inline constexpr std::size_t`, one per line that several
modules print (63 lines). Debt.4 to debt.6 use the same form for their homes.

- [ ] **Step 1: Red.** In `named-values.tsv`, set `text` to `single-definition`. Delete the 231 `text` rows. Run
  `check_named_values.py` as in CI. Expected: exit 1 and `231 new`.
- [ ] **Step 2: The home's test.** `TextIndexTest.TheSharedLinesSayWhatTheBmdSays` reads
  `Client/assets/Data/Local/Text.bmd` through `Tables::TextTable` and checks that a sample of the home's names reaches
  the expected line. The sample is `Texts::Close` (1002) and the three most repeated lines after it, with their text
  copied from `mutools get`. It skips when the data folder is missing, as the goldens do.
- [ ] **Step 3: The homes.** Read each repeated line in `Text.bmd` and name it after what it says. A role keeps its
  local name, as in "Named-value moves". A constant named `…Text` that is not a `Text.bmd` line is renamed for what it
  is.
- [ ] **Step 4: Green.** Expected: `0 new`, `TextIndexTest`, the suite and the goldens. With `-Wconversion` on Linux and
  `/W4 /WX` on Windows, every comparison keeps the declared type it had.
- [ ] **Step 5: Commit** `refactor(debt.3): give each repeated text line one home`.

### debt.4 (design): skills, models, textures and sounds

**Branch** `refactor/debt.4-ids`. **Files:**
- Modify: `Tables/SkillId.h` and `Assets/ModelIds.h`, the homes of skills and models.
- Create: `game/Assets/TextureSlots.h`, with the shared slots as `inline constexpr Render::TextureSlot` (named-values
  plan Task 8).
- Modify: the files of the 69 rows, `named-values.tsv` and the baseline.
- Test: `Client/tests/data/test_named_ids.cpp`.

- [ ] **Step 1: Red.** Set the four spaces to `single-definition` and delete their 69 rows. Expected: `69 new`.
- [ ] **Step 2: The homes' test.** `NamedIdsTest.TheSharedValues` pins every new home name to its value. One example is
  `Assets::TextureSlots::Gates == Render::TextureSlot{0x69}`, which `GateTexturesStart` and `SpecialModelsFirstSlot`
  share.
- [ ] **Step 3: Give each value its home, by meaning.** A name the pattern caught that is not a skill, model, texture or
  sound (`MirroredSkill`, `FirstAttackSound` if it is an index offset) is renamed for what it is, so it leaves the
  space.
- [ ] **Step 4: Green.** Expected: `0 new`, the suite and the goldens.
- [ ] **Step 5: Commit** `refactor(debt.4): give skills, models, textures and sounds one home each`.

### debt.5 (design): player actions and the actor's kind, by type

**Branch** `refactor/debt.5-actions`. **Files:**
- Modify: `Tables/PlayerActions.h`, adding `using PlayerAction = std::uint8_t;`. Its constants are `std::uint8_t`
  today, so they only change spelling.
- Modify: the actor's kind byte (`+0x88`, today `byte88`). It gets `enum class ActorKind : std::uint8_t { Player = 1,
  Monster = 2 }` in `game/Actors` (or a named constant pair, if the field's type cannot change without moving
  `math-release`), and the field gets its name.
- Modify: `named-values.tsv`. `player-action` becomes `type=(?:Client::)?(?:Tables::)?PlayerAction;values=0..255`, and
  `character-class` becomes `type=(?:Client::)?(?:Kernel::)?CharacterClass`. Both are `single-definition`.
- Modify: the files of the 70 rows and the baseline.
- Test: `Client/tests/gamelogic/test_player_actions.cpp`.

- [ ] **Step 1: Red.** Switch both spaces as above and delete their 70 rows. Expected: no `player-action` finding,
  because nothing is declared `PlayerAction` yet. The red is the test of Step 2.
- [ ] **Step 2: The test.** `PlayerActionsTest.TheSharedActions` pins each shared action's value. Examples: the stand
  action `0x0`, `Shock` `0xc2`, the first emote `0xc5`, and `NoAction` `0xff` if it is the player's.
- [ ] **Step 3: Declare the player's actions.** A constant that is set on, or compared with, a character's action (the
  object's model is `PlayerSkeletonModel`) is declared `Tables::PlayerAction`. A value that repeats takes the home's
  name. A model's own actions (`ModelBody`, `HelperTable`, `KalimaParticleKernels`) and other "actions" stay as they
  are, outside the space.
- [ ] **Step 4: Green.** Expected: `0 new` with both spaces strict, the suite and the goldens.
- [ ] **Step 5: Commit** `refactor(debt.5): match player actions and classes by type`.

### debt.6 (design): items, and the end of the named-value baseline

**Branch** `refactor/debt.6-item-codes`. This is Task 9 of the item vocabulary plan, with its files, interfaces and
steps (`Tables/ItemCode.h`, `ItemGroup`, `Codes::`, `Models::`, the five `ItemCodeTest` tests), plus:

- [ ] **Step 1: Red.** Set `item-code` and `item-model` to `single-definition` and delete their 60 rows. Expected: `60
  new`.
- [ ] **Steps 2 to 4:** the item plan's Task 9, Steps 1 to 3.
- [ ] **Step 5: The end of the baseline.** `named-values-baseline.tsv` now has only its header. Delete it, together
  with the `--baseline` and `--write-baseline` options and their tests in `test_check_named_values.py`. Delete the
  `watch` policy too, since no space uses it any more. Update the CI step, `move.py`'s `NAMED_VALUES_BASELINE`, the
  `muret-move` skill, `CODING_RULES.md` §5 and rule 7, `AGENTS.md` and `Client/README.md`.
- [ ] **Step 6: Green.** Run `python3 -I -m unittest discover -s Client/tools/architecture -p 'test_*.py'`, then the
  check without a baseline. Expected: `0` findings, the suite and the goldens.
- [ ] **Step 7: Commit** `refactor(debt.6): one home for item codes and models; no named-value baseline`.

### debt.7 to debt.12 (design): the other function groups

These follow debt.1's steps for the groups in the table: Ui, Hud, Actors and Monsters, the four item and skill modules,
the 14 small game modules, and the rest. Each one:
- deletes its group's rows (red: `N grown or new`);
- cuts with the recipe;
- moves a transcribed switch that is still over 60 lines into the exceptions with its address (`PanelRegistry::Open`
  with its 26 cases is the likely one);
- ends with `0 grown or new`, the suite and the goldens.

Their steps are written in full when each one starts, as in the master plan, because a group's shapes are read from
its code. Their commits are `refactor(debt.N): cut the long functions of <modules>`, all in PR C.

### debt.13 (design): no size baseline

The last commits of PR C, after debt.12.

- [ ] Delete `function-size-baseline.tsv`, the `--baseline` and `--shrink-baseline` options, and their tests in
  `test_check_function_size.py`. The check reads only the exceptions.
- [ ] Delete `check_comments_only.py`'s `SIZE_BASELINE` branch and its test. Remove the baseline from `move.py`'s
  `FUNCTION_SIZES`, keeping the exceptions.
- [ ] Update the CI step, `CODING_RULES.md` §5, `AGENTS.md`, `Client/README.md` and the `muret-move` skill: a function
  over 60 lines fails unless it is a listed transcribed switch.
- [ ] Green: run `python3 -I -m unittest discover -s Client/tools/architecture -p 'test_*.py'` and the check. Expected:
  `0 grown or new`.
- [ ] Commit `refactor(debt.13): the size check runs without a baseline`, and open PR C.

## Order

```text
debt.1 ─► debt.2 ─► debt.3 ─► debt.4 ─► debt.5 ─► debt.6 ─► debt.7 … debt.12 ─► debt.13
```

The order is Emanuel's: Particles, Effects and the texts come first (2026-12-03). The other named-value tasks come next
because they are small and turn their spaces strict early. The rest of the function groups follow, from the largest.
No task depends on another's code, so two PRs can be open at once. Debt.13 waits for all of the function groups.
PR A opens after debt.2, PR B after debt.6 and PR C after debt.13.

## Decisions

1. **The end state for long functions.**
   - Recommended: all 330 are cut. Only transcribed switches and tables stay, as listed exceptions with their address,
     and the baseline is deleted (debt.13).
   - Alternative: only the 78 over 100 lines are cut. The baseline stays for the functions of 61 to 100 lines, and it
     still only shrinks.
2. **Items.**
   - Recommended: debt.6 runs the item plan's Task 9 now, with `Tables/ItemCode.h` in `game/Tables`, as that plan's
     decision 1 recommends.
   - Alternative: the 60 item rows wait for the item plan, and the named-value baseline stays until then with only
     those rows.
3. **Spaces that mix numberings.**
   - Recommended: match by a declared type, as the named-values plan's Task 9 planned for AR6. `PlayerAction` is an
     alias of the same `std::uint8_t`, and `CharacterClass` is the existing enum.
   - Alternative: keep the name match and rename every constant that is not a player action, such as a monster's
     `OpeningAction` or a letter window's `NextAction`.
4. **Branches.**
   - Recommended: one branch per task from `main`, not stacked. The tasks touch different modules, so each PR builds in
     CI on its own and can merge in any order. A conflict in a baseline file is a one-line merge of `main`, without a
     force push.
   - Alternative: one stack, like AR5 to AR7, where only the top builds.
   - Outcome (Emanuel, 2026-12-03): branches from `main`, but three combined PRs instead of one per task.

## Self-review

- **Coverage:**
  - The 330 functions are in debt.1, debt.2 and debt.7 to debt.12. Their counts add up to 330 and their excess to
    10,114.
  - The 430 rows are in debt.3 to debt.6: 231 + 69 + 70 + 60 = 430.
  - Both baselines end in debt.6 and debt.13.
- **Counts versus estimates:** the tables come from scripts run on `main` at c734f8fc over the two baseline files. The
  split of a value into "one module" or "across modules" counts a module as the first folder under `game/`. Which
  function takes which shape is an estimate, made from the 15 longest functions. Debt.7 to debt.12 confirm it when they
  start.
- **Not in this plan:** the VM-only fidelity cuts and the 60 FPS smoothing (option 2 of 2026-12-03). They wait for
  Emanuel's VM access and are planned after this one.
