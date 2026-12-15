# A CrossRetro edition for the original X4: a plan

Status: phase 2 memory implemented and host-tested (2026-12-15). The four X4 images build; none has been run on hardware. Sizes are measured below; RAM figures are to measure on device.

## What the X4 edition is for

CrossPoint already serves the X4 as a reader, so an X4 CrossRetro is only worth
making for what CrossPoint does not have: the typing apps, the games and the
two reading companions. Everything comes across except the two emulators.

| In | Out, and why |
| --- | --- |
| BASIC, Text Adventure (Z-machine) | Game Boy, Apple II: their memory lives in PSRAM, which the X4 does not have |
| The games, card games included | |
| Reading Quest and PET, by build (see Builds) | |
| The reader and everything CrossPlay already runs on the X4 | |

No game in CrossRetro drags. Solitaire, FreeCell and both Mahjongs are "tap a
piece, then tap where it goes" (one `wasScreenTapped` each), the same shape as
the board games, so all of them fit one cursor model: the arrows move a
highlight, Confirm picks and places, Back undoes the pick. The work is per game
(which cells exist, in what order the cursor visits them), not a redesign.

## Builds: four per device, eight in all

The same companion switches as the X4 Pro's three images today
(`CROSSRETRO_APP_QUEST`, `CROSSRETRO_APP_PET`), plus one for the Game Boy, give
four images per device:

| Image | X4 Pro | X4 |
| --- | --- | --- |
| plain | no companion, Game Boy | no companion |
| quest | Reading Quest, Game Boy | Reading Quest |
| pet | PET, Game Boy | PET |
| both | Reading Quest and PET, **no Game Boy** | Reading Quest and PET |

The X4 never has the Game Boy or the Apple II (no PSRAM). Measured X4 Pro sizes
(slot 8,323,072 bytes): plain 7,425,726 (89.2%), quest 7,618,182 (91.5%), pet
7,709,182 (92.6%). Quest costs about 192KB linked and PET about 283KB, so the
"both" image would be about 7.9MB (95%) even with the Game Boy left in.
Dropping it is a choice of shelf and headroom, not something flash forces
today.

Eight images need: a variant tag in the version string so OTA offers each
device the same variant it runs, eight release envs, and a release job that
builds them all (about ten minutes each).

### Phase 1 built and measured (2026-12-15)

Four X4 build envs exist: `x4_plain`, `x4_quest`, `x4_pet`, `x4_both` (dev)
and their `gh_release_x4_*` counterparts. They extend CrossPlay's X4 envs
(`default` and `gh_release`), set `CROSSRETRO_EDITION_X4=1`, and use the
`[crossretro]` version. `CROSSRETRO_EDITION_X4` (default 0) removes the Game
Boy and Apple II from `Shelf.cpp`, so neither is compiled into the image.
`FirmwareBoardTag.h` gives the X4 its own update files (`firmware-x4.bin`,
`firmware-x4-pet.bin`, `firmware-x4-plain.bin`, `firmware-x4-both.bin`).

Phase 1 baseline `firmware.bin` size against the 8,323,072-byte slot (dev envs,
built 2026-12-15; phase 2 numbers follow below; the ELF-reported flash is about
14 KB smaller than the padded bin):

| Env | Image size | Slot |
| --- | ---: | ---: |
| x4_plain | 7,620,864 | 91.56% |
| x4_quest | 7,832,752 | 94.11% |
| x4_pet | 7,937,008 | 95.36% |
| x4_both | 8,138,384 | 97.78% |

The X4 images are larger than the X4 Pro's even without the two emulators:
RISC-V plus the rebuilt tuned C3 core costs about 200 KB more than the S3
prebuilt profile in the X4 Pro tree. `x4_pet` is therefore at 95.4% of the
slot, and `x4_both` is the tightest image at 97.8%, with 184,688 bytes spare.
Flash is still not the blocker for phase 1, but it leaves little room for
growth.

