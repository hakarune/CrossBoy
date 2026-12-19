<h1 align="center">CrossRetro</h1>

<p align="center">
  <strong>Retro games and old computers, on an e-reader.</strong><br>
  Firmware for the Xteink X4 Pro and the X4: everything CrossPoint reads and
  CrossPlay plays, plus Game Boy and Apple II emulators on the X4 Pro, a Bible
  reader, and more games.<br>
  <em>Formerly CrossBoy (renamed 2026-12-13).</em>
</p>

<p align="center">
  <a href="#what-crossretro-adds">What CrossRetro adds</a> &middot;
  <a href="#the-whole-shelf">The whole shelf</a> &middot;
  <a href="#install-it">Install it</a> &middot;
  <a href="docs/crossretro/README.md">Developer docs</a> &middot;
  <a href="#upstream-crossplay-and-crosspoint">Upstreams</a>
</p>

CrossRetro is firmware for the **Xteink X4 Pro**, an e-ink device with an 800x480
touch panel and two physical buttons, and for the original **Xteink X4**, which
has no touch and less memory and gets an edition of its own. It is the third
link in a chain, and each link added one thing:

| | |
| --- | --- |
| [**CrossPoint**](https://crosspointreader.com/) | made these devices good at **reading**: the EPUB engine, sync, the file browser |
| [**CrossPlay**](https://github.com/ma-r-s/crossplay) | added a shelf of games and apps, spaced-repetition flashcards, and two devices that play together |
| **CrossRetro** | adds a **Game Boy emulator**, an **Apple II emulator**, **BLE gamepad** support, **Turbo** (a faster refresh mode for games), a **Bible** reader, more games, an **X4 edition**, and takes out everything that talked to its upstreams' servers |

Between them the shelf holds **39 games and 14 apps**. Twelve of the games and
two of the apps are CrossRetro's own, and three games and three apps are ported
from [CrossNext](https://github.com/manuelx900/CrossNext). Everything from the two projects underneath is still here and
still works, apart from the apps CrossRetro removed for privacy, and all of it is
listed below -- you do not have to go and read their feature lists to find out
what this firmware does.

### Why it exists

E-ink is good at waiting, which is why a chess position or a flashcard suits it.
A Game Boy is the opposite: it wants to redraw sixty times a second, and this
panel takes about 680 milliseconds a frame.

CrossRetro is the attempt anyway, and most of its work is about that gap. The
emulator runs at full speed and the screen shows what it can; Turbo pushes the
panel to roughly three frames a second by driving it outside its rated timings;
and because a thumb on glass is a poor D-pad, a Bluetooth controller can drive
it instead.

## Status: what works and what has not been tested

**This fork is unfinished, and the honest state matters more than the feature
list.** It was started on an Android tablet in Termux, where no ESP32 toolchain
exists, and is now built and gated on Windows, but it still has not run on a
device:

| | |
| --- | --- |
| **Compiles; not yet run on hardware** | Every logic layer is host-tested and mutation-checked -- the emulator cores, the app's rules, the HID parser, the controller mapping, the panel-driver register writes -- and every screen is drawn and measured by the screen tests on every push. The device glue **builds and links clean** for the X4 Pro's ESP32-S3 (`pio run -e x4pro`, flash 93.1% on 2026-12-18) and the X4's ESP32-C3. Nothing has run on a device yet; CHECKPOINTS.md is the test plan. |
| **Turbo is written but unmeasured** | The panel driver really does change the temperature, frame rate and waveform, and turbo-off is asserted byte-identical to stock. Nobody has watched it run. The 2-3x figure is Ink-boy's measurement, not ours. |
| **Gamepads are implemented; not yet on hardware** | The descriptor parser, the scan, the radio handover, the button mapping and the in-app Controllers screen are written and host-tested. Pairing and mapping have never run against a real pad; CHECKPOINT 3a/3b is the test plan. The Stadia descriptor is still constructed until 3a captures it. |
| **The X4 edition is built, never run** | Four images for the original X4 (ESP32-C3, no PSRAM, no touch) since 2026-12-15: the whole shelf except the Game Boy and Apple II, which need the X4 Pro's memory. Its memory budget is measured on the host; no X4 has run one. |
| **Alpha releases, built by GitHub** | Every push builds eight images, four for the X4 Pro and four for the X4, and a `v` tag publishes them as a release ([docs/crossretro/releasing.md](docs/crossretro/releasing.md)). They are alphas: nobody has run one on a device yet. |

[PROGRESS.md](PROGRESS.md) is the per-item status,
[CHECKPOINTS.md](CHECKPOINTS.md) the hardware test plan, and
[docs/crossretro/changes.md](docs/crossretro/changes.md) the complete record of
what changed and what is knowingly missing.

## What CrossRetro adds

### A Game Boy, with your own ROMs

Put `.gb` and `.gbc` files in **`/Games/GB/`** on the SD card. **CrossRetro ships
no ROMs**; these are your own dumps. The folder is created on first use and the
web portal's file manager can reach it, so you can upload from a phone without
taking the card out.

The picture is 160x144 drawn at 3x in portrait, centred, with a touch D-pad and
A/B below it. Colour games run through a dither. The two side keys are A and B,
and settings can swap them.

Each game keeps two saves beside the ROM. **SAVE** (`.sav`, the file other
emulators read) is written when you pick SAVE in the menu, when you quit, and
before the device sleeps. **AUTO-SAVE** (`.auto.sav`) is written every minute
while you play, and is where a crashed game's last state goes, so neither the
timer nor a crash can overwrite the save you made. If both exist and differ,
opening the game asks which to continue from. A save interrupted by a power
cut is recovered from its `.tmp` or `.bak` file. The game you played last gets a
CONTINUE row at the top of the list. A cartridge with no battery says
`NO BATTERY` rather than offering a save that would do nothing.

The emulation is **Peanut-GB** by Mahyar Koshkouei, with **Walnut-CGB** by
Mr. Paul for Game Boy Color, both vendored unmodified. The app around them is
ported from **Ink-boy** by thebitsworld. See
[Credit and licence](#credit-and-licence).

### An Apple II, with your own ROMs

An Apple II+ with 64KB and a Disk II drive, for the slow, turn-based games of
the late 70s and 80s: text adventures, strategy, simulations, BASIC programs.
Put `.dsk`, `.do`, `.po` or `.nib` disk images (the 140KB 5.25-inch kind) in
**`/Games/Apple2/`** on the SD card, and `.d13` images of the older 13-sector
DOS 3.2 disks. A folder of disks inside it (`/Games/Apple2/My Disks/`) is read
too, one level deep, up to 512 disks in all.

**CrossRetro ships no Apple ROMs**: they are Apple's and copyrighted, so the
emulator needs your own dumps in the same folder. Any `.rom` file of 12KB (or
16KB) is taken as the Apple II+ ROM, and any `.rom` file of 256 bytes as the
Disk II boot ROM; the names do not matter. DOS 3.2 disks boot from the older
13-sector Disk II boot ROM, so put your dump of that one there too if you
have such disks: the app tells the two 256-byte ROMs apart by their code and
boots each disk from the one it needs. With only the 12KB ROM the
**APPLESOFT BASIC** row still works, at the `]` prompt with no disk.

The picture is 280x192 drawn across the full width in portrait, dark on light
like the reader, with a touch keyboard under it: letters and digits, a SYM
layer for punctuation, and ESC, CTRL, SPACE, DEL (the backspace), the arrows and RETURN. The two side
keys are SPACE and RETURN. The screen refreshes only when the picture changes,
so a game waiting for a key costs nothing. While the disk spins the machine
runs as fast as it can, so a disk that took ten seconds to load on the real
thing takes a second or two.

Quitting (QUIT in the menu, or Back twice), or the device going to sleep, saves the whole machine beside the
disk (`OREGON.dsk` gets `OREGON.a2s`) and writes anything the program saved
back into the disk image, so the next visit picks up where you left off. The
menu also has SWAP DISK for games that come on several disks, RESET (the
Ctrl-Reset key), RESTART, and END GAME, which leaves without keeping the
machine, so the disk starts over next time (what the program saved to the disk
is kept). A disk inside a folder shows the folder's name under its own. Colour is drawn as the black-and-white monitors of
the day showed it. Copy-protected originals are not supported; the `.dsk`
images most archives carry are already unprotected.

Applesauce flux captures (`.a2r`, often zipped) are converted on a computer
first, with Python 3 and nothing else installed:

```
python3 tools_local/apple2/a2r2disk.py "Oregon Trail.zip"
```

It writes `Oregon Trail.dsk` beside the zip when every sector reads cleanly
(`.d13` for a 13-sector DOS 3.2 disk), and a `.nib` (raw disk bytes, which keep simple copy protection) when some do
not. A folder can be given instead of a file. Protection that depends on
half tracks or exact timing does not survive the conversion, so a few
originals will not boot. 3.5-inch disks (Apple IIgs era) are skipped, and the
script warns about disks whose labels say they need an Apple IIe, IIc or IIgs,
or more than 64KB.

The emulator (CPU, memory, Disk II, video and its text font) is CrossRetro's
own, written for this firmware.

### Send files from a phone with LocalSend

Besides the web portal, **File Transfer** now takes files from the free
[LocalSend](https://localsend.org) app on Android, iOS, Windows, macOS and
Linux. Open File Transfer and join a network (or start the hotspot and join
it from the phone); the screen shows `LocalSend: <your player name>` at the
bottom, and the device appears under that name in LocalSend's Send tab. Pick
files, tap the device, and the reader asks **Accept** or **Decline** with the
file list. Progress is shown while it receives.

`.gb` and `.gbc` files go to `/Games/GB/`, where the Game Boy app finds them.
Everything else, books included, goes to the root of the card. A name that is
already taken gets ` (1)`, ` (2)` and so on rather than overwriting. Up to 32
files are taken per send; LocalSend skips the rest.

Receive only, over plain HTTP on port 53317 like the portal on port 80, so use
it on a network you trust. The phone's own Encryption setting can stay on: a
LocalSend sender talks to each receiver in the scheme that receiver announces.
If the device does not show up, the network may block multicast (common on
guest and campus Wi-Fi). Then turning off Encryption in LocalSend's settings
lets its fallback scan, which uses the phone's own scheme, find it.
**Not yet tried on a device against the LocalSend app**; the protocol handling
is covered by `host-tests/localsend`. Warpinator was considered and left out: it needs gRPC over HTTP/2 and TLS with
per-peer certificates, far too much for this chip's flash budget.

### Controllers, over Bluetooth LE only

**A Bluetooth Classic pad can never work here, and that is the chip rather than
a missing feature.** The ESP32-S3's radio is BLE-only -- no BR/EDR at all -- so
a Classic controller cannot even be detected. That rules out the 8BitDo Zero 2
and most generic pads sold as "Bluetooth" with no qualifier.

A BLE HID pad can work. The Stadia controller in Bluetooth mode is BLE 4.2;
hold **Y + Stadia for two seconds** and its light flashes orange for pairing.
Xbox Wireless controllers are BLE on firmware 5.x and later.

Any pad is read through its own HID report descriptor rather than a per-device
table, so a controller nobody has tested can still work, and a
"press the button for A" flow lets you map it yourself. There is one radio
shared with the page turner, and the game borrows it and gives it back, so a
page turner bonded before a game still works after it.

**Not verified on hardware:** the Controllers screen pairs, scans, forgets and
teaches a mapping, and the descriptor parser, radio lease and input merge are
host-tested. No real pad has been through it; CHECKPOINT 3b is that test.

### Turbo: a faster screen, at a cost

The panel takes about 680ms a refresh, which is about 1.3 pictures a second.
Turbo drives it harder for roughly two to three times that.

> **Turbo drives the screen outside its normal limits for about 2-3x faster
> updates. It may shorten the screen's life. Use it for games only.**

It changes three things on fast refreshes only: the forced temperature, the PLL
frame rate, and a host-loaded refresh waveform shortened to 40% of its frame
counts. A full refresh -- the one that clears ghosting -- is left exactly as
stock, and so is every refresh with Turbo off.

It is off by default, it asks you to accept that warning once, and it is only
offered on the panel it was validated on (UC8279 variant 0x68) -- on any other
screen the row is greyed out and tells you which panel it found. It is scoped
to the emulator screen and reset to stock on every way out, including sleep, a
crash and an OTA starting, and it is reset at boot regardless, so a crash
mid-game cannot leave the reader running in turbo.

**Not yet measured on hardware.** See
[CHECKPOINTS.md](CHECKPOINTS.md) checkpoint 4.

### Private by default

Nothing on a CrossRetro reader talks to a server of CrossRetro's or of the
projects underneath it. Compared with CrossPlay:

- **Removed:** the device report, the Live, Instapaper, Hacker News, xkcd and
  Wallpapers apps, Trivia's report sync, and every default server address
  (KOReader sync, Study sync). Sync now goes only where you point it.
- **Wikipedia** comes from a [Kiwix](https://www.kiwix.org/) ZIM file you
  download and convert yourself; the steps are on
  [hakarune.github.io/CrossRetro/wikipedia](https://hakarune.github.io/CrossRetro/wikipedia/).
- **Trivia** fetches about a thousand questions from
  [Open Trivia DB](https://opentdb.com) on the device, or reads your own pack
  from `/trivia`.
- **RSS** reads articles on the device, shows a post's **pictures**, and takes
  links from your phone with **SEND A LINK**: a page on
  [hakarune.github.io/CrossRetro/link](https://hakarune.github.io/CrossRetro/link/)
  hands the address over Bluetooth, no server involved.
- **Study's** Anki converter runs in your browser at
  [hakarune.github.io/CrossRetro/study](https://hakarune.github.io/CrossRetro/study/).

[What it does over the network](#what-it-does-over-the-network) has the
details; [UPDATING.md](UPDATING.md) lists exactly what was removed and changed,
so an upstream update does not bring it back.

### A Bible, from your own SWORD modules

**Bible** reads the SWORD modules that Bible apps such as AndBible, Xiphos and
BibleTime use, from **`/Bible/`** on the card: a module's `mods.d/` `.conf` and
its `modules/` folder, copied as they are. It never downloads anything; the
modules come from CrossWire's or eBible.org's libraries, or from the app you
already read in. Books, chapters and verses are big tiles, so John 3:16 is three
taps, and BIBLES switches translation at the same verse.

It reads every versification SWORD has (KJV, NRSV, Vulgate, Catholic, Luther,
Synodal, LXX and the rest, with a MORE BOOKS tab for the Apocrypha and the
deuterocanonical books), zlib- and LZSS-compressed modules, and locked modules
once their key is in their `.conf`. Each verse is reduced to plain words as it
is read, so the longest chapter needs about 75 KB, which the X4 has too. All
twenty Bibles of a real AndBible export open, every chapter.
[docs/apps/bible.md](docs/apps/bible.md) has the details.

### More games of its own

Twelve of the shelf's games are CrossRetro's, besides the two emulators:

- **Text Adventure** plays Infocom-style Z-machine stories (`.z3`, `.z5`,
  `.z8`) from **`/Games/ZMachine/`**, with saves beside them.
- **Shogi** and **Mancala**, each against the device at three levels or two
  players passing it across.
- **Artillery** and **Ballerburg**, turn-based castle duels in landscape: set
  the angle and the powder, mind the wind, arc over the mountain.
- **FreeCell**, with the Windows deal numbers; **Mahjong** against three device
  players with Hong Kong scoring; and **Mahjong Solitaire**.
- **Tic Tac Toe** against the device at two strengths or pass-and-play.
- **Hangman**, with twelve lives and your own word lists in
  **`/Games/hangman/`** -- one word per line, one file per category, named after
  the file. Lists written by hand are the expected case: blank lines, Windows
  line endings, mixed case and duplicates are all handled. A word with a
  character no key can guess is skipped rather than silently shortened, and an
  empty or missing folder falls back to a built-in list and says so on screen.

**Wallpaper Finder** is its other app: a random e-ink wallpaper from a few free
sites you choose, saved for the sleep screen. From CrossNext come **2048**,
**Othello** and **The Intercept**, and the **Flashcards**, **Reading Quest** and
**PET** apps.

## The whole shelf

Every game and app on the shelf, so you can see what the firmware does without
leaving this page. Most come from CrossPlay and are here unchanged; the ones
CrossRetro added are marked **CrossRetro** or **CrossNext** in the last column.
On the X4 the Game Boy and Apple II are left out.

### Games

|                  |                                                                              | From |
| ---------------- | ---------------------------------------------------------------------------- | --- |
| **Chess**        | A full engine on the device, or a board between two of them.                 | CrossPlay |
| **Battleship**   | Lay out a fleet, then hunt someone else's. The computer plays at three levels; EASY is one a young child can beat. | CrossPlay |
| **Connections**  | The daily word grid, with an archive of past boards.                         | CrossPlay |
| **Solitaire**    | Klondike, turned sideways because that is the shape of a tableau.            | CrossPlay |
| **Hearts**       | Duck the tricks. Every heart costs one and the queen of spades costs 13.     | CrossPlay |
| **D&Diagrams**   | A nonogram whose clues are a dungeon. 64 of them.                            | CrossPlay |
| **Insider**      | A party game for a table and one device.                                     | CrossPlay |
| **Jaipur**       | The two-player trading game, solo or nearby.                                 | CrossPlay |
| **Murdle**       | A logic grid built through the solver, so you never have to guess.           | CrossPlay |
| **Checkers**     | English draughts, where taking is compulsory and the board says so.          | CrossPlay |
| **Connect Four** | Drop a disc, get four in a line. Seven columns, one tap each.                | CrossPlay |
| **Yahtzee**      | Thirteen boxes, three rolls a turn, and the Joker rules in full.             | CrossPlay |
| **Knucklebones** | Cult of the Lamb's dice game. Matching dice multiply; yours destroy theirs.  | CrossPlay |
| **Minesweeper**  | Tap to dig, hold to flag, tap a finished number to chord its neighbours.     | CrossPlay |
| **Sudoku**       | Generated on the device and graded by the technique it needs, not the clues. | CrossPlay |
| **Picross**     | Fill the grid from the clues and a picture appears. Wrong fills lock in.     | CrossPlay |
| **Sea Salt**     | Sea Salt & Paper: collect duos, bet on STOP or LAST CHANCE.                  | CrossPlay |
| **Forehead**     | Screen against your forehead, the room shouts clues, sixty seconds.          | CrossPlay |
| **Trivia**       | 50,000 questions off 42 years of Jeopardy. Read them out, or play alone.     | CrossPlay |
| **Wavelength**   | A hidden point on a spectrum, one clue, and the whole table arguing.         | CrossPlay |
| **Go**           | 9x9, 13x13 or 19x19, against the device or someone next to you. It counts.   | CrossPlay |
| **Hex**          | Join your two edges before they join theirs. No captures, and no draws.      | CrossPlay |
| **Wordle**       | Six guesses for the day's word, with every past day in an archive.           | CrossPlay |
| **Tic Tac Toe**  | Against the device at two strengths, or two of you passing it across.        | CrossRetro |
| **Hangman**      | Twelve lives and a word, from your own lists on the card or the built-in one.| CrossRetro |
| **Game Boy**     | Your own .gb and .gbc dumps from `/Games/GB/`, saves beside them.            | CrossRetro |
| **Apple II**     | Apple II+ disk images from `/Games/Apple2/`, with your own ROMs.             | CrossRetro |
| **2048**         | Slide the tiles, merge the pairs, by swipe or by arrow.                      | CrossNext |
| **Othello**      | Flip the line you outflank, against the device at two strengths.             | CrossNext |
| **The Intercept** | inkle's short interrogation story: what you say decides how it ends.       | CrossNext |
| **Mahjong**      | Four sets and a pair, against three device players. Hong Kong scoring.       | CrossRetro |
| **Mahjong Solitaire** | Match free pairs off a stacked layout. Every deal can be cleared.       | CrossRetro |
| **FreeCell**     | The Windows patience, with its numbered deals: deal 1 is deal 1.             | CrossRetro |
| **Train Tracks** | Connect the two stations with a single continuous set of train tracks that matches every edge count. | CrossPlay |
| **Artillery** | A turn-based cannon duel: set angle and powder, mind the wind, and take three hits to topple the enemy castle. | CrossRetro |
| **Ballerburg** | Arc over the central mountain and break the enemy castle: hit the king or powder magazine, or knock out both cannons. | CrossRetro |
| **Shogi**        | Japanese chess, 9x9: captured pieces join your side. Three levels, or two players. | CrossRetro |
| **Mancala**      | Sow the seeds round the board and fill your store. Three levels, or two players. | CrossRetro |
| **Text Adventure** | Infocom-style Z-machine stories from `/Games/ZMachine/`: .z3, .z5, .z8 and .dat, with saves beside them. | CrossRetro |

### Apps

|                 |                                                                          | From |
| --------------- | ------------------------------------------------------------------------ | --- |
| **Study**       | Anki decks with the FSRS scheduler, offline.                             | CrossPlay |
| **Wikipedia**   | A Kiwix ZIM you convert and copy to the card, read like a book, offline.  | CrossPlay |
| **Calculator**  | A calculator with keys the size of a thumb, and the sums you already did. | CrossPlay |
| **Notes**       | Lists you tick with one hand, kept as plain text files on the card.      | CrossPlay |
| **RSS**         | The sites you read, newest first, with their pictures. Feeds are added from a phone; links are sent over Bluetooth to read later. | CrossPlay |
| **Weather**     | Today and the next six days for your city, read only when you open it.   | CrossPlay |
| **Reading Stats** | Minutes read a day, this week's total, your streak, and the books you finished this year. | CrossPlay |
| **Flashcards**  | Anki and CSV decks imported from the card, reviewed with Study's scheduler. | CrossNext |
| **Reading Quest** | A role-playing campaign you advance by reading. Art and text live on the card; see [Art for Reading Quest and PET](#art-for-reading-quest-and-pet). | CrossNext |
| **Pomodoro** | A focus timer: 15, 25 or 60 minutes, or type your own. Counts down inside a ring that empties as time passes, and rings the buzzer where the device has one. | CrossPlay |
| **Sign** | A sign for your desk or door: BUSY, MEETING, ON CALL, OPEN TO TALK, AWAY, a BACK AT time, or your own words, full screen, turnable to landscape, and stamped with when you put it up. It stays on the screen while the device sleeps when the sleep screen is Quick Resume. | CrossPlay |
| **PET**         | A companion that grows with the minutes you read, with care, games, decorations and past generations. From CrossNext. Only in the pet and both images, and it needs its art on the card; see [Art for Reading Quest and PET](#art-for-reading-quest-and-pet). | CrossNext |
| **Wallpaper Finder** | A random e-ink wallpaper from a few free wallpaper sites you can turn on or off. SAVE keeps it in `/sleep/` for the Custom sleep screen; NEXT shows another. See [docs/apps/wallfind.md](docs/apps/wallfind.md). | CrossRetro |
| **Bible** | SWORD Bible modules you copy to `/Bible/` on the card, read a chapter at a time. Books, chapters and verses as big tiles, so John 3:16 is three taps; it reopens where you stopped, and BIBLES switches translation at the same verse. Nothing is downloaded. See [docs/apps/bible.md](docs/apps/bible.md). | CrossRetro |

Reading Quest and PET are two reading companions from CrossNext. Each device
has four images that differ only in them: quest (Reading Quest), pet (PET),
plain (neither) and both (both, which on the X4 Pro leaves the Game Boy out to
make room). [Install it](#install-it) has the table.

Don't want all of them? Tap GAMES or APPS at the top of the list on your device and
untick what you don't play.

### Art for Reading Quest and PET

Both companions draw their pictures and words from files on the microSD card,
so they cost no flash, and neither opens until its files are there. The first
time you open one it shows what is missing, with two buttons:

- **DOWNLOAD** joins Wi-Fi and fetches the files from this repository's
  [art release](https://github.com/hakarune/CrossRetro/releases/tag/art-2):
  one zip per app, about 8 MB for Reading Quest and 2 MB for PET, which the
  device unpacks onto the card (34 MB and 10 MB once unpacked) and then
  deletes. It shows the size and waits for a tap before it starts, and checks
  the zip and every file in it. The device restarts when you leave, then open
  the app again.
- **Or copy them from a computer.** Reading Quest's go in
  `/apps/reading-adventure-v2/` and PET's in `/apps/pet-v2/`. Download the same
  files from the art release (strip the `quest-` or `pet-` from each name), or
  build them: `tools_local/quest/pack_sd.py` from a CrossNext checkout
  ([docs/apps/reading-quest.md](docs/apps/reading-quest.md)) and
  `tools_local/pet/fetch_art.py` from CrossNext's resources zip.

The artwork is [CrossNext's](https://github.com/manuelx900/CrossNext) (MIT).
Your saves are separate from the art, so deleting or replacing it loses
nothing.

And the reader is still CrossPoint's reader: the EPUB engine, sync and the file
browser are theirs and stay theirs.

### Try the games in your browser

CrossPlay's own site, [crossplay.ma-r-s.com](https://crossplay.ma-r-s.com), runs
CrossPlay's firmware in the browser. **It is CrossPlay, not CrossRetro**, and it
is run by CrossPlay's author, not by this project: the Game Boy app and
CrossRetro's games are not in it, and apps CrossRetro removed still are. It is a
quick way to see what the shelf feels like without a device.

### Two devices, nothing to type

Eleven of the games play over **PLAY NEARBY**: Chess, Checkers, Connect Four,
Yahtzee, Knucklebones, Battleship, Jaipur, Sea Salt, Go, Hex and Mahjong. Put
two devices next to each other and they find one another. No pairing screen, no
room code, no account, no router, no internet.

Two more games are in the firmware's source but **hidden from the shelf** to
save flash: **Toy Battle** (which also plays over PLAY NEARBY) and
**Underhand**. Each comes back by restoring its row and `#include` in
`src/apps_local/Shelf.cpp`.

### Why it is shaped like this

The decisions are written down rather than remembered. Each of these is the
short version of one of them:

- [docs/identity.md](docs/identity.md) -- why a screen that holds still is the
  point rather than a limitation. The rest is downstream of it.
- [docs/design-language.md](docs/design-language.md) -- what that means on a
  1-bit panel, and the ink budget that governs it.
- [docs/buttons.md](docs/buttons.md) -- how the two physical buttons are used,
  and why there are only two.
- [docs/games-at-scale.md](docs/games-at-scale.md) -- how a game gets built, and
  the critic agents that tear it apart before it ships.
- [docs/apps/](docs/apps/) -- per-game rules, state machines and the decisions
  behind each one.

## Install it

> **CrossRetro is for the Xteink X4 Pro and the Xteink X4**, and each has its
> own images. **The X4 Pro is not the X4:** the X4 Pro is an ESP32-S3 with
> touch and 8 MB of PSRAM, the X4 an ESP32-C3 with neither, and an image built
> for one does not run on the other. Pick the files with your device's name in
> them. The browser installers read the chip off the device before writing
> anything, and stop with "Nothing was written" on the wrong one.
>
> The X4 edition has never run on a real X4, and the X3 is not supported. The
> Game Boy app, the gamepad and Turbo are the X4 Pro's alone; Turbo refuses to
> arm on any other panel by design. CrossPlay underneath also supports the
> Seeed reTerminal Sticky and the M5Stack PaperMono / Lite, and those builds
> still compile here, but none of CrossRetro's work has been near them.

**Releases are on [github.com/hakarune/CrossRetro/releases](https://github.com/hakarune/CrossRetro/releases)**,
alphas for now. Each comes in four images per device, which differ only in the
shelf:

| Image | Carries | X4 Pro app file | X4 app file |
| --- | --- | --- | --- |
| quest | Reading Quest (and the Game Boy on the X4 Pro) | `firmware.bin` | `firmware-x4.bin` |
| pet | PET (and the Game Boy on the X4 Pro) | `firmware-pet.bin` | `firmware-x4-pet.bin` |
| plain | neither reading companion (and the Game Boy on the X4 Pro) | `firmware-plain.bin` | `firmware-x4-plain.bin` |
| both | Reading Quest and PET, without the Game Boy | `firmware-both.bin` | `firmware-x4-both.bin` |

The X4 never has the Game Boy or the Apple II: both need the X4 Pro's PSRAM.

Open [**crosspointreader.com/install**](https://crosspointreader.com/install) in
Chrome or Edge on a computer, choose your device (**X4 Pro** or **X4**), then
**Advanced options** and **Custom .bin**, and pick the image's app file from the
table. The installer refuses a `-full.bin` with "declared size ... does not
match file size". Or write the release's
`crossretro-<version>-x4pro-<image>-full.bin` (X4 Pro) or
`crossretro-<version>-x4-<image>-full.bin` (X4) at `0x0` with esptool
([docs/install.md](docs/install.md)). A first install over USB is worth doing
once rather than by OTA, because the partition table only changes on a full
serial flash. After that, **Settings** finds newer releases and keeps you on
the image you chose. To try an image without a device, load its `-full.bin` in
the [eink-qemu browser emulator](https://serialx.github.io/eink-qemu/).

Once installed, CrossRetro checks `github.com/hakarune/CrossRetro` for updates
rather than CrossPlay's releases. **Do not install a CrossPlay build over the
top** unless you mean to: it would replace this firmware and take the Game Boy
app with it.

Flashing replaces the firmware, not the SD card: your library, your reading
positions and your fonts are left alone, and installing stock CrossPoint or
CrossPlay over the top puts the device back where it was.

If you want the firmware underneath this one instead, CrossPlay's
[releases](https://github.com/ma-r-s/crossplay/releases) and its own site
install it; it is the better choice if you do not specifically want the
emulator or CrossRetro's privacy changes.

[**docs/install.md**](docs/install.md) covers the rest: installing by hand with
esptool, updating a device you already flashed, a **USB-locked X4 Pro** (the
Xteink Unlocker to CrossPoint, then our `firmware.bin` from the SD card), and
Developer Mode, which reflashes over Wi-Fi with no cable. If a flash goes wrong,
[docs/fix-bricked-xteink.md](docs/fix-bricked-xteink.md) is the way back.

Once it is running, [USER_GUIDE.md](USER_GUIDE.md) is the guide to the device
itself: the controls, the reader, the web server and what to do when something
goes wrong. It is upstream's guide with this fork's hardware folded in, so it
covers several boards at once: where it names Left or Right, that is the older
X4, which had a front button row the X4 Pro dropped. Back here is a swipe and
Confirm exists only on the Sticky, which
[docs/buttons.md](docs/buttons.md) explains.

### BOOX Picco (experimental) -- CrossPlay's, not CrossRetro's

> Inherited device support. CrossRetro's own work is for the X4 Pro and the X4,
> and none of it has been near a Picco; this section is kept because the builds
> still exist.


The **BOOX Picco** (BOOX Tiles) is an ESP32-S3 with the same 800x480 panel
class, but it keeps its maker's partition table: one app slot at `0xE0000`
beside a `safeboot` recovery partition. CrossPlay writes that one slot and
nothing else, as CrossPoint does, so each release carries `firmware-picco.bin`
for it and no `-full.bin`. Write it with
[CrossPoint's web flasher](https://crosspointreader.com/) (BOOX Picco, then
Custom .bin), which writes only the app slot, or with esptool once the Picco is
in its ROM bootloader (device off, hold Power and Volume Up together while
connecting USB, for about ten seconds):

    esptool.py --chip esp32s3 --baud 921600 write_flash 0xE0000 firmware-picco.bin

Back up the whole flash first, once, and keep the file:
`esptool.py --chip esp32s3 read_flash 0 0x1000000 picco-stock.bin`. From a
source checkout, `pio run -e gh_release_picco -t upload` makes the same write
and refuses to run if any other offset, an erase or a filesystem would be
written. With one slot the Picco cannot update itself: Check for updates and
the SD-card update are not offered on it, Developer Mode's Wi-Fi flash and
`scripts_local/usb-flash.sh` refuse it, the site's Install button reads its
partition table and stops, and every update is that same write.

Nobody working on CrossPlay owns one. An earlier build ran on one contributor's
Picco for two weeks; this one has not been on a Picco at all. Its side keys
page like the X4 Pro's, Back is the same left-edge swipe, Home is an up-swipe
from the bottom edge (it has no Home key, like the Sticky), and
**Settings > Controls > Slide Switch** binds the slide switch to the
frontlight, night mode or the reader's touch controls.
[docs/picco.md](docs/picco.md) has what is and is not known, and
`CROSSPOINT_SIM_ENV=simulator_picco ./scripts_local/sim-shot.sh` runs the
desktop simulator's Picco profile.

### EEGO Reader A4 and A4 Lite (experimental)

The **EEGO Reader A4** and **A4 Lite** are ESP32-S3 readers with a 552x768
panel, the one CrossPlay board that is not 480x800, so the games lay out at
their own size there. Each release carries `crossplay-<version>-eego_a4-full.bin`
for a first install at `0x0` and `firmware-eego_a4.bin` for updates; the site's
Install button offers it, marked experimental. **Back up the reader's own
firmware first**, because nobody here can give you a copy:

    esptool.py --chip esp32s3 --baud 921600 read_flash 0x0 0x1000000 eego-a4-stock.bin

Nobody working on CrossPlay owns one, so no CrossPlay image has run on a real
unit yet. [docs/eego.md](docs/eego.md) has what is known and what a first owner
should check, and `CROSSPOINT_SIM_ENV=simulator_eego_a4 ./scripts_local/sim-shot.sh`
runs the desktop simulator's EEGO profile.

Every release is flashed to a real X4 Pro and a real Sticky before it ships.
That is still a small field record, so if you install it, please
[say what happened](https://github.com/ma-r-s/crossplay/issues), either way.

## What it does over the network

Most of the shelf never touches the network. Of the parts that do:

- **Nothing reports home.** There is no device report, heartbeat or usage
  counting. Requests carry only the firmware version as their user agent.
- **Reading-position sync has no default server.** It stays off until you type
  a KOSync server's address. Whoever runs that server sees your username, which
  books you read and how far, and your IP address, so a self-hosted one is the
  private choice.
- **Study sync has no default server either.** Put the address of your own
  `server/study-bridge` in `/study/bridge.txt` to turn it on.
- **Connections, Wordle and Trivia**
  fetch what you ask them for, when you ask. Connections downloads the
  published puzzle archive in one go when you press the button for it, from a
  GitHub mirror rather than from the New York Times, and no build here ships
  any of the puzzles. Wordle does the same from another mirror, and asks the New
  York Times itself only for the day or two that mirror has not caught up with,
  never for a day after today. Trivia asks
  [Open Trivia DB](https://opentdb.com) for about a thousand questions and
  keeps them on the card, unless you copy your own `pack.dat` into `/trivia`
  or name your own pack folder in `/trivia/source.txt`.
- **Articles linked from RSS are read on the device.** The
  page is fetched from its own site and the article pulled out of it, so no
  one in the middle learns what you read. If you want a stronger extractor
  you can opt in by putting its URL prefix (for example `https://r.jina.ai/`)
  in `/.crosspoint/reader-service.txt`. Jina AI / Elastic sees your real
  public IP address alongside the exact URL of every article you open.
- **SEND A LINK uses Bluetooth, not a server.** The
  [send-a-link page](https://hakarune.github.io/CrossRetro/link/) is a plain
  file on GitHub Pages; the address you type goes from your browser straight
  to the reader, which listens only while its SEND A LINK screen is open.
- **Pictures in RSS posts** are fetched from wherever the post points, only
  when you tap PICTURES.
- **File Transfer answers LocalSend on the local network** while its screen
  is open: it announces the device's player name by multicast on
  224.0.0.167:53317 and accepts files only after you press Accept. Nothing
  leaves the device, and nothing listens once you close the screen.
- **Reading Quest's and PET's art** is downloaded from this repository's
  GitHub release only when you tap DOWNLOAD on the app's art-missing screen.
  GitHub sees your IP address and which files you fetch; nothing else is sent.
- **Developer Mode is off** until you turn it on. While it is on the device
  will not deep-sleep, and the panel says so.

## Build it

```bash
git clone --recursive https://github.com/hakarune/CrossRetro.git
cd CrossRetro
git submodule update --init --recursive   # freeink-sdk, and nothing builds without it
pio run -e x4pro                          # the X4 Pro firmware (Reading Quest image)
pio run -e x4pro_pet                      # or x4pro_plain, x4pro_both: the other images
pio run -e x4_quest                       # the X4 edition (or x4_pet, x4_plain, x4_both)
pio run -e simulator_x4_pro               # a desktop simulator, SDL2 + a FreeRTOS shim
./scripts_local/check.sh                  # host tests and the device builds
```

**You do not have to build to get an image.** GitHub builds all eight on every
push to `crossretro/main` (the **CrossRetro build** run on the Actions tab keeps
them for 14 days), and pushing a tag such as `v1.17.1-alpha.1` publishes them as
a release. [docs/crossretro/releasing.md](docs/crossretro/releasing.md) covers
versions, the images and the art release.

**It builds** on Windows and Linux (see
[Status](#status-what-works-and-what-has-not-been-tested)); what has never
happened is a device running it.
[**docs/crossretro/building.md**](docs/crossretro/building.md) is CrossRetro's own
build guide: the toolchain versions, how to read `check.sh`'s verdict, which
suites run where, and what to do first on a machine that can actually compile.

Always name an environment. A bare `pio run` builds `[env:default]`, which is
upstream's ESP32-C3 target, not CrossRetro's X4 edition (`x4_quest` and its
siblings are). [docs/contributing/](docs/contributing/) is the long
version of all of this -- prerequisites, the clone, the hooks, what CI checks
and how a branch lands.

The apps live in `src/apps_local/`, which is what keeps the merge with upstream
close to conflict-free. Read [LOCAL_SCOPE.md](LOCAL_SCOPE.md) for what the fork
owns and what it turns down, [docs/shelf.md](docs/shelf.md) for the shelf
contract, and [docs/building-apps.md](docs/building-apps.md) for how an app is
put together. [docs/README.md](docs/README.md) indexes the rest, including
[docs/workflow/](docs/workflow/), which is how the work itself is run.
`pages/` is CrossRetro's own website (GitHub Pages: SEND A LINK, Wikipedia,
Study), published by `.github/workflows/pages.yml` through
`tools_local/pages/assemble.py`. `site/` is CrossPlay's website, kept because it
merges from upstream and because the Study page borrows its large files; it is
not published here.

## Upstream: CrossPlay and CrossPoint

CrossRetro is a GitHub fork of [**CrossPlay**](https://github.com/ma-r-s/crossplay),
which is itself a fork of
[**CrossPoint Reader**](https://github.com/crosspoint-reader/crosspoint-reader).
It shares their commit history and merges from them. About three quarters of
the tree is theirs, untouched; roughly 12% of the files are CrossRetro's own, 7%
are theirs with CrossRetro changes, and 162 of CrossPlay's files were removed
(counted 2026-12-13; [UPDATING.md](UPDATING.md) has the table).

| | |
| --- | --- |
| **CrossPlay** | [repo](https://github.com/ma-r-s/crossplay) &middot; [its site](https://crossplay.ma-r-s.com) &middot; [releases](https://github.com/ma-r-s/crossplay/releases) |
| **CrossPoint Reader** | [site](https://crosspointreader.com/) &middot; [repo](https://github.com/crosspoint-reader/crosspoint-reader) &middot; [its README](docs/crosspoint-readme.md) |
| **FreeInk SDK** | [freeink.org](https://freeink.org/), the hardware layer under all three |

**Issues and pull requests about the reader and CrossPlay's games belong
upstream, not here.** CrossRetro's own scope is the emulators, the gamepad,
Turbo, the games and apps it added (the Bible among them), the X4 edition and
its privacy changes. If GitHub offers to open a pull request after you push to this fork, it
is proposing to send CrossRetro's commits to CrossPlay -- that is not wanted;
dismiss it.

**Before merging from any upstream, read [UPDATING.md](UPDATING.md):** what
CrossRetro removed and must stay removed, what it changed and must keep, and what
it takes but does not use. `host-tests/forkguard` fails if a merge brings a
removed app or an upstream server address back.
[docs/crossretro/upstreams.md](docs/crossretro/upstreams.md) is the mechanics: every
upstream, who owns each, and the commands.

## Credit and licence

**CrossRetro is free software under the GNU GPL, version 3 or later**
([LICENSE](LICENSE)): you may use, study, change and share it, and anything
you distribute that is built from it must be shared under the same terms, with
its source. The code it builds on from CrossPoint and CrossPlay stays under
their MIT licence, whose notice is kept in
[licenses/MIT-CrossPoint-CrossPlay.txt](licenses/MIT-CrossPoint-CrossPlay.txt);
[licenses/README.md](licenses/README.md) has the full picture, library by
library. The built firmware was already GPLv3 before the switch, because it
links wolfSSL.

This repository is a GitHub fork
of [ma-r-s/crossplay](https://github.com/ma-r-s/crossplay), which is itself a
fork of
[crosspoint-reader/crosspoint-reader](https://github.com/crosspoint-reader/crosspoint-reader);
it shares both their commit histories and merges from them rather than
re-implementing anything. It stands on CrossPlay (by ma-r-s), CrossPoint
(Dave Allie and its contributors) and the [FreeInk SDK](https://freeink.org/).
CrossRetro is an independent fork: none of those projects runs or endorses it,
and CrossRetro uses none of their servers.

Flashcards, Reading Quest, 2048, Othello, The Intercept, Home's Carousel,
Framed and Bookshelf styles and Study's long-card paging are ported from
**CrossNext** by manuelx900
([manuelx900/CrossNext](https://github.com/manuelx900/CrossNext), MIT). CrossPoint's own README is kept at
[docs/crosspoint-readme.md](docs/crosspoint-readme.md).

The Game Boy app is a port of **Ink-boy** by thebitsworld
([hellominecraft913-dev/Ink-boy](https://github.com/hellominecraft913-dev/Ink-boy),
MIT): its activity, its game library and its CGB dithering are adapted from it,
and the two emulator cores it vendors came into this tree through it.
Those cores are **Peanut-GB** by Mahyar Koshkouei
([deltabeard/Peanut-GB](https://github.com/deltabeard/Peanut-GB), MIT) and
**Walnut-CGB** by Mr. Paul ([Mr-PauI](https://github.com/Mr-PauI), MIT), both
vendored unmodified. CrossRetro ships no ROMs; the app plays your own dumps from
`/Games/GB/` on the card.

The Bible app reads [SWORD](https://www.crosswire.org/sword/) modules
(CrossWire's format) with CrossRetro's own code; its verse-numbering tables are
generated from [PySword](https://gitlab.com/tgc-dk/pysword)'s (MIT). No Bible
text is in the firmware: the modules are your own, from CrossWire, eBible.org
or the Bible app you already use.

The Apple II emulator is CrossRetro's own (GPL-3.0-or-later): the 6502, the
memory map, the Disk II and the 5x7 text font were written for it, and no
Apple code or character ROM is in the firmware. It needs your own ROM dumps in
`/Games/Apple2/`.

Trivia questions fetched on the device come from
[Open Trivia DB](https://opentdb.com), [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
Connections puzzles are
the New York Times'; no build here ships any of them, and the archive is
fetched, when you ask for it, from the community mirror at
[Eyefyre/NYT-Connections-Answers](https://github.com/Eyefyre/NYT-Connections-Answers).
Wordle's answers and its list of accepted guesses are the New York Times' too;
again none are shipped, and they are fetched, when you ask, from
[mfilej/wrdl](https://github.com/mfilej/wrdl) and, for the newest days, from
the Times' own daily answer.
Trivia's full pack, when you build it yourself, comes from the community
[Jeopardy! clue dataset](https://github.com/jwolle1/jeopardy_clue_dataset).
Wikipedia articles are the Wikipedia contributors' (CC BY-SA 4.0), from a
[Kiwix](https://www.kiwix.org/) ZIM file you download.
Mahjong's tile faces are reduced from
[FluffyStuff/riichi-mahjong-tiles](https://github.com/FluffyStuff/riichi-mahjong-tiles)
(public domain, CC0). File Transfer speaks the
[LocalSend](https://localsend.org) protocol (MIT) with CrossRetro's own code.
Underhand's cards are the text of Underhand (Spoopy Squad, Cornell GDIAC, 2017),
used with its authors' permission; none of its art or sound is.
Type is Jersey 25 and Instrument Serif, both SIL OFL. The Calculator's
arithmetic is IBM's [decNumber](https://speleotrove.com/decimal/decnumber.html),
under the ICU License (ICU 1.8.1 and later), vendored at `lib/decNumber` with
its notice; it is there so the calculator answers 0.1 + 0.2 - 0.3 with zero,
which a binary one cannot.

Where a game on the shelf carries the name of a published game, that name is
its owner's trademark and is used to say what the thing is; game mechanics are
not copyrightable. Sea Salt & Paper was designed by Bruno Cathala and Theo
Riviere and is published by Bombyx. Toy Battle was designed by Paolo Mori and
Alessandro Zucchini and is published by Repos Production. This firmware
implements the games; it is not affiliated with, endorsed by or sponsored by
any of their owners.

Every third-party notice in one place, including what is knowingly outstanding:
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). To report a security problem,
[SECURITY.md](SECURITY.md).
