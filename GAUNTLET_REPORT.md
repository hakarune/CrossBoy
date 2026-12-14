# GAUNTLET REPORT

Run: 2026-12-09
Branch: `gauntlet/2026-12-09`, created from `crossretro/main` at `99850bf4`.
The branch is merged back into `crossretro/main` and deleted at the end of the
run, so the repository is left with one branch.

## Audit limitation (read this first)

The auditor subagents were repeatedly unable to return a verdict. Six fresh
agents were started: each ran the requested tests (and in two cases the
`pio run` build), but the subagent harness stalled before the agent wrote its
PASS/FAIL. The last cumulative reviewer was also stopped after it had run the
tests and was inspecting the diff. No auditor returned FAIL; no auditor returned
PASS. Every "VERIFIED" below is therefore a main-thread re-run plus a manual
diff review, recorded against the exact commands and logs. This is an
environment/tooling limitation, not a claim that an independent review happened.
A later session should repeat the audit on a host where the subagent harness is
stable.

## Issue table

| ID | Title | Status | Fix attempts | Audits completed |
| --- | --- | --- | --- | --- |
| GATE | nodash em-dash; docsclaims branch parsing, path exemption and inherited workflow; contributor branch text | VERIFIED (main-thread) | 1 | 0 (4 auditor spawns stalled) |
| GB-TURBO | Turbo acknowledgement/profile restore; side-key swap persistence | VERIFIED (main-thread) | 1 | 0 |
| GB-ORIENT | Landscape orientation not restored after menu/settings | VERIFIED (main-thread) | 1 | 0 |
| GB-SAVE | Unreadable/truncated save treated as new; save mutex unchecked | VERIFIED (main-thread) | 1 | 0 |
| TEST-UI | UI host suite could not compile the Game Boy screens | VERIFIED (main-thread) | 1 | 0 |
| DOCS | CrossRetro identity, status, contributor/agent, technical and high-impact app docs | VERIFIED (main-thread) | 1 | 0 |
| BUILD-WARN | Wallpapers enum-compare and Underhand narrowing warnings | VERIFIED (main-thread) | 1 | 0 |
| GB-STORE | ControllerStore lookup broke after forgetting a non-last pad | ALREADY-FIXED in baseline (`920754a9`); suite 185 checks | 0 in this run | 0 |
| GB-HOST-REGRESSION | FreeRTOS include broke the Game Boy host suite | ALREADY-FIXED in baseline (`7fd5e8c4`); suite passes | 0 in this run | 0 |
| GB-FATAL | Fatal callbacks must not return; CGB must not reboot | ALREADY-FIXED in baseline (`a4ee0f2e`); NEEDS-HW-RECHECK | 0 in this run | 0 |
| GB-STOPEMU | stopEmuTask timeout can free state under a running task | SKIPPED-HW | 0 | 0 |
| GB-MENUPAUSE | Emulator keeps running behind menu/settings | SKIPPED-HW | 0 | 0 |
| GB-HIDMULTI | HID parser assumes one report id; gamepad state write races the reader | SKIPPED-HW | 0 | 0 |
| GB-PADFIFTH | Fifth-pad mapping failure is silent | SKIPPED-HW | 0 | 0 |

## What changed

### GATE (`23870fcb`)

- Removed the unicode em-dash added to `walnut_cgb_impl.c`; `nodash` passes.
- `docsclaims` now keeps the full default branch (`crossretro/main`) from
  `git symbolic-ref --short` (`origin/crossretro/main`), normalizes Windows
  relpaths to `/` so `docs/crosspoint-readme.md` stays exempt, and skips only
  the inherited `crossplay-emulator.yml` xteink trigger. Contributor docs now
  target `crossretro/main`.

### GB-TURBO (`ce2be9be`)

- `settings.refresh`: 0 = never answered, 1 = disabled and acknowledged,
  2 = enabled and acknowledged. `turbo.restore(enabled, refresh != 0)`, so
  Cancel and turning Turbo off no longer replay the warning.
- Back out of the warning now saves the acknowledgement.
- `startGame()` calls `readPanelForTurbo()` after reloading the colour profile,
  so a Turbo preference saved in the GBC profile is read.
- Side-key swap is settings V5 byte 18. V1-V4 files still load; a V4 regression
  test was added. ControllerStore remains a separate file.

