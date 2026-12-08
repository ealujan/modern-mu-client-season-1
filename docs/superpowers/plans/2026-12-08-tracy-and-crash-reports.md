# Tracy and crash reports (P1 and P2 of the engine upgrade)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** see where a frame's time goes (Tracy, and the GPU time on OpenGL in `--stats`), and get every crash back
from a player's machine as a symbolicated minidump in BugSplat, without a password or an account in it.

**Architecture:** the profiler is a compile-time option: `MURET_PROFILER` adds a vcpkg feature with Tracy's client and
turns MuRet's own `MU_PROFILE_*` macros into Tracy's; off, they expand to nothing and nothing links Tracy. Crash
reports are a small port in `engine/Diagnostics` and a Crashpad adapter in a static library that only `main` and its
own tests link; Crashpad's handler process writes the minidump and uploads it to the URL in the config. The port of
the original's `MuError.dmp` handler goes (ADR 0032, Decision 5).

**Tech Stack:** C++20, CMake presets, vcpkg manifest features (Tracy 0.14.1, Crashpad 2026-07-02 at the pinned
baseline), GoogleTest death tests, OpenGL 3.3 timer queries, GitHub Actions, BugSplat's `symbol-upload`.

**Spec:** [engine upgrade design](../specs/2026-12-08-engine-upgrade-design.md), § Crash reports (C1), § 5, § 6,
§ Testing and § Milestones (P1, P2); [ADR 0032](../../adr/0032-no-original-mode.md).

## Global Constraints

- `MURET_PROFILER` is off by default; with it off the binary does not link Tracy and the zones compile to nothing.
- `[Diagnostics] CrashReports = off | local | send`, default `local`; `off` starts no handler; `send` uploads only
  while `[Diagnostics] CrashUploadUrl` is set.
