# PROGRESS.md -- CrossRetro unattended run

Run started 2026-12-05, finished 2026-12-06. Termux on Android (aarch64).

---

## 2026-12-13: privacy cleanup, app removals, GitHub Pages

Done on the Windows build machine; firmware builds (flash 89.8%) and the gate
is green apart from CrossPlay's own website cards. Not run on a device.

- Removed: Hacker News (its reader kept as `src/apps_local/article/`), xkcd,
  Wallpapers, Instapaper, Live, the device report, Trivia's report sync,
  `site/wikipedia`, `server/read-bridge`, `server/fridge-bridge`.
- No default servers: KOReader sync, Study sync (`/study/bridge.txt`).
- RSS: articles read on the device (opt-in reader service), PICTURES,
  SEND A LINK over Bluetooth (`src/apps_local/sendlink/`, `pages/link/`).
- Trivia: Open Trivia DB on the device, or your own pack / `/trivia/source.txt`.
- Wikipedia: Kiwix ZIM converted at home (`pages/wikipedia/`).
- Study: the converter page ported to `pages/study/` (no CDN, no emulator).
- GitHub Pages: `pages/`, `.github/workflows/pages.yml`,
  `tools_local/pages/assemble.py`. Needs Settings > Pages > Source: Actions.
- Merge safety: `UPDATING.md` and `host-tests/forkguard`.

Deferred to a device: SEND A LINK end to end (Web Bluetooth to the reader),
PICTURES decoding real feeds' images, Open Trivia DB's full 20-batch fetch.

## 2026-12-08, later: item 5's app side is closed

The Controllers screen, the auto-reconnect and the input merge are written and
both device envs still build clean. The screen pairs through a new
`bleturner::connectGamepad()` so a gamepad can never overwrite the page
turner's chosen remote; the lease is taken when the screen opens or a game
starts and released on quit, exit and sleep. Item 5 is now software-complete;
CHECKPOINT 3b has steps to flash. One more Termux blind spot surfaced at link:
`ControllerStore` had a header and a file format but no `.cpp` anywhere --
written on 2026-12-08. Full trail in docs/crossretro/changes.md.

---

## 2026-12-08, on a build machine

`pio run -e x4pro` and `pio run -e gh_release_x4pro` both **build and link
clean** (RAM ~59%, flash ~91%). The first compile found exactly the class of
error the run predicted, twice: Turbo's four display calls had no
`HalDisplay` methods to reach (the "no seam needed" note in LOCAL_SCOPE.md was
wrong; four forwarders added and the row corrected), and `peanut_gb_impl.c`
still sat behind Ink-boy's `CROSSINK_GAMEBOY` gate, which this fork never
defines, so every `gb_*` symbol was missing at link. A third fix, found by
reading: `saveCartRam()` could run on two tasks at once, so it is now
serialized by a save mutex. Full audit trail in docs/crossretro/changes.md.

---

# FINAL SUMMARY

## The one thing that matters most

**No firmware had been compiled when this run was written.** PlatformIO's ESP32
toolchains do not run on Android, so every line of device code written in this
run -- the whole Game Boy app, the turbo wiring, the SDK display API -- had never
been through a compiler for the target. The first `pio run -e x4pro`, on a build
machine on 2026-12-08, found two bugs (both fixed) and now builds and links
clean. Nothing has run on hardware. Everything below is written knowing that.

What IS proved is everything that could be run here: 116 host-test suites, and
the emulator cores actually executing a ROM.

## The final suite run

All 116 suites, after the last commit: **102 passed, 14 failed.**

The failure set was compared against the environmental baseline taken before
any CrossRetro code was written, rather than eyeballed:

- **13 of the 14 are the exact environmental set from the baseline** --
  `bugflow`, `cacheguard`, `checksh`, `freshness`, `fridge`, `gatepath`,
  `mergestate`, `portguard`, `pushguard`, `ship`, `study`, `submodules`,
  `xkcd`. Not one of them is new, and none is a code failure: they need an exec
  bit Android shared storage cannot give, or Docker, or pid visibility, or a
  wheel that does not build here.
- **`site` is the fourteenth, and it is this run's doing.** Three new shelf
  games with no card on the site. 297 checks, 3 failed, one per game.
- **Nothing regressed**: no suite that passed at the baseline fails now.

So the honest reading is: one real red, and it is a screenshot deliverable.

## Per item

| Item | State | Commits |
|---|---|---|
| 1. Setup and baseline | **done** | `c0d70513` |
| 2. Tic-tac-toe | **done** | `3836d685` |
| 3. Hangman | **done** | `3836d685` |
| 4. Game Boy app | **written, never compiled for ESP32** | `43fa9542` `b2dbd8a3` `8e3f5cc8` |
| 5. BLE gamepad | **software-complete** (2026-12-08): parser, decoder, scan, report dispatch, the 3a capture dump, radio lease, Controllers screen, learner and input merge. Never run on hardware -- CHECKPOINT 3a/3b. | SDK `a715d04` `3dbfc8b` `698732e` `70ec548` `12b5c49` + `3b268673` `61b70862` `cccf452b` |
| 6. Turbo mode | **done in software, unvalidated on hardware** -- state machine, gate, dialog, SDK API and the UC8279 register/waveform port, all host-tested and mutation-checked. `_diffWindow` deliberately not ported. | `d39fedcc` `a96abfba` + SDK `59ca9f8` `PENDING-SDK` |
| 7. Release prep | **done except the build and the tag** | `fab9cd2a` |

Nothing is on a `wip/` branch: no item failed an audit. Item 5 is the one
incomplete item, and it is incomplete in a way that is safe to ship -- a gamepad
that can be seen and decoded but not yet paired or mapped, which the Controllers
row says on screen.

Item 6 is now software-complete: turbo really does change the panel's
temperature, frame rate and waveform. What is NOT verified is the panel's
*response* -- the speed and the ghosting -- which only CHECKPOINT 4 can show.
Turbo stays off until a player turns it on, and it is gated to the one validated
controller variant.

## Pushed

