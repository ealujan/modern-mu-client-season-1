# 0033. Crash reports: Crashpad and BugSplat, with the password kept out

**Status** · Accepted as the design of [the engine upgrade](../superpowers/specs/2026-12-08-engine-upgrade-design.md)
(§ Crash reports, C1; § 5), P2, whose route and service Emanuel chose on 2026-12-08. The default of the setting
(`local`) and the privacy rules below are the spec's proposal, taken as written until he says otherwise. It carries
out [ADR 0032](0032-no-original-mode.md), Decision 5, and amends [ADR 0028](0028-shared-library-modules.md): what
ships beside `main` now includes Crashpad's handler.

## Context

- **What the client had.** `Diagnostics::CrashHandler` ported the original's filter: on a crash it wrote `MuError.dmp`
  in the original's own x86 record and logged a line. Nothing outside the machine ever saw it, and no tool reads that
  format. With no original mode (ADR 0032) nothing needs it.
- **What a player's machine can give back.** A standard minidump with symbols says where the client died. The route
  chosen, C1 of the design, is Crashpad (vcpkg `crashpad`, Apache-2.0) with the upload URL choosing the service: its
  handler is a program of its own, so a crashed client does not have to write anything, and BugSplat and Sentry both
  take its uploads.
- **What a report can carry.** A minidump holds the crashed thread's stack and registers, and the system's
  description. The login scene types the password into a text field and the login request copies it; the account is
  personal data too. `--auto-login` takes the password from the environment, which a minidump can hold.

## Decision

1. **Crashpad, one handler.** `crashpad_handler` ships beside `main` (`main.exe` and `crashpad_handler.exe` in the
   Windows package, with the DLLs the handler imports, z.dll (zlib), which vcpkg installs beside it) and is the only crash
   handler: the port of the original's, its tests and its files are gone. The
   crashed process cannot write safely once Crashpad takes the crash, so the next start names the minidump in the log
   (`the last run crashed: its report is ...`) instead of the crash writing its own line.
2. **The setting.** `[Diagnostics] CrashReports = off | local | send`, default `local`. `off` starts no handler.
   `local` keeps each minidump in `Crashes/<n>/`, beside the log (`[Log] Path`'s folder; see 6 for `<n>`). `send` also uploads it, and only
   while `[Diagnostics] CrashUploadUrl` is set; the URL has to start with `https://`. A `send` with no URL is logged
   once and behaves as `local`. The values are case-insensitive, like the config's others.
3. **BugSplat, by the URL.** The annotations are `format = minidump`, `product = MuRet`, `version` (the project's
   version, a `+` and the first 12 characters of the build's commit; `local` in a build that was not given one) and
   `database`, the first label of an `https://<database>.bugsplat.com/...` host. A URL of another service gets no
   `database`. Nothing else is annotated. The handler runs with `--no-rate-limit`.
4. **What a report is kept from carrying.** (Not a guarantee: see Risks.)
   - No indirectly referenced memory: `CrashpadInfo` gathers none, so Crashpad does not follow the pointers on the
     stack into the heap. It still captures the stacks and the memory around register values.
   - The password's bytes are wiped (`Core::Wipe`) when the login request is written (`FrontEnd::Out::SubmitCredentials`
     takes the credentials and wipes the password on every way out) and when the login window hands the request over
     (it empties its password field). The original keeps the field until the next build; this is a deliberate
     difference, and a rejected login now starts from an empty password.
   - A crash in the login scene is kept locally and never sent, whatever the setting: `GameClient` tells the reporter
     `AllowSending(scene != Login)` each time it makes a scene, and the reporter starts with sending not allowed.
   - A run with `--auto-login` never sends: its password comes from the environment, which a minidump can hold.
   - Only a crash of this run can be uploaded: `CrashpadReporter::Start` gives up every report still pending in the
     database (`SkipReportUpload`) before it starts the handler. A report left by a `local` run, a `send` run without a
     URL or an `--auto-login` run has no handler with a URL to send it, and would otherwise wait for a later `send` run
     whose handler scans after `AllowSending(true)`.
   - The account is neither attached nor annotated. The attachments are the session log and `Crashes/<n>/settings.txt`,
     which the client writes at start with the `[Video]` and `[Diagnostics]` values (the upload URL among them) and no
     font path. What the upload still holds is not free of the player's paths: the log is the file the session wrote,
     with earlier sessions up to its cap and the file paths it names, and a minidump's module list holds the install
     paths of the client and its libraries, which often include the OS user name. The upload also carries Crashpad's own
     client fields (its client and report ids, and the process' and system's description); this ADR does not list
     them and promises none.
   A death test crashes a child that has logged in with a known password and checks that its bytes (ASCII and UTF-16)
   are in no file under the reports folder and in no upload; others check that a login crash, an `--auto-login`
   crash and a crash left by an earlier run upload nothing (no connection reaches the listener).
5. **Where it lives.** `Diagnostics::ICrashReporter`, `CrashReportSettings` and `BugSplatDatabaseOf` are in
   `engine/Diagnostics` (layer 1), with no library behind them. The Crashpad adapter is `app/CrashReports`, its own
   static library, linked by `Main` and its tests alone, so no other binary sees Crashpad's headers. `main.cpp` starts
   it after the log opens; a handler that cannot start is one warning, and the client runs without reports.
6. **One folder for each client at once.** A Crashpad database has one "uploads enabled" flag and every send-mode
   handler rescans every pending report in it every 15 minutes, so two clients on one database could upload each
   other's login-scene or local crash. So each client takes the first free `Crashes/<n>/` (`n` from 0 to
   `MaxReportSlots - 1`, 8) and holds an exclusive lock on `Crashes/<n>/lock` until the process ends: on Windows
   `CreateFileW` with no sharing, on POSIX `flock(LOCK_EX | LOCK_NB)` on a close-on-exec descriptor. The reporter's
   database, `settings.txt` and `last-start` are in that folder, and `the last run crashed` names that folder's
   crashes: a crash is named by the next client that takes the same slot (the first client, in the usual case of one at
   a time). With no free folder (eight clients, or a folder that cannot be made) the client runs without reports and
   logs one warning. The lock is in `app/CrashReports` (`ReportsSlot`), not in `Diagnostics`.