- No report ever carries the password or the account: no indirectly referenced memory; the password's bytes are wiped
  once the login request is written; a crash in the login scene, or in a run with `--auto-login` (its password comes
  from the environment, which a minidump can hold; our addition to the spec's rule), is kept locally and never sent; the
  account is neither attached nor annotated. Attachments: the session log and the `[Video]` and `[Diagnostics]` settings
  only.
- BugSplat's annotations are `format = minidump`, `database`, `product = MuRet`, `version`; nothing else.
- The BugSplat database and the symbol upload's client ID and secret are Emanuel's: they live in the repository's
  secrets and in his own config, never in a commit.
- One concept per PR, English code, comments, commits and PR text (`AGENTS.md`).
- Builds and tests: `cmake --preset linux-x64-debug`, `cmake --build --preset linux-x64-debug`,
  `ctest --preset linux-x64-debug -R '<regex>'`. A cloud session cannot build: push and read the CI job instead.

## Review Focus

1. The handler executable missing or failing to start on a player's machine: the client logs one warning and runs
   without reports. Pinned in Task 3 (`CrashReportsTest.AMissingHandlerOnlyWarns`).
2. `send` with an empty `CrashUploadUrl`: crashes stay in `Crashes/` and the log says why at start. Pinned in Task 3.
3. A crash in the step that leaves the login scene: sending is allowed again only after that step, so it stays
   local. Pinned in Task 3 (`GameClientTest.SendingFollowsTheScene`).
4. A read-only install folder: `Crashes/` goes next to the log, which is already where the client may write
   (`App::LogPathOf`). Pinned in Task 3 (`CrashReportsTest.TheFolderIsBesideTheLog`).
5. A profiler build next to a normal build in the same tree: the profiler's define lives in a generated header, so a
   normal build's objects do not change and ccache keeps them. Checked in Task 1 by the build itself.

---

### Task 1: Tracy behind MURET_PROFILER

**Files:**
- Modify: `vcpkg.json` (a `profiler` feature), `CMakeLists.txt` (the option, before `project()`),
  `cmake/triplets/x64-linux-shared-sdl.cmake` (`tracy` linked dynamic, like `sdl3`), `CMakePresets.json` (a
  `linux-x64-profiler` configure and build preset inheriting `linux-x64-debug` with `MURET_PROFILER=ON`),
  `Client/CMakeLists.txt`, `.github/workflows/ci.yml`
- Create: `Client/src/engine/Diagnostics/Profiler.h`, `Client/src/engine/Diagnostics/ProfilerConfig.h.in`
- Modify (zones): `Client/src/game/Scenes/FrameScript.h` (each stage of `RunTheStages`),
  `Client/src/engine/Render/Gl/GlFrameTarget.cpp` (`FlushSprites`, `FlushModels`, `Present`),
  `Client/src/engine/Render/Gl/TextureTable.cpp` (`Load`), `Client/src/engine/Network/Connection.cpp` (the receive),
  `Client/src/app/App/GameLoop.cpp` (`Draw`: the frame mark)
- Test: `Client/tests/core/test_profiler.cpp`

**Interfaces:**
- Produces, in `Diagnostics/Profiler.h`:
  - `MU_PROFILE_ZONE(literal)`: a zone named by a string literal for the rest of the scope.
  - `MU_PROFILE_ZONE_TEXT(std::string_view)`: a zone for the rest of the scope with a runtime name (Tracy's
    `ZoneScoped` plus `ZoneName(data, size)`, so the name is copied).
  - `MU_PROFILE_FRAME()`: the end of a presented frame (`FrameMark`).
  - `MU_PROFILE_PLOT(literal, value)`: a numeric plot (`TracyPlot`).
  - `inline constexpr bool ProfilerEnabled` (in `Client::Diagnostics`).
  Off, each macro is `static_cast<void>(0)` and evaluates none of its arguments.

- [ ] **Step 1: Write the failing test** `ProfilerTest.OffCompilesToNothing` in `test_profiler.cpp`:
  ```cpp
  if (Client::Diagnostics::ProfilerEnabled)
      GTEST_SKIP() << "a MURET_PROFILER build evaluates the arguments";
  int evaluated = 0;
  MU_PROFILE_ZONE("test");
  MU_PROFILE_ZONE_TEXT((++evaluated, std::string_view{"name"}));
  MU_PROFILE_PLOT("plot", ++evaluated);
  MU_PROFILE_FRAME();
  EXPECT_EQ(evaluated, 0);
  ```
- [ ] **Step 2: Run it to see it fail.** Run: `ctest --preset linux-x64-debug -R ProfilerTest`. Expected: FAIL, the
  header does not exist.
- [ ] **Step 3: Add the option and the header.** `CMakeLists.txt`, before `project()`:
  `option(MURET_PROFILER "Link Tracy's client and compile the profiler's zones" OFF)` and, when on,
  `list(APPEND VCPKG_MANIFEST_FEATURES profiler)`. `vcpkg.json`'s `profiler` feature depends on `tracy` with
  `"default-features": false` (Tracy's own crash handler would fight Crashpad's) and `"features": ["on-demand"]`
  (nothing is collected until the profiler connects). `Client/CMakeLists.txt` generates `ProfilerConfig.h` with
  `configure_file` (`#define MU_PROFILER_ENABLED 0` or `1`) and, when on, `find_package(Tracy CONFIG REQUIRED)` and
  links `Tracy::TracyClient` PUBLIC to `Engine`. `Profiler.h` includes only `ProfilerConfig.h` and, when enabled,
  `tracy/Tracy.hpp`.
- [ ] **Step 4: Run the test to see it pass.** Expected: PASS.
- [ ] **Step 5: Place the zones** (our call: no `TracyOpenGL.hpp` GPU zones, since it calls GL by its global names and
  MuRet loads GL into its own table; Task 2 measures the GPU instead): one `MU_PROFILE_ZONE_TEXT(stage.name)` per stage
  in `FrameScript.h`, beside the `StageTimer`; `MU_PROFILE_ZONE` in the two flushes, `Present`, `TextureTable::Load` and
  the connection's receive; `MU_PROFILE_FRAME()` at the end of `GameLoop::Draw`; plots `"model vertices"`,
  `"model draws"`, `"sprite vertices"` and `"sprite draws"` per presented frame from `GlFrameTarget::Present`.
- [ ] **Step 6: CI.** A matrix entry `Linux (GCC, Debug, profiler)` with `kind: profiler`,
  `configure-preset: linux-x64-profiler`, its own `ccache-key`, building `--target Main` and running
  `main --frames 60` under Xvfb; no tests. Our call: one more Linux job per CI run instead of the profiler on all four
  build jobs, which would double the Windows time; the PR says so.
- [ ] **Step 7: Check both builds.** Run: `cmake --preset linux-x64-profiler && cmake --build --preset linux-x64-profiler --target Main`,
  then `nm -C build/linux-x64-profiler/bin/main | grep -c tracy` (expected above 0) and the same `nm` on
  `build/linux-x64-debug/bin/main` (expected 0).
- [ ] **Step 8: Commit** `feat(diagnostics): Tracy zones behind MURET_PROFILER` and open the PR; its body says how to
  connect Tracy's profiler 0.14 to `main` built with `-Define MURET_PROFILER=ON` on Windows.

### Task 2: The GPU's time per frame on OpenGL, in --stats

**Files:**
- Modify: `Client/src/engine/Platform/Sdl/GlFunctionList.h` (six functions), `Client/tests/platform/test_gl_loader.cpp`
  (its name list), `Client/src/engine/Render/Gl/GlFrameTarget.h`, `GlFrameTarget.cpp`,
  `Client/src/app/Main/SceneRuns.cpp` (`DrawCostMeter::Print`)
- Test: `Client/tests/render_gl/test_gl_frame_target.cpp`

**Interfaces:**
- Consumes: `MU_PROFILE_PLOT` (Task 1).
- Produces: `GlFrameCounts::gpuTime` (`Core::Duration`) and `GlFrameCounts::gpuTimedFrames` (`std::uint64_t`): the
  `GL_TIME_ELAPSED` of each frame from `BeginFrame` to `Present`, read without waiting from a ring of 4 queries, so a
  result arrives up to 3 frames late and none is ever waited for.

- [ ] **Step 1: Write the failing test** `GlFrameTargetTest.TimesTheGpuWithoutWaiting`: present 8 frames, call
  `glFinish`, present 4 more; `TakeCounts()` has `gpuTimedFrames >= 1`, `gpuTimedFrames <= 12` and
  `gpuTime > Core::Duration::zero()` (llvmpipe has timer queries).
- [ ] **Step 2: Run it to see it fail.** Run: `xvfb-run -a -s '-screen 0 800x600x24' ctest --preset linux-x64-debug -R 'GlFrameTargetTest|GlLoader'`.
  Expected: FAIL to compile (no field).
- [ ] **Step 3: Implement.** Add `glGenQueries`, `glDeleteQueries`, `glBeginQuery`, `glEndQuery` and
  `glGetQueryObjectui64v` (plus `glGetQueryObjectiv` for `GL_QUERY_RESULT_AVAILABLE`) to the render list, in the
  order of the code that uses them, and to the loader test's list. `GlFrameTarget` owns the ring (created on first
  use, deleted in the destructor); `Present` ends this frame's query, collects every finished one, and plots
  `"gpu ms"`. `DrawCostMeter::Print` adds `GPU: %.1f ms por frame` after the draw time when `gpuTimedFrames > 0`.
