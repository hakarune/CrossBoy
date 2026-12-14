# GAUNTLET STATE

Run date: 2026-12-09
Branch: `gauntlet/2026-12-09` (created from `crossretro/main` at `99850bf4`; the run
will be merged back into `crossretro/main` and the branch deleted at the end so the
repository is left with one branch, as requested)
Starting HEAD: `99850bf4` (local main; `origin/crossretro/main` is `920754a9`)

## Environment / verification commands

- Device build: `PYTHONUTF8=1 PYTHONIOENCODING=utf-8 "/c/Users/Hakar/.platformio/penv/Scripts/pio.exe" run -e x4pro`
- Game Boy host suite: `bash host-tests/gameboy/run.sh`
- UI host suite: `bash host-tests/ui/run.sh`
- Gate suites: `bash host-tests/docsclaims/run.sh`, `bash host-tests/nodash/run.sh`,
  `bash host-tests/forkoverrides/run.sh`, `bash host-tests/settingsorder/run.sh`
- Host compilers: `/c/Users/Hakar/.vibe-tools/w64devkit/bin` (gcc/g++ 16.2.0)
- Python: `/tmp/pyshim/python3` (shim to Python 3.13); set `PYTHONUTF8=1`
  and `PYTHONIOENCODING=utf-8` on Windows.
- `clang-format`: not installed on this host. `pio check -e x4pro` was attempted
  but crashed with `FileNotFoundError` in the cppcheck launch; lint is therefore
  limited to compiler warnings and the repo's own prose gates.
- Docs-ownership suites need `crosspoint/develop`; this run fetched it with
  `git fetch --no-tags crosspoint develop:refs/remotes/crosspoint/develop`
  (remote `crosspoint` added for the run and removed at the end). The repo is
  NOT shallow.

## Baseline (branch `gauntlet/2026-12-09`, HEAD `99850bf4`)

- Build: **SUCCESS**, RAM 59.7% (195,780 / 327,680), Flash 91.9%
  (7,648,010 / 8,323,072). 14 compiler warnings (see BUILD-WARN).
- `host-tests/gameboy`: **PASS** -- 1088 app, 309 gamepad, 337 mapping,
  185 store, 78 dither, 900-frame equivalence, dual-core link.
- `host-tests/ui`: **FAIL** -- `ControllerMap.h:21` cannot find `HidGamepad.h`.
- `host-tests/docsclaims`: **FAIL 4/136** -- upstream README environment-less
  command, inherited workflow branch, two contributor branch instructions; the
  suite also parses `crossretro/main` as `main`.
- `host-tests/nodash`: **FAIL 1/1** -- em-dash in
  `src/apps_local/gameboy/core/walnut_cgb_impl.c:164` added by the latest commit.
- `host-tests/forkoverrides`: PASS.
- `host-tests/settingsorder`: PASS.
- Full `check.sh --tests` is not a clean Windows gate (cp1252, POSIX headers,
  Docker, EXPAT, port visibility); the targeted suites above are the usable
  signal here. Linux/macOS remains required for the authoritative run.

## Issue list

