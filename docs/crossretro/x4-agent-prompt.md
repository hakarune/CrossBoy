# Prompt: build the X4 edition of CrossRetro (phase 1)

Paste everything below the line into the agent. It covers phase 1 of
`docs/crossretro/x4-plan.md` and stops there for a report, because every later
phase depends on numbers only phase 1 can measure.

---

You are working in the CrossRetro repository (`E:\Programming\GitHub\CrossRetro`,
branch `crossretro/main`). CrossRetro is GPL-3.0-or-later e-reader firmware for
the Xteink X4 Pro (ESP32-S3, 8 MB PSRAM, touch). It is a fork of CrossPlay,
which is a fork of CrossPoint Reader. Your job is to start an edition for the
original **Xteink X4**: ESP32-C3, single-core RISC-V, about 380 KB SRAM, **no
PSRAM**, no touch, buttons Back, Confirm, Left, Right and side Up/Down.

## Read first, in this order

1. `docs/crossretro/x4-plan.md`: the plan. Follow it; where you disagree, say so
   in your report rather than quietly doing something else.
2. `docs/crossretro/agents.md` and `AGENTS.md`: the repository's rules.
3. `docs/crossretro/releasing.md`: the four X4 Pro images, versions, CI.
4. `docs/buttons.md`: the X4 Pro has only Up/Down keys; the X4 has all six.
5. `platformio.ini` (`[env:default]` and `[env:gh_release]` are CrossPlay's X4
   builds, `-DFREEINK_DEVICE_X4=1`, `firmware_tuned_c3`), `src/apps_local/Shelf.cpp`
   (the `CROSSRETRO_APP_*` flags), `src/network/FirmwareBoardTag.h` (which update
   file each image asks for).

## Rules you must keep

- Work on a new local branch, `x4/phase1`, from `crossretro/main`. Do not commit
  to `crossretro/main`. **Never push**, never force anything, never delete
  branches, never touch a remote. The owner reviews and pushes.
- Commit messages: plain, no co-author lines, no AI or agent attribution.
- No em-dash characters anywhere (code, comments, docs, commits). Use a period,
  comma, colon, semicolon, parentheses or `--`. `host-tests/nodash` enforces it.
- Never run `scripts_local/ship.sh` (it publishes CrossPlay, not this fork).
- Local and private first: add no network calls to any server by default.
- Do not change behaviour of the X4 Pro images. Everything new is behind
  `FREEINK_DEVICE_X4` or a new `CROSSRETRO_*` flag. After your change,
  `pio run -e x4pro` must still build and produce the same shelf.
- Fork changes to files the fork does not own get a `FORK CHANGE (CrossRetro):`
  comment, as the existing ones do.
- Always name a build env. A bare `pio run` builds CrossPlay's default.
- Another change may be landing in `src/apps_local/ui/ToyboxScreen.h` (header
  back arrows). Avoid editing that file; if you must, keep the edit small.

## Phase 1: what to do

1. **A shelf flag for the edition.** Add `CROSSRETRO_EDITION_X4` (default 0) to
   `Shelf.cpp` that removes Game Boy and Apple II from the shelf (and does not
   compile them in), alongside the existing `CROSSRETRO_APP_QUEST`,
   `CROSSRETRO_APP_PET`, `CROSSRETRO_APP_GAMEBOY` flags. Follow the pattern
   already used for `CROSSRETRO_APP_GAMEBOY`, including the include guard.
2. **Four X4 build envs**, mirroring the X4 Pro ones: `x4_quest`, `x4_pet`,
   `x4_plain`, `x4_both` (dev) and `gh_release_x4_quest` and so on (release),
   all extending CrossPlay's X4 envs with `-DCROSSRETRO_EDITION_X4=1` and the
   right `CROSSRETRO_APP_*` values, and using `[crossretro] version`, as the
   `x4pro*` envs do.
3. **Update file names.** In `FirmwareBoardTag.h`, give the X4 images their own
   names (`firmware-x4.bin`, `firmware-x4-pet.bin`, `firmware-x4-plain.bin`,
   `firmware-x4-both.bin`) so an X4 is never offered an X4 Pro file or the
   reverse. The X4 Pro names must not change. Run `host-tests/release/run.sh`
   and keep it passing.
4. **Make it build.** Build all four X4 envs. Fix what breaks, preferring a
   compile-time switch over deleting code. Where an app cannot work without
   PSRAM yet (Text Adventure, BASIC, Reading Quest card loading), leave it on
   the shelf but have it show a clear "not enough memory on this device yet"
   screen rather than crash. Do not attempt phase 2's memory rework yet.
5. **Measure.** For each X4 env record the image size and percentage of the
   8,323,072-byte slot. Add a small log line at boot and on each app's start in
   X4 builds that prints free heap and largest free block (internal RAM), so the
   owner can read them on a real device over serial. Do not guess numbers you
   cannot measure: mark them "to measure on device".
6. **CI.** Add the four X4 release envs to the matrix in
   `.github/workflows/crossretro-build.yml` (one line each; the asset names from
   step 3, image names `x4-quest`, `x4-pet`, `x4-plain`, `x4-both`), and update
   the release-notes table in that workflow so X4 owners know which file is
   theirs. Keep `host-tests/ci/run.sh` passing.
7. **Docs.** Update `docs/crossretro/x4-plan.md` (status line, measured sizes,
   anything you learned), `docs/crossretro/releasing.md` (the X4 images) and
   `docs/crossretro/changes.md` (one entry). Do not claim the X4 edition works
   on hardware; nobody has run it.

## Checks before you stop

Run and report the result of each:

```bash
pio run -e x4pro
pio run -e x4_quest -e x4_pet -e x4_plain -e x4_both
bash host-tests/release/run.sh
bash host-tests/ci/run.sh
bash host-tests/docsclaims/run.sh
bash host-tests/forkguard/run.sh
bash host-tests/homeshelf/run.sh
python3 host-tests/nodash/check_nodash.py
```

## Then stop and report

Stop after phase 1. Report: what you changed (files), each env's size, every
check's result, what you could not do or verify, and what you recommend for
phase 2 given the sizes. Leave everything committed on `x4/phase1`, not pushed.
