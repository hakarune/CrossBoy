# CHECKPOINTS.md -- what to flash, in what order, and what to look for

PLAN.md's hardware checkpoints, written up by the unattended run so they can be
worked through on the device without re-reading the plan.

**No firmware has run on hardware.** The first compile, on a build machine on
2026-12-08, found and fixed two bugs; `x4pro` and `gh_release_x4pro` now build
and link clean. The build command is given with each checkpoint. See PROGRESS.md
for the deferred list and the device results still outstanding.

## Before any of it: get the tree

```bash
git clone --recursive https://github.com/hakarune/CrossRetro.git
cd CrossRetro
git checkout crossretro/main
git submodule update --init --recursive     # freeink-sdk at gb/main
```

The SDK submodule points at `hakarune/freeink-sdk` branch `gb/main`, which is
pushed and whose pinned commit (`0352e7c`, seven commits past the CrossPlay pin
`58ee439`) is reachable there, so `--recursive` resolves without any extra step.

Then, before trusting anything below:

```bash
pio run -e x4pro                 # the dev build, LOG_LEVEL=2
pio run -e gh_release_x4pro      # what a release would ship
./scripts_local/check.sh         # host tests AND the device builds
```

`check.sh` is the real gate and it was never run as a whole during the
unattended run: its suite loop requires an exec bit that Android shared storage
cannot provide, so the suites were run individually instead. **Expect it to
find things Termux could not**, in particular any ESP32 compile error in the
Game Boy app, which compiled for the first time only on 2026-12-08.

## Flashing order

1. **Checkpoint 1**, the baseline. Proves the fork did not break the reader.
2. **Checkpoint 2**, the Game Boy app.

3. **Checkpoint 3a**, the Stadia descriptor capture. Reachable now, and worth
   doing early: it is the one thing only a device can provide, and it retires
   the constructed descriptor the gamepad tests currently lean on. It needs its
   own build flag, so it is a separate flash.

4. **Checkpoint 4**, turbo mode. Reachable now that the panel driver is
   ported. It is the same `.bin` as checkpoint 2, so no extra flash: do it in
   the same session, right after measuring the stock update rate.

Checkpoint 3b is now written too (the pairing path and the Controllers screen,
2026-12-08): it is the same `.bin` as checkpoint 2, so it needs no extra flash
-- do it in the same session, after checkpoint 2 and before or with checkpoint
4. Its steps are at the foot.

Install with crosspointreader.com/install, X4 Pro, Advanced options, Custom
`.bin`. The partition table only changes on a full serial flash, so a first
install from USB is worth doing once rather than an OTA.

---

## CHECKPOINT 1 -- the baseline still reads

**Build:** `pio run -e x4pro`, then flash
`.pio/build/x4pro/firmware.bin`.

Nothing here is new behaviour. The point is that pointing OTA, the SDK and the
version at the fork did not disturb the reader, and that the two new games on
the shelf did not cost anything elsewhere.

Check, in order:

- [ ] It boots to Home, and Home still has **Games** and **Apps** rows.
- [ ] Wi-Fi joins a network.
- [ ] Calibre OPDS lists books: `http://10.1.1.10:8081/opds`.
- [ ] The web portal loads, and an upload works.
- [ ] An existing game plays. Chess or Solitaire; anything that was there before.
- [ ] **Settings, About: the version reads the release you flashed plus `-x4pro` (for example `1.17.2-alpha.2-x4pro`).** This is
      the one genuinely new thing to look at. If it says anything else, the
      `[crossretro]` section in `platformio.ini` is not reaching the env.
- [ ] **Settings, Check for updates.** It should report no update and NOT offer
      to install anything. It is now asking
      `api.github.com/repos/hakarune/CrossRetro/releases/latest`, which has no
      releases yet, so "no update" is the correct answer. If it offers a
      CrossPlay build, the OTA repoint failed and **do not install it** -- it
      would replace this firmware with stock CrossPlay.

### Two new games, while you are here

- [ ] **TIC TAC TOE** is on the Games shelf. Play one game against HARD; it
      cannot be beaten, so a draw is the expected result. Tap DIFFICULTY to get
      EASY and beat it. Then 2 PLAYERS, which is pass-and-play.
- [ ] **HANGMAN** is on the shelf. With nothing in `/Games/hangman/` it should
      show one category, `EVERYDAY`, and say `NO WORD LISTS ON THE CARD`. Put a
      `.txt` file of one word per line in `/Games/hangman/` and it should appear
      as a category named after the file, with its word count.

---

## CHECKPOINT 2 -- the Game Boy app

