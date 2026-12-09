# GAUNTLET STATE

Run date: 2026-12-09
Branch: `crossboy/main` (user directed all work into main; no gauntlet branch)
Starting HEAD: `a4ee0f2e` ("audit compile fix agajn")
Current HEAD: `920754a9` ("compile test audit fix")

## Environment / verification commands

- Device build: `PYTHONUTF8=1 PYTHONIOENCODING=utf-8 "/c/Users/Hakar/.platformio/penv/Scripts/pio.exe" run -e x4pro`
- Game Boy host suite: `bash host-tests/gameboy/run.sh`
- UI host suite: `bash host-tests/ui/run.sh`
- Docs/gate suites: `bash host-tests/docsclaims/run.sh`, `bash host-tests/nodash/run.sh`,
  `bash host-tests/forkoverrides/run.sh`, `bash host-tests/settingsorder/run.sh`
- Host compilers: `/c/Users/Hakar/.vibe-tools/w64devkit/bin` (gcc/g++ 16.2.0)
- Python: `/tmp/pyshim/python3` (shim to Python 3.13); set `PYTHONUTF8=1`
  and `PYTHONIOENCODING=utf-8` for Windows.
- `clang-format`: not installed on this host; `pio check` was not run in this
  session (the baseline attempt was interrupted). Compiler warnings are the
  lint signal recorded here.
- Docs-ownership suites need a `crosspoint/develop` ref. It was fetched with:
  `git fetch --no-tags --shallow-since='6 months ago' https://github.com/crosspoint-reader/crosspoint-reader.git develop:refs/remotes/crosspoint/develop`
  The temporary `crosspoint` remote was removed again after the branch cleanup;
  re-add it for any suite that needs upstream ownership.

## Baseline (HEAD `a4ee0f2e`, before this run's fixes)

- Build: **FAIL (host tests), device build not re-run for the new commit at baseline.**
  The new commit added FreeRTOS includes to `walnut_cgb_impl.c`; the Game Boy host
  suite failed with `freertos/FreeRTOS.h: No such file or directory`.
- Device build earlier at `264f6634`: SUCCESS, RAM 59.7% (195,780 / 327,680),
  Flash 91.9% (7,647,766 / 8,323,072). 14 compiler warnings.
- `host-tests/gameboy`: FAIL (missing FreeRTOS header) at `a4ee0f2e`.
- `host-tests/ui`: FAIL (`ControllerMap.h` -> `HidGamepad.h` missing; then
  `ControllerStore::count()` link error).
- `host-tests/docsclaims`: FAIL 4/136 (upstream README command, workflow branch,
  two contributor branch instructions; also a branch-name parsing bug).
- `host-tests/nodash`: PASS with the `crosspoint/develop` ref (112 false
  failures without it).
- `host-tests/forkoverrides`: PASS with the ref.
- `host-tests/settingsorder`: PASS with a deep enough `crosspoint/develop` ref.
- Full `check.sh --tests` was stopped on Windows at the macOS-only `usbflash`
  suite; many suites fail for Windows environment reasons (cp1252 encoding,
  POSIX headers, Docker, EXPAT, port visibility). The Windows run is not an
  authoritative gate; Linux/macOS remains required for that.

## Issue list

Classification: STATIC = build/tests/code reading can verify it; HW-ONLY =
the effect is only observable on a device.