- `crossretro/main` -> `hakarune/CrossRetro`
- `freeink-sdk` `gb/main` -> `hakarune/freeink-sdk`, always pushed FIRST so the
  superproject's pin resolves. Verified reachable, so `clone --recursive` works.

No tags pushed. No releases. No `gh`. No force-pushes.

## What to do on the build machine, in order

See CHECKPOINTS.md for the detail. The short version:

```bash
git clone --recursive https://github.com/hakarune/CrossRetro.git
cd CrossRetro && git checkout crossretro/main
git submodule update --init --recursive
pio run -e x4pro                 # EXPECT ERRORS: first ever compile of item 4
pio run -e gh_release_x4pro
./scripts_local/check.sh         # the real gate; never run whole in this env
scripts_local/sim.sh             # the simulator, also never run here
```

Then CHECKPOINT 1 (the baseline still reads) and CHECKPOINT 2 (the Game Boy
app). 3a, 3b and 4 need items 5 and 6 finished.

## Deferred to the build machine

| What | Why | Command |
|---|---|---|
| Every firmware build | no ESP32 toolchain on Android | `pio run -e x4pro`, `pio run -e gh_release_x4pro` |
| The simulator and every screenshot | needs a build | `scripts_local/sim.sh`, `scripts_local/sim-shot.sh` |
| `host-tests/site`'s three cards | a card needs a shot AND an honest alt text describing it | shoot, then add three `<article>` blocks |
| 13 suites that need an exec bit, Docker, or pid visibility | Android shared storage has no exec bit | listed under "Deferred to build machine" below |
| Judging turbo on the panel | the host test proves which bytes reach the panel, not what the panel does with them | CHECKPOINT 4 |
| The local release tag | a tag for an image that was never built | after `gh_release_x4pro` passes |

## One bug found by reading, not by a test

`applyTurboToDisplay()` took a `RenderLock`, and **that would have hung the
device on the way out of the Game Boy app.**

`activityManager.renderingMutex` is `xSemaphoreCreateMutex()` -- NOT recursive
-- and both `ActivityManager::exitActivity()` (ActivityManager.cpp:373) and
`ActivityManager::prepareForSleep()` (:613) call into the activity with that
lock already taken. So `onExit()` and `prepareForSleep()`, two of turbo's six
exit paths, would each have deadlocked on the second acquire.

Fixed with an explicit `lockHeld` parameter rather than something the function
works out for itself, because `RenderLock::peek()` reports that the mutex is
BUSY and not that this task owns it, so it cannot be used to decide. The two
callers that hold the lock pass `true` and say why at the call site.

Worth recording for two reasons: no host test on this machine could have caught
it (it needs FreeRTOS and two tasks), and it is the same shape as the rest of
the risk in items 4 and 6 -- code that reads correctly, compiles nowhere, and
only misbehaves on the device.

## Needs a decision from Trevor

1. **`host-tests/site` is RED and it is this run's doing.** Three new shelf
   games, no site cards. It is a screenshot deliverable, so it is deferred
   rather than failed, but it is the only non-environmental red.
2. **Multi-touch for the Game Boy app.** Only one finger works today, so B+A
   cannot be held by touch (the side keys cover it). The SDK can already do it;
   the blocker is that `normalizeTouchPoint()` is private and keyed to
   `BoardConfig`'s calibration. Three layers: an SDK accessor, a new
   `HalGPIO` seam, and a `MappedInputManager` seam. Worth doing, not done.
3. **A CrossRetro release must bump the PATCH, not the suffix.**
   `1.17.0-crossretro.0` parses as 1.17.0 under `sscanf("%d.%d.%d")`, so
   `v1.17.0-crossretro.1` would compare equal and never be offered.
4. **A pre-existing flake**, measured so it is not mistaken for a regression:
   the SDK's `testAutoReconnect` `isConnecting()` check fails about 1 run in 10,
   and it reproduces with this run's changes stashed.

## The environment, in one line

The repo lives on Android shared storage, which has **no exec bit**. That makes
`scripts_local/check.sh` unusable as the gate here -- its suite loop is
`[ -x "$suite/run.sh" ] || continue`, false for every suite, so it would skip
all 115 and still print a verdict. A stand-in runner honouring each shebang was
used instead. **The real `check.sh` has never run on this work.**

---

## Environment

| Thing | State |
|---|---|
| git / python3 | 2.56.0 / 3.14.10 |
| clang++ | 21.1.8 (aarch64-unknown-linux-android24). Host tests build and run. |
| uv | Installed this run (`pkg install uv`, 0.13.13). Recovered 2 suites. |
| rsvg-convert + pillow | Both present, so the Lucide icon generator RUNS here. |
| PlatformIO | **Not installed, and deliberately not installed.** ESP32 toolchains do not run on Android. |
| Host test build dir | `$TMPDIR` = `/data/data/com.termux/files/usr/tmp` (executable) |
| Repo location | `/storage/emulated/0/Programs/Github/CrossRetro` (Android shared storage) |

`~/github` is a symlink to `/storage/emulated/0/Programs/Github`, so the two
working directories given to this run are **the same checkout**. There is no
copy of the repo on the executable filesystem, and per the run's rules the repo
is not moved.

### Termux rules in force (override PLAN.md where they disagree)

- No firmware builds, no `pio run`, no simulator, no screenshots here. Each such
  acceptance check is recorded under "Deferred to build machine" with its exact
  command.
- Code is still written for the ESP32, following existing repo APIs and the
  patterns in `src/apps_local/`. Nothing here can catch an ESP32 compile error.
- Host tests do run here and must pass.
- Pushing is allowed this run: `crossretro/main` to `origin`, and the SDK
  submodule's `gb/main` to `hakarune/freeink-sdk` (submodule first).
- Never force-push, delete branches, push elsewhere, use `gh`, or flash a device.

### Shared-storage quirks hit

- **No exec bit, and it cannot be granted.** `./host-tests/<suite>/run.sh` fails
  with "permission denied". Worked around by invoking each suite through the
  interpreter its shebang names.
