# Rules for AI agents working on CrossRetro

Read this before editing. It is short on style advice and long on the specific
traps in *this* tree, because that is what actually goes wrong.

**This file is tracked and shared.** Agent *state* is not: `.claude/`,
`.zed/`, `.codex/`, `.artifacts/` and `.history/` are gitignored (only
`.claude/skills/` is shared). Put durable instructions here; let scratch stay
ignored.

Also read, in this order:

1. [AGENTS.md](../../AGENTS.md) -- the inherited development guide. Its chip
   numbers are **upstream's C3**, not this fork's S3. The banner says so.
2. [LOCAL_SCOPE.md](../../LOCAL_SCOPE.md) -- overrides `SCOPE.md` for the fork.
3. [docs/building-apps.md](../building-apps.md) -- the shape every app here has.
4. [upstreams.md](upstreams.md) and [building.md](building.md).
5. [changes.md](changes.md) -- what the fork has already done, so you do not
   redo or undo it.
6. [UPDATING.md](../../UPDATING.md) -- before any merge from upstream: what
   was removed, what was changed, and what must survive.

## The six rules that matter most

### 0. Local and private first. No upstream servers, ever.

Nothing on the device may talk to a server run by this project or by the
upstream author (ma-r-s.com and its subdomains), by default or as a fallback.
A feature that needs a server takes an address the owner types or puts in a
file on the card, and is off without one. A third-party service is opt-in,
with a sentence in the docs saying what it learns. `host-tests/forkguard`
fails on an upstream host in code and on any removed app coming back;
[UPDATING.md](../../UPDATING.md) says what was removed and why.

### 1. On a phone you cannot compile for the device. Write as if you cannot.

The tree builds on Windows and Linux (`pio run -e x4pro`; see
[building.md](building.md)). If you are in Termux on Android, there is no
ESP32 toolchain and there will not be one. Do not install PlatformIO; do not
run `pio run`. Instead:

- Follow the APIs, includes and patterns already in the repo **exactly**.
  Nothing can catch a typo in device glue.
- Copy the shape of an existing app in `src/apps_local/` rather than inventing
  one.
- Push every piece of logic you can into freestanding files with host tests,
  because those are the only things that get verified.
- When an acceptance criterion needs a build, a simulator or a screenshot, it
  is **deferred**, not done. Record it in `PROGRESS.md` with the exact command.

### 2. Never claim a test passed without running it, and check the anchor applied.

This happened in this tree: a mutation test's search string was mangled by
shell quoting, the replacement never applied, the suite passed, and the result
was reported as "caught" -- a green result for a test that did not happen.

If you script edits or mutations, **assert the anchor matched**:

```python
assert s.count(a) == 1, (a, s.count(a))
```

Drive anything with quotes, `||`, backslashes or `\0` from a Python file, not
from a shell one-liner inside a heredoc inside another heredoc.

And read the verdict token from `check.sh` rather than `tail`ing it. See
[building.md](building.md).

### 3. Mutation-check new logic, and write down what survives.

`scripts_local/mutate.sh` exists, and the discipline is in
`docs/building-apps.md`. Break the code deliberately and confirm a test fails.

**A survivor is information, not a failure to hide.** Three kinds, all seen
here, all handled differently:

| Kind | What to do |
| --- | --- |
| provably equivalent | keep the code, comment the proof |
| unreachable guard | keep it, say why it cannot be reached and what it would prevent |
| a real uncovered behaviour | **decide what should happen**, then test it |

The third is the valuable one. In the gamepad learner, a surviving mutant meant
nothing had decided whether a press arriving in the same report as a release
should count -- and the answer turned out to be that the original code was
wrong.

### 4. One radio, one owner. Do not start or stop NimBLE from an app.

There is a single BLE stack shared by the page turner and the gamepad.
Arbitration goes through `lib/BlePageTurner`'s port, and the Game Boy app
borrows the radio with a lease:

```cpp
bleturner::takeRadioForGamepad();      // policy rules stop applying
bleturner::releaseRadioForGamepad();   // page-turner mode comes back
```

A lease overrides **policy only** -- not reading, no bond, the user's
page-turner setting, the idle timer. It never overrides the heap rules (no
lease makes the stack fit) and never overrides a card handed to USB. That line
is tested in both directions; do not blur it.

The ESP32-S3 is **BLE only**. There is no BR/EDR, so Classic controllers can
never work, however the code is written.

**One exception, written down:** SEND A LINK (`src/apps_local/sendlink/`)
starts NimBLE itself, as a peripheral, while its screen is open. It first
refuses if a gamepad lease is held and asks the page turner to stop
(`bleturner::stopNow`), and it brings the stack down when the screen closes.
Do not copy that pattern into another app; route new radio users through
`lib/BlePageTurner`.

