# Mahjong and Mahjong Solitaire

Two games from one set of tiles. Both live in `src/apps_local/mahjong/` and draw
their faces with the same code, `MahjongTiles.cpp`. The 34 faces (three suits of
nine, four winds, three dragons) are FluffyStuff's riichi-mahjong-tiles, Regular
set, which is public domain (CC0):
<https://github.com/FluffyStuff/riichi-mahjong-tiles>. They ship as 1-bit
bitmaps at four sizes, about 18 KB in all (`MahjongTileArt.h`, written by
`tools_local/mahjong/gen_tile_art.py`; the source SVGs are not committed). A
face smaller than the smallest drawing, and the blank white dragon, are drawn
from shapes instead.

## MAHJONG SOLITAIRE

Match free pairs until the board is clear. A tile is free when nothing lies on
it and its left or right side is open. Three layouts: PYRAMID (106 tiles),
FORTRESS (78) and BUTTERFLY (68), each sized so a tile is at least 42 pixels
wide in either orientation.

Every deal can be won. The deal works backwards from the empty board: it takes
random free pairs off the full layout and gives each pair a face, so playing
those pairs in reverse clears it. The host tests replay that order through the
same `tap()` the player uses, for 300 deals on every layout. Undo, a hint and a
shuffle (which keeps every face, only moves them) are on the board.

| File                          | Knows about                         |
| ----------------------------- | ----------------------------------- |
| `MahjongSolitaireCore.h`      | nothing: freestanding C++17         |
| `MahjongSolitaireScreens.h`   | FreeInkUI and Toybox tokens         |
| `MahjongSolitaireActivity.cpp`| renderer, storage, input, shelf     |

Save: `/.crosspoint/mahjong-solitaire.sav`.

## MAHJONG

You against three device players, with casual Hong Kong rules on the 136-tile
set (no flowers):

- A winning hand is four sets (chow, pung or kong) and a pair.
- Anyone may claim a discard to win, pung or kong it; only the next player may
  chow it. A win beats a pung or kong, which beats a chow, and between two wins
  the one nearer in turn order takes it.
- A kong draws a replacement from the back of the wall. When the wall runs out
  the hand is a draw.
- No minimum score to win. Faan: self-drawn 1, concealed on a discard 1, all
  chows 1, each dragon pung 1, seat wind pung 1, east wind pung 1, all pungs 3,
  half flush 3, full flush 7, all honours 10. Points are 2 to the faan, capped
  at 64. On a discard the discarder pays three times that; on a self-draw each
  other player pays it once. The prevailing wind is always east.
- The deal passes on unless the dealer wins. Scores run across hands until NEW
  MATCH.

The device players discard by shanten (how many tiles short of a winning hand
they are). NORMAL also counts how many unseen tiles would improve each hand it
could keep and claims sets when they bring it closer; EASY keeps any discard
that leaves it equally close, and claims only dragons and its own winds.

On the table, tap a tile to pick it and tap it again (or DISCARD) to throw it.
The device players' moves run between yours and the panel refreshes once when
it is your turn: a refresh per discard would take minutes a hand. Every river
shows its newest discards and the one up for claim is ringed. To choose between
two chows, pick a tile of the one you want before CHOW.

| File                   | Knows about                     |
| ---------------------- | ------------------------------- |
| `MahjongCore.h`        | nothing: freestanding C++17     |
| `MahjongScreens.h`     | FreeInkUI and Toybox tokens     |
| `MahjongActivity.cpp`  | renderer, storage, input, shelf |

The save (`/.crosspoint/mahjong.sav`) checks every tile: what has left the wall
must be in a hand, a set or a discard pool, kind by kind, or the save is
refused.

### Playing other people

PLAY NEARBY plays a match between two devices over the same link as Chess and
Go: the two of you sit across the table from each other, with a device player
on either side, for eight hands at NORMAL. There is no free public Mahjong
server to join.

A table is too big for the link's 192-byte packet (the wall alone is 136
tiles), so the packet carries how the hand began (the wall's seed, the dealer,
the scores) and every decision either person has made since. Each device
replays the hand from that, which works because the device players have no
randomness of their own. Each device turns the table so its own person sits at
the bottom; the device players break ties by seat wind, not seat number, so
both devices see the same moves. Whoever has a decision holds the turn, and
the device that has it when a hand ends deals the next.

| File                 | Knows about                           |
| -------------------- | ------------------------------------- |
| `MahjongLink.h`      | MahjongCore: freestanding C++17       |

## Tests

`host-tests/mahjong/run.sh` runs both cores: Solitaire's deals, taps, undo,
shuffle and save; Mahjong's hand analysis, scoring, claims, illegal moves, the
save's tile audit, and 300 whole hands played out by the device in every seat
with the scores checked to sum to zero; and 40 nearby matches played through
the link, checking after every decision that both devices hold the same table
turned two seats. The screens are in
`host-tests/ui/mahjong_ui.inc`.