- **`scripts_local/check.sh` cannot be used as the gate here.** Its suite loop is
  `[ -x "$suite/run.sh" ] || continue` (line 708), which is false for every
  suite on shared storage, so it would skip all 110 and still print a verdict.
  A stand-in runner honours each shebang instead; see "How the suites were run".
- `git config core.fileMode false` set locally, so the missing exec bit does not
  show up as a diff on every tracked script.

### How the suites were run

The stand-in runner lives in this run's scratchpad, not in the repo (it is a
workaround for one machine, not a tool the fork should carry):

```sh
for name in host-tests/*/; do
  interp=$(head -1 "$name/run.sh" | sed -n 's|^#!\s*\(/\S*\).*|\1|p')
  case "$interp" in */bash) bash "$name/run.sh" ;; *) sh "$name/run.sh" ;; esac
done
```

## Setup

- **PLAN.md: RESOLVED.** Trevor moved the file out of Downloads and into the
  repository himself, which is why the working tree already held it when the
  first session started and why `/storage/emulated/0/Download/PLAN.md` was
  missing. The plan in the tree IS the intended file; the earlier deviation note
  is kept below for the record only. Original note: **that file did not exist**,
  and did not exist on a later recheck either; the whole of
  `/storage/emulated/0/Download` was listed and searched. The repo's
  working tree already held the new version, and both gates the run specifies
  pass on it: the H1 is the exact heading the run names (checked character for
  character, and not requoted here because it carries the one em-dash this file
  is not allowed to hold), and there is an
  "Unattended mode (overnight runs)" section at line 56. The content gate was
  therefore treated as satisfied and the run proceeded. Committed as `c244e068`.
  **What cannot be verified is that it is a byte copy of the intended file**,
  because there is no file to compare against. Flagged for Trevor.
- `termux-wake-lock` acquired (re-acquired on session restart).

## Baseline: the suites before any CrossRetro code

Run before touching anything, so every later failure can be attributed. All 110
suites: **99 passed, 14 failed**, and **13 of the 14 are environmental**.

The one real failure was `nodash`, and this run caused it. See below.

### Deferred to build machine: suites that cannot pass in Termux

Not failures of the code. Each needs something Android cannot give.

| Suite | Why | Command on the build machine |
|---|---|---|
| `cacheguard` | needs the exec bit | `host-tests/cacheguard/run.sh` |
| `checksh` | asserts `scripts_local/whose-gate.sh` is executable | `host-tests/checksh/run.sh` |
| `freshness` | asserts `scripts_local/tree_freshness.sh` is executable | `host-tests/freshness/run.sh` |
| `gatepath` | cannot execute `scripts_local/device-build-needed.sh` | `host-tests/gatepath/run.sh` |
| `mergestate` | asserts `scripts_local/merge_state.sh` is executable | `host-tests/mergestate/run.sh` |
| `pushguard` | asserts `.githooks/pre-push` is executable | `host-tests/pushguard/run.sh` |
| `ship` | asserts `scripts_local/ship.sh` is executable | `host-tests/ship/run.sh` |
| `submodules` | asserts `scripts_local/submodule_state.sh` is executable | `host-tests/submodules/run.sh` |
| `xkcd` | cannot execute `./test_layout.py` | `host-tests/xkcd/run.sh` |
| `bugflow` | its fake `check.sh` on PATH cannot be made executable | `host-tests/bugflow/run.sh` |
| `study` | its real checks PASS (111/119/7, 0 failed); the suite then dies on `mkdtemp: Permission denied` | `host-tests/study/run.sh` |
| `portguard` | Android does not let one process name the pid holding a port | `host-tests/portguard/run.sh` |
| `fridge` | `pydantic-core` has no aarch64-android wheel and will not build here | `host-tests/fridge/run.sh` |

`boardmigrate` and `relwatch` SKIP cleanly (they want Docker) and are counted as
passes, which is what they do on any machine without Docker.

`headerrow` and `wavelength` were in this list until `uv` was installed; both
pass now.

## Per-item status

| Item | Status | Commit |
|---|---|---|
| 1. Setup and baseline | **done, pushed** | `c0d70513` |
| 2. Tic-tac-toe | **done, pushed** | `3836d685` |
| 3. Hangman | **done, pushed** | `3836d685` |
| 4. Game Boy app | **written, pushed; NEVER COMPILED for ESP32** | `43fa9542` `b2dbd8a3` `8e3f5cc8` |
| 5. BLE gamepad support | **parser, decoder and scan done; connect and app screens not started** | SDK `a715d04` `3dbfc8b` |
| 6. Turbo mode | **done in software, unvalidated on hardware**; UC8279 register and waveform port landed | `d39fedcc` + SDK `59ca9f8` `PENDING-SDK` |
| 7. Release prep | **done except the build and the tag** | `fab9cd2a` |

## Pushed

Both pushes done, submodule first so the pinned SDK commit exists on GitHub
before CrossRetro references it:

- `freeink-sdk` `gb/main` -> `hakarune/freeink-sdk`, at `58ee439` (the commit the
  superproject already pinned). Verified reachable on the fork, so a
  `git clone --recursive` resolves.
- `crossretro/main` -> `hakarune/CrossRetro`, at `35b000a5`.

Items 1 to 3 were reviewed inline before the push rather than by subagents: an
earlier attempt ran three auditor subagents in parallel, they were killed by a
session restart before reporting, and the spend bought nothing.

### What the inline review confirmed

- Item 1: one OTA source and it is CrossRetro's; the five remaining
  `ma-r-s/crossplay` hits in `src/` are three content-pack downloads, one
  comment and one footer link, none of which drives a firmware update; the
  submodule pin is unchanged by this run; `[crossretro] version` parses as
  1.16.1 under `sscanf("%d.%d.%d")` and `[crossplay]` is still present for
  `host-tests/release`.
- Items 2 and 3 cost **zero** new upstream code seams. The only file they touch
  outside `src/apps_local/`, `host-tests/`, `tools_local/` and `docs/` is
  `README.md`, which LOCAL_SCOPE.md already lists as fork identity and which
  `host-tests/docsclaims` and `host-tests/site` both require a row in.
