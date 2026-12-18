# What is in docs/apps/

One directory, and until this index its files were a raw listing. A
doc lands here when something about an app would otherwise be rediscovered the
hard way; not every app has one, and some have several.

**Read the status first.** Several of these are plans, and a plan describing
something that shipped six weeks ago reads like unfinished work if nothing says
otherwise. Where a file is a record rather than a description, it says so in its
own first paragraph.

## What an app is, and how to use it

The fork's only user-facing app docs. `USER_GUIDE.md` at the repository root is
upstream's and covers the reader, not these.

| | |
| --- | --- |
| [`study.md`](study.md) | Anki decks on the reader: the deck, the scheduler, and what a review does. |
| [`trivia.md`](trivia.md) | The question app, and where the questions come from. |
| [`rss.md`](rss.md) | Feeds added from a phone, read as text, refreshed only when the app opens. |
| [`weather.md`](weather.md) | Today and six days from Open-Meteo, read only when the app opens, kept for when it cannot be. |
| [`wallfind.md`](wallfind.md) | Wallpaper Finder: a random picture from four e-ink wallpaper sites, saved as a sleep screen. |
| [`readingstats.md`](readingstats.md) | Minutes a day, the streak and the year's finished books, from one call in the reader. |
| [`reading-quest.md`](reading-quest.md) | CrossNext's Reading Quest, ported: reading minutes from the reader's session log, art and words on the SD card. |
| [`zmachine.md`](zmachine.md) | Infocom-style Z-machine stories from the card: versions 3, 5 and 8, saves beside them, and the screen the games expect. |
| [`bible.md`](bible.md) | SWORD Bibles from the card: every versification, LZSS and locked modules, the book, chapter and verse grids, and switching translation at the same verse. |
| [`calculator.md`](calculator.md) | Keys the size of a thumb, decimal arithmetic, and the sums you already did. |
| [`flashcards.md`](flashcards.md) | CrossNext's Flashcards: Anki and CSV decks imported on the reader, reviewed with Study's scheduler. |
| [`notes-design.md`](notes-design.md) | Notes: lists you tick with one hand, one Markdown file each. |

## The rules a game implements

What the game is, the decisions the rules forced, and what the screens do about
them. These are the ones worth a stranger's time.

| | |
| --- | --- |
| [`chess.md`](chess.md) | The screen graph rather than the rules of chess. |
| [`checkers.md`](checkers.md) | English draughts, and the compulsory capture the board has to say out loud. |
| [`connectfour.md`](connectfour.md) | Seven columns, one tap each. |
| [`yahtzee.md`](yahtzee.md) | The Joker rules are three rules, and conflating them is the bug. |
| [`knucklebones.md`](knucklebones.md) | The dice duel, and what the critic agents found after "finished". |
| [`minesweeper.md`](minesweeper.md) | Flagging without a right button. |
| [`sudoku.md`](sudoku.md) | Difficulty proved by a grader rather than estimated. |
| [`traintracks.md`](traintracks.md) | Built; device pass to come. One track from gate to gate, rated by a tiered solver. |
| [`jaipur.md`](jaipur.md) | The two-player trading game, solo or nearby. |
| [`seasalt.md`](seasalt.md) | Sea Salt & Paper, and the rulebook contradiction Mario settled. |
| [`hearts.md`](hearts.md) | The shelf's first trick-taking game, and the shared deck it created. |
| [`toybattle.md`](toybattle.md) | The fork's first graph board. |
| [`hex.md`](hex.md) | A connection game with no captures and no draws, and the geometry that fills the panel. |
| [`murdle.md`](murdle.md) | A logic grid built through the solver, so a case is never a guess. |
| [`wavelength.md`](wavelength.md) | The dial, and why the board is public. |
| [`forehead.md`](forehead.md) | The first game to make both physical buttons load-bearing. |
| [`artillery.md`](artillery.md) | The clean-room cannon duel: wind, three-hit castles and three opponents. |
| [`ballerburg.md`](ballerburg.md) | A castle artillery duel over a central mountain, with destructible parts and three layouts. |
| [`shogi.md`](shogi.md) | Japanese chess with drops, every standard restriction, and a computer at three levels. |
| [`go.md`](go.md) | Go on three board sizes, and the engine underneath. |
| [`freecell.md`](freecell.md) | FreeCell with the Windows deal numbers. |
| [`mahjong.md`](mahjong.md) | Mahjong against three device players, and Mahjong Solitaire. |
| [`crossnext-ports.md`](crossnext-ports.md) | 2048, Othello and The Intercept, ported from CrossNext. |
| [`mancala.md`](mancala.md) | Kalah, six pits a side, with big counted pits for young players and a computer at three levels. |
| [`underhand.md`](underhand.md) | The cult card game, its rules read from the original's compiled code, and a screen that never moves. |
| [`wordle.md`](wordle.md) | The daily word in Connections' shape: one download, an archive, and the marks a black-and-white panel can tell apart. |
| [`trivia.md`](trivia.md) | Also the app doc, above. |

