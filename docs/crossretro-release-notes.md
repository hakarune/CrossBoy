# CrossRetro release notes

CrossRetro's own releases. CrossPlay's are in
[release-notes.md](release-notes.md) and are not these: the two carry separate
version numbers on purpose, because a device compares a release's tag against
the string compiled into it and the two forks publish from different places.

Install from crosspointreader.com/install, X4 Pro, Advanced options, Custom
`.bin`. CrossRetro publishes `firmware.bin` for the X4 Pro and nothing else.

## 1.17.0-crossretro.0

The first CrossRetro release. Everything CrossPlay had, plus:

### Three new games

**TIC TAC TOE.** Against the device at two strengths, or two people passing the
device across. HARD is a full minimax and **cannot be beaten**, so a draw
against it is the best result available; EASY plays anywhere. A session tally
counts each mode separately, because a draw against HARD and a draw against the
person opposite are not the same fact.

**HANGMAN.** Six lives and a word. Put your own word lists in
`/Games/hangman/` on the card, one word per line, one file per category, and
each file appears as a category named after it with its word count. A missing or
empty folder falls back to a built-in list and the picker says so, rather than
leaving you wondering whether the card was read. Lists written by hand are
expected: blank lines, Windows line endings, mixed case and duplicates are all
handled, and a line with a character no key can guess is skipped rather than
silently shortened.

**GAME BOY.** Your own `.gb` and `.gbc` dumps from `/Games/GB/`, with saves
written beside them as `.sav`. CrossRetro ships no ROMs. Saves are written on a
timer while you play, on quit, and before the device sleeps, so a flat battery
costs at most a minute. The last game played gets a CONTINUE row at the top of
the list.

The emulator is a port of **Ink-boy** by thebitsworld, built on **Peanut-GB**
(Mahyar Koshkouei) and **Walnut-CGB** (Mr. Paul), all MIT. See
[THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md).

### Controllers: Bluetooth LE only

**A Bluetooth Classic controller can never work on this device, and that is
hardware, not a missing feature.** The ESP32-S3 has a BLE-only radio: it has no
BR/EDR support at all, so a Classic pad cannot even be detected, let alone
paired. That rules out the 8BitDo Zero 2 and most generic pads sold as
"Bluetooth" without qualification.

What can work is a BLE HID gamepad. The scan now lists pads at all, which it
previously did not: it accepted keyboards only, and several pads -- the Stadia
controller among them -- advertise a gamepad appearance with no HID service in
their advertisement, so they were invisible.

**Gamepad support is implemented and host-tested, but has not run on hardware.**
The report-descriptor parser and decoder, the scan, the radio lease, the
Controllers screen and the button learner are in this release. Pairing and
mapping have not been tried against a real pad; CHECKPOINT 3b is that test. The
Stadia default table and descriptor are constructed from public descriptions
until CHECKPOINT 3a captures one.

### Turbo mode: off by default, and read this before turning it on

The X4 Pro's panel takes about 680ms for a refresh, which is about 1.3 pictures
a second. Turbo drives it harder -- a host-loaded waveform at 40% of its frame
counts, a faster frame rate, and the display SPI at the controller's rated
20MHz -- for roughly 2 to 3 times that.

> **Turbo drives the screen outside its normal limits for about 2-3x faster
> updates. It may shorten the screen's life. Use it for games only.**

That warning is shown once, the first time you turn it on, and you have to
accept it. Beyond that:

- It is **off by default** and it is **only offered on the panel it was
  validated on** (UC8279, variant 0x68). On any other screen the row is greyed
  out and names the panel it found.
- It is **scoped to the game**. It is applied when the emulator screen opens and
  reset to stock on every way out: quit, the in-game menu, sleep, low battery, a
  crash, and an OTA starting.
- It is **reset at boot no matter what**, so a crash mid-game can never leave
  the reader running in turbo.
- The periodic cleaning refresh stays on while it is active.

**Turbo is implemented and host-tested, but unverified on the panel.** The
settings row, the warning, the panel gate, the scoping, the SDK API and the
UC8279 register/waveform port are in this release, and turbo-off is asserted
byte-identical to stock. What has not been measured is the panel's response:
the speed and the ghosting are CHECKPOINT 4. The switch is safe to leave off.

### Updating

CrossRetro checks its own releases, not CrossPlay's. A CrossPlay build installed
over CrossRetro would remove the Game Boy app and every CrossRetro setting, so
"Check for updates" asks `github.com/hakarune/CrossRetro` and nothing else.