- Suites at the push: tictactoe 297914, hangman 34942, ui 103762, devreport 418,
  release 119, brand 47, homeshelf 175, shelfhidden 79, docsclaims 135,
  nodash, vendored, fittedtitle, typefold, fmtwidth, forkoverrides, ci,
  papermono, picco -- all 0 failed. Plus the gameboy suite (below).

### Two findings from the review

1. **`host-tests/site` is RED and it is this run's doing.** Every shelf game
   needs an `<article>` on `site/index.html` whose `<h3>` is the title and whose
   body carries an `assets/shots/` image. TIC TAC TOE and HANGMAN have none.
   This is a SCREENSHOT deliverable and so deferred: the card convention in that
   file is a detailed alt text describing the actual rendering, and writing one
   for an image that does not exist would be inventing it. See "Deferred to
   build machine".
2. **A CrossRetro release must bump the PATCH, not the suffix.** Item 7 did
   bump it, to **1.17.0-crossretro.0**, so this is now a standing rule rather
   than an open task: `1.17.0-crossretro.0` parses as 1.17.0 under
   `sscanf("%d.%d.%d")`, so a later release tagged `v1.17.0-crossretro.1` would
   also parse as 1.17.0, compare equal, and never be offered. The suffix after
   the three numbers is decorative. Move one of the numbers per release.

## Item 1: setup and baseline

Done, except where noted.

1. `origin` already points at `https://github.com/hakarune/CrossRetro.git`, so the
   fork step was a no-op as the plan allows.
2. `.gitmodules` repointed to `https://github.com/hakarune/freeink-sdk.git`,
   branch `gb/main`. **Deviation from the plan's wording:** the plan says to keep
   `fix/sd-free-space` as the base. The superproject does not pin that branch; it
   pins `58ee439`, which descends from CrossPlay's 1.16.0 SDK pin. `gb/main` was
   branched from **the pinned commit**, which is what keeps the SDK content
   byte-identical to what CrossPlay builds against. Branching from
   `fix/sd-free-space` (`770e704`) instead would have silently changed the SDK
   under the firmware. The recorded gitlink is unchanged.
3. OTA repointed. The URL list is `src/network/ReleaseSources.h`; `OtaUpdater.cpp`
   carries the comment. One source now, `hakarune/CrossRetro`'s
   `releases/latest`. CrossPlay's site source is dropped rather than repointed,
   for two independent reasons: it answers with CrossPlay's releases, and it is
   somebody else's host to be sending this fork's device reports to.
   `host-tests/devreport` was updated to pin the two facts that survive a source
   being added (every source names CrossRetro; no source is a host the device
   reports to) rather than one literal URL. 418 checks, 0 failed.
4. Version suffix: new `[crossretro] version` in `platformio.ini`, used by
   `[env:x4pro]` and `[env:gh_release_x4pro]`. Item 1 set it to
   `1.16.1-crossretro.0`; **item 7 later bumped it to `1.17.0-crossretro.0`**, which
   is the current value.
   The numbers lead and the tag follows because `OtaUpdater::isUpdateNewer()`
   parses both sides with `sscanf("%d.%d.%d")` and refuses a tag that does not
   give three numbers. `[crossplay]` is left alone on purpose:
   `host-tests/release` reads that key by name to gate CrossPlay's release notes,
   so moving it now would red-gate a suite over notes CrossRetro has not written.
   **Carrying that gate over is item 7's job**, and it is the one loose end item
   1 leaves.
5. `LOCAL_SCOPE.md` seam table updated: the `OtaUpdater.cpp` row now names
   `ReleaseSources.h` beside it and says what CrossRetro changed and why, and the
   `platformio.ini` row records the `[crossretro]` section.

### The `grep -r "ma-r-s/crossplay" src/` acceptance check

It is **not** empty, and it is still satisfied. What is left does not drive
updates:

- `trivia/TriviaActivity.cpp`, `wallpapers/WallpapersActivity.cpp`,
  `xkcd/XkcdActivity.cpp`: content pack downloads (`pack.dat`, `pack.json`,
  `wallpapers.dat`). Data for three apps, hosted on CrossPlay's releases. They
  are not firmware and cannot flash anything.
- `xkcd/XkcdActivity.cpp:190`: a comment citing an upstream issue.
- `src/network/html/shared/Footer.html.inc`: a "Project" link in the web portal
  footer.

Repointing the pack URLs at CrossRetro would break all three apps, because
CrossRetro publishes no packs. Left as they are, and recorded here so the next
reader does not have to re-derive it.

### The one real baseline failure, and the fix

`nodash` forbids the unicode em-dash in every fork-owned text file. It is
Trevor's standing rule and the suite exists because the rule was broken
repeatedly. This run's own setup commits broke it again:

- `PROGRESS.md` had four. Rewritten without them; the fork uses `--` everywhere.
- `PLAN.md` has exactly one, in its H1. That heading is a **checked constant**:
  this run's setup verifies the first line against an exact string and stops if
  it differs, and that string carries the character. Rewriting it would break the
  gate that proves the plan in the tree is the plan that was handed over, so
  `PLAN.md` was added to the suite's `ALLOWED` set with that reason written
  beside it, which is the form that list requires. The heading is not requoted
  anywhere else in the fork's own prose, this file included.

### Deferred to build machine (item 1)

| Acceptance check | Command |
|---|---|
| Clean `x4pro` build | `pio run -e x4pro` |
| **The whole Game Boy app's first compile** | `pio run -e x4pro` -- the app has never been through an ESP32 compiler; expect errors here first |
| Game Boy simulator run with a test ROM | `scripts_local/sim.sh`, then the shelf, GAME BOY |
| **Site cards for TIC TAC TOE, HANGMAN and GAME BOY** (makes `host-tests/site` green) | `scripts_local/sim-shot.sh` each game, save to `site/assets/shots/{tictactoe,hangman}.png`, then add an `<article class="card">` to `site/index.html` with the shot, a `<span class="tag">Game</span>`, an `<h3>` that is exactly the shelf title, and an alt text describing the shot |
| The release env also builds | `pio run -e gh_release_x4pro` |
| Simulator boots to Home | `scripts_local/sim.sh` |
| The full gate, including device builds | `scripts_local/check.sh` |