### 5. Storage goes through `HalFile`, and the render lock is not recursive.

- **Never** use a raw SdFat `FsFile`. Every SD access goes through
  `HalFile`/`HalStorage`, which take `storageMutex`. SdFat tracks SPI bus state
  in an unsynchronised bool, and two tasks inside it can panic the device
  (SdFat issue #518). The emulator runs on its own task, so this is live, not
  theoretical.
- `activityManager.renderingMutex` is `xSemaphoreCreateMutex()` -- **not
  recursive**. Taking a `RenderLock` in a function that is sometimes called
  with the lock already held deadlocks the device.

That second one was a real bug in this work: `applyTurboToDisplay()` took a
`RenderLock`, and `onExit()` and `prepareForSleep()` both call it with the lock
held. The fix was an explicit `lockHeld` parameter. `RenderLock::peek()` is
**not** the fix -- it reports "busy", not "mine".

## Things that look wrong and are not

Leave these alone unless you have read why they are that way.

| Thing | Why |
| --- | --- |
| `Settings::refresh` is stored and ignored | kept so the wire format does not change twice; Turbo owns refresh now |
| Turbo's `setFastRefreshDiffWindow()` call does nothing | the driver deliberately does not implement it; `displayWindow()` already does that job |
| `lastRefreshTimings` is not overridden in `Uc8279X4Driver` | the base returns "this driver does not measure it", which is true |
| `GbInput`, not `GbButton` | `docsclaims` censuses the reader's hardware-key enum by grepping for its scoped names, and `GbButton` matched on its tail |
| `_pllWritten` starts at 0 meaning "whatever `begin()` wrote" | stock never writes PLL during a refresh, so 0 == 0 writes nothing and Turbo-off stays byte-identical |
| the DU waveform scaler needs no DC repair | every table drives at most one rail, asserted by a test |
| `descriptors/stadia_shaped.h` and the default button tables | **constructed from public descriptions**, not captured. Checkpoint 3a replaces them. |

## Typography and doc gates

Two gates fail on prose, and both are cheap to run:

```bash
python3 host-tests/nodash/check_nodash.py   # no em-dashes outside the allowlist; use --
bash host-tests/docsclaims/run.sh           # docs must match the code they describe
```

`docsclaims` counts things in the tree and compares them with numbers written
in `docs/`. **Adding an app directory, or a file that mentions a button enum,
can turn it red** -- it did repeatedly during this work. If it complains, the
census is usually right and the doc (or your naming) is wrong.

## Where the fork's tools are

| Task | Tool |
| --- | --- |
| build one image | `pio run -e x4pro` (or `x4pro_pet`, `x4pro_plain`, `x4pro_both`) |
| what GitHub builds and releases | `.github/workflows/crossretro-build.yml`; [releasing.md](releasing.md) |
| which apps an image carries | `CROSSRETRO_APP_*` in `src/apps_local/Shelf.cpp`; the update file per image in `src/network/FirmwareBoardTag.h` |
| Reading Quest's card files | `tools_local/quest/pack_sd.py` |
| PET's card files | `tools_local/pet/fetch_art.py` |
| the art release the apps download | `tools_local/art/make_release.py`; the device side is `src/apps_local/art/` |
| Apple II disk images | `tools_local/apple2/a2r2disk.py` |
| the website | `pages/`, published by `pages.yml` through `tools_local/pages/assemble.py` |
| a simulator header the simulator library lacks | `sim-stubs/` |

`scripts_local/ship.sh` is CrossPlay's release script and publishes to
`ma-r-s/crossplay`. Never run it here.

## Pushing

- The owner commits and pushes (GitHub Desktop). An agent leaves work
  uncommitted or committed locally and says so; it does not push, and it does
  not add co-author or AI attribution lines to commits.
- Submodule first, superproject second. A superproject commit naming an
  unpushed SDK SHA breaks `clone --recursive` for everybody.
- Never force-push, never delete branches, never push to an upstream remote.
- Failed work stays on a local `wip/<item>` branch; push those too so they are
  not lost.

## Scope

Do the work asked. If you find a real problem with the request, say so in a
sentence or two and then deliver the whole thing under stated assumptions.

Do not quietly widen scope: this fork's reason for existing is
`src/apps_local/`, and the reader underneath it belongs to upstream. A change
to shared reader code is a change that has to survive the next merge from two
upstreams, so it needs a reason that a fork-local file could not satisfy.
