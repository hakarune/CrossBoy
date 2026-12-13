# FreeCell

The patience game that came with Windows, with its numbered deals: the deals
come from the same generator, so deal 1 here is deal 1 there and a deal can be
looked up by its number. The host tests check deal 1 card for card and the
first row of deal 617 against the published listings.

## Rules

- Build each suit from ace to king on the four foundations (top right).
- In the eight columns a card goes on one a rank higher of the other colour.
- Any card may go to an empty free cell (top left) or an empty column.
- A run moves as a whole when the free cells and empty columns could carry it
  one card at a time: (free cells + 1) doubled for each empty column, not
  counting a column it is moving into.
- Cards nothing could still want go up by themselves: aces and twos always,
  any other card once both cards of the other colour one rank down are up.
  Undo takes those back along with the move that let them go.

## On the device

Portrait only: eight columns need the panel's height, and a column can grow to
nineteen cards. The shared card face is drawn for 92-pixel cards, so FreeCell
draws a compact one (rank top left, suit top right, a large suit on a card
nothing covers) with the same suit art.

Tap a card, then where it goes. Tapping a run's first card picks up the run.
Tapping a picked card again sends it to the best place: a foundation, then a
column that takes it, then a free cell, then an empty column. NEW DEAL picks a
random deal from 1 to 1,000,000.

| File                    | Knows about                     |
| ----------------------- | ------------------------------- |
| `FreeCellCore.h`        | the deck (`cards/Cards.h`)      |
| `FreeCellScreens.h`     | FreeInkUI, Toybox and CardArt   |
| `FreeCellActivity.cpp`  | renderer, storage, input, shelf |

Save: `/.crosspoint/freecell.sav`, with the last 160 moves for undo. The save is
refused unless every card is on the table exactly once.

## Tests

`host-tests/freecell/run.sh`: the Windows deals, the move rules, the carry
limit, safe auto-play, winning, and random legal play over 300 deals checking
that no card is lost, that undo restores the board exactly, and that the save
round-trips. The screens are in `host-tests/ui/freecell_ui.inc`.