The three apps that still needed PSRAM after phase 1 (Text Adventure, BASIC
and Reading Quest's card loading) stayed on the shelf and showed "Not enough
memory on this device yet" instead of crashing. Phase 2 replaces those
notices with the memory work below. X4 builds log internal free heap and the
largest free internal block at boot and whenever a shelf app opens. Those
numbers are to measure on device; no device run has happened yet.

### Phase 2 memory (2026-12-15)

- **Shared allocation helper.** `src/apps_local/AppMemory.h` replaces the
  separate `bigAlloc` wrappers and allocator lambdas in Apple II, Game Boy,
  Text Adventure, BASIC and Reading Quest. It takes PSRAM where present and
  internal RAM otherwise, with a per-device single-allocation ceiling (64KB on
  no-PSRAM devices, 16MB with PSRAM). The host test profile has no PSRAM, so the
  tests exercise the internal-RAM ceiling.
- **BASIC.** The `Internal` profile caps programs at 16KB, variables at 512,
  arrays at 64 definitions and 2048 elements, DATA at 512 values, the literal
  pool at 16KB and the token array at 2048 tokens; the PSRAM profile keeps
  the 64KB limits. `BasicActivity` selects it from `appmem::hasPsram()`, and
  the picker allocates the program buffer to the active cap.
- **Text Adventure.** When there is no PSRAM the story is loaded paged:
  only dynamic memory (`0` to `staticBase`) sits in RAM, static and high
  memory are read through an 8-page, 1KB LRU cache, and restart, checksum and
  compressed Quetzal restores read original bytes back from the story file
  instead of holding a pristine copy. Save scratch is `staticBase + 20KB`;
  autosave writes the screen block when it fits and falls back to format 1
  otherwise. The X4 build also uses an 8KB transcript ring and a 128-entry
  evaluation stack so the interpreter fits internal RAM. Stories whose dynamic
  memory cannot be allocated say so. The X4 Pro keeps the whole-story PSRAM
  path.
- **Reading Quest.** Card packs are streamed instead of read whole: the art
  index (2.5KB) and text offset table (about 11KB) stay in RAM, covers and
  icons are read into reused buffers on draw, and strings are fetched into
  eight 1.5KB slots. Missing or invalid files still show the install notice;
  only index allocation failure shows the memory message.
- **PET.** `SdBitmapPack` already draws from piece buffers (a 512-byte read
  buffer plus a row buffer) and only uses its optional sprite cache when
  PSRAM exists, so PET needs no change and its own state remains small.
- **Host tests.** BASIC covers the internal profile and allocation ceiling;
  Z-machine covers paged run/cache reads, restart from source, Quetzal
  restore (including CMem) and checksum verification; Quest covers the
  streaming index parsers. All run with internal RAM only.

Sizes after phase 2 (dev envs, 2026-12-15):

| Env | Image size | Slot | Spare |
| --- | ---: | ---: | ---: |
| x4_plain | 7,627,120 | 91.64% | 695,952 |
| x4_quest | 7,840,560 | 94.20% | 482,512 |
| x4_pet | 7,943,264 | 95.44% | 379,808 |
| x4_both | 8,146,176 | 97.87% | 176,896 |

`sizeof(zmachine::Machine)` on the X4 build is 20,400 bytes (the paged-mode
evaluation stack and transcript ring are smaller), leaving room for dynamic
memory, the 8KB page cache and save scratch in internal RAM. The X4 Pro build
keeps the 62,728-byte layout. Nothing has been run on hardware; the real free
heap and the largest free block are still to measure on device.

**One codebase, not X4 copies of apps.** Each app gets its button path once,
switched on by the input that arrives, not by the build. The X4 Pro has only two
side keys (Up/Down; no Back, Confirm, Left or Right keys: `docs/buttons.md`),
but the same cursor path lets a BLE gamepad or keyboard play every game there
too. Builds differ only in which apps are on the shelf and in memory limits.

## The two devices

| | X4 Pro | X4 |
| --- | --- | --- |
| Chip | ESP32-S3 (Xtensa, two cores) | ESP32-C3 (RISC-V, one core) |
| RAM | 512KB SRAM plus **8MB PSRAM** | about **380KB SRAM, no PSRAM**; code (IRAM) and data share it |
| Flash | 16MB | 16MB |
| App slot (partitions.csv) | 7.94MB, two of them for OTA | the same table, the same 7.94MB |
| Input | touch, two side keys | no touch: Back, Confirm, Left, Right and the side Up/Down |
| Bluetooth | BLE | BLE (the SDK's `BleKeyboardHost` builds for both) |
| Build env today | `x4pro`, `x4pro_pet`, `x4pro_plain`, `x4pro_both` with `gh_release_x4pro*` | `x4_plain`, `x4_quest`, `x4_pet`, `x4_both` with `gh_release_x4*` (phase 1) |

## Flash: not the problem

The X4 has the same 16MB chip and the same partition table, so an X4 image gets
the same 7.94MB slot. The X4 Pro image already fits in it with everything:
7,618,182 bytes (91.5%) with Quest and 7,709,182 (92.6%) with PET.

The X4 edition drops the emulators, the heaviest code after the companions. Compiled size of
each app's objects in the X4 Pro build (before the linker drops unused code, so
upper bounds):

| App | Compiled | X4 edition |
| --- | ---: | --- |
| PET | 498KB | in |
| Reading Quest | 272KB | in |
| Game Boy | 149KB | out |
| Mahjong | 123KB | in |
| Apple II | 64KB | out |
| Chess | 59KB | in |
| Sudoku | 56KB | in |
| Checkers | 48KB | in |
| Connect Four | 46KB | in |
| 2048 | 43KB | in |
| Othello | 42KB | in |
| Solitaire | 38KB | in |
| Text Adventure | 33KB | in |
| BASIC | 31KB | in |

Linked, Quest costs about 192KB and PET about 283KB, and even the X4 Pro's
"both" image with the Game Boy would be about 95% of the slot (see Builds). With
the emulators gone the X4's images have more room still. RISC-V code is about
the same size as Xtensa code; phase 1 measures it.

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
3. **Buttons.** The cursor helper, then the games one at a time, easiest first:
   2048, Connect Four, Othello, Checkers, Sudoku, Chess, Go, Hex, then the card
   games and the two Mahjongs. Then the keyboard path for BASIC and Text
   Adventure. The same path serves BLE gamepads on the X4 Pro.
4. **Bluetooth keyboard.** Route `BleKeyboardHost` into BASIC, Text Adventure and
   the Apple II, on both devices.
5. **Release.** A `gh_release_x4` env, a board tag so an X4 is never offered an
   X4 Pro image over the air (and the reverse), the README, the site, and the
   button census in `docs/buttons.md`.

### Phase 2 recommendation (from phase 1 sizes)

- Flash headroom is small: `x4_both` has 184,688 bytes free (2.2% of the
  8,323,072-byte slot), `x4_pet` 386,064 (4.6%), `x4_quest` 490,320 (5.9%) and
  `x4_plain` 702,208 (8.4%). Keep the shared allocation helper, BASIC's 16KB
  cap, Text Adventure's paging and Quest's chunked card reading small; avoid
  adding new large tables to the X4 edition, and revisit whether `x4_both`
  should be kept or trimmed.
- Measure on a real X4 first: collect the boot and app-start `MEM` lines with
  Wi-Fi off, Wi-Fi on and Bluetooth on, and record free heap, largest free
  block, low-water mark and fragmentation per app. Do not size the limits from
  estimates.
- Then land the shared allocator, BASIC caps, Text Adventure paged access and
  Quest streaming, with host tests running internal-RAM-only. Rebuild all four
  X4 envs after each change to track the remaining slot headroom.

## Testing

- Host tests: everything above that is not device glue, run with the PSRAM
  allocator switched off.
- The browser emulator the X4 Pro images are tried in
  (https://serialx.github.io/eink-qemu/) emulates the S3; check whether it has
  a C3/X4 target before relying on it. If not, the X4 is tested on hardware.
- On a device: free heap and the low-water mark over a long session in each
  app, with Wi-Fi and Bluetooth on and off.

## Open questions

- How much heap does an app really get on the X4 with Wi-Fi off? Phase 1 adds
  the boot and app-start `MEM` log line; still to measure on device, along with
  Wi-Fi on and Bluetooth on.
- Does CrossPlay's on-screen keyboard already work with buttons on the X4?
- Does the chess engine's search fit the C3's stack and speed?
- Is one X4 image with both companions what we want, or the same three-way
  split as the X4 Pro for consistency? Phase 1 built the four-way split to
  mirror the X4 Pro; after phase 2 `x4_pet` uses 95.4% of the slot and
  `x4_both` 97.9% (176,896 bytes spare). Later code additions need to fit that
  headroom.
