# Shogi

Japanese chess on the full 9x9 board, built for CrossRetro. Captured pieces
change sides: they go to your hand, and dropping one back onto the board is a
move. Play against the device at three levels, or two players passing it.

The app lives in `src/apps_local/shogi/`:

- `ShogiCore.h` / `ShogiCore.cpp` hold the freestanding rules: the moves of
  every piece, promotion, drops, check, checkmate, repetition and the save.
- `ShogiBrain.h` / `ShogiBrain.cpp` are the computer player.
- `ShogiScreens.h` / `ShogiScreens.cpp` are freestanding Toybox screen builders
  for the menu, how-to, board and result.
- `ShogiActivity.h` / `ShogiActivity.cpp` are the device layer: taps, the
  computer's turn, and the save in `/.crosspoint/shogi.sav`.

## The pieces

Pieces are the traditional pentagons, pointing at the side they attack, so
whose piece it is reads from its shape. A set's kanji are replaced by one Latin
letter: **K** king, **R** rook, **B** bishop, **G** gold, **S** silver, **N**
knight, **L** lance, **P** pawn. A promoted piece keeps its letter and turns
solid black. The menu's small board has no letters; the squares are too small.

## Playing

Tap one of your pieces and dots show where it can go; brackets mark a capture.
Tap a dot to move. Tap the piece again, or another of yours, to change your
mind. Pieces you capture wait in your hand, the row below the board (the
opponent's is above it): tap one there and the dots show every square it may be
dropped on. A move into, out of or inside the far three rows asks **PROMOTE**
or **KEEP**; Back from that question takes the move back. Where a piece could
never move again unpromoted (a pawn or lance on the last row, a knight on the
last two), it promotes without asking.

Against the device your side is at the bottom. With two players the board turns
to whoever is to move, so each player's pieces are nearest them.

## Rules

All of standard shogi, checked by `host-tests/shogi`:

- Black (sente) moves first. Each side's rook is on its right and its bishop on
  its left, as on a real board.
- Promotion is optional except where the piece would be dead. Gold and king do
  not promote. A promoted rook or bishop also steps one square any way; any
  other promoted piece moves as a gold.
- Drops go only onto empty squares, never where the piece could not move again,
  never a second unpromoted pawn of yours on a column (nifu), and never a pawn
  that gives checkmate as it lands (uchifuzume). Moving a pawn up to mate is
  allowed.
- No move may leave your own king attacked. A side with no legal move has lost:
  shogi has no stalemate.
- The same position (board, both hands and the side to move) four times is a
  draw, as is reaching 400 moves. Neither is the professional rule exactly (that
  sends perpetual check to the checker's loss, and uses impasse points); both
  end a game a child would otherwise never finish.

The move generator matches the published move counts from the opening
position: 30, 900, 25,470 and 719,731 at one to four plies.

## The computer

Alpha-beta search on material, with a piece in hand valued a little above the
same piece on the board, because it can be dropped anywhere.

| Level  | What it does                                                         |
| ------ | -------------------------------------------------------------------- |
| EASY   | A random legal move three times in four, its best capture otherwise. |
| NORMAL | Two plies, ties broken at random.                                     |
| HARD   | Deepens to four plies inside a 60,000-node budget.                    |

HARD takes about 12 ms a move on a laptop, so roughly one to two seconds on the
device. The search's move lists (about 14 KB) belong to the activity, not the
stack. The tests play the levels against each other, and the stronger one
finishes every match ahead (it has mated, or leads on material when the match
stops): NORMAL over EASY in six, HARD over NORMAL in four.

## The save

320 bytes: the board, both hands, the side to move, the level, who plays which
side, and the last 48 positions for the repetition rule, under a checksum. A
save that fails the checksum, holds the wrong number of any piece, or has no
legal move in a running game is refused and a new game starts.
