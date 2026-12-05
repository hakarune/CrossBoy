# PROGRESS.md — CrossBoy unattended run

Run started 2026-12-05, unattended mode, in Termux on Android (aarch64).

## Environment

| Thing | State |
|---|---|
| git / gh / python3 | 2.56.0 / 2.103.3 / 3.14.10 |
| clang++ / g++ | clang 21.1.8 (aarch64-unknown-linux-android24) — host tests build and run |
| PlatformIO | **Not installed, and deliberately not installed.** ESP32 toolchains do not run on Android. |
| Host test build dir | `$TMPDIR` = `/data/data/com.termux/files/usr/tmp` (executable) |
| Repo location | `/storage/emulated/0/Programs/Github/CrossBoy` (Android shared storage) |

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

- **No exec bit.** `./host-tests/<suite>/run.sh` fails with "permission denied".
  Workaround: invoke as `sh host-tests/<suite>/run.sh`. Applies to every
  `scripts_local/` and `host-tests/` script in this run.
- `git config core.fileMode false` set locally, so the missing exec bit does not
  show up as a diff on every tracked script.

## Setup

- **PLAN.md replacement — deviation.** The new plan was specified at
  `/storage/emulated/0/Download/PLAN.md`. **That file does not exist**; searched
  all of `/storage/emulated/0` for `PLAN*.md` and for any file containing
  "CrossBoy" and found none outside the repo. The repo's **working tree** already
  held the new version, uncommitted: 397 lines, first line
  `# PLAN.md — CrossBoy for the Xteink X4 Pro`, with the
  "Unattended mode (overnight runs)" section at line 56. Both required checks
  therefore pass on the content that was already in place, so the run proceeded
  and the content gate was treated as satisfied. Committed as `c244e068`.
- `termux-wake-lock` acquired.

## Per-item status

| Item | Status |
|---|---|
| 1. Setup and baseline | in progress |
| 2. Tic-tac-toe | not started |
| 3. Hangman | not started |
| 4. Game Boy app | not started |
| 5. BLE gamepad support | not started |
| 6. Turbo mode | not started |
| 7. Release prep | not started |

## Deferred to build machine

(Filled in as items complete.)

## Needs Trevor (root)

(none yet)
