# What CrossRetro changed

The complete delta between CrossPlay's `xteink` branch and CrossRetro's
`crossretro/main`: **34 commits, 104 files, 32,479 lines added and 115
removed** (at the audit on 2026-12-09). Regenerate the raw version any time with:

```bash
git diff --stat xteink..crossretro/main
git log --oneline xteink..crossretro/main
git -C freeink-sdk log --oneline 58ee439..gb/main   # the SDK's own 7 commits
```

The 45 removed lines are the point of that last number: this fork **adds**.
Nothing of the reader was rewritten, which is what keeps the next merge from
two upstreams tractable.

## December 2026: private by default, and fewer apps

After the audit numbers above, CrossRetro stopped being purely additive. It
**removed** CrossPlay's Hacker News, xkcd, Wallpapers, Instapaper and Live apps,
the device report, Trivia's report sync, `site/wikipedia` and two of the
author's servers (162 files), dropped every default server address, and
changed RSS (on-device reading, pictures, SEND A LINK over Bluetooth), Trivia
(Open Trivia DB or your own pack), Wikipedia (Kiwix ZIM, converted at home) and
Study (its page on CrossRetro's own GitHub Pages).

[UPDATING.md](../../UPDATING.md) is the list of all of it, file by file, with
what to do on the next merge, and the 2026-12-13 count of what is whose.
`host-tests/forkguard` fails if a merge undoes the removals.

## Status at a glance

| Item | State |
| --- | --- |
| 1. Setup, OTA, version | done |
| 2. Tic-tac-toe | done |
| 3. Hangman | done |
| 4. Game Boy app | written; **compiles and links for ESP32-S3** (2026-12-08), never run on hardware |
| 5. BLE gamepad | **software-complete** (2026-12-08): parser, decoder, scan, report dump, radio lease, Controllers screen with scan/pair/forget/learner, auto-reconnect, input merge. Never run on hardware -- CHECKPOINT 3a/3b |
| 6. Turbo mode | software-complete, **unvalidated on hardware** |
| 7. Release prep | done except the build and the tag |

[PROGRESS.md](../../PROGRESS.md) has the detail and the deferred list.
[CHECKPOINTS.md](../../CHECKPOINTS.md) is the hardware checklist.

## New: three apps on the games shelf

| Directory | What |
| --- | --- |
| `src/apps_local/tictactoe/` | Core, Brain (negamax + alpha-beta for HARD, seeded xorshift for EASY), Flow, Screens, Activity |
| `src/apps_local/hangman/` | Core, Words (a `.txt` parser), Flow, Screens (26-key grid), Activity |
| `src/apps_local/gameboy/` | the emulator app; see below |

All three follow `docs/building-apps.md`'s three-way split: freestanding rules,
freestanding screen builders, thin Activity. Registered on the shelf in
`src/apps_local/Shelf.cpp` (`kGames[]`); no app names its own destination.

### The Game Boy app

| File | What |
| --- | --- |
| `core/peanut_gb_impl.c`, `core/walnut_cgb_impl.c`, `core/walnut_cgb_port.h`, `core/walnut_cgb_color.h` | every ESP32 concern, so the vendored cores stay unmodified |
| `GameBoyRom.{h,cpp}` | cartridge header, title, battery detection, save paths |
| `GameBoyLibrary.{h,cpp}` | the ROM list, ordered, paged, FAT-case-aware |
| `GameBoySettings.{h,cpp}` | the settings file: freestanding `pack`/`unpack`, V1-V5 readable |
| `CgbDither.h` | the colour dither, byte-identical to the per-pixel Floyd-Steinberg it replaced |
| `GameBoyScreens.{h,cpp}` | library, in-game menu, settings, turbo confirm |
| `GameBoyTurbo.h` | Turbo's state machine |
| `ControllerMap.{h,cpp}` | gamepad mapping, the learner, the input merge |
| `ControllerStore.{h,cpp}` | per-controller persistence |
| `GameBoyActivity.{h,cpp}` | the device glue; the Controllers screen, the lease lifecycle and the three-source input merge live here too |

### The Apple II app (2026-12-13)

An Apple II+ (48KB, a 16KB language card, a Disk II in slot 6), written for
CrossRetro. No Apple code is in it: the player's own ROM dumps are read from
`/Games/Apple2/`, found by size. Appended to `kGames[]` as APPLE II.

| File | What |
| --- | --- |
| `apple2/Cpu6502.{h,cpp}` | the NMOS 6502: every documented opcode, decimal mode, the JMP (ind) page bug, LAX/SAX |
| `apple2/DiskII.{h,cpp}` | nibblizing .dsk/.do/.po (6-and-2) and DOS 3.2's .d13 (5-and-3), the controller's soft switches, writes decoded back to sectors |
| `apple2/Apple2Machine.{h,cpp}` | memory map, language card, keyboard queue, paddles, video switches, save states |
| `apple2/Apple2Video.{h,cpp}` | text (own 5x7 font), lo-res as dithered greys, hi-res as mono dots |
| `apple2/Apple2Keyboard.{h,cpp}` | the 280-to-480 picture mapping and the touch keyboard's layout |
| `apple2/Apple2Library.{h,cpp}` | disk and ROM names, sizes, orderings, save-state paths |
| `apple2/Apple2Screens.{h,cpp}` | disk list and in-game menu |
| `apple2/Apple2Activity.{h,cpp}` | the device glue: emulator task on CPU 0, refresh-on-change, saving |

`host-tests/apple2` runs all of it except the activity, with test programs in a
ROM image the test builds; set `A2_FUNCTIONAL_TEST` to also run Klaus Dormann's
6502 suite. The icon is drawn by `tools_local/toybox/apple2_icon.py`.
`tools_local/apple2/a2r2disk.py` turns Applesauce `.a2r` flux captures (bare or
zipped) into `.dsk` (`.d13` for a 13-sector disk), or `.nib` when sectors do
not read; `test_a2r.py` in the same suite checks it on A2R 1.x, 2.x and 3.x
files it builds.

13-sector disks (added 2026-12-14): the 5-and-3 encoding was worked out from
real DOS 3.2 disks and checked against them (3,662 sectors from 35 disks
decode and re-encode to the same disk bytes DOS wrote). A 13-sector disk
boots only from the 13-sector Disk II boot PROM, which DOS 3.2's second
stage calls back into, so that PROM is the player's own dump too:
`isThirteenSectorProm()` tells it from the 16-sector one by the mark its
address search compares (CMP #$B5 against CMP #$96), the machine holds both,
and the activity puts the one the disk needs at $C600.

### Art download for Reading Quest and PET (2026-12-14)

Both companions' "art missing" screens gained a DOWNLOAD button above Back.
It opens `src/apps_local/art/ArtDownloadActivity`, which joins Wi-Fi, reads
`art.txt` from this repository's `art-2` release, shows the pack's size and
waits for a tap, then fetches the pack's `<pack>-art.zip` to `/.crosspoint/`,
checks its size and CRC-32, unpacks it into the app's folder (each file
checked against the CRC the zip records) and deletes it. A zip that already
checks out is not downloaded again. Where each pack lands is fixed in
`ArtManifest.cpp` (`/apps/reading-adventure-v2/`, `/apps/pet-v2/`), and list
names and zip entries are limited to letters, digits, `.`, `_` and `-`, with no
folders, so neither can write anywhere else. (`art-1`, the first release,
carried the 57 files separately; the device still reads a list like that.)
Leaving restarts the device, as the font downloader does. `host-tests/artpack`
covers the list parser and CRC; `tools_local/art/make_release.py` builds the
release from a prepared card.

### A back arrow on every header (2026-12-15)

32 screens, nearly all of them games, drew a header with no back control, so
the left-edge swipe was the only way out: invisible to a first-time player and
awkward in the browser emulator. `toybox::bandFitted()` in
`src/apps_local/ui/ToyboxScreen.h` now gives every header band the same back
chevron the Game Boy, 2048 and Wikipedia already wore, unless the band puts
something else in its leading slot or centres its title. A tap on it arrives
as Button::Back through `HeaderBackTapTarget`, the same door as the swipe, so
no app needed a line of its own. The how-to page counters beside "HOW TO
PLAY" in eleven games changed from "1 OF 4" to "1/4" (Forehead's spelling), so
the title keeps its size with the chevron beside it (`host-tests/fittedtitle`
pins Train Tracks'). The art download screen draws its own chevron, as BASIC
and the Calculator do. Wavelength, which has no header, still exits by swipe
or Back only; Text Adventure keeps its tappable `<`.

### BASIC and Apple II libraries that hold a collection (2026-12-15)

The BASIC list held 24 card files and moved only with the side keys, a row a
press, and the Apple II library read only the top of `/Games/Apple2/`, 64
disks at most. Both now look one folder deep, so a collection copied in as its
own folder is found: BASIC lists up to 400 programs, the Apple II up to 512
disks (16 folders), each list kept in PSRAM. A vertical swipe pages the BASIC
list and the run transcript, and the list's foot shows `21-40 OF 112`. The
interpreter learned the DEC dialect of the 1973 *101 BASIC Computer Games*
(see `docs/apps/basic.md`): of that book's 108 listings, 35 ran before and 53
run now; most of the rest need files, HP's string INPUT, statement modifiers
or a fix to a misprint in the scan. `host-tests/basic` (165 checks) and
`host-tests/apple2` cover the new rules and the folder paths.

### Shogi (2026-12-16)

A new game: **Shogi**, Japanese chess on the 9x9 board, with drops, promotion
and every standard restriction (nifu, uchifuzume, dead squares). Against the
device at EASY, NORMAL or HARD, or two players passing it, with the board turned
to whoever moves. Pieces are pentagons with a Latin letter. See
[docs/apps/shogi.md](../apps/shogi.md). `host-tests/shogi` checks the rules
against the published move counts from the opening (719,731 at four plies), the
drop rules, the save, and that each level beats the one below; the UI suite
checks the board's taps in both orientations. It costs about 22 KB of flash.

### Page buttons on the emulator lists, and BASIC removed (2026-12-16)

The Game Boy, Apple II and Text Adventure lists show **< PREV** and **NEXT >**
buttons under a list longer than one page, with "PAGE 2 OF 5" between them
(`toybox::pageBar`, `src/apps_local/ui/ToyboxPageBar.h`). The side keys and a
vertical swipe still turn the page; the Apple II list, which turned only on the
side keys, now swipes too. On the X4, Text Adventure's list can be used without
touch: Left and Right move a highlight and Confirm opens the story.
`testALongGameBoyLibraryPagesWithButtons` checks every row of every page sits
above the buttons.

The standalone **BASIC** app is gone: the Apple II's own Applesoft BASIC
(APPLESOFT BASIC in its disk list, no disk needed) does what it did, and runs
the same programs. Its source, tests, doc, icon and shelf row are removed.

### Two players on one device, and a computer a child can beat (2026-12-16)

Connect Four, Checkers and Othello gain a **2 PLAYERS** row (pass and play),
which Tic Tac Toe, Chess, Go and Hex already had. A six-year-old lost every game
to every computer, so:

- Connect Four and Checkers gain a **LEVEL** row (EASY, NORMAL, HARD). Connect
  Four's HARD is the old opponent, unchanged; Checkers' NORMAL is.
- Othello's EASY plays any legal square instead of taking the most discs.
- Chess's EASY plays a random legal move three times in four instead of always
  searching one ply.
- Hex's EASY spends 30 simulations instead of 100 and no longer blocks a
  winning cell on sight.

Go is unchanged: its levels were measured against GNU Go, and its handicap
setting is the better help for a beginner. Each game's tests now play its
levels against each other and require the stronger to win most games.

### Back arrows on the last headerless apps, and a Game Boy list that swipes (2026-12-15)

Wavelength draws no header band, so none of its twelve screens had the back
arrow the rest of the shelf wears: each now has the header's black square and
chevron beside its first line, which moves over 48px to clear it
(`tools_local/wavelength/check_widths.py` measures those lines at the new
width). On the dial and the peek the first line is a deck word, and three of
them do not fit beside the arrow at any cut; on those two cards the arrow stays
off and the swipe still works. Wallpaper Finder's screens gained a title bar
with the arrow, and its picture screen's BACK cell draws one. The Game Boy
library paged only on the side keys; a vertical swipe pages it too, as BASIC's
list does. Left without an arrow on purpose, with the swipe: Forehead's card
while it is on a forehead, a Sign on display, and the two emulators while a
game runs.

### Wallpaper Finder (2026-12-15)

A new app on the Apps shelf: a random wallpaper from E-InkWall, EinkDeck,
EinkDashboard and ReaderBackdrops, each a source you turn on or off. Each list
fetched keeps five pictures, so NEXT rarely asks a site twice in a row; SAVE
puts the picture, already a 480x800 four-grey BMP, in `/sleep/` and moves a
Dark, Light or Blank sleep screen to Custom. It replaces nothing of
CrossPlay's removed Wallpapers app, which uploaded from a phone; the directory
is `wallfind` so the fork guard still keeps that one out. In shared code,
`lib/PngToBmpConverter` now blends a PNG's transparency onto white instead of
dropping it, which turned clear areas black in covers too. See
`docs/apps/wallfind.md`; `host-tests/wallfind` (43 checks) covers each site's
list reader.

### The X4 edition, phase 1 (2026-12-15)

The original X4 (ESP32-C3, no PSRAM, no touch) has its own edition.
`CROSSRETRO_EDITION_X4` (default 0) in `src/apps_local/Shelf.cpp` leaves the
Game Boy and Apple II off the shelf and out of the image. Four dev envs
(`x4_plain`, `x4_quest`, `x4_pet`, `x4_both`) and four release envs
(`gh_release_x4_plain`, `gh_release_x4_quest`, `gh_release_x4_pet`,
`gh_release_x4_both`) extend CrossPlay's X4 envs, use `[crossretro] version`,
and build in CI. `src/network/FirmwareBoardTag.h` gives them their own update
files (`firmware-x4.bin`, `firmware-x4-pet.bin`, `firmware-x4-plain.bin`,
`firmware-x4-both.bin`) so an X4 and an X4 Pro can never take each other's
update.

Text Adventure, BASIC and Reading Quest's card loading still need PSRAM; each
stays on the shelf and shows "Not enough memory on this device yet" instead of
crashing. X4 builds log internal free heap and the largest free internal block
at boot and when a shelf app opens. Measured `firmware.bin` sizes against the
8,323,072-byte slot:

| Env | Image size | Slot |
| --- | ---: | ---: |
| x4_plain | 7,620,864 | 91.56% |
| x4_quest | 7,832,752 | 94.11% |
| x4_pet | 7,937,008 | 95.36% |
| x4_both | 8,138,384 | 97.78% |

All four envs build; none has been run on hardware.

### The X4 edition, phase 2: memory (2026-12-15)

`src/apps_local/AppMemory.h` is the shared allocation helper: PSRAM where a
board has it, internal RAM otherwise, with a single-allocation ceiling (64KB
on no-PSRAM devices, 16MB with PSRAM). It replaces the separate `bigAlloc`
wrappers and allocator lambdas in Apple II, Game Boy, Text Adventure, BASIC
and Reading Quest.

BASIC gained an `Internal` memory profile selected automatically on the X4:
programs are capped at 16KB, with matching smaller limits for variables,
arrays, DATA, literal pool and tokens. `BasicActivity` allocates the program
buffer from the active cap.

Text Adventure's paged loader keeps only the story's dynamic memory in RAM and
reads static and high memory through an 8-page, 1KB LRU cache over the card.
Restart, checksum and compressed Quetzal restores read the original bytes from
the story file instead of keeping a pristine copy. The X4 build also shrinks
the transcript ring and evaluation stack so the interpreter fits internal
RAM; autosave falls back to format 1 when its screen block does not fit the
smaller scratch. The X4 Pro keeps the whole-story PSRAM path.

Reading Quest streams its art and text packs from the card: only the art
index (2.5KB) and text offset table (about 11KB) stay in RAM, and covers,
icons and strings are read on demand into small reused buffers. PET needed no
change: `SdBitmapPack` already draws in pieces and skips its PSRAM cache when
there is no PSRAM.

Host tests cover the allocation ceiling, BASIC's internal profile, paged
Z-machine runs, restart from source, Quetzal restore including CMem, checksum
verification and the Quest streaming index parsers. All four X4 envs and
`x4pro` build; none has been run on hardware.

### Battleship gets a level (2026-12-18)

Battleship's computer had one strength, and it was hard to beat: it finishes
every ship it hits and searches on a lattice that halves the board. The menu
now has a LEVEL row that steps through EASY, NORMAL and HARD, remembered in
`/.crosspoint/bship.lvl`. EASY shoots at random and follows up a hit only one
shot in eight, so it needs about 87 shots to sink a fleet; NORMAL finishes the
ships it finds but searches at random (about 59); HARD is the old gunner
(about 51). NORMAL is the default. `host-tests/battleship` measures all three
over 3,000 fleets each and fails if they stop being different strengths.

### Labels clear the back arrow; the screen tests run on every push (2026-12-18)

Since every header gained its back arrow, a few screens still drew into the
corner it took. Forehead, Trivia, Underhand and Toy Battle drew their counts
in a box that ran across it, and so did the home shelf's page counter while
choosing a folder; they now keep to the right half of the band. The note
shown as the sleep screen had an arrow too, on a device nobody can press;
it has none now. Wavelength's dial ran a long clue under the round tag: the
word stops short of the tag where it fits, and otherwise keeps the row and
the tag is left off that screen.

The screen test suite (host-tests/ui) is back to zero failures and runs in
the CrossRetro build on every push, so new failures are no longer silent.

### Artillery and Ballerburg menus fit; Wikipedia packs without zstd (2026-12-18)

Both games' main menus cut off their last row, HOW TO PLAY, on the device: the
list was sized for rows of the standard height, and a row with a subtitle is
taller. The lists now take the rest of the screen, and Ballerburg's menu rows
lose their subtitles so all five fit. The screen tests draw these two games at
the real font sizes, which is how they now catch it.

The Wikipedia pack tools fall back to Python 3.14's built-in zstd when the
`zstd` program is not installed, and print their summary safely on a Windows
console.

### Bible: every versification, locked and LZSS modules, less memory (2026-12-18)

The Bible app now reads all eighteen of SWORD's versifications (NRSV, NRSVA,
Vulg, Catholic, Luther, Synodal, LXX and the rest), so Bibles such as the
Catholic Public Domain Version, the Geneva Bible 1599, the Easy-to-Read Version
and eBible.org's KJV with the Apocrypha open. Books beyond the 66 go on a third
tab, MORE BOOKS, and the books follow each Bible's own order. Switching to a
Bible without the place you were at opens the nearest one and says so.
LZSS-compressed modules and locked modules whose key is in their `.conf` are
read too. Each verse is now reduced to plain words as it is read, so a chapter
needs about 75 KB at its peak instead of its whole markup (113 KB for Psalm
119 of the KJV) on top: enough headroom for the X4. Verses a translation joins
into one paragraph are shown once. Checked against twenty real Bibles exported
from AndBible: every chapter of every one opens. See
[docs/apps/bible.md](../apps/bible.md).

### Bible (2026-12-18)

A new app: **Bible**, a reader for SWORD Bible modules (the format of the
CrossWire library that Bible Study, AndBible and others use). Copy a SWORD
library's `mods.d` and `modules` folders into `/Bible/` (or `/sword/`) on the
card; nothing is downloaded. It reads RawText, RawText4, zText and zText4
modules in OSIS, ThML, GBF or plain markup, in UTF-8 or Latin-1, with KJV verse
numbering. The books are a grid of tiles (Old and New Testament on their own
pages), then the chapters, then the verses, so John 3:16 is three taps. It
reopens at the last place, and BIBLES switches to another translation at the
same verse. Compressed modules are inflated only as far as the chapter wanted.
Commentaries, maps, locked modules and other verse numberings are listed with
the reason they cannot open yet. See [docs/apps/bible.md](../apps/bible.md).
`host-tests/bible` writes its own small modules in every layout and reads every
chapter of them back, and checks the verse index against SWORD's, the .conf
parsing and the markup; the UI suite checks the grids both ways, that every
book, chapter and verse is one tap, and the reader's controls.

### Mancala (2026-12-17)

A new game: **Mancala**, the Kalah rules (six pits a side, four seeds each, a
store at each end, another go when the last seed lands in your store, and a
capture from an empty pit of yours). Against the device at EASY, NORMAL or HARD,
or two players passing it, with the board turned to whoever moves. Each pit
shows its count as a number and, up to fifteen, as dots, for young players. See
[docs/apps/mancala.md](../apps/mancala.md). `host-tests/mancala` checks the
rules, the save, thousands of random games and that each level beats the one
below; the UI suite checks the layout both ways, the sowing order on screen and
which pits take taps.

### Hangman: twelve lives (2026-12-17)

Six wrong guesses ended the game before a young player got going, so
`hangman::kMaxWrong` is now 12. The figure gains six stages after the legs:
two hands, two feet, then two eyes (`drawGallows` in
`src/apps_local/hangman/HangmanScreens.cpp`). The how-to page, README and both
test suites follow the constant.

### Ballerburg-lite (2026-12-17)

A new standalone castle artillery duel appended to the games shelf. A central
mountain sits between the castles and blocks flat low shots, so players arc
over it with angle and powder. Castles are built from seven destructible parts
on their skyline: hit the king or the powder magazine for an instant win, or
knock out both cannons; balls, treasure, vane and walls can also be broken.
Three layouts move the parts, EASY/NORMAL/HARD set the computer's aim, and TWO
PLAYERS shares the device. Landscape 800x480 with six controls (ANGLE -/+,
POWDER -/+, CANNON, FIRE), wind arrow and number, persistent trails and shot
banners. Code in `src/apps_local/ballerburg/`, rules in `host-tests/ballerburg/`,
renders in `host-tests/ui/`, docs in `docs/apps/ballerburg.md`. Not yet run on
hardware.

### Artillery: hills, moving castles, powder barrels (2026-12-16)

Every game rolls a new field: the castles stand at new spots near their edges
and a hill of random width and height rises between them, checked so each
side can still hit the other at any wind. Each side's powder is stacked as
barrels beside its castle (one per 5, a pyramid of 20 at full). The status
row measures its readouts instead of using fixed shares, which had pushed
POWDER off the row, and the buttons are sized to their labels, which had cut
POWDER - to "POWDE...". The status names the turn shortly (YOUR TURN, CPU
TURN, PLAYER 1, PLAYER 2).

### Artillery (2026-12-16)

A clean-room standalone cannon duel on the games shelf, appended last so no row
above it moved. It is landscape on both X4 panels (800x480, 56px band), with
the battlefield above a control strip holding the turn, angle, powder, a wind
arrow with its numeric strength, and five large buttons: ANGLE -, ANGLE +,
POWDER -, POWDER + and FIRE.

- **Controls:** touch taps work on every button. The X4 buttons map Up/Down to
  angle, Left/Right to powder and Confirm to fire; Back leaves the screen or
  menu. The menu and HOW TO PLAY pages also move with the physical Up/Down and
  Confirm keys, so the X4 needs no touch. X4 Pro side keys step angle and its
  touch screen carries the rest.
- **Rules:** angle moves 5 to 85 degrees and powder 5 to 100 in steps of 5.
  Wind is signed -8 to +8, drawn as an arrow whose head points the way the
  shot is pushed, with the number beside it. Wind is rolled when a turn starts
  and never changes in flight. Every shot's arc is kept, newest twelve shots,
  and castles need three hits to be destroyed. One-player faces EASY, NORMAL
  or HARD; TWO PLAYERS is pass and play on the same device.
- **Clean room:** the app follows the description of the 1989 Mac shareware
  game (turn-based duel, angle and powder controls, wind by turn, persistent
  shot arcs, three difficulties, two players, multi-hit castles). No binary,
  art, text or code from the original is included.
- **Code:** `src/apps_local/artillery/` (`ArtilleryCore` freestanding rules,
  `ArtilleryScreens` freestanding builders, thin `ArtilleryActivity`),
  `host-tests/artillery/` for the rules and CPU aim, and screen renders in
  `host-tests/ui/`. Not yet run on hardware.

### The Controllers screen (2026-12-08)

PLAN.md item 5's app side, closed. What it does and the three decisions in it:

- **Reach it** from Game Boy settings, CONTROLLERS row. Three views in one
  screen: the menu (GAMEPAD toggle, FIND CONTROLLERS, MAP BUTTONS, one FORGET
  row per known pad), the scan list, and the mapping display driven by
  `MapLearner`.
- **Pairing never touches the reader's chosen remote.** The screen pairs via
  the new `bleturner::connectGamepad(addr)` -- a plain connect while the lease
  is held -- and NOT via `pair()` + `service()`, because `service()` promotes
  the peer into `Config::peerAddr`, the page turner's chosen remote, and a
  gamepad must never overwrite it.
- **One radio, one owner, stated through the lease.** Opening the screen or
  starting a game takes `takeRadioForGamepad()`; quitting a game, leaving the
  app and sleep release it (`releaseRadioForGamepad()` is idempotent, and
  Runtime's `beforeSleep` drops it too, belt and braces). Leaving the screen
  keeps the radio only while a pad is linked or a game is live.
- **The bond store is shared with the page turner** -- 4 bonds, one NimBLE
  stack. FORGET on this screen forgets a radio bond whatever it was paired
  for, and pairing a fifth device evicts the oldest bond at the stack level.
  That is the hardware's shape, not a choice this screen makes.
- **Auto-reconnect**: the store's first remembered pad is connected when a
  game starts, and retried every 5 s while a game runs if the link drops.
- **Input merge**: pad + touch + side keys all at once, OR'ed in
  `applyJoypad()`. The pad is LEVEL state (`popGamepadState`), the D-pad comes
  from hat and left stick through `directionsFrom` with a 25% deadzone, and
  mapped direction buttons are ORed on top.
- **Battery**: not shown. The SDK's BleKeyboardHost does not read the HID
  battery service; the row appears when the stack does.

`lib/BlePageTurner` gained the gamepad seam: `gamepadLinked()`,
`popGamepadState()`, `connectGamepad()` and `gamepadShape()` over a new
`port::hasGamepad` / `port::popGamepad` / `port::gamepadShape`, with the
allow-list test amended for the freestanding `HidGamepad.h`.

## Vendored in

`lib/PeanutGB/` and `lib/WalnutCGB/`, both **unmodified**, 14,377 lines. See
[upstreams.md](upstreams.md) for who wrote them (not Ink-boy) and how to take
an update.

## Changed in shared code

Small and deliberate. Each of these is a line a merge could silently revert, so
each is listed with what breaks if it does.

| File | Change | If a merge reverts it |
| --- | --- | --- |
| `platformio.ini` | `[crossretro] version`, the next release's version (a release tag overrides it); every x4pro env uses it | the build claims to be CrossPlay |
| `src/network/ReleaseSources.h` | one URL: `hakarune/CrossRetro` releases | "check for updates" offers a stock CrossPlay build that would **overwrite this firmware** |
| `src/network/OtaUpdater.cpp` | version comparison for the fork's tag shape | updates compare wrongly |
| `.gitmodules` | SDK points at `hakarune/freeink-sdk`, branch `gb/main` | `clone --recursive` gets upstream's SDK, and Turbo vanishes |
| `src/apps_local/Shelf.cpp` | three new shelf entries | the apps exist but cannot be reached |
| `src/apps_local/ui/ToyboxIcons.h`, `tools_local/toybox/icons.txt` | icons for the new apps | missing art |
| `docs/buttons.md`, `docs/README.md`, `README.md` | censuses and docs `docsclaims` verifies | the gate goes red (which is the system working) |
| `host-tests/nodash/check_nodash.py` | `PLAN.md` allowlisted | the typography gate goes red on the brief |
| `lib/PngToBmpConverter/PngToBmpConverter.cpp` | alpha (grey+alpha and RGBA rows) blended onto white in `convertScanlineToGray`, marked FORK CHANGE | transparent PNGs, covers and Wallpaper Finder pictures, come out black where they are clear |
| `lib/hal/HalDisplay.{h,cpp}` | four Turbo passthroughs (`setFastRefreshTuning/DuScale/DiffWindow`, `setDisplaySpiHz`), forwarding to the SDK's no-op-by-default API. The plan predicted this seam; the unattended run recorded that none was needed, and the first device compile proved that wrong | the Game Boy app does not compile; Turbo cannot reach the panel |

### `lib/BlePageTurner` -- the gamepad radio lease

The one change to a shared *subsystem*, and the one to read carefully before
merging over it.

| File | Change |
| --- | --- |
| `src/RadioPolicy.h` | `RadioInputs::gamepadLease`, and a branch in `radioVerdict` |
| `include/BlePageTurner.h` | `takeRadioForGamepad()`, `releaseRadioForGamepad()`, `gamepadLeaseHeld()` |
| `src/Runtime.cpp` | the lease flag; `beforeSleep()` drops it; `pair()` honours it |
| `test/RadioOwnershipTest.cpp` | 14 new cases |
| `test/RadioVerdictTest.cpp` | the policy-versus-physics table |

The design in one line: **a lease overrides policy and never physics.** Not
reading, no bond, the page not painted, the user's page-turner setting and the
idle timer all stop applying; the heap rules and a card handed to USB still
win. Both halves are tested, and 131 pre-existing tests are untouched (145/145
total).

## The SDK fork (`freeink-sdk`, branch `gb/main`)

Seven commits on top of the pin CrossPlay was using:

| Commit | What |
| --- | --- |
| `a715d04` | parse HID report maps into a `GamepadLayout` |
| `3dbfc8b` | list gamepads in the scan (appearance `0x03C4`/`0x03C3`, HID-service advertisers); sort by RSSI; `kMaxDiscovered` 32 |
| `698732e` | scan tests against appearance-only advertisers |
| `59ca9f8` | the Turbo display API, as **no-op** `PanelDriver` virtuals |
| `70ec548` | decode gamepad reports and hand them to the app |
| `12b5c49` | dump the report map as pasteable C, for Checkpoint 3a |
| `0352e7c` | the UC8279 Turbo implementation |

New files: `libs/network/BleKeyboardHost/{include/HidGamepad.h,src/HidGamepad.cpp}`
-- freestanding, so a descriptor's bytes can be checked without a radio.

### What Turbo actually does to the panel

In `Uc8279X4Driver`, Fast refreshes only:

- **TSSET**, the forced temperature, tunable.
- **PLL**, the frame rate, to `0x0F`. Stock never writes PLL during a refresh,
  so the write is gated on `_pllWritten`, whose resting value of 0 means
  "whatever `begin()` wrote". Turbo-off therefore writes nothing and is
  **byte-identical** to the pre-port driver, asserted against the recorded bus
  traffic.
- **The DU waveform**, host-loaded from `kUc8279X3_BwDu` with each phase scaled
  to 40% of its frame count, levels and repeats untouched.
- **The PSR REG bit**, kept only when a scaled bank was uploaded -- otherwise
  the panel ignores the upload and silently runs the OTP waveform.

Scaling needs no DC repair, unlike the four-grey bank: every DU table drives at
most one rail, so there are no opposing phases for scaling to unbalance. A test
asserts that, so a future bank driving both rails fails loudly.

Measured prize, from Ink-boy's notes and **not verified here**: a refresh from
about 680 ms to about 276 ms, roughly 1.3 to 3 updates a second. The host test
proves which bytes reach the panel, not what the panel does with them.
Checkpoint 4 is the only way to know.

## Borrowed designs, and from whom

| From | What was taken | Where |
| --- | --- | --- |
| Ink-boy | the Game Boy app's shape: activity, ROM library, CGB dithering, settings file format, host smoke tests, the Turbo driver patch | `src/apps_local/gameboy/`, the SDK driver |
| Ink-boy | the default HID keyboard usages, byte for byte, so a card it wrote still reads | `GameBoySettings.h` (`kDefaultControllerUsages`) |
| Bluepad32 (Apache-2.0, read as reference) | nothing adapted. Its Stadia/Xbox descriptions informed the default button tables, which are **constructed, not captured** | `ControllerMap.h` |
| Peanut-GB, Walnut-CGB | the emulation itself, vendored unmodified | `lib/` |

Two deliberate departures from Ink-boy, both because this tree's rules differ:

1. Ink-boy opens settings with a raw SdFat `FsFile`. This fork may not --
   everything goes through `HalFile`, which takes `storageMutex` (SdFat issue
   #518), and the emulator runs on its own task.
2. Ink-boy's turbo took no render lock. Here `applyTurboToDisplay()` needs one,
   but `renderingMutex` is **not recursive** and two callers already hold it,
   so it takes an explicit `lockHeld` parameter.

## Tests added

| Suite | Checks |
| --- | --- |
| `host-tests/gameboy/run.sh` | 8 binaries: cores (900 frames of state equivalence), dither, app logic (1,092), HID gamepad (309), controller mapping (337), controller store (185), smoke, dual-core link |
| `host-tests/tictactoe/`, `host-tests/hangman/` | the two games' rules |
| `lib/BlePageTurner/test/` | radio ownership, 14 cases |
| `freeink-sdk/.../test/host/test_pro.cpp` | Turbo: stock-identical, per-register, the DU bank, DC balance, the restore |
| `freeink-sdk/.../BleKeyboardHost/test/host/` | 807 checks |

`host-tests/gameboy/descriptors/` holds the HID descriptors, each with its
provenance written down. `synthetic_gamepad.h` and `stadia_shaped.h` are
**constructed** and say so; Checkpoint 3a replaces the latter with a capture.

## Bugs found and fixed during the work

Kept because each is a trap the next person can fall into.

| Bug | How it was found |
| --- | --- |
| `applyTurboToDisplay()` took a non-recursive lock two callers already held -- would hang the device on exit | reading, not a test |
| Stock never wrote PLL in `startBwRefresh`, so an unconditional write was itself a deviation | the byte-identical Turbo test |
| The grayscale paths restore `_cfg.pll` behind the Turbo cache's back | reading the other PLL writers |
| The learner's per-question baseline swallowed a press arriving with a release | mutation |
| `sameName` used the ordering comparator, so `ZELDA.gb` != `zelda.GB` on FAT | review |
| `kAxisMin` was `-512` against `kAxisMax` 511, so "fully left" read harder than "fully right" | review |
| Five buffers too small, a 4.3 KB stack temporary, 1 KB path buffers per loop iteration | `fmtwidth`, review |
| A failed ROM load discarded its error; a SAVED badge never cleared; library paging was unreachable; the menu and library shared one action id | review |
| A mutation reported "caught" whose anchor never applied -- a green result for a test that never ran | re-running it from a Python driver |
| `peanut_gb_impl.c` still sat behind Ink-boy's `CROSSINK_GAMEBOY` gate, which this fork never defines -- every `gb_*` symbol missing at link | the first device compile, 2026-12-08 |
| Turbo's four display calls went straight to `HalDisplay`, which has no such methods -- the "no seam needed" note was wrong | the same compile; the four forwarders now exist and LOCAL_SCOPE.md's row was corrected |
| `ControllerStore` was declared with a fully specified file format but had **no `.cpp` anywhere** -- the Termux run listed it as a gap and the link confirmed it | closing the gap, 2026-12-08 |

## Known gaps

| Gap | Why |
| --- | --- |
| Nothing has been run on hardware | no device in the loop yet; CHECKPOINTS.md is the list |
| Gamepad battery level not shown on the Controllers screen | the SDK's BleKeyboardHost does not read the HID battery service; the row appears when the stack does |
| Single-finger touch only | needs an SDK multi-touch accessor plus two seams |
| `_diffWindow` not ported | overlaps `displayWindow()`; needs the panel |
| Turbo unmeasured | Checkpoint 4 |
| Stadia descriptor and default tables constructed, not captured | Checkpoint 3a |
| `PROGRESS.md` predates the lease and the mapping module | updated with the 2026-12-08 sections; keep it current |