### GB-ORIENT (`7e1a8230`)

- `goTo(Playing)` and the Playing render restore Portrait or
  LandscapeCounterClockwise, so leaving the menu no longer leaves the renderer
  in the chrome orientation while touch hit-tests the game controls.

### GB-SAVE (`54a3c87a`)

- A missing save is still the new-save case. An existing save that cannot be
  opened or read, or a short read, shows an error and refuses to start instead
  of zeroing and later overwriting it.
- A failed save-mutex creation is logged; `saveCartRam()` returns false
  instead of silently claiming success.

### TEST-UI (`3cc8c70a`)

- `host-tests/ui/run.sh` adds the BLE host include path and compiles
  `ControllerStore.cpp`, `ControllerMap.cpp` and `HidGamepad.cpp`. The suite
  now passes 103,887 checks.

### BUILD-WARN (`50abff68`)

- The Wallpapers sleep-mode mirror compares through a constexpr helper; the
  Underhand guide inset uses `int16_t`. The final incremental build has 0
  warnings. The vendored michi `board.h` UB warning is pre-existing and appears
  only when that file is compiled; it is deferred.

### DOCS (`d9e8dc6d`)

- README status, duplicate paragraph and delta counts; release notes now say
  gamepads and Turbo are implemented but unverified on hardware.
- `install.md` is marked as CrossPlay's inherited guide; `SECURITY.md` reports
  to `hakarune/CrossRetro` and names `crossretro/main`; `docs/crossretro/README.md`
  says the device code compiles but has not run on hardware.
- `CHECKPOINTS.md` records the built images and the `0352e7c` SDK pin;
  `PROGRESS.md` and `docs/crossretro/changes.md` no longer say the device code was
  never compiled or that the Controllers screen is unwritten.
- `AGENTS.md`, `.agents/**`, contributor docs and `scripts_local/README.md` now
  point at `crossretro/main`, `hakarune/CrossRetro` and the local scripts, and state
  that the inherited workspace/scope rules are CrossPlay/CrossPoint's.
- Technical docs: section format 75 and the ImHex pattern, the mDNS name and
  hotspot SSID, 35 languages, current shelf/shot counts, `scripts_local/` paths,
  the PDF binary attribute, font upload formats, `/api/status` device value and
  the C3 activity guidance note.
- High-impact app docs: `docs/apps/README.md` no longer says every decision
  record shipped and now lists ten undocumented shelf items; Study sync, RSS
  row order, the Wikipedia directory claim and the Live/Fridge status are
  corrected.

## Baseline vs final

| Check | Baseline (`99850bf4`) | Final |
| --- | --- | --- |
| `pio run -e x4pro` | SUCCESS, RAM 59.7%, Flash 91.9%; the last full build before the run had 14 warnings (11 enum-compare, 2 narrowing, 1 michi UB) | SUCCESS, RAM 59.7%, Flash 91.9%, 0 warnings in the final incremental build; the michi UB warning remains only on a clean compile of that vendored file |
| `host-tests/gameboy` | PASS (app 1,088, store 185) | PASS (app 1,092, store 185, mapping 337, gamepad 309) |
| `host-tests/ui` | FAIL, `HidGamepad.h` missing | PASS, 103,887 checks |
| `host-tests/docsclaims` | FAIL 4/136 | PASS 135/0 |
| `host-tests/nodash` | FAIL 1/1 (em-dash) | PASS 1/0 |
| `host-tests/forkoverrides` | PASS | PASS |
| `host-tests/settingsorder` | PASS | PASS |
| `host-tests/homeshelf` | PASS 175 | PASS 175 |
| `host-tests/devreport` | PASS 418 | PASS 418 |
| `host-tests/brand` | 2 Windows-only failures (backslash path and CRLF logo) | same 2 Windows-only failures; no new content failure |
| Lint | `clang-format` absent; `pio check` crashed launching cppcheck (`FileNotFoundError`) | same; lint not runnable on this host |

The full `check.sh --tests` was not used as the final gate on Windows: it
depends on POSIX headers, Docker, uv, port visibility and EXPAT, and it hung at
the macOS-only `usbflash` suite. The targeted suites above are the usable signal
on this host. Linux/macOS remains required for the authoritative gate.

## Hardware test checklist