## Item 4: the Game Boy app

Written and pushed, in three commits: the vendored cores plus their host tests
(`43fa9542`), the cartridge/save/settings/library logic (`b2dbd8a3`), and the
app (`8e3f5cc8`).

**Nothing in it has been compiled for the ESP32.** That is the single most
important fact about this item. What IS verified here:

- the two emulator cores run: a synthetic CGB ROM for 900 frames with
  byte-identical state between a run that composes every frame and one that
  skips most, all 65,536 colours through the luminance tables, and CgbDither
  byte-identical to the per-pixel Floyd-Steinberg it replaced;
- the app's own logic, 1,092 checks: ROM bank counts, battery-backed cartridge
  types exhaustively, save-path derivation, the settings file across all five
  format versions, and the library's row-to-ROM conversion;
- the three screens, through `host-tests/ui`.

What is NOT verified is a single line of the device glue: the emulator task,
the frame handoff, the dither into the panel framebuffer, the touch layout, the
SD reads. `pio run -e x4pro` is where that starts.

### Deliberate deviations from Ink-boy

| What | Why |
|---|---|
| One activity with a screen enum, not two activities | No parameterised activity push here, and every multi-screen app in this fork is one activity. Avoids an ActivityManager edit. |
| Settings via `HalFile`, not raw `FsFile` | AGENTS.md requires it; SdFat is not thread-safe and this app runs a second task. |
| A fatal core error shows an error screen | Ink-boy calls `ESP.restart()`. A reader that reboots over a bad cartridge loses whatever else it was doing. |
| `char battery[16]`, was 8 | `host-tests/fmtwidth` caught it: `"%u%%"` can print twelve characters. |
| No `TouchRegistry` | CrossInk-only, and the activity hit-tests its own controls anyway. |
| No perf log | It measured the fast-refresh paths through `lastRefreshTimings` and logged against `AppVersion`, neither of which exists here. Item 6 owns refresh measurement. |

### The known gap: one finger at a time

The touch controls read a SINGLE contact, so B and A cannot be held together by
touch; the two side keys are how you hold a button while a finger is on the
D-pad. PLAN.md task 6 asks for a D-pad plus side keys mapped to A/B, which is
what was built, so this is within scope -- but Ink-boy does better and the
hardware can.

The capability is already in this fork's SDK: `InputManager::supportsMultiTouch()`
and `getTouchSnapshot()` report up to four contacts. What stops it being a
one-line addition is that the snapshot carries RAW controller coordinates, and
`InputManager::normalizeTouchPoint()` -- which maps them into the 0..1 frame
every other touch accessor uses, against `BoardConfig::ACTIVE.touch`'s per-board
calibration -- is **private**. Normalising in the app would duplicate that
calibration and drift from it.

Doing it properly costs three layers:

1. `freeink-sdk` (`gb/main`, which this fork owns): a public accessor returning
   the contacts already normalised.
2. `lib/hal/HalGPIO.{h,cpp}`: surface it. **A new seam row in LOCAL_SCOPE.md.**
3. `src/MappedInputManager.{h,cpp}`: `getTwoFingerTouch()` / `getOneFingerTouch()`.
   This file is ALREADY a seam (it carries `swallowCurrentTouch()`), so this
   extends an existing row rather than adding one.

Ink-boy's own implementations of (3) are a direct model, though its snapshot
struct spells the contacts differently (`contacts[i].nx` against this fork's
`points[i].point`).

## Item 5: BLE gamepad

**The parser half is done and proved. The radio half is not started.**

### Done: the report map (SDK `gb/main`, commit `a715d04`)

`libs/network/BleKeyboardHost/{include,src}/HidGamepad.*` -- freestanding
C++17, no NimBLE and no Arduino, so a descriptor's bytes can be checked against
the layout they describe with no radio. 309 checks in `host-tests/gameboy`.

Why a parser at all: the existing `BleKeyboardHost` decodes KEYBOARD reports,
where the boot protocol fixes the layout. A gamepad has no such agreement, and
the only thing that says where its buttons are is the descriptor it publishes.
Parsing it is what makes a pad nobody has seen work without a per-device table.

The cases it handles, each because a real descriptor contains it: report IDs
with a separate bit position each; Constant padding, which occupies bits and
must advance the offset; the usage PAGE and not just the number; Gamepad and
Joystick collections but not Mouse or Keyboard; sign-extended Logical Minimum;
axes scaled to one symmetric range; and the three different hat ranges pads
actually use.

Mutation-checked, four mutations. Three died at once; the fourth survived and
exposed a test passing for the WRONG REASON -- the vendor-collection case was
caught by the collection gate, not the usage-page gate -- so a descriptor with
a vendor field inside the gamepad collection was added and it now dies.

### Done: the scan (SDK `3dbfc8b`)

The host listed keyboards only: HID service `0x1812` or appearance `0x03C1`. A
gamepad is neither, and several pads -- the Stadia among them -- advertise an
APPEARANCE with no HID service UUID in the primary advertisement, so they never
reached the list and could not be picked at all.

- `isHidAppearance()` accepts keyboard `0x03C1`, joystick `0x03C3` and gamepad
  `0x03C4`.
- `kMaxDiscovered` 24 to 32. A gamepad scan runs in a room full of phones,
  earbuds and beacons, and the pad is often the WEAKEST thing in it, so the
  evict-the-weakest rule was protecting the nearest device rather than the
  interesting one. About 480 bytes.
- `sortDevicesByRssi()` for the picker, called once before drawing rather than
  during the scan: reordering a list under a finger is how a tap opens the
  wrong device.
- Unnamed HID advertisers already worked (the filter lets `hid` through without
  a real name, and the name falls back to the address), so that part of the
  task needed no change.