| ID | Title | Files | Sev | Class | Status |
| --- | --- | --- | --- | --- | --- |
| GATE | Gate hygiene: nodash em-dash regression; docsclaims branch parsing and inherited-workflow false positive; contributor branch text | `walnut_cgb_impl.c`, `host-tests/docsclaims/run.sh`, `docs/contributing/*.md` | P0 | STATIC | VERIFIED by main-thread re-run; auditor harness stalled after running the tests and build. Commit `23870fcb`. |
| GB-TURBO | Turbo acknowledgement not persisted; Turbo restored from the wrong colour profile; side-key swap not persisted | `GameBoyActivity.cpp`, `GameBoySettings.{h,cpp}`, `test_gameboy.cpp` | P1 | STATIC | VERIFIED by main-thread re-run; auditor harness stalled. Commit `ce2be9be`. |
| GB-ORIENT | Landscape orientation not restored after menu/settings | `GameBoyActivity.cpp` | P1 | STATIC | VERIFIED by main-thread re-run; auditor harness stalled. Commit `7e1a8230`. |
| GB-SAVE | Save read failure/truncation treated as a new save; save mutex creation unchecked | `GameBoyActivity.cpp` | P1 | STATIC | VERIFIED by main-thread re-run; auditor harness stalled. Commit `54a3c87a`. |
| TEST-UI | UI host suite cannot compile Game Boy screens | `host-tests/ui/run.sh` | P1 | STATIC | VERIFIED by main-thread re-run; auditor harness stalled. Commit `3cc8c70a`. |
| DOCS | Documentation drift: CrossRetro identity, status, contributor/agent instructions, technical and high-impact app docs | `README.md`, `SECURITY.md`, `docs/**`, `AGENTS.md`, `.agents/**`, `scripts_local/README.md`, `.gitattributes` | P1/P2 | STATIC | VERIFIED by docsclaims/nodash main-thread re-run; auditor harness stalled. Commit `d9e8dc6d`. Lower app-doc nits deferred (see report). |
| BUILD-WARN | Build is not warning-free: narrowing, enum-compare; michi UB warning | `UnderhandScreens.cpp`, `WallpapersActivity.cpp`, `go/michi/board.h` | P2 | STATIC | VERIFIED for the narrowing/enum warnings; final incremental build has 0 warnings. The pre-existing michi `-Waggressive-loop-optimizations` warning remains when that vendored file compiles and is logged as deferred. Commit `50abff68`. |
| GB-STORE | ControllerStore lookup broke after forgetting a non-last pad | `ControllerStore.cpp`, `test_controllerstore.cpp` | P1 | STATIC | ALREADY-FIXED in baseline (`920754a9`); suite 185 checks passes |
| GB-HOST-REGRESSION | FreeRTOS include broke the Game Boy host suite | `walnut_cgb_impl.c` | P0 | STATIC | ALREADY-FIXED in baseline (`7fd5e8c4`); suite passes |
| GB-FATAL | Fatal callbacks must not return; CGB must not reboot | `GameBoyActivity.cpp`, `walnut_cgb_impl.c` | P0 | HW-ONLY / code-visible | ALREADY-FIXED in baseline (`a4ee0f2e`); NEEDS-HW-RECHECK |
| GB-STOPEMU | stopEmuTask timeout can free state under a running task | `GameBoyActivity.cpp` | P2 | HW-ONLY / code-visible | SKIPPED-HW |
| GB-MENUPAUSE | Emulator keeps running behind menu/settings | `GameBoyActivity.cpp` | P2 | HW-ONLY | SKIPPED-HW |
| GB-HIDMULTI | HID parser assumes one report id; gamepad state writes race the reader | SDK `HidGamepad.cpp`, `BleKeyboardHost.cpp` | P2 | HW-ONLY / needs real descriptor | SKIPPED-HW |
| GB-PADFIFTH | Fifth-pad mapping failure is silent | `GameBoyActivity.cpp` | P3 | HW-ONLY (UI) | DEFERRED (newly noticed) |

## Scope decision

The earlier audit produced a much larger set of documentation nits and
pre-existing warnings. This run fixes the high-severity code issues and the
highest-impact documentation/gate issues. Remaining audit findings are recorded
in `GAUNTLET_REPORT.md` under "Newly noticed / deferred" and were not touched.

## Progress log

- Branch cleanup from the previous user request is complete: only
  `crossretro/main` remained before this run; `gauntlet/2026-12-09` was created
  from it. The temporary shallow fetch side effect was already repaired with
  `git fetch --unshallow origin`; the repository is not shallow.
- Baseline recorded. `pio check -e x4pro` crashed (cppcheck launch
  `FileNotFoundError`); clang-format is absent. Lint is not runnable here.
- GATE: fixed the nodash em-dash, docsclaims branch parsing (full
  `crossretro/main`, forward-slash relpaths), the inherited `crossplay-emulator.yml`
  skip, and the contributor branch text. `docsclaims` 135 checks 0 failed,
  `nodash` 1/0, gameboy suite passes, x4pro SUCCESS. Commit `23870fcb`.
  Auditor note: four fresh auditor subagents ran the tests and build but stalled
  in the harness before returning a verdict; main-thread re-runs are recorded
  above. This is logged as an environment limitation, not a code failure.
