# PROGRESS.md -- CrossBoy unattended run

Run started 2026-12-05, unattended mode, in Termux on Android (aarch64).

## Environment

| Thing | State |
|---|---|
| git / python3 | 2.56.0 / 3.14.10 |
| clang++ | 21.1.8 (aarch64-unknown-linux-android24). Host tests build and run. |
| uv | Installed this run (`pkg install uv`, 0.13.13). Recovered 2 suites. |
| rsvg-convert + pillow | Both present, so the Lucide icon generator RUNS here. |
| PlatformIO | **Not installed, and deliberately not installed.** ESP32 toolchains do not run on Android. |
| Host test build dir | `$TMPDIR` = `/data/data/com.termux/files/usr/tmp` (executable) |
| Repo location | `/storage/emulated/0/Programs/Github/CrossBoy` (Android shared storage) |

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
- Pushing is allowed this run: `crossboy/main` to `origin`, and the SDK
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

- **PLAN.md replacement: deviation, carried over from the first session.** The
  new plan was specified at `/storage/emulated/0/Download/PLAN.md`. **That file
  does not exist**, and does not exist on this session's recheck either; the
  whole of `/storage/emulated/0/Download` was listed and searched. The repo's
  working tree already held the new version, and both gates the run specifies
  pass on it: the H1 is the exact heading the run names (checked character for
  character, and not requoted here because it carries the one em-dash this file
  is not allowed to hold), and there is an
  "Unattended mode (overnight runs)" section at line 56. The content gate was
  therefore treated as satisfied and the run proceeded. Committed as `c244e068`.
  **What cannot be verified is that it is a byte copy of the intended file**,
  because there is no file to compare against. Flagged for Trevor.
- `termux-wake-lock` acquired (re-acquired on session restart).

## Baseline: the suites before any CrossBoy code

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

| Item | Status |
|---|---|
| 1. Setup and baseline | in progress |
| 2. Tic-tac-toe | in progress (core, brain, flow and host test written) |
| 3. Hangman | not started |
| 4. Game Boy app | not started |
| 5. BLE gamepad support | not started |
| 6. Turbo mode | not started |
| 7. Release prep | not started |

## Item 1: setup and baseline

Done, except where noted.

1. `origin` already points at `https://github.com/hakarune/CrossBoy.git`, so the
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
   carries the comment. One source now, `hakarune/CrossBoy`'s
   `releases/latest`. CrossPlay's site source is dropped rather than repointed,
   for two independent reasons: it answers with CrossPlay's releases, and it is
   somebody else's host to be sending this fork's device reports to.
   `host-tests/devreport` was updated to pin the two facts that survive a source
   being added (every source names CrossBoy; no source is a host the device
   reports to) rather than one literal URL. 418 checks, 0 failed.
4. Version suffix: new `[crossboy] version = 1.16.1-crossboy.0` in
   `platformio.ini`, used by `[env:x4pro]` and `[env:gh_release_x4pro]`.
   The numbers lead and the tag follows because `OtaUpdater::isUpdateNewer()`
   parses both sides with `sscanf("%d.%d.%d")` and refuses a tag that does not
   give three numbers. `[crossplay]` is left alone on purpose:
   `host-tests/release` reads that key by name to gate CrossPlay's release notes,
   so moving it now would red-gate a suite over notes CrossBoy has not written.
   **Carrying that gate over is item 7's job**, and it is the one loose end item
   1 leaves.
5. `LOCAL_SCOPE.md` seam table updated: the `OtaUpdater.cpp` row now names
   `ReleaseSources.h` beside it and says what CrossBoy changed and why, and the
   `platformio.ini` row records the `[crossboy]` section.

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

Repointing the pack URLs at CrossBoy would break all three apps, because
CrossBoy publishes no packs. Left as they are, and recorded here so the next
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
| The release env also builds | `pio run -e gh_release_x4pro` |
| Simulator boots to Home | `scripts_local/sim.sh` |
| The full gate, including device builds | `scripts_local/check.sh` |

## Needs Trevor

- **`/storage/emulated/0/Download/PLAN.md` never existed.** The plan in the tree
  passes both specified gates but cannot be proved a byte copy. If the intended
  file differs, say so and the run's output will need re-reading against it.
- **`[crossplay]` vs `[crossboy]` version split** (item 1 task 4 above). Item 7
  has to decide whether CrossBoy's release notes gate moves onto `[crossboy]` or
  whether `host-tests/release` is retargeted.