**Build:** `pio run -e x4pro`, then flash `.pio/build/x4pro/firmware.bin`.

**Compiled 2026-12-08, never run on hardware.** The first compile found two
bugs (a lost `CROSSINK_GAMEBOY` gate in `peanut_gb_impl.c` and Turbo's missing
`HalDisplay` forwarders), both fixed; it now builds and links clean. What is
verified is the emulator cores (900 frames of state equivalence, the dither
byte-identical to its reference) and the app's own logic (933 checks); what is
NOT verified is any line of the device glue against real hardware.

Put your own dumps in `/Games/GB/` on the card first. The folder is created on
first entry if it is missing, and it is reachable from the web portal's file
manager, so ROMs can be uploaded from a phone.

Check, in order:

- [ ] **GAME BOY** is on the Games shelf and opens to a list of your ROMs,
      alphabetical. A game with a `.sav` beside it shows `SAVE` in its row;
      others show `GB` or `GBC`.
- [ ] An empty `/Games/GB/` says where to put a ROM rather than showing a blank
      list.
- [ ] More than eight ROMs: the two side keys page the list, and the band shows
      `2/3`. Walking off either end does nothing (no repaint).
- [ ] Open a game. It should draw at 3x in portrait, 480x432, centred, with the
      D-pad and A/B below it and a SEL / START / MENU row at the foot.
- [ ] **Play a few minutes.** Report the update rate you see. Expected is about
      **1.3 pictures a second**: that is the panel's stock Fast refresh (~680 ms
      on the X4 Pro's UC8279), and it is the number item 6's Turbo mode exists
      to improve. Note any ghosting.
- [ ] The two **side keys** are A and B. Settings can swap them.
- [ ] Save in-game, then MENU, then SAVE. Then QUIT (which saves first), reopen
      the game, and confirm the save loaded.
- [ ] **CONTINUE** appears at the top of the list after playing something, and
      opens that game. Delete that ROM from the card and confirm the row
      disappears rather than opening a different game.
- [ ] **Sleep and wake** while playing: the save should survive. The app comes
      back on its own library screen, not mid-game -- that is deliberate, the
      same as Checkers and Knucklebones.
- [ ] A **.gbc** game runs in colour-dithered mode. A `.gb` file whose header
      asks for Color hardware should also take the colour core: the header wins
      over the extension.
- [ ] **A cartridge with no battery** (many puzzle games): MENU shows SAVE
      greyed out with `NO BATTERY` beside it, rather than hiding the row.
- [ ] **Memory.** Watch the serial log for the heap at game start, and after
      quitting open an EPUB to confirm the reader did not lose memory to the
      session. PLAN.md asks for this explicitly.
- [ ] A deliberately broken file (rename a `.txt` to `.gb`) should show an error
      screen naming the reason, and a tap should return to the library. It must
      not reboot the device.

### Known gap at this checkpoint

**Only one finger at a time.** The touch controls read a single contact, so B
and A cannot be held together by touch. The side keys are how you hold a button
while a finger is on the D-pad. Ink-boy reads two contacts; this fork's
`MappedInputManager` exposes no multi-touch accessor and adding one needs an SDK
change plus two seams. See PROGRESS.md.

---

## CHECKPOINT 3a -- capture the Stadia's descriptor

Reachable now. The other two below are not.

- **CHECKPOINT 3a (capture)** -- item 5, BLE gamepad. The most useful thing a
  device can do for this work, because it is the only thing on this list that
  cannot be substituted for.

  Build with the report debug flag on, so the descriptor is printed:

  ```bash
  PLATFORMIO_BUILD_FLAGS="-DFREEINK_BLE_HID_REPORT_DEBUG=1" pio run -e x4pro -t upload
  ```

  Then: put the Stadia in pairing mode (hold **Y + Stadia** for 2 seconds, the
  light flashes orange), open the serial monitor
  (crosspointreader.com/debug, Serial monitor), and run a scan from the app.

  The pad should now APPEAR in the list -- it did not before, because it
  advertises a gamepad appearance with no HID service UUID and the scan
  accepted keyboards only. On connect the log prints the report map as a
  **pasteable C array** between
  `--- report map, N bytes, paste into descriptors/ ---` and
  `--- end report map ---`.

  Save that block as `host-tests/gameboy/descriptors/stadia.h`, add a
  provenance line saying which controller and which firmware it came from, and
  point the Stadia tests at it instead of `stadia_shaped.h` -- which is
  CONSTRUCTED from public descriptions and says so. Then
  `host-tests/gameboy/run.sh` is testing a real pad's bytes.

  If the connect times out rather than reaching the map, `kConnectTimeoutMs`
  in `BleKeyboardHost.cpp` is 8000ms and is the one knob to raise; it was left
  alone because raising it affects page turners too and there was no Stadia to
  measure against.
