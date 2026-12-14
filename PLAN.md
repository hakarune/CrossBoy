# PLAN.md — CrossRetro for the Xteink X4 Pro

A personal fork of **CrossPlay** (itself a fork of CrossPoint Reader) that adds:

1. Tic-tac-toe and Hangman on the Games shelf
2. A Game Boy / Game Boy Color emulator app, ported from **Ink-boy**
3. Real **BLE gamepad** support (Stadia first, then Xbox BLE)
4. A **Turbo mode** toggle (Ink-boy's fast-refresh driver patch), off by default

Everything CrossPlay already has stays as-is: CrossPoint's reader, WiFi, Calibre
OPDS, the web portal (upload, settings, WebDAV), SD plugins, OTA, and CrossPlay's
games (Solitaire, Minesweeper, Sudoku, etc.).

Target device: **Xteink X4 Pro only** (ESP32-S3, 480x800 touch). Build env: `x4pro`.

---

## 0. Ground rules for Claude Code

### Workflow
- The main thread reads the docs and writes the code itself. No delegated coding.
- After each numbered work item below is complete, spawn **one auditor subagent**
  that has not seen the work. It checks the diff against that item's
  **Acceptance** list, runs the build and the tests, and reports pass/fail with
  specifics.
- Fix what the auditor finds and re-audit. **Max 3 audit cycles per item.** If an
  item still fails after 3, stop and report to Trevor.
- After consensus (the auditor passes), continue to the next item autonomously.
- **Commit locally after each passed item. Do not push anything** until Trevor
  says to push.
- **Never flash the device.** At each `HARDWARE CHECKPOINT`, build `firmware.bin`,
  say exactly what to test, and stop until Trevor reports back.

### Read before writing any code
In this repo:
- `AGENTS.md` / `CLAUDE.md`
- `LOCAL_SCOPE.md`: the fork's rules. Everything new goes in new files. Every
  upstream-owned file touched gets a row in its seam table.
- `docs/building-apps.md`, `docs/shelf.md`, `docs/design-language.md`, `docs/buttons.md`
- `src/apps_local/sample/`: the minimal app template
- `src/apps_local/Shelf.cpp`: the single list of games and apps
- `lib/BlePageTurner/`: the radio abstraction (`RadioPort.h`, `SdkRadio.cpp`)

Reference only, never a merge source: Ink-boy, cloned to `reference/inkboy`
(originally `../inkboy`; moved inside the tree and gitignored) from
`https://github.com/hellominecraft913-dev/Ink-boy`.

### Hard constraint: Bluetooth Classic is impossible
The ESP32-S3 supports **Bluetooth LE only**. Classic (BR/EDR) controllers, such
as the 8BitDo Zero 2 and most generic Amazon pads, can never be detected on this
hardware. Do not attempt BR/EDR. Target BLE HID gamepads only. The Stadia
controller in Bluetooth mode is BLE 4.2. Xbox Wireless controllers are BLE on
firmware 5.x+.

---

## Unattended mode (overnight runs)

When Trevor starts a run with "unattended mode", the rules below override the
rest of this plan wherever they disagree.

**Don't wait at hardware checkpoints.** At each `HARDWARE CHECKPOINT`:
- Build the firmware for that point and copy it to
  `dist/checkpoint-<N>-<short sha>.bin`.
- Append the checkpoint's test steps to `CHECKPOINTS.md`, with the .bin path and
  what to look for.
- Then keep going with the next item.

**Order and dependencies.** Work through items 1 → 2 → 3 → 4 → 5 → 6. Items 2
and 3 don't depend on anything but item 1. Items 5 and 6 depend on item 4.
- Item 5: do everything that runs off-device. For the parser tests, use a
  synthetic gamepad descriptor plus a Stadia-shaped one built from public
  descriptions. Mark the real-device capture (3a) as pending in `CHECKPOINTS.md`.
- Item 6: build it fully, with turbo default OFF. It is only ever tested by
  Trevor.

**If an item fails 3 audit cycles:**
- Leave its work on a branch `wip/<item>`.
- Return to `crossretro/main` and log the failure in `PROGRESS.md`.
- Continue with the next item that doesn't depend on it.
- If everything left depends on it, stop.

**Progress log.** After every item, and before any long step, update
`PROGRESS.md` with:
- What finished
- Commit hashes
- Audit results
- What's next
- Anything skipped, and why

If the session restarts, reads `PROGRESS.md` first and resume from there.

**Environment problems are not blockers.**
- If PlatformIO is missing, install it in a venv without root:
  `python3 -m venv ~/.venvs/pio && ~/.venvs/pio/bin/pip install platformio`,
  then use `~/.venvs/pio/bin/pio`.
- If something needs root (for example SDL2 dev libraries for the simulator),
  don't try `su` or `sudo`. Log it in `PROGRESS.md` under "Needs Trevor (root)"
  and continue without it. Treat simulator screenshots as optional in that case:
  host tests and the device build must still pass.

**Never, in unattended mode:**
- Flash a device.
- `git push`, or anything with `gh` that changes GitHub.
- `git reset --hard`, `git clean -fdx`, a force anything, or history rewrites on
  `crossretro/main`.
- Delete files outside the repo, its `.pio/`, or the PlatformIO venv.
- Change anything outside the CrossRetro folder, except the PlatformIO install
  under `~/.platformio` and `~/.venvs/pio`.

**Done.** When all items are done or blocked, write a final summary at the top
of `PROGRESS.md`: per-item status, firmware files to flash and in what order,
everything in "Needs Trevor", and the next decisions. Then stop.

---

## 1. Setup and baseline

**Tasks**
1. Fork `ma-r-s/crossplay` to Trevor's GitHub as **CrossRetro** and clone it
   (done by the setup prompt; skip if `origin` already points at CrossRetro).
2. Fork `ma-r-s/freeink-sdk` to Trevor's GitHub (also done by the setup prompt).
   Repoint `.gitmodules` `freeink-sdk` at his fork, keeping branch
   `fix/sd-free-space` as the base, and create branch `gb/main`. Work items 4
   and 5 patch the SDK there.
3. Repoint OTA at the new fork. `src/network/OtaUpdater.cpp` points its release
   URL at `ma-r-s/crossplay`. Left alone, the device would "update" back to stock
   CrossPlay and lose everything here. This is an existing seam, so update its
   row in `LOCAL_SCOPE.md`.
4. Set the version suffix in `platformio.ini` so builds read `-crossretro` (for example
   `<crossplay version>-crossretro.0`).
5. Build `pio run -e x4pro`. Run the simulator (`scripts_local/sim.sh`) and the
   existing host tests (`scripts_local/check.sh`).

**Acceptance**
- Clean `x4pro` build. Existing host tests pass. The simulator boots to Home.
- The OTA URL resolves to the new fork's releases. `grep -r "ma-r-s/crossplay" src/`
  shows nothing left that drives updates.
- `LOCAL_SCOPE.md` seam table is updated.

**HARDWARE CHECKPOINT 1:** Trevor flashes the baseline build
(crosspointreader.com/install → X4 Pro → Advanced options → Custom .bin). He
confirms WiFi, Calibre OPDS (`http://10.1.1.10:8081/opds`), the web portal and
an existing game.

---

## 2. Tic-tac-toe

**Tasks**
- `src/apps_local/tictactoe/`, following `docs/building-apps.md` and the
  `sample/` app.
- 3x3 touch grid. Modes: vs device (easy is random, hard is minimax) and
  2-player pass-and-play. Score tally for the session. Play Again / Close dialog
  matching the other games.
- Buttons per `docs/buttons.md`. Back is the left-edge swipe.
- Register it in `Shelf.cpp` under Games.
- Host test: win/draw detection, and minimax never loses.

**Acceptance**
- Simulator screenshots of empty board, a win and a draw, in portrait. They pass
  the header-row check built into `sim-shot.sh`.
- Host test passes. No upstream files touched besides what the shelf docs say.

## 3. Hangman

**Tasks**
- `src/apps_local/hangman/`.
- Word lists from SD: `/Games/hangman/*.txt`, one word per line. Each file is a
  category, picked at start. Ship a small default list compiled in for when the
  SD folder is empty. Keep it family-friendly.
- On-screen A-Z keyboard. Use the existing keyboard component if it fits,
  otherwise a 26-key grid. Guessed letters are disabled. Draw the gallows in 6
  stages. Show the word on loss.
- Host test: guess logic, repeated letters, win/loss states, word file parsing
  (CRLF, blank lines, mixed case, UTF-8 letters skipped or rejected cleanly).

**Acceptance**
- Simulator screenshots of the category pick, mid-game, a win and a loss.
- An empty or missing SD folder falls back to the built-in list with no crash.

---

## 4. Game Boy app (stock refresh only)

Port Ink-boy's emulator as a CrossPlay app. No driver patch in this item: every
display call must be one CrossPlay's `HalDisplay` already has.

**Sources in `reference/inkboy`**
| From | To |
|---|---|
| `lib/PeanutGB/` (MIT, Mahyar Koshkouei) | `lib/PeanutGB/` as-is |
| `lib/WalnutCGB/` (MIT, Mr. Paul) | `lib/WalnutCGB/` as-is |
| `src/peanut_gb_impl.c`, `src/walnut_cgb_impl.c`, `walnut_cgb_port.h`, `walnut_cgb_color.h` | `src/apps_local/gameboy/core/` |
| `src/activities/gameboy/GameBoyActivity.{h,cpp}`, `CgbDither.h` | `src/apps_local/gameboy/` |
| `src/activities/GameLibraryActivity.{h,cpp}` | `src/apps_local/gameboy/GameLibraryActivity.*` |
| `src/activities/GameBoySettingsStore.h` | `src/apps_local/gameboy/GameBoySettings.*` |
| `integration/host_smoke/*` | `host-tests/gameboy/` |

**Tasks**
1. Copy the cores. Add both licenses to `THIRD-PARTY-NOTICES.md`. Credit Ink-boy
   (MIT) and thebitsworld in the app's About text and the README.
2. Port `GameBoyActivity` to CrossPlay's activity, render and input APIs. Drop
   every `CROSSINK_GAMEBOY` hook. Entry is the shelf, not Home.
3. Remove all fast-refresh code paths for now (`setFastRefreshTuning`,
   `setFastRefreshDuScale`, `setFastRefreshDiffWindow`, `displayBufferOverlapped`,
   `setDisplaySpiHz`, `kRefreshPresets[1]`). Keep the structure so item 6 can put
   them back behind one flag. Keep the periodic cleaning refresh.
4. Game Library:
   - ROM folder `/Games/GB/` (create it if missing). Accept `.gb` and `.gbc`.
     Also list the ROM folder in the web portal's file manager so ROMs can be
     uploaded from a phone. Use the existing upload route; no new server code
     unless needed.
   - Saves: `.sav` next to the ROM. Autosave cartridge RAM on the existing
     interval, plus on exit, sleep and low battery.
   - Remember the last-played ROM, and add a "Continue" row at the top.
5. Display: 160x144 at integer 3x scale (480x432), centered in portrait. Dither
   the 4 GB shades as Ink-boy does. GBC goes through `CgbDither`.
6. Touch controls: a D-pad below the screen area, A/B, Start/Select, and an
   in-game menu (Resume, Save, Settings, Quit). The side keys map to A/B by
   default and can be changed in settings.
7. Shelf: register "Game Boy" under Games.
8. Host tests: port Ink-boy's smoke tests (CGB test ROM, dither test). Add a save
   round-trip test.

**Acceptance**
- Clean build. Host tests pass. The simulator runs a test ROM with an
  input-scripted run, and screenshots show the game screen and the menu.
- A heap/PSRAM report at game start fits within the budget used by other apps
  (see `docs/building-apps.md` on memory). No regression in reader memory after
  quitting the game, verified by opening an EPUB after a game session in the
  simulator.
- No fast-refresh symbol from Ink-boy remains reachable.
- `LOCAL_SCOPE.md` updated if any upstream file was touched.

**HARDWARE CHECKPOINT 2:** Trevor flashes and tests with his own ROM dumps
(Link's Awakening, Mario Golf): load, play a few minutes, save in-game, quit,
reload the save, and play through a sleep and wake. He reports the screen update
rate felt (expected about 1.3 per second) and any ghosting.

---

## 5. BLE gamepad support

The biggest item. The SDK's `BleKeyboardHost` is built for keyboards and page
turners. It only lists devices advertising HID service `0x1812` or keyboard
appearance `0x03C1`, decodes keyboard and consumer reports, and turns gamepad
axes into crude taps. `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1`, with 4 bonds.

**Design decisions (already made)**
- Stay on NimBLE inside the SDK. Do **not** add Bluepad32: it brings its own
  BTstack-based stack and would fight the page-turner radio. Its Stadia and Xbox
  BLE parsers may be read as a reference (Apache-2.0); keep attribution if any
  logic is adapted.
- One radio, one owner. While the Game Boy app is in front, it owns the radio in
  gamepad mode. On exit, the radio goes back to page-turner mode. Arbitration
  goes through `lib/BlePageTurner`'s radio port; do not start or stop NimBLE
  from the app directly.

**Tasks in the SDK fork (`gb/main`), `libs/network/BleKeyboardHost`**
1. Scan:
   - Also accept gamepad appearance `0x03C4`, joystick `0x03C3`, and
     HID-service advertisers with no name.
   - Keep the scan-response and extended-advertising handling already there.
   - Raise `kMaxDiscovered` if memory allows. Show unnamed devices by address.
     Sort by RSSI.
2. Report map parser:
   - Parse the full HID report descriptor: Generic Desktop page
     Gamepad/Joystick collections, Button page `0x09`, Hat switch `0x39`,
     X/Y/Z/Rz axes, report IDs.
   - Produce a `GamepadLayout` (bit and byte offsets per control) and decode
     reports into a `GamepadState` (16 buttons, hat, 4 axes).
   - Add a gamepad event callback next to the keyboard and raw ones.
3. Connect robustness (aimed at the Stadia's repeated failures):
   - Encrypt and bond before subscribing.
   - Subscribe to every Input Report characteristic, writing a CCCD for each.
   - Use report protocol mode, with a sensible MTU and connection params.
   - Add a longer connect timeout and retry with backoff.
   - Log every step at a debug level readable over the serial monitor.
4. Expose the new API through `freeink::` without breaking the page-turner path.

**Tasks in the app**
5. `src/apps_local/gameboy/Controller*`, with a "Controllers" screen in Game Boy
   settings:
   - Scan, list and pair. Show the connected device and battery level if
     reported. Forget a pairing.
   - Button mapping: "press the button for A", and so on. Mappings are stored per
     controller. Built-in defaults for the Stadia and for the standard Xbox BLE
     layout.
   - Auto-reconnect a bonded controller when the game starts.
6. Input merge: gamepad, touch and side keys all work at once. The hat and left
   stick both drive the D-pad, with a deadzone.
7. Hand-back: on app exit or sleep, disconnect the gamepad and restore
   page-turner mode. A page turner bonded before the game reconnects afterward.

**Host tests**
- Report map parser against real descriptors. Captured descriptors live in
  `host-tests/gameboy/descriptors/`, with one synthetic case if a real one isn't
  available yet. Include the Stadia descriptor once captured at Checkpoint 3a.
- Decode tests: buttons, hat in all 8 directions plus neutral, axes with
  deadzone, report-ID routing.
- Radio ownership: entering and leaving the game restores page-turner mode
  (using `test/FakeRadio`).

**Acceptance**
- The page-turner path is unchanged: existing BLE page-turner tests pass.
- Parser and decode tests pass. The auditor confirms no Classic/BR-EDR code was
  added.

**HARDWARE CHECKPOINT 3a (capture):** Trevor puts the Stadia in pairing mode
(hold Y + Stadia for 2 seconds; the light flashes orange). He runs the scan with
the serial monitor open (crosspointreader.com/debug → Serial monitor) and sends
the log, including the report map dump. Claude Code adds that descriptor to the
host tests before any further fixes.

**HARDWARE CHECKPOINT 3b (play):** pair, map, play, then exit the game and
confirm a page turner still works in the reader. Re-enter the game and confirm
the Stadia reconnects without re-pairing.

---

## 6. Turbo mode (driver patch behind a toggle)

**Tasks in the SDK fork (`gb/main`)**
1. Re-apply Ink-boy's display additions on top of the current SDK:
   - `FreeInkDisplay.{h,cpp}`: `setFastRefreshTuning`, `setFastRefreshDuScale`,
     `setFastRefreshDiffWindow`, `setDisplaySpiHz`, `lastRefreshTimings`
   - `PanelDriver.h`
   - `Uc8279X4Driver.{h,cpp}`
   - `pulseScan`, `pulseFinish` and `endPulseDrive` only if the emulator actually
     uses them.
   Diff `reference/inkboy/freeink-sdk/libs/display` against this repo's SDK. Port only
   the additions, not Ink-boy's older copies of unrelated code.
2. Defaults are untouched. With tuning at (0,0), DU scale 0, diff window off and
   SPI at the driver default, every refresh must behave exactly like stock.

**Tasks in the app**
3. `HalDisplay` passthroughs for the new calls. This is an upstream-owned file,
   so keep it minimal and add a seam row.
4. **Turbo mode** setting in Game Boy settings, plus a quick toggle in the
   in-game menu:
   - Default **OFF**.
   - First time it's turned on, show a confirm dialog: "Turbo drives the screen
     outside its normal limits for about 2–3x faster updates. It may shorten the
     screen's life. Use it for games only." Buttons: [Enable] [Cancel].
   - Only offered when the panel is the validated one (UC8279, variant `0x68`,
     Ink-boy's `fastRefreshValidated()`). Otherwise show the row greyed out,
     with "Not supported on this screen (<controller>-<variant>)".
   - **Scoped to the game:** turbo settings are applied when the emulator screen
     is entered and turbo is on, and reset to stock on every exit path (quit,
     menu, sleep, low battery, crash, OTA start). They are also reset at boot no
     matter what, so a crash mid-game can never leave the reader in turbo.
   - The periodic cleaning refresh stays on in turbo.
5. Optional debug overlay (dev builds only): measured updates per second from
   `lastRefreshTimings`.

**Host tests**
- A settings state machine test: turbo never stays active outside the game
  screen, whatever the exit path.

**Acceptance**
- With turbo off, the screen behaves exactly as in item 4. The auditor diffs the
  refresh calls made.
- Turbo can't be enabled on an unvalidated panel.
- Seam rows are added for `HalDisplay`.

**HARDWARE CHECKPOINT 4:** Trevor checks his panel ID, which is shown on the
turbo row or in the log. With turbo on, he reports the update rate (expected
about 3 per second) and ghosting. He then leaves the game and confirms the
reader's page turns look normal.

---

## 7. Release prep (local only)

- Bump the version, build `gh_release_x4pro`, and write release notes covering
  the new apps, the controller list (BLE only, with the Classic limitation
  explained), and the turbo warning.
- README section: install via crosspointreader.com Custom .bin, ROMs in
  `/Games/GB/`, hangman word lists in `/Games/hangman/`, how to pair a Stadia,
  and what Turbo does.
- Tag locally. **No push, release or upload** until Trevor says so.

---

## Keeping up with CrossPlay

- Pull CrossPlay updates with its own sync workflow (`scripts_local/` and
  `LOCAL_SCOPE.md`). After each sync, re-check every seam this fork added, by
  name.
- Rebase the SDK fork `gb/main` onto whatever SDK commit CrossPlay moves to.

## Out of scope
- Classic Bluetooth controllers (not possible on the ESP32-S3).
- GBA, NES and SNES. A Link to the Past is a SNES game; Link's Awakening is the
  target.
- Shipping or downloading ROMs. Trevor supplies his own dumps.
- Any change to the reading experience. That belongs upstream.
