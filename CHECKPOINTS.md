# CHECKPOINTS.md -- what to flash, in what order, and what to look for

PLAN.md's hardware checkpoints, written up by the unattended run so they can be
worked through on the device without re-reading the plan.

**No firmware was built.** The run happened in Termux on Android, where
PlatformIO's ESP32 toolchains do not run, so every `.bin` below has to be built
on a build machine first. The build command is given with each checkpoint. See
PROGRESS.md for the full deferred list.

## Before any of it: get the tree

```bash
git clone --recursive https://github.com/hakarune/CrossBoy.git
cd CrossBoy
git checkout crossboy/main
git submodule update --init --recursive     # freeink-sdk at gb/main
```

The SDK submodule points at `hakarune/freeink-sdk` branch `gb/main`, which is
pushed and whose pinned commit (`58ee439`) is reachable there, so `--recursive`
resolves without any extra step.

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
Game Boy app, which has never been compiled for the target.

## Flashing order

1. **Checkpoint 1**, the baseline. Proves the fork did not break the reader.
2. **Checkpoint 2**, the Game Boy app.

3. **Checkpoint 3a**, the Stadia descriptor capture. Reachable now, and worth
   doing early: it is the one thing only a device can provide, and it retires
   the constructed descriptor the gamepad tests currently lean on. It needs its
   own build flag, so it is a separate flash.

Checkpoints 3b and 4 belong to work that is not written yet (the pairing path
and the Controllers screen for 3b, the panel driver for 4); they are listed at
the foot so the order is visible, but there is nothing to flash for them.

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
- [ ] **Settings, About: the version reads `1.17.0-crossboy.0-x4pro`.** This is
      the one genuinely new thing to look at. If it says anything else, the
      `[crossboy]` section in `platformio.ini` is not reaching the env.
- [ ] **Settings, Check for updates.** It should report no update and NOT offer
      to install anything. It is now asking
      `api.github.com/repos/hakarune/CrossBoy/releases/latest`, which has no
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

**This code has never been compiled.** Expect to fix compile errors before this
checkpoint is reachable at all. What is verified is the emulator cores (900
frames of state equivalence, the dither byte-identical to its reference) and the
app's own logic (933 checks); what is NOT verified is a single line of the
device glue.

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
## Not yet reachable

Nothing to flash for these; the work is not written.

- **CHECKPOINT 3b (play)** -- item 5. Pair, map, play; then leave the game and
  confirm a page turner still works in the reader; re-enter and confirm the
  Stadia reconnects without re-pairing.
- **CHECKPOINT 4 (turbo)** -- item 6. Check the panel ID shown on the turbo row,
  then with turbo on report the update rate (expected about 3 a second) and any
  ghosting, and confirm leaving the game returns the reader's page turns to
  normal.
