# Upstreams: where CrossRetro's code comes from, and how to stay current

CrossRetro sits at the end of a chain of forks and vendors from seven other
projects. This file is the map: who owns what, what was borrowed, what was
changed, and how to pull each one forward without losing the fork's own work.

If you only read one thing: **`crossretro/main` merges FROM upstreams and never
pushes TO them.** Nothing in this tree is a pull request anybody upstream is
waiting for.

**What a merge must not undo** (removed apps, privacy changes, files we keep
our side of) is in [UPDATING.md](../../UPDATING.md). This file is the how;
that one is the what.

## The chain

```
crosspoint-reader/crosspoint-reader   (develop)        the original e-reader firmware
          |
          v   fork
    ma-r-s/crossplay                  (xteink)         + games, apps, X4 Pro/Sticky support
          |
          v   fork
   hakarune/CrossRetro                   (crossretro/main) + Game Boy, BLE gamepad, Turbo
```

and alongside the firmware, a submodule and two vendored emulator cores:

```
   ma-r-s/freeink-sdk  (main)  --fork-->  hakarune/freeink-sdk  (gb/main)   submodule
   deltabeard/Peanut-GB        --vendor-> lib/PeanutGB/                     copied in
   Mr-PauI/Walnut-CGB          --vendor-> lib/WalnutCGB/                    copied in
   hellominecraft913-dev/Ink-boy  --read-> reference/inkboy                 reference only
```

## The seven upstreams, one table