## Where the content came from

A game whose difficulty is a property of its bank, not its code.

| | |
| --- | --- |
| [`dungeon.md`](dungeon.md) | The 64 D&Diagrams puzzles and how they were transcribed. |
| [`picross.md`](picross.md) | Why no open nonogram corpus exists, and what was generated instead. |
| [`../trivia-curation.md`](../trivia-curation.md) | Outside this directory: how the Jeopardy pack is cut and ranked. |

## Formats on the card

The on-disk shapes. Read these before changing a writer.

| | |
| --- | --- |
| [`study-deck-format.md`](study-deck-format.md) | |
| [`study-anki-compatibility.md`](study-anki-compatibility.md) | What converts, what is reduced, what stays behind. |
| [`trivia-pack-format.md`](trivia-pack-format.md) | |
| [`wikipedia-pack-format.md`](wikipedia-pack-format.md) | The Wikipedia pack the reader opens, as `tools_local/wikipedia/` writes it. |

## Decision records for things that shipped

Written before the code, kept for the reasoning. **Most of these landed.** Where
a record still says a step is "not built", read that step as still open rather
than as history; only some carry a marker saying so at the top.

| | |
| --- | --- |
| [`study-installer-plan.md`](study-installer-plan.md) | The browser page that converts a deck. |
| [`study-sync-bridge-plan.md`](study-sync-bridge-plan.md) | Every device syncs, nobody runs a server. |
| [`study-syncflow-ui.md`](study-syncflow-ui.md) | The sync flow rework. |
| [`trivia-sync-design.md`](trivia-sync-design.md) | Report a question, filter what you get, sync the pack. |
| [`wikipedia-plan.md`](wikipedia-plan.md) | Wikipedia on the reader. Its hosting sections are history: packs are now built at home from a Kiwix ZIM. |
| [`notes-research.md`](notes-research.md) | What notes apps on small, slow screens have built, behind Notes' shape. |

## Generated, not written

[`study-quick-reference.pdf`](study-quick-reference.pdf) is the one file here
that is not prose: a printable page for the Study app, produced rather than
edited.

## Decided, and nobody is on it

| | |
| --- | --- |
| [`wavelength-teams.md`](wavelength-teams.md) | Teams mode. `Mode::Teams` exists and is tested, but `WavelengthActivity::kMode` is pinned to `CoOp`, so no player can select it. |

## Argued, and deliberately not built

| | |
| --- | --- |
| [`guesswho.md`](guesswho.md) | There is no `src/apps_local/guesswho/`. The doc talks the idea down to the reason it does not work: the faces are hashes, and hashes have no askable attributes. |

## Eleven things on the shelf have no doc of their own

Battleship, Connections, Solitaire, Insider, Tic Tac Toe, Hangman, Game Boy,
Apple II, Pomodoro, Sign and PET. The README's own sections cover the Game Boy
and the Apple II in some depth.
Some have auxiliary records here (a format, a plan, a flow); none has a file
saying what the app is. That is a gap
rather than a decision. To check the number, read `Shelf.cpp`'s `kGames` and
`kApps` against the two sections above that say what a thing IS -- "What an app
is" and "The rules a game implements". A format or a plan is not a doc for the
app, which is the whole point of the gap.