- GB-TURBO: `refresh` 0/1/2 now distinguishes never-answered, disabled and
  enabled; Cancel via the dialog and Back both persist 1; `startGame` re-reads
  Turbo after a colour-profile reload; the side-key swap is settings V5 byte 18
  with V1-V4 still readable. Gameboy suite 1,092 app checks + 185 store checks
  pass; nodash 0 failed; x4pro SUCCESS 59.7%/91.9%. Commit `ce2be9be`.
  Auditor harness stalled after running the tests; main-thread re-run recorded.
- GB-ORIENT: `goTo(Playing)` and the Playing render now restore Portrait or
  LandscapeCounterClockwise before touch hit-testing, so leaving the menu no
  longer leaves the renderer in the chrome orientation. Gameboy suite passes;
  x4pro SUCCESS. Commit `7e1a8230`.
- GB-SAVE: `loadSave` now distinguishes a missing save from an unreadable or
  short one and refuses to continue rather than zeroing and later overwriting
  it; a null save mutex logs and returns false instead of silently "saving".
  Gameboy suite and nodash pass; x4pro SUCCESS. Commit `54a3c87a`.
- TEST-UI: the UI suite now has the BLE host include path and compiles
  `ControllerStore.cpp`, `ControllerMap.cpp` and `HidGamepad.cpp`; the suite
  passes 103,887 checks. Firmware source unchanged since the last SUCCESS
  build. Commit `3cc8c70a`.
- BUILD-WARN: the Wallpapers sleep-mode mirror now compares through a
  constexpr helper and the Underhand guide inset uses int16_t; the incremental
  x4pro build has 0 warnings. The vendored michi `board.h` UB warning remains
  only when that file is compiled and is recorded as pre-existing/deferred.
  Commit `50abff68`.
- DOCS: corrected the user-facing install/security/release/status/identity
  docs, the contributor and agent branch/remotes/scope instructions, the
  technical version/webserver/language/script-path docs, and the high-impact
  app-doc contradictions. `docsclaims` 135/0, `nodash` 0 failed; brand shows the
  same two Windows-only baseline failures. Commit `d9e8dc6d`. Lower-severity
  app-doc nits are listed as deferred in the final report.
- DOCS follow-up `a6877d94`: updated the settings format count to V5 and the
  app-logic check count to 1,092 in `docs/crossretro/changes.md` and `PROGRESS.md`.

## Final verification (Pass 2)

- `pio run -e x4pro`: SUCCESS, RAM 59.7%, Flash 91.9%, 0 warnings in the final
  incremental build.
- `host-tests/gameboy`: PASS (900-frame equivalence; 1,092 app, 309 gamepad,
  337 mapping, 185 store, 78 dither; dual-core link).
- `host-tests/ui`: PASS, 103,887 checks.
- `host-tests/docsclaims`: PASS 135/0.
- `host-tests/nodash`: PASS 1/0.
- `host-tests/forkoverrides`: PASS 2/0.
- `host-tests/settingsorder`: PASS 7/0.
- `host-tests/homeshelf`: PASS 175/0.
- `host-tests/devreport`: PASS 418/0.
- `host-tests/brand`: the same two Windows-only baseline failures (backslash
  relpath and CRLF logo), no new content failure.
- Lint: `clang-format` is absent and `pio check` crashed launching cppcheck
  (`FileNotFoundError`); lint could not be run on this host. The compiler
  warning count is 0 in the final incremental build.
- Final cumulative auditor: started, ran the Game Boy/UI/docs gates, and
  stalled in the harness before a verdict, like the per-issue auditors. The
  full committed diff `99850bf4..HEAD` was reviewed in the main thread; no
  regression or conflict was found. The extra docs fix `a6877d94` is outside
  that auditor's range and was reviewed in the main thread.