| # | Project | Owner | How it reaches us | Watch for |
| --- | --- | --- | --- | --- |
| 1 | [crosspoint-reader](https://github.com/crosspoint-reader/crosspoint-reader) | CrossPoint Reader | git remote `crosspoint`, branch `develop` | reader, EPUB, display, OTA |
| 2 | [crossplay](https://github.com/ma-r-s/crossplay) | ma-r-s | git remote `upstream`, branch `xteink` | games, shelf, X4 Pro, Toybox UI |
| 3 | [freeink-sdk](https://github.com/ma-r-s/freeink-sdk) | ma-r-s | submodule remote `crossplay-sdk`, branch `main` | panel drivers, BLE, touch |
| 4 | [Peanut-GB](https://github.com/deltabeard/Peanut-GB) | Mahyar Koshkouei | vendored header | emulator accuracy fixes |
| 5 | [Walnut-CGB](https://github.com/Mr-PauI) | Mr. Paul (Mr-PauI) | vendored header | colour emulator fixes |
| 6 | [Ink-boy](https://github.com/hellominecraft913-dev/Ink-boy) | thebitsworld | `reference/inkboy`, pinned | ideas only, never code |
| 7 | [CrossNext](https://github.com/manuelx900/CrossNext) | manuelx900 | ported by hand (Flashcards, Reading Quest, 2048, Othello, The Intercept, Home styles, Study paging) | fixes to port by hand; never merged |

Licences and the exact attribution text for all six are in
[THIRD-PARTY-NOTICES.md](../../THIRD-PARTY-NOTICES.md). That file is the legal
record; this one is the maintenance record.

## Who actually wrote the Game Boy emulation

Not Ink-boy. This is worth being precise about, because Ink-boy is where the
cores reached this tree from, which is a different thing from where they came
from.

```
Lior Halphon          SameBoy          2015-2019   MIT   parts of the below
      |
Mahyar Koshkouei      Peanut-GB        2018-2023   MIT   the DMG emulator core
      |
Mr. Paul (Mr-PauI)    Walnut-CGB       2025-2026   MIT   Game Boy COLOR, built on Peanut-GB
      |
thebitsworld          Ink-boy                      MIT   put them on an e-ink ESP32
      |
CrossRetro                                                 ported that onto this firmware
```

**Peanut-GB, by Mahyar Koshkouei, is the origin of the emulation.** It is a
single header implementing the DMG (original Game Boy): CPU, PPU, timers, MBC
cartridge mappers. Walnut-CGB is Mr. Paul's Game Boy Color extension of it, and
reproduces Peanut-GB's grant alongside its own. Peanut-GB itself notes that at
least two parts were taken from Lior Halphon's SameBoy, marked in comments.

Ink-boy wrote none of that. What Ink-boy contributed, and what CrossRetro took
from it, is the ESP32 e-ink *integration*: the activity, the ROM library, the
dithering approach, the settings file format, the turbo driver patch.

So **watch 4 and 5 for emulator bugs**, not 6. A game that renders wrong or
crashes in a particular mapper is a Peanut-GB or Walnut-CGB question, and their
upstreams are where a fix would appear.

## Keeping current

### 1 and 2: the firmware (CrossPoint, then CrossPlay)

CrossPlay already owns tooling for pulling CrossPoint forward, and it runs on a
mirror discipline worth understanding before using it:

- **`base`** is a pure mirror of the upstream branch. Never commit there.
  Fast-forward only. Because it is pure, `git diff base..xteink` is exactly
  what the fork owns.
- **`xteink`** is CrossPlay's integration branch. `base` merges into it, never
  the reverse.
- **`crossretro/main`** is ours. `git rev-list --count upstream/xteink..HEAD`
  says how far ahead; UPDATING.md has the 2026-12-13 count of what is whose.

Where things stood on 2026-12-18: CrossPlay had published nothing since the
2026-12-13 merge (`upstream/xteink` is `ca367cb8`), and CrossPoint `develop`
was 116 commits ahead of what CrossPlay has taken. Those arrive through
CrossPlay (step a below) or not at all; UPDATING.md's merge log says what
merging them early would cost.

```bash
scripts_local/sync.sh            # report what changed upstream, change nothing
scripts_local/sync.sh --apply    # merge and verify in a trial worktree, then land
```

Read the header of `scripts_local/sync.sh` before `--apply`. It merges in a
throwaway worktree at the committed tip rather than in your working directory,
for two reasons it learned the hard way, both written down there.

CrossRetro adds one step on top. The chain has three levels, so pulling forward
is two merges, in order, and **never skip a level**:

```bash
# a) CrossPoint -> CrossPlay's integration branch
git fetch crosspoint
git checkout base && git merge --ff-only crosspoint/develop
git checkout xteink && git merge base

# b) CrossPlay -> CrossRetro
git fetch upstream
git checkout xteink && git merge --ff-only upstream/xteink    # if ours is behind theirs
git checkout crossretro/main && git merge xteink
```

Merging `crosspoint/develop` straight into `crossretro/main` would work and
should not be done: it destroys the `base..xteink` diff that tells you which
changes are CrossPlay's and which are ours, and that diff is the only cheap way
to answer "is this bug mine or theirs".

**Before any merge**, and this one is not optional:

```bash
scripts_local/merge_state.sh     # refuses to gate a tree that is mid-conflict
```

A session once merged, conflicted, had the failure swallowed by a pipe, and
then gated a tree with conflict markers in `platformio.ini` as "all green" --
because no suite parses `platformio.ini`. That is what this script exists for.

### 3: the SDK submodule

The submodule has two remotes and two branches, and the asymmetry is the whole
point:

| | Remote | Branch |
| --- | --- | --- |
| upstream | `crossplay-sdk` -> ma-r-s/freeink-sdk | `main` |
| ours | `origin` -> hakarune/freeink-sdk | `gb/main` |

A checkout made before `.gitmodules` moved to `hakarune/freeink-sdk` still has
`origin` -> ma-r-s/freeink-sdk inside `freeink-sdk/` (this one did, on
2026-12-13). `git submodule sync` fixes `origin`; add `crossplay-sdk` by hand:
`git -C freeink-sdk remote add crossplay-sdk https://github.com/ma-r-s/freeink-sdk.git`.

```bash
cd freeink-sdk
git fetch crossplay-sdk
git checkout main && git merge --ff-only crossplay-sdk/main
git checkout gb/main && git merge main
# then, back in the superproject, record the new pin:
cd .. && git add freeink-sdk && git commit
```

**Push the submodule before the superproject, always.** The superproject
commits a bare SHA; if that SHA is not reachable on `hakarune/freeink-sdk`,
then `git clone --recursive` fails for everyone including you on the next
machine. It is the single easiest way to publish a broken tree.

```bash
git -C freeink-sdk push origin gb/main    # first
git push origin crossretro/main             # second
```

### 4 and 5: the vendored emulator cores

These are **copied files, not submodules**: `lib/PeanutGB/src/peanut_gb.h` and
`lib/WalnutCGB/src/walnut_cgb.h`, both vendored **unmodified**.

Unmodified is a property worth keeping, and it is why the port put every ESP32
concern in `src/apps_local/gameboy/core/` (`peanut_gb_impl.c`,
`walnut_cgb_impl.c`, `walnut_cgb_port.h`, `walnut_cgb_color.h`) instead of
editing the headers. Updating a core is then a file copy:

```bash
# Check what moved upstream first; these are single headers, so the diff is readable.
curl -sL https://raw.githubusercontent.com/deltabeard/Peanut-GB/master/peanut_gb.h \
  | diff -u lib/PeanutGB/src/peanut_gb.h - | less
```

If you take an update: copy the file in, bump `version` in the matching
`library.json`, and run `host-tests/gameboy/run.sh`. That suite exists for
exactly this moment -- it runs 900 frames of a synthetic ROM and asserts
frame-by-frame state equivalence, so a core that changed behaviour says so
rather than being discovered as a game that plays wrong.

**If you ever have to edit a core header**, say so in three places: a comment
at the edit, `THIRD-PARTY-NOTICES.md`, and the table at the top of
[changes.md](changes.md). A silently-patched vendored file is the thing that
makes the next update impossible to take.

### 6: Ink-boy

Pinned at `1589e000` (2026-11-27) in `reference/inkboy`, which is gitignored.
See [reference/README.md](../../reference/README.md).

**Reference only. Never a merge source.** Do not `git merge`, `cherry-pick` or
`subtree` from it: it is a different project with a different SDK fork point,
and its tree contains older copies of code this fork has since changed. Port by
reading and rewriting.

To recreate or update it:

```bash
bash tools_local/crossretro/fetch-reference.sh          # shallow, at the pin
bash tools_local/crossretro/fetch-reference.sh --full   # with history
```

Run it with `bash` rather than directly: Android shared storage cannot set an
exec bit, so the file is not executable in a checkout made there.

## What is still owed to Ink-boy

Two pieces of PLAN.md's work were left undone on purpose, and both need that
reference tree:

1. **`_diffWindow`**, Ink-boy's changed-rectangle fast refresh. CrossRetro
   already has `displayWindow()` doing that job, so taking this is a merge of
   two implementations at panel-register level, and it needs the panel to judge
   against. The SDK API and the app's call site both exist and are no-ops; see
   `setFastRefreshDiffWindow` and the comment at its call in
   `src/apps_local/gameboy/GameBoyActivity.cpp`.
2. **Two-finger touch.** Ink-boy reads two contacts so B and A can be held
   together. The SDK already has `getTouchSnapshot` and `supportsMultiTouch`,
   but `normalizeTouchPoint()` is private and BoardConfig-keyed, so this needs
   changes at three layers.

Reference for both:
`reference/inkboy/freeink-sdk/libs/display/FreeInkDisplay/src/driver/Uc8279X4Driver.{h,cpp}`.

## A merge checklist

Short, because the long version is in `sync.sh` and `merge_state.sh`.

1. `scripts_local/merge_state.sh` -- not mid-conflict.
2. Merge one level at a time, upstream-most first. Resolve with
   [UPDATING.md](../../UPDATING.md)'s rules; `git rm` a removed app that
   upstream edited.
2a. `bash host-tests/forkguard/run.sh` -- nothing removed came back.
3. Run the gate. In Termux it cannot run whole; see [building.md](building.md).
3a. `bash host-tests/ui/run.sh` -- must end `0 failed`. Upstream's screens
    predate the back chevron every CrossRetro header carries, so a merged
    screen that draws into the band's left corner shows up here first.
3b. Build both devices: `pio run -e x4pro` and `pio run -e x4_quest`. A new
    upstream app that needs PSRAM breaks only the second.
4. Check the submodule pin is pushed before the superproject.
5. Check `platformio.ini`'s `[crossretro] version` survived the merge. It is
   fork-only and sits next to `[crosspoint]` and `[crossplay]`, which is
   exactly the shape a careless conflict resolution drops.
6. Check `src/network/ReleaseSources.h` still points at
   `hakarune/CrossRetro`. If a merge restores upstream's URL, the next "check for
   updates" offers a stock CrossPlay build that would overwrite this firmware.

Items 5 and 6 are the two that have no test and would ship silently.