The harness gained `fakeble::advertiseAs()` and the advertised-device stub a
settable appearance, RSSI and HID-service flag, which is what a test needs to
advertise an appearance-only gamepad. **The scan tests themselves are not
written yet** -- the ingredients are in place, the assertions are not.

### A PRE-EXISTING FLAKE in the SDK's BLE suite

`testAutoReconnect`'s `isConnecting()` check
(`test_ble_keyboard_host.cpp:185`) fails about **one run in ten**. It is
timing-dependent: `peerDisconnect()`, `advanceMillis()`, `poll()`, against the
connection task.

Measured, because a flake that looks like a regression wastes somebody's
afternoon: 1 of 12 runs at `a715d04` with the scan changes stashed, and 1 of 10
with them applied. **Pre-existing, not introduced by this run.** Worth fixing;
not fixed here.

### Done: report dispatch (SDK `70ec548`) and the 3a dump (`12b5c49`)

The layout is parsed from the real device's report map at connect
(`onReportMapIngest`), and every notified report is decoded through it.
`hasGamepad()`, `gamepadLayout()` and `popGamepadState()` are the app's view.
807 checks in the SDK's BLE suite.

One latest-state slot rather than a ring, deliberately: a key is an EDGE and a
dropped one is a lost keystroke, so the keyboard keeps its ring; a gamepad is
LEVEL state and a dropped frame is superseded 8ms later. The changed flag is
LATCHED so two identical frames cannot clear a change the app never saw, and a
dropped link clears the layout AND the state. Both mutation-checked.

**And the report-map dump CHECKPOINT 3a needs**, which did not exist: the host
printed its parsed hints but never the descriptor bytes, so the capture step
could not be carried out at all. It now prints as a pasteable C array, for
every device rather than only recognised pads -- a pad the parser does not
recognise is exactly the one worth capturing.

### Task 3 was mostly already done, and the plan did not know

Audited in the source rather than assumed. Already implemented before this run:

- bond and encrypt BEFORE subscribing (`secureConnection()` at line 498,
  `setupHid()` at 506)
- subscribe to every Input Report characteristic, CCCD per characteristic
  (a loop over `getCharacteristics(true)` calling `subscribe(true, ...)`)
- report protocol mode (writes 1 to `0x2A4E`)
- connection params (`setConnectionParams(12, 24, 0, 800)`)
- retry with backoff (`kReconnectBackoffMs` 4000, 6 attempts)

So the real gap in task 3 was the dump. The connect TIMEOUT is left at 8000ms:
the plan asks for "a longer" one, but raising it affects every page turner and
there is no Stadia here to measure against. One constant,
`kConnectTimeoutMs`, if 3a shows connects timing out.

### Not started: the rest of the radio

1. **~~The gamepad event callback~~** -- done, see above.
3. **Connect robustness**, which is what the Stadia's repeated failures are
   about: encrypt and bond BEFORE subscribing, write a CCCD for every Input
   Report characteristic, use report protocol mode, a longer connect timeout
   with backoff, and a debug log at every step.
4. **The app half** -- a Controllers screen in Game Boy settings, per-controller
   button mapping with Stadia and Xbox defaults, auto-reconnect, the input
   merge, and hand-back to page-turner mode on exit.
5. **Radio-ownership tests** using `test/FakeRadio`.

### The descriptor is still constructed, not captured

`host-tests/gameboy/descriptors/` holds three descriptors and its README says
plainly which is which. `stadia_shaped.h` is **built from public descriptions,
not captured from a device** -- PLAN.md allows exactly that until CHECKPOINT
3a. So the tests prove the parser handles the SHAPES a pad of that kind uses;
they do not prove a Stadia works. The suite names those tests `...Shaped...` so
the two claims cannot be confused.

CHECKPOINT 3a is the capture, and CHECKPOINTS.md has the steps.

## Item 5, continued: the radio lease and the controller mapping

Written after the final summary above was first assembled, so read these two
sections as part of item 5 rather than as an appendix.

### The gamepad radio lease (`3b268673`)

PLAN.md's "one radio, one owner", and the acceptance host test the plan asks
for ("entering and leaving the game restores page-turner mode").

The problem: the Game Boy app needs the radio on a screen where every one of
the page turner's conditions is false. Not reading. Possibly no remote ever
chosen. Possibly the page turner switched off entirely. And a player who takes
40 seconds to find their controller's pairing button looks exactly like a
reader lying idle on a table, which is what `kIdleOffMs` exists to switch off.
Any one of those would take the radio away mid-play.

So the app borrows the radio and says so, through three calls in
`lib/BlePageTurner/include/BlePageTurner.h`:
`takeRadioForGamepad()`, `releaseRadioForGamepad()`, `gamepadLeaseHeld()`.

**A lease overrides POLICY and never PHYSICS.** That line is the design:

| Stops applying under a lease | Still wins over a lease |
| --- | --- |
| not reading | the heap rules (no lease makes the stack fit) |
| no remote chosen | a card handed to USB |
| the page not painted | |
| the user's page-turner setting | |
| the idle timer | |

Both halves are asserted. The heap half needed a direct `radioVerdict` test,
because the Runtime's `heapInputs()` never carries the lease at all -- so at
the Runtime layer alone, a mutant that let a lease override the heap phases is
EQUIVALENT, and only a policy-level test can kill it.

The lease does not survive the app. `releaseRadioForGamepad()` stops the radio
rather than handing it over warm, because the stack is still bonded and
subscribed to a gamepad and the reader's remote needs its own start.
`beforeSleep()` drops a lease unconditionally -- a lease outliving its app would
leave the reader's radio owned by a game that is gone, with nothing left to
give page-turner mode back.

One behaviour change outside the lease: `pair()` required `config->enabled`, so
the Controllers screen could not have paired a controller for a player who does
not use a page turner. It now also accepts a held lease.

145/145 in the suite, with all 131 pre-existing tests unchanged.
Mutation-checked, 9 mutants, all caught.

### Controller mapping, the learner and the input merge (`61b70862`, `cccf452b`)

