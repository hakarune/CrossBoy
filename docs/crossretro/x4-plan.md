# A CrossRetro edition for the original X4: a plan

Status: plan only, nothing built yet (2026-12-14).

## What the X4 edition is for

CrossPoint already serves the X4 as a reader, so an X4 CrossRetro is only worth
making for what CrossPoint does not have: the typing apps, board games and the
two reading companions. It is a smaller shelf than the X4 Pro's, not a port of
all of it.

| In | Out, and why |
| --- | --- |
| BASIC, Text Adventure (Z-machine) | Game Boy, Apple II: their memory lives in PSRAM, which the X4 does not have |
| Chess, Checkers, Othello, Connect Four, Go, Hex, Sudoku, 2048 | Solitaire, FreeCell, Mahjong and the other drag games: they would have to be redesigned around a cursor |
| Reading Quest and PET, both in one image (see Flash) | |
| The reader and everything CrossPlay already runs on the X4 | |

## The two devices

| | X4 Pro | X4 |
| --- | --- | --- |
| Chip | ESP32-S3 (Xtensa, two cores) | ESP32-C3 (RISC-V, one core) |
| RAM | 512KB SRAM plus **8MB PSRAM** | about **380KB SRAM, no PSRAM**; code (IRAM) and data share it |
| Flash | 16MB | 16MB |
| App slot (partitions.csv) | 7.94MB, two of them for OTA | the same table, the same 7.94MB |
| Input | touch, two side keys | no touch: Back, Confirm, Left, Right and the side Up/Down |
| Bluetooth | BLE | BLE (the SDK's `BleKeyboardHost` builds for both) |
| Build env today | `x4pro`, `x4pro_pet`, `x4pro_plain` | `default`, `gh_release` (CrossPlay's, `-DFREEINK_DEVICE_X4`) |

## Flash: not the problem

The X4 has the same 16MB chip and the same partition table, so an X4 image gets
the same 7.94MB slot. The X4 Pro image already fits in it with everything:
7,618,182 bytes (91.5%) with Quest and 7,709,182 (92.6%) with PET.

The X4 edition drops the heaviest code instead of adding any. Compiled size of
each app's objects in the X4 Pro build (before the linker drops unused code, so
upper bounds):

| App | Compiled | X4 edition |
| --- | ---: | --- |
| PET | 498KB | in |
| Reading Quest | 272KB | in |
| Game Boy | 149KB | out |
| Mahjong | 123KB | out |
| Apple II | 64KB | out |
| Chess | 59KB | in |
| Sudoku | 56KB | in |
| Checkers | 48KB | in |
| Connect Four | 46KB | in |
| 2048 | 43KB | in |
| Othello | 42KB | in |
| Solitaire | 38KB | out |
| Text Adventure | 33KB | in |
| BASIC | 31KB | in |

Linked, PET costs about 90KB more than Quest. Dropping the emulators and the drag
games frees more than that, so **the X4 image can carry Quest and PET together**,
which the X4 Pro images cannot. RISC-V code is about the same size as Xtensa
code, so the margin holds; phase 1 measures it.

## RAM: the real work

The X4 has about 380KB of SRAM in all, and the Wi-Fi driver, the display
buffer (800x480 at 1 bit is 48KB), the reader and the shelf all come out of it
before an app starts. On the X4 Pro a game sees about 83KB of internal heap
free (Train Tracks' measurement), and large buffers go to PSRAM. Expect a
similar 80 to 100KB on the X4 with Wi-Fi off, and less with Bluetooth on;
phase 1 measures it.

Every PSRAM request in these apps is `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`,
which returns nothing on a chip without PSRAM, so today each of them would stop
with "not enough memory". What each needs:

| App | Asks for today | On the X4 |
| --- | --- | --- |
| Text Adventure | the whole story file, a second copy of its dynamic memory, and a scratch buffer: up to about 1MB for a .z8 | **Rework.** Keep only dynamic memory in RAM (the Z-machine caps it at 64KB, most stories need 10 to 30KB) and page the rest from the card through a small cache (say 8 to 16 pages of 1KB). Restart and undo read the pristine bytes back from the file instead of a second copy. Stories whose dynamic memory does not fit say so. |
| BASIC | programs up to 64KB, variables and strings, all in PSRAM | **Small change.** Cap programs at about 16KB on the X4 (every bundled program is far smaller) and size the string space to match. |
| Reading Quest | each card file read whole into PSRAM (`QuestCard.cpp`) | **Check, then stream.** Read card files in chunks or cap their size. |
| PET | its art packs come from the card; its own state is small (56 bytes per pet) | **Measure.** Confirm it draws art in pieces rather than holding whole frames. |
| Chess and the board games | small; Chess has a 2KB buffer | **Fine.** Check the engine's search depth and stack on the C3. |

The shared fix comes first: one allocation helper that takes PSRAM where there
is some and internal RAM where there is not, with a per-device size limit, in
place of the five copies of `bigAlloc`.

## Input: buttons first, a keyboard as a bonus

- **Shelf, settings, reader:** already work with the X4's buttons; CrossPlay runs
  there today.
- **Reading Quest and PET:** already read Confirm and next/previous through their
  navigation code, so they are the closest to ready.
- **Board games:** one shared cursor helper. The arrows move a highlight around
  the board, Confirm picks a piece and then a target, and Back undoes the pick or
  leaves. Each game supplies its cells and what a press does. Up and Down only
  move along one axis, so on a grid Left and Right handle the other.
- **BASIC and Text Adventure:** typing goes through the on-screen keyboard, which
  needs a button path (a highlighted key moved with the arrows) if CrossPlay's
  does not already have one. A **Bluetooth keyboard** turns both into the best
  apps on the device. This also helps the X4 Pro, so it can come first.

## Phases

1. **Measure.** Add an `x4` env (`-DFREEINK_DEVICE_X4`, `firmware_tuned_c3`) with a
   `CROSSRETRO_EDITION_X4` flag that trims the shelf to the list above. Build it,
   boot it, and record image size, free heap and the largest free block, with
   Wi-Fi off, Wi-Fi on and Bluetooth on. Every number in this plan marked
   "expect" gets replaced.
2. **Memory.** The allocation helper, then BASIC's limits, Text Adventure's
   paging, and Quest's card reading. Host tests run each with internal RAM only.
3. **Buttons.** The cursor helper and the board games one at a time, easiest first:
   2048, Connect Four, Othello, Checkers, Sudoku, Chess, Go, Hex. Then the keyboard
   path for BASIC and Text Adventure.
4. **Bluetooth keyboard.** Route `BleKeyboardHost` into BASIC, Text Adventure and
   the Apple II, on both devices.
5. **Release.** A `gh_release_x4` env, a board tag so an X4 is never offered an
   X4 Pro image over the air (and the reverse), the README, the site, and the
   button census in `docs/buttons.md`.

## Testing

- Host tests: everything above that is not device glue, run with the PSRAM
  allocator switched off.
- The browser emulator the X4 Pro images are tried in
  (https://serialx.github.io/eink-qemu/) emulates the S3; check whether it has
  a C3/X4 target before relying on it. If not, the X4 is tested on hardware.
- On a device: free heap and the low-water mark over a long session in each
  app, with Wi-Fi and Bluetooth on and off.

## Open questions

- How much heap does an app really get on the X4 with Wi-Fi off? (Phase 1.)
- Does CrossPlay's on-screen keyboard already work with buttons on the X4?
- Does the chess engine's search fit the C3's stack and speed?
- Is one X4 image with both companions what we want, or the same three-way
  split as the X4 Pro for consistency?