- [ ] **Step 4: Run the tests to see them pass.** Expected: PASS, and `main --frames 300 --stats` under Xvfb prints the
  GPU line.
- [ ] **Step 5: Commit** `feat(stats): the GPU's time per frame on OpenGL` and open the PR.

### Task 3: Crash reports with Crashpad, in place of the MuError.dmp port

**Files:**
- Delete: `Client/src/engine/Diagnostics/` `CrashHandler.*`, `CrashDump.*`, `CrashFrames.*`, `CrashReport.h`,
  `CrashTexts.*`, `Crc32.*`, `IMemoryReader.h`, `MemoryTotals.*`, `ProcSelfFiles.*`, `Registers64.*`,
  `SignalCodes.*` (only the old handler uses them; the build confirms it), and their tests in `Client/tests/core/`
  (`test_crash_dump`, `test_crash_frames`, `test_crash_handler`, `test_crash_texts`, `test_memory_totals`,
  `test_proc_self_files`, `test_registers64`). `test_system_crash_reports.cpp` and its support stay.
- Create: `Client/src/engine/Diagnostics/CrashReporter.h`, `CrashReporter.cpp` (the port);
  `Client/src/app/CrashReports/CrashpadReporter.h`, `CrashpadReporter.cpp` (the adapter, its own static library
  `CrashReports`, excluded from `ClientLib`'s glob as `src/app/Main/` is); `Client/src/engine/Core/Wipe.h`;
  `docs/adr/0033-crash-reports.md`
- Modify: `vcpkg.json` (`crashpad`), `Client/CMakeLists.txt` (the library, `Main` links it, `crashpad_handler`
  copied beside `main` after the build), `Client/src/app/main.cpp`, `Client/src/app/App/LogOutputs.h/.cpp`,
  `Config.h/.cpp`, `GameClient.h/.cpp`, `Client/src/game/FrontEnd/Out/SessionRequests.cpp` and the login window's
  password field (the wipe), `Client/tools/windows/build.ps1` (the package copies `crashpad_handler.exe`),
  `Client/README.md` (the two keys)
- Test: `Client/tests/core/test_crash_reporter.cpp`, `Client/tests/app/test_crash_reports.cpp` (links
  `CrashReports`), `Client/tests/app/test_config.cpp`, `Client/tests/app/test_game_client.cpp`,
  `Client/tests/scenes/test_login_scene_session.cpp`

**Interfaces:**
- Produces, in `Diagnostics/CrashReporter.h` (namespace `Client::Diagnostics`):
  - `enum class CrashReportMode : std::uint8_t { Off, Local, Send };`
  - `struct CrashReportSettings { CrashReportMode mode = CrashReportMode::Local; std::string uploadUrl;
    std::filesystem::path folder; std::string version; std::vector<std::filesystem::path> attachments; bool
    autoLogin = false; };`
  - `class ICrashReporter { public: virtual ~ICrashReporter() = default; virtual void AllowSending(bool allowed) = 0;
    };`
  - `[[nodiscard]] ENGINE_API std::optional<std::string> BugSplatDatabaseOf(std::string_view uploadUrl);`: the first
    label of an `https://<db>.bugsplat.com/...` host, otherwise empty.
- Produces, in `CrashReports/CrashpadReporter.h`: `class CrashpadReporter final : public Diagnostics::ICrashReporter`
  with `static Core::Expected<std::unique_ptr<CrashpadReporter>, std::string> Start(const
  Diagnostics::CrashReportSettings& settings, const std::filesystem::path& handler)` and
  `std::vector<std::filesystem::path> CrashesSinceLastStart() const`; and, in the same library,
  `std::unique_ptr<CrashpadReporter> StartCrashReports(const App::Startup& startup, const std::filesystem::path&
  executableFolder, Core::Log& log)`, which builds the settings from the config, logs a failure as one warning and
  returns null, and logs each crash since the last start.
- Produces: `Core::Wipe(std::string&)`, which writes zeros through a `volatile char*` and clears.
- Produces: `GameClientOptions::crashReporter` (`Diagnostics::ICrashReporter*`, null without reports); `GameClient`
  calls `AllowSending(scene != Kernel::SceneId::Login)` after every step that changed the scene, and once at `Start`.

- [ ] **Step 1: Write the failing tests.**
  - `CrashReporterTest.ReadsTheBugSplatDatabase`: `"https://muret.bugsplat.com/post/bp/crash/crashpad.php"` gives
    `"muret"`; `"https://o1.ingest.sentry.io/api/1/minidump/?sentry_key=k"`, `""` and `"http://muret.bugsplat.com/x"`
    give nothing.
  - `ConfigTest.ReadsTheCrashReportSettings`: `[Diagnostics]` with `CrashReports = send` and an `https://` URL fills
    both; the default is `Local` and an empty URL; `CrashReports = maybe` and a non-`https://` URL are errors on their
    line.
  - `LoginSceneSessionTest.TheLoginRequestWipesThePassword`: after the scene writes the login request, the
    credentials' password and the window's password field are empty.
  - `GameClientTest.SendingFollowsTheScene`: with a recording `ICrashReporter`, `Start` (the loading scene) gives
    `true`, entering the login gives `false`, and the step that enters the character selection gives `true` only
    after it ends.
  - In `test_crash_reports.cpp`, death tests that crash a child (`EXPECT_EXIT`, with `SuppressSystemCrashReports`)
    after starting `CrashpadReporter` against a local TCP listener (`http://127.0.0.1:<port>/`, passed straight to
    `Start`, not through the config), with a known password held by the real login request path:
    - `CrashReportsTest.AGameCrashIsSentWithoutThePassword`: sending allowed; one upload arrives within 10 s; neither
      the request body nor any file under the folder holds the password's bytes, in ASCII or UTF-16.
    - `CrashReportsTest.ALoginCrashStaysLocal`: sending not allowed; no upload within 10 s; one report in the folder.
    - `CrashReportsTest.AnAutoLoginRunNeverSends`: `autoLogin = true` and sending allowed; no upload.
    - `CrashReportsTest.OffStartsNothing`: `mode = Off`; `Start` returns no reporter and the folder stays empty.
    - `CrashReportsTest.AMissingHandlerOnlyWarns`: `StartCrashReports` with an executable folder that has no
      handler returns null and logs exactly one warning (a recording log sink).
    - `CrashReportsTest.TheFolderIsBesideTheLog`: after `StartCrashReports`, `Crashes/` exists in the folder of
      `LogPathOf(startup)`, not in the executable's.
    - `CrashReportsTest.TheNextStartNamesTheCrash`: after a crashed child, a new `Start` on the same folder returns
      its minidump from `CrashesSinceLastStart`, and a second new `Start` returns nothing.
- [ ] **Step 2: Run them to see them fail.** Run:
  `ctest --preset linux-x64-debug -R 'CrashReporterTest|ReadsTheCrashReportSettings|WipesThePassword|CrashReportsTest'`.
  Expected: FAIL to compile.
- [ ] **Step 3: The port, the wipe and the config.** `CrashReporter.h/.cpp` and `Core/Wipe.h` as in Interfaces; the
  login request's writer wipes the credentials' password once the packet is built, and the login window wipes its
  field when it hands the request over. `Config` gets `[Diagnostics] CrashReports` and `CrashUploadUrl` (values
  case-insensitive like the others, the URL must start with `https://`).
- [ ] **Step 4: The adapter.** `CrashpadReporter::Start`: `Off` returns an error the caller treats as "no reporter";
  otherwise it opens the Crashpad database in `settings.folder`, sets uploads enabled only for `Send` with a URL and
  without `autoLogin`, sets `CrashpadInfo`'s indirectly referenced memory to disabled, and starts the handler with the
  URL, the four annotations (`database` from `BugSplatDatabaseOf`, `version` from `settings.version`), the
  attachments and `--no-rate-limit`. `AllowSending(false)` turns the database's uploads off and `true` turns them back
  on under the same conditions. `CrashesSinceLastStart` compares the reports' creation time with the time stored in
  `last-start` in the folder, then rewrites it. Our call on the spec's log line: once Crashpad takes the crash, the
  crashed process cannot write safely, so the next start names the minidump instead.
- [ ] **Step 5: Wire it.** `main.cpp` calls `StartCrashReports` after `ReadStartup` (the original's first-call handler
  goes with ADR 0032). In it, the folder is `Crashes/` beside `LogPathOf(startup)`, the handler is `crashpad_handler`
  beside the executable, the version is `MU_VERSION` plus `+` and the first 12 characters of `MU_BUILD_COMMIT` (a CMake
  cache variable, `local` by default), the attachments are the session log and `Crashes/settings.txt` (written at start
  with the `[Video]` and `[Diagnostics]` values only), and a `send` with no URL is logged once. `LogOutputs` loses the
  crash handler. `GameClient` gets the reporter through its options.
- [ ] **Step 6: Delete the old handler** and its tests (Files), and run the whole suite.
  Run: `ctest --preset linux-x64-debug` and the GL tests. Expected: PASS; the Windows job compiles the adapter and
  runs the death tests too.
- [ ] **Step 7: ADR 0033** (crash reports: Crashpad and BugSplat, the settings and their default, the privacy rules
  with the login scene and `--auto-login`, one handler; it amends ADR 0028 by adding Crashpad's handler to what ships
  beside `main`). Add it to `docs/adr/README.md`.
- [ ] **Step 8: Commit** `feat(diagnostics): crash reports with Crashpad, in place of MuError.dmp (ADR 0033)` and open
  the PR.

### Task 4: Symbols in BugSplat for every Windows package

**Files:**
- Modify: `CMakeLists.txt` (`MU_PACKAGE_SYMBOLS`), `Client/tools/windows/build.ps1`,
  `.github/workflows/windows-build.yml`

**Interfaces:**
- Consumes: `MU_BUILD_COMMIT` and the `version` annotation (Task 3).
- Produces: a second artifact, `muret-client-windows-x64-symbols` (the PDBs, kept 90 days), and, when the secrets
  exist, the symbols in BugSplat under `product = MuRet` and the package's version.

- [ ] **Step 1: Debug information without losing ccache.** `MU_PACKAGE_SYMBOLS` (off by default): with MSVC it sets
  `CMAKE_MSVC_DEBUG_INFORMATION_FORMAT` to `Embedded` (`/Z7`, which ccache can store, unlike `/Zi`) and links with
  `/DEBUG:FULL /OPT:REF /OPT:ICF`; with GCC it adds `-g` and `-Wl,--build-id`. `build.ps1 -Package` passes it and
  `-DMU_BUILD_COMMIT=<git rev-parse HEAD>`, copies `main.exe`, its DLLs and their PDBs to `build\package\symbols\`
  (`--dumpSyms` reads the binaries beside their PDBs), and leaves the PDBs out of the zip.
- [ ] **Step 2: The workflow.** `windows-build.yml` uploads the symbols artifact, then runs
  `npx --yes @bugsplat/symbol-upload@10 -b "$BUGSPLAT_DATABASE" -a MuRet -v "<the package's version>" -d build/package/symbols -f "**/*.{pdb,exe,dll}" --dumpSyms`
  with the three secrets (`BUGSPLAT_DATABASE`, `SYMBOL_UPLOAD_CLIENT_ID`, `SYMBOL_UPLOAD_CLIENT_SECRET`) mapped to
  the job's `env`, only when `env.BUGSPLAT_DATABASE != ''` (a step's `if` cannot read `secrets`); otherwise a
  notice says the upload was skipped.
- [ ] **Step 3: Verify.** Run the workflow on the branch (Actions, "Windows build", Run workflow). Expected: the zip
  holds `crashpad_handler.exe` and no PDB, the symbols artifact holds the PDBs, and the upload step is skipped until
  the secrets exist.
- [ ] **Step 4: Commit** `ci(windows): ship the package's symbols to BugSplat` and open the PR. Its body asks Emanuel
  for the three secrets and the `[Diagnostics]` lines of his config, as an action of his.