| ID | Title | Files | Sev | Class | Status |
| --- | --- | --- | --- | --- | --- |
| GB-HOST-REGRESSION | New main commit breaks Game Boy host suite (FreeRTOS include) | `src/apps_local/gameboy/core/walnut_cgb_impl.c` | P0 | STATIC | FIXED, build/suite pass; audit not run (run paused) |
| GB-STORE | ControllerStore lookup breaks after forgetting a non-last pad | `ControllerStore.{h,cpp}`, `GameBoyActivity.cpp`, `GameBoyScreens.cpp`, `test_controllerstore.cpp` | P1 | STATIC | FIXED, suite 185 checks and x4pro build pass; audit not run (run paused) |
| GB-TURBO | Turbo acknowledgement not persisted; Turbo read from wrong colour profile; side-key swap not persisted | `GameBoyActivity.cpp`, `GameBoySettings.{h,cpp}`, `test_gameboy.cpp` | P1 | STATIC | TODO |
| GB-ORIENT | Landscape orientation not restored after menu/settings | `GameBoyActivity.cpp` | P1 | STATIC | TODO |
| GB-SAVE | Save read failure/truncation treated as a new save; save mutex creation unchecked | `GameBoyActivity.cpp` | P1 | STATIC | TODO |
| TEST-UI | UI host suite cannot compile Game Boy screens | `host-tests/ui/run.sh` | P1 | STATIC | TODO |
| TEST-GATE | docsclaims branch parsing and upstream-README false positive | `host-tests/docsclaims/run.sh` | P1 | STATIC | TODO |
| DOCS | Documentation drift: CrossBoy identity, status, contributor/agent instructions, technical and app docs | `README.md`, `SECURITY.md`, `docs/**`, `AGENTS.md`, `.agents/**`, `scripts_local/README.md`, `.gitattributes` | P1/P2 | STATIC | TODO |
| BUILD-WARN | Build is not warning-free: narrowing, enum-compare; michi UB warning | `UnderhandScreens.cpp`, `WallpapersActivity.cpp`, `go/michi/board.h` | P2 | STATIC | TODO |
| GB-FATAL | Fatal callbacks must not return; CGB must not reboot | `GameBoyActivity.cpp`, `walnut_cgb_impl.c` | P0 | HW-ONLY / code-visible | ALREADY-FIXED by a4ee0f2e; NEEDS-HW-RECHECK |
| GB-STOPEMU | stopEmuTask timeout can free state under a running task | `GameBoyActivity.cpp` | P2 | HW-ONLY / code-visible | SKIPPED-HW (not changed in this run) |
| GB-MENUPAUSE | Emulator keeps running behind menu/settings | `GameBoyActivity.cpp` | P2 | HW-ONLY | SKIPPED-HW (behavior decision deferred) |
| GB-HIDMULTI | HID parser assumes one report id; gamepad state writes race the reader | SDK `HidGamepad.cpp`, `BleKeyboardHost.cpp` | P2 | HW-ONLY / needs real descriptor | SKIPPED-HW |
| GB-PADFIFTH | Fifth-pad mapping failure is silent | `GameBoyActivity.cpp` | P3 | HW-ONLY (UI) | DEFERRED (newly noticed) |

## Scope decision

The earlier audit produced a much larger set of documentation nits and
pre-existing warnings. This run fixes the high-severity code issues and the
highest-impact documentation/gate issues. Remaining audit findings are recorded
in `GAUNTLET_REPORT.md` under "Newly noticed / deferred" and were not touched.

## Progress log

- Branch cleanup: deleted `fix/audit-findings`, `gauntlet/2026-12-09`, and
  `xteink` after verifying each was an ancestor of `crossboy/main`; pruned
  remote-tracking refs; only `crossboy/main` remains.
- GB-HOST-REGRESSION: guarded FreeRTOS includes and `vTaskDelay` with
  `ARDUINO_ARCH_ESP32`; Game Boy host suite passes; x4pro build passes.
  Commit `7fd5e8c4`.
- GB-STORE: `forget()` now compacts the used entries; added
  `testForgetKeepsTheRemainingPadsReachable`; controller-store suite went from
  175 to 185 checks and passes; x4pro build passes. Commit `920754a9`.
- The user directed all work into `crossboy/main` and asked for branch cleanup;
  the run was paused there before the remaining issues. No gauntlet branch exists.
- Side effect fixed: a temporary shallow `crosspoint` fetch made the repository
  shallow; `git fetch --unshallow origin` restored full history (5,579 commits
  on `crossboy/main`), and the temporary remote was removed again.