`src/apps_local/gameboy/ControllerMap.{h,cpp}`, freestanding, 337 host checks.

The split that matters: `parseGamepadReportMap` already answered "where in the
report are the buttons", which is the pad's business and not negotiable. This
answers "which of them does the player want to be A", which is a preference.
Keeping them apart is what lets an unknown pad work with a mapping a player
makes in thirty seconds.

- **Default tables** for Stadia and Xbox BLE, plus a generic fallback so an
  unknown pad is still playable. **Constructed from public descriptions**, the
  same standing as `descriptors/stadia_shaped.h`; nobody has held either pad
  against this code, and CHECKPOINT 3a is expected to change one of them. The
  header says so at length, because a default presented as a fact is worse than
  no default.
- **`MapLearner`**, the "press the button for A" flow. Rising edges only, and
  never a button already used: without the first, one held press fills every
  remaining input in four reports; without the second, a player who presses the
  same button twice silently loses an input.
- **`fromGamepad()`**, which ORs mapped direction buttons with the hat and
  stick rather than replacing them, and **`merge()`**, which is OR so that
  touching the screen cannot switch the controller off.

`ControllerStore.{h,cpp}` is implemented (the `.cpp` was written on 2026-12-08
after the link found it missing) and host-tested. Its header records the
decision behind it: mappings go in a file of their own rather than in the
per-colour settings file, because the same pad drives a `.gb` and a `.gbc` and
storing it twice would let the two copies disagree.

Two things the mutation pass found, both worth keeping in view:

1. **A real bug.** `advance()` re-took the button baseline for every question,
   and the comment claimed that stopped a held button answering twice. It did
   not -- `lastButtons_` already records held buttons, so the edge rule covered
   that alone. What the reset actually did was eat a legitimate press: a player
   who releases A and presses B between two samples sends ONE report with B
   down and A up, and the baseline threw it away. Fixed in `cccf452b`.
2. **A false green.** A mutant reported "caught" whose search string had been
   mangled by shell quoting, so no mutation was ever applied. Re-run from a
   Python driver, where a missed anchor asserts rather than passing silently.
   It is genuinely caught. The lesson is in `docs/crossretro/agents.md`.

15 mutants over the two commits, 13 caught, 2 documented as unreachable (one
provably equivalent, one a guard no test can reach from the current tables).

## Item 6: turbo mode

**Half done, and the half that is done is the half with teeth.**

Done, and host-tested (1088 checks in `host-tests/gameboy`, 103887 in
`host-tests/ui`):

- `GameBoyTurbo.h`, the state machine. It keeps FOUR facts apart that a single
  bool conflates: the panel is validated, the player's preference, the warning
  has been acknowledged, and **the panel is being driven right now**. Only the
  last one ever reaches the display, and the only thing that can make it true
  is being told the emulator screen is live.
- Every exit PLAN.md names drops it: quit, the in-game menu, sleep, low
  battery, a crash, an OTA start. They are one function called from six places
  rather than six places each remembering to clear a flag, and the test walks
  all seven entry points and asserts the driving stops while the PREFERENCE
  survives. Mutation-checked: making `onSleep()` a no-op fails the suite.
- Reset at boot is structural, not a step: nothing persists `driving`, so a
  fresh `Turbo` is never driving and a crash mid-game cannot carry it over.
- The confirm dialog with PLAN.md's exact wording, shown once. Cancel counts as
  having READ the warning, so it is not shown again, and Back out of the dialog
  is a cancel rather than a dismissal.
- The panel gate: an enabled preference carried to an unvalidated panel is
  DROPPED, so a card moved between two readers cannot silently arm turbo on the
  one that was never validated. The settings row greys out and names the panel
  it found (`NOT SUPPORTED ON THIS SCREEN (SSD1677-00)`) rather than hiding.
- `goTo()` is the single chokepoint: every screen change arms or drops turbo, so
  there is no path that enters the emulator without arming it.

### Also done: the SDK API (`59ca9f8`)

- `EpdBus::setSpiHz()`, public beside `begin()`.
- `PanelDriver`: `setFastRefreshTuning`, `setFastRefreshDuScale`,
  `setFastRefreshDiffWindow`, `RefreshTimings` and `lastRefreshTimings` --
  **all no-ops by default**, which IS the plan's "defaults are untouched"
  guarantee: stock is all zeroes, so a caller restores stock by passing zeroes
  rather than remembering the old values.
- `FreeInkDisplay`: five forwarders. `setDisplaySpiHz(0)` restores the driver's
  own clock through `PanelDriver::spiHz()`.
- `applyTurboToDisplay()` now calls the real API under a `RenderLock`, with
  Ink-boy's measured preset (`PLL 0x0F`, DU scale 40%, SPI 20MHz).

All eight display host suites pass: bus, pro, uc8279, text_aa, picco,
uc8253_murphy, uc8253_power, uc8279c_a4.

**No `HalDisplay` seam was needed.** PLAN.md item 6 task 3 predicted one;
`display` is already a global the app can use, so the four calls live in one
fork-owned function. Recorded in LOCAL_SCOPE.md precisely because the plan
predicted a seam and there is none.

### The UC8279 driver implementation: PORTED

The TSSET/PLL register writes and the scaled DU waveform now live in
`freeink-sdk/.../src/driver/Uc8279X4Driver.{h,cpp}`, so turbo is a real panel
change rather than a no-op. It was held back earlier in this run on the belief
that it could not be tested here; that was wrong. `test/host/run_pro.py`
compiles the driver, and the fake `EpdBus` records every command byte and
payload, which makes PLAN.md's own acceptance criterion -- "with turbo off the
auditor diffs the refresh calls made" -- directly testable.

What was ported:

- **TSSET**, the forced temperature, tunable for Fast refreshes only.
- **PLL**, the frame rate. Stock never writes PLL in `startBwRefresh` at all,
  so the write is gated on a `_pllWritten` cache whose resting value is 0,
  meaning "whatever `begin()` wrote". With turbo off nothing is written and the
  refresh is byte-for-byte what it was before the patch. Leaving a game writes
  `_cfg.pll` back exactly once, not on every pass.