### NEEDS-HW-RECHECK

- **GB-FATAL (CGB and DMG):** corrupt a ROM or force a core invalid opcode/read.
  Expect the Game Boy error screen, no reboot, and a tap returning to the
  library. Repeat for a `.gbc` (Walnut) and a `.gb` (Peanut). The callbacks now
  park/delete the emulator task instead of returning into the cores'
  `unreachable` paths; only the device can prove the panel and the task teardown
  behave.

### SKIPPED-HW

- **GB-STOPEMU:** quit/sleep while an SD save is unusually slow. The task waits
  1 second and then proceeds; confirm no crash and no use-after-free. A code fix
  was not attempted because the correct recovery needs device timing data.
- **GB-MENUPAUSE:** open the in-game menu during a moving game. The emulator
  task keeps running behind the menu by design today. If the game should pause,
  this remains a behavior change for a later pass.
- **GB-HIDMULTI:** with a real multi-report Stadia/Xbox descriptor, check that
  the parser selects the gamepad report and that the decoded buttons/axes match.
  CHECKPOINT 3a's captured descriptor is the input.
- **GB-PADFIFTH:** pair a fifth controller. The store refuses the fifth mapping
  without a message; confirm the behavior is acceptable or add a UI message.
- **Turbo:** CHECKPOINT 4 on the validated UC8279 panel for the actual update
  rate and ghosting. The host tests prove the register bytes, not the panel.
- **Gamepad pairing:** CHECKPOINT 3b for scan/pair/map/forget/reconnect and the
  page-turner hand-back.

## Newly noticed / deferred (not touched)

- Lower-severity app-doc contradictions: `notes-design.md` byte-flip wording,
  `go.md` komi row and 13x13 example, `jaipur.md` camel wording,
  `forehead.md` entry counts, `trivia.md`/`trivia-pack-format.md` counts and US
  flags, `xkcd-viewing-plan.md` 720/858 arithmetic, stale `toybattle.md` and
  `wavelength.md` passages, `dungeon.md` 64/65, `murdle.md` round counts, and
  the `docs/apps/README.md` index omissions.
- The vendored michi `board.h:208` `-Waggressive-loop-optimizations` warning
  (pre-existing; only when that file compiles).
- `scripts_local/ship.sh` and `wt.sh` are still CrossPlay-hardcoded; the docs
  now say so rather than rewriting release tooling.
- `THIRD-PARTY-NOTICES.md` still describes CrossPlay rather than crediting the
  CrossPlay fork explicitly; LICENSE does credit it.
- `AGENTS.md`'s no-assistant-co-author rule disagrees with historical commits
  that carry the trailer; this run added no such trailer.
- The HID multi-report parser limitation and the gamepad-state write/read race
  are not fixed; they need a real descriptor and a device.

## Branch and commits

Branch `gauntlet/2026-12-09`, based on `99850bf4`:

- `553312cb` chore(gauntlet): start run and record baseline
- `23870fcb` fix(GATE): correct branch and path handling in the docs gate
- `170daf64` chore(gauntlet): GATE verified
- `ce2be9be` fix(GB-TURBO): persist Turbo acknowledgement, profile restore and side-key swap
- `16048eb8` chore(gauntlet): GB-TURBO verified
- `7e1a8230` fix(GB-ORIENT): restore the game orientation after chrome screens
- `baabaa47` chore(gauntlet): GB-ORIENT verified
- `54a3c87a` fix(GB-SAVE): refuse to start on an unreadable save and fail loudly without the save mutex
- `65d147d2` chore(gauntlet): GB-SAVE verified
- `3cc8c70a` fix(TEST-UI): compile the Game Boy controller sources in the UI suite
- `a78d8e06` chore(gauntlet): TEST-UI verified
- `50abff68` fix(BUILD-WARN): make the sleep-mode mirror and the guide inset warning-free
- `57afbe86` chore(gauntlet): BUILD-WARN verified
- `d9e8dc6d` docs(DOCS): carry CrossRetro identity and current status through the docs
- `c14bce86` chore(gauntlet): DOCS verified
- `a6877d94` docs(DOCS): update the Game Boy settings format and check counts
- `fc598acb` chore(gauntlet): final state and report

The branch is fast-forwarded into `crossretro/main` and deleted after this report
is committed. No push was made.
