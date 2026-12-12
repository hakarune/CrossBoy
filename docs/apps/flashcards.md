# Flashcards: import a deck on the reader

Flashcards imports an Anki export or a plain text file on the device itself
and reviews it with the same FSRS-5 scheduler Study uses. No computer-side
tool is needed: copy a file to the card (or upload it from the web portal)
and open **Apps > FLASHCARDS**.

Ported from [CrossNext](https://github.com/manuelx900/CrossNext)'s Flashcards
(MIT). See THIRD-PARTY-NOTICES.md.

## What it reads

Put files in `/flashcards/` on the SD card (created the first time the app
opens). Files in `/.crosspoint/flashcards/` are listed too.

| File | What it is |
| --- | --- |
| `.apkg`, `.colpkg` | Anki's export (File > Export). Newer `collection.anki21b` packages are zstd-compressed; both kinds work. |
| `.anki2`, `.anki21` | A bare Anki collection database. |
| `.csv`, `.tsv`, `.txt` | One card per line: front, then back. Comma, tab or semicolon, detected from the first line, or named by Anki's `#separator:` header. Quoted fields may hold commas and line breaks. A `front,back` or `question,answer` header row is skipped. |

From an Anki deck it takes each card's first field as the question and the
second as the answer. A "Basic (and reversed card)" note gives two cards.
Cloze notes give one card per hole, with the note's second field (Back Extra)
under the answer. HTML becomes plain text, entities become characters,
`[sound:]` tags are dropped and simple TeX is written out as text.

Not imported: pictures, audio, Anki's scheduling history (every card starts
new) and image occlusion notes. A card left empty once its pictures are gone
is skipped and counted on the result screen. A card too long for Study's note
record (1 KB for both faces together) is shortened with "..." and counted.

## Using it

The library lists installed decks with how many cards are waiting today, then
files not imported yet. Tap a file to import it. A large Anki package takes a
while: the screen updates every few seconds. Back cancels and removes what
was written.

A deck opens on its counts: due reviews, new cards for today, and the total.
START REVIEW shows a question; SHOW ANSWER (or the confirm key) turns the card.
Then rate it AGAIN, HARD, GOOD or EASY. The time until the card comes back is
written over each button. On the keys: confirm is GOOD, left is AGAIN, right
is EASY, and up/down scroll a face too long for the screen.

Daily limits are Anki's defaults: 20 new cards and 200 reviews a day, with
1m/10m learning steps and a 10m relearning step, at 90% desired retention.
Cards inside a learning step come back in the same session.

DELETE DECK removes the deck and its progress. The file it came from stays,
so it can be imported again.

The clock has to be set (join Wi-Fi once) before reviewing: scheduling
against an unset clock would date every review 1970.

## Where things live

Each imported deck is a folder under `/.crosspoint/flashcards/decks/<name>/`
in Study's own deck format (docs/apps/study-deck-format.md, version 3):
`meta.dat`, `deck.dat`, `cards.dat`, plus `today.dat` (12 bytes: what today
has used of the daily limits). `meta.dat` is written last, so an interrupted
import never shows up as a deck.

## Why it is its own app and not part of Study

Study is an Anki *client*: it syncs every review back to AnkiWeb through the
bridge, and its decks come from the user's own collection with real Anki card
ids and the user's own FSRS weights. A deck imported from a shared `.apkg` or
a spreadsheet has neither, and sending its reviews to AnkiWeb would put cards
into the account that the account never had. Keeping imported decks in their
own app, under `/.crosspoint/`, keeps Study's sync honest while sharing all of
its engine: `study::StudyDeck` reads the files, `study::Fsrs` and
`study::Scheduler` schedule them, and ZipFile and zstd are the ones the reader
and Wikipedia already link.

## Tests

`host-tests/flashcards/run.sh` covers file names, the CSV reader, HTML and
cloze handling, the deck records (read back through `study::StudyDeck`), the
daily counts, the review queue, and the SQLite reader against a collection
written by Python's `sqlite3`. The screens are in `host-tests/ui`
(`flashcards_ui.inc`).