- **The scaled DU bank.** `loadScaledDuLut()` uploads `kUc8279X3_BwDu` -- which
  this fork already had, in `src/lut/Uc8279X3Luts.h` -- with each phase's frame
  count scaled, levels and repeats untouched.
- **The PSR REG bit**, which stock CLEARS to select the panel's built-in
  waveform. It is kept only when a scaled bank was just loaded, because
  otherwise the panel ignores the upload and silently runs the OTP waveform --
  a turbo that did nothing.

Everything is Fast-refresh-only. A full refresh during a game -- the periodic
de-ghost, or turbo's own cleaning pass -- runs the panel's waveform at the
panel's rate, which matters because that is the refresh whose job is to undo
DU's ghosting.

**Why scaling this bank needs no DC repair.** The driver's `makeQualityBank()`
goes to real trouble after time-scaling the four-grey waveform: it nudges
phases until the VSH and VSL frame counts cancel again, because a naive cut
breaks DC balance. `loadScaledDuLut()` does none of that, and the reason is
measurable: every table in the DU bank drives **at most one rail**, so there are
no opposing phases for scaling to unbalance. Scaling shrinks each table's charge
while keeping its sign -- strictly less DC stress than stock. A test asserts the
single-rail property, so a future bank that drives both rails fails loudly
instead of quietly cooking the panel.

Tests, in `test/host/test_pro.cpp`:

| Test | What it pins |
|---|---|
| `testTurboOffIsByteIdenticalToStock` | stock vs all-knobs-zero traces equal command-for-command and byte-for-byte, PLUS the literal stock bytes (TSSET `0x5A`, no PLL write, no bank, PSR REG clear, CDI `0xD7`) |
| `testTurboOnChangesExactlyTheRegistersItShould` | each knob moves only its own register |
| `testAFullRefreshIsStockEvenWithTurboConfigured` | turbo is Fast-only |
| `testTheScaledDuBankKeepsLevelsAndShortensPhases` | levels and repeats preserved, phases shortened, 100% is a no-op |
| `testTheDuBankIsSingleRailSoScalingCannotUnbalanceIt` | the DC-stress argument above |
| `testTheStockFrameRateComesBackAfterTurbo` | leaving a game restores `_cfg.pll`, exactly once |

A trap worth recording: the FIRST refresh after `begin()` is promoted to a full
clear, so a test that measures it is not measuring a Fast refresh at all. The
first version of these tests did exactly that and passed while proving nothing.
`refreshTrace()` settles with one refresh before measuring.

Mutation-checked, 8 mutants: tuned TSSET ignored, PLL guard removed, PLL cache
never updated, PSR REG bit not kept, each of the three `fast` guards dropped,
and the levels/repeats guard dropped. Seven caught. The eighth is recorded in
the test as a deliberate survivor: dropping `if (pos < 1 || pos > 4) continue;`
is behaviourally EQUIVALENT on this bank, because every level and repeat byte
in `kUc8279X3_BwDu` has low six bits of 0 or 1 and scaling only moves a byte
above 1. The guard stays because it is what makes the function safe for a bank
that is not this one, and the test says so, so it does not get "simplified"
away later on the strength of a green suite.

#### Still NOT ported, on purpose

- **`_diffWindow`**, Ink-boy's changed-rectangle refresh. It is an independent
  second implementation of behaviour this fork already has in
  `displayWindow()`, and merging two changed-rectangle paths at register level
  needs the panel to judge. The SDK API and the app's call site both exist and
  are no-ops; turning it on is a one-line driver change. `GameBoyActivity.cpp`
  says so at the call.
- **`pulseScan` / `pulseFinish` / `endPulseDrive`.** PLAN.md says port them
  "only if the emulator actually uses them", and Ink-boy's Game Boy sources
  reference none of them.
- **The refresh timing instrumentation.** `lastRefreshTimings` stays the base
  class's no-op: the members needed `micros()`, which is not available in the
  driver header here.

The measured prize, from Ink-boy's own notes: the DU waveform at 40% of frames,
PLL `0x0F`, SPI at 20MHz instead of 10, taking a refresh from ~680ms to ~276ms.
About 1.3 updates a second to about 3. **None of that is verified here** -- the
host test proves which bytes go to the panel, not what the panel does with
them. CHECKPOINT 4 is the only way to confirm the speed and judge the ghosting.

## Item 7: release prep

Done: `[crossretro] version` bumped to **1.17.0-crossretro.0**,
`docs/crossretro-release-notes.md` written, and the README section the plan asks
for (Custom .bin install, `/Games/GB/`, `/Games/hangman/`, Stadia pairing,
Turbo).

`docs/crossretro-release-notes.md` is a THIRD notes file on purpose, not an edit
of CrossPlay's `release-body.md`: that one is gated by `host-tests/release`
against `[crossplay] version` and rewritten by `release_notes.py`, so
overwriting it would break the gate and claim CrossPlay's release as CrossRetro's.
`docs/README.md` records that (docsclaims requires every doc in that directory
to be named there).

The notes and the README both say what does NOT work rather than describing the
finished feature: gamepads are not-yet-working (parser and scan only) and Turbo
does nothing (no driver half). Shipping notes that imply otherwise is how a
release page becomes a support queue.

NOT done, and both deliberately:

- **`pio run -e gh_release_x4pro`** -- no ESP32 toolchain here.
- **The local tag.** PLAN.md says tag locally and do not push. A tag naming a
  version whose firmware has never been compiled would point at an image that
  does not exist, so it belongs on the build machine after the build passes.

## Needs Trevor

- **`/storage/emulated/0/Download/PLAN.md` never existed.** The plan in the tree
  passes both specified gates but cannot be proved a byte copy. If the intended
  file differs, say so and the run's output will need re-reading against it.
- **`[crossplay]` vs `[crossretro]` version split** (item 1 task 4 above). Item 7
  has to decide whether CrossRetro's release notes gate moves onto `[crossretro]` or
  whether `host-tests/release` is retargeted.