7. **Not here.** The symbols workflow (debug information in the package, `symbol-upload` with the client ID and secret
   from the repository's secrets) and the BugSplat database itself are Emanuel's and not part of this change. Neither
   the database name nor any secret is in a commit: they live in his own `muret-client.ini` and in the repository's
   secrets.

## Consequences

- **Gained:** reports a tool can read, from machines the author does not have; no code of ours running in a crashed
  process beyond Crashpad's signal handler.
- **Lost:** `MuError.dmp` and its log line, and the handler's tests; a Crashpad handler (a program and its libraries)
  beside `main`.
- **Linux uploads need TLS in curl.** The vcpkg port builds curl without TLS on Linux, so a Linux build cannot upload to
  an `https://` URL until `curl` gets its `ssl` feature in the port's dependencies; this change does not add it. The
  Linux tests post to `http://127.0.0.1`, which the settings reject but `CrashpadReporter::Start` takes directly.
  Windows uploads over WinHTTP and is not affected.
- **The upload is compressed by default.** The handler gzips what it sends, so the test that reads the request body
  for the password proves little by itself; the minidumps under the folder, which are the same bytes uncompressed, are
  what it reads too.
- **Risks, said plainly.** The wipe, the empty field and the login-scene rule shrink what a crash after the login can
  find; they do not make the process memory free of the password. What stays:
  - Copies that are not wiped: the short (SSO) strings the compiler leaves behind when `LoginWindow::Send` moves the
    account and password out, and the `std::optional<LoginRequest>` that `Step` returns, hold the bytes inline until
    their stack slot is reused; `Credential`'s `CredentialField` and the `PacketWriter` buffer in `Login.cpp` hold the
    password under XOR3, MU's fixed public XOR, which is not protection. They are `const` or owned by code that does not
    know it holds a secret, and none was cheap to wipe, so none is.
  - `gather_indirectly_referenced_memory = kDisabled` leaves out the heap a stack pointer reaches, but Crashpad still
    captures a window of memory around each register's value whatever that setting says, and the crashed thread's stack
    whole. "No indirectly referenced memory" does not mean "no memory near the stack".
  - The crashed process's own stack is in the dump: a password in a stack buffer at the crash would be in it. The death
    test checks one known password in the minidumps and the upload; it proves the cases it covers, not every layout.
  - A crash in the login scene stays local, so the window where the password is typed is the one never uploaded.
  - **Some failures never reach Crashpad.** On Windows `abort`, `std::terminate` from `noexcept` code, a pure-virtual
    call and the CRT's invalid-parameter failure end in `__fastfail`, which Crashpad's exception filter never sees; the
    old handler missed them too. Those ends leave no report. Handlers for them (`signal(SIGABRT)`, `set_terminate`,
    `_set_purecall_handler`, `_set_invalid_parameter_handler`, each calling `CrashpadClient::DumpAndCrash`) are a
    follow-up.