---

## CHECKPOINT 4 -- turbo mode

**Build:** the same `.bin` as checkpoint 2. Do the two together, because
checkpoint 2 asks you to measure the stock update rate and this one is that
measurement repeated with turbo on.

Turbo drives the panel outside its rated limits and **may shorten the screen's
life**. It is off by default, resets to off at every boot, and only arms on the
emulator screen. What the host tests prove is which bytes reach the panel; what
nobody can know without this checkpoint is what the panel does with them.

The three things turbo changes: the PLL frame rate to `0x0F`, the DU waveform to
40% of its frame counts (host-loaded, replacing the panel's built-in one), and
the display SPI to 20MHz from the driver's 10.

Check, in order:

- [ ] **Game Boy settings shows a TURBO row**, and it names the panel it found.
      Turbo was validated only on UC8279 variant `0x68`. On any other
      controller or variant the row is greyed and says which one it saw --
      which is the expected result on a different panel revision, not a bug.
- [ ] Turning it on the first time shows a **confirm dialog** with the
      shortened-life warning. Decline it and turbo stays off. Accept, and the
      dialog does not appear again.
- [ ] **The update rate with turbo on.** Expected about **3 pictures a second**
      against checkpoint 2's ~1.3. Report the number you actually see; it is
      the only real measurement of this item.
- [ ] **Ghosting.** Look at it honestly after a few minutes of play, especially
      on scrolling backgrounds. A shortened DU waveform ghosts more than a full
      one -- the question is whether it is acceptable, and if it is not, the knob
      is `kTurboDuPercent` in `GameBoyActivity.h` (raise it toward 100, which is a
      no-op scale and a useful A/B control).
- [ ] **Leaving the game restores the reader.** Quit, then turn pages in an
      EPUB. Page turns must look exactly as they did at checkpoint 1 -- the
      driver writes the stock frame rate back on the first non-Fast refresh. If
      reader page turns stay fast or start ghosting, that restore is the thing
      to look at.
- [ ] **The six ways out all drop turbo**, each followed by a page turn in the
      reader to confirm: quit, open the in-game menu, sleep and wake, let the
      battery get low, and start an OTA check.
- [ ] **A reboot leaves turbo off as a driving state** even though the
      preference is remembered: turn turbo on, play, reboot, open a book first.
      Page turns must be stock before you ever enter the game again.
- [ ] A full refresh during a game -- the periodic de-ghost -- should look like
      a normal full refresh, not a fast one. Turbo is Fast-only by design.

## CHECKPOINT 3b -- pair, map, play, hand back

**Build:** the same `.pio/build/x4pro/firmware.bin` as checkpoint 2; the
Controllers screen shipped in it. The app's GAMEPAD toggle must be ON
(Controllers screen) before any of this.

- [ ] **The screen is where the plan says.** Game Boy app, in-game menu,
      SETTINGS, CONTROLLERS. With the GAMEPAD toggle off, FIND CONTROLLERS and
      MAP BUTTONS are greyed, and the toggle's turning on brings the radio up
      (the header's right label says so once a pad links).
- [ ] **Scan and pair.** Put the Stadia in pairing mode (hold Y + Stadia for 2
      seconds; the light flashes orange). FIND CONTROLLERS lists it; tap it.
      The status line should name the pad once it links. A pad that fails to
      link shows the failure text instead.
- [ ] **Map it.** MAP BUTTONS, TEACH THIS CONTROLLER: press A, B, START,
      SELECT on the pad when asked. A pad with a hat or sticks asks only for
      those four; a pad with neither also asks UP/DOWN/LEFT/RIGHT. The
      mapping survives leaving the app (stored per controller on the card).
- [ ] **Play with the pad.** Start a game; the D-pad, A/B, START/SELECT all
      come from the pad, and touch and the side keys still work at the same
      time.
- [ ] **A dropped pad comes back.** Turn the pad off and on mid-game; within
      about 5 seconds the link returns without leaving the game.
- [ ] **Hand-back.** Quit the game to the shelf, open an EPUB, and turn pages
      with a BLE page turner (if one is bonded): the reader's radio must work
      again. Then re-enter a game: the pad reconnects without re-pairing.
- [ ] **FORGET.** On the Controllers screen, FORGET a pad: it disappears from
      the list and the radio forgets the bond.
- [ ] **Battery**: this build does NOT show a pad's battery level -- the
      stack does not read the HID battery service yet. Not a defect to hunt.
