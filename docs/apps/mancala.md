# Mancala

The seed-sowing game, built for CrossRetro, with the Kalah rules most people
know as mancala. Play against the device at three levels, or two players
passing it. It is made to be easy for a young player to read: every pit shows
its count as a big number, and as dots up to fifteen.

The app lives in `src/apps_local/mancala/`:

- `MancalaCore.h` holds the freestanding rules: sowing, the extra turn, the
  capture, the end of the game and the save.
- `MancalaBrain.h` is the computer player.
- `MancalaScreens.h` / `MancalaScreens.cpp` are freestanding Toybox screen
  builders for the menu, how-to, board and result.
- `MancalaActivity.h` / `MancalaActivity.cpp` are the device layer: taps, the
  computer's turn, and the save in `/.crosspoint/mancala.sav`.

## The rules

- Each side has six pits with four seeds in each, and a store at its end.
- Tap one of your pits that has seeds. They are sown one at a time into the pits
  after it, going round the board anticlockwise, into your own store but never
  the other player's.
- If the last seed lands in your store, you go again.
- If the last seed lands in an empty pit of yours and the pit across has seeds,
  that seed and all of those across go to your store.
- When either side's six pits are empty, the game ends and the seeds still on
  the other side go to that side's own store. The most seeds wins; equal is a
  draw.

## The board

In portrait your six pits run down the left with your store at the bottom, and
the other side's run up the right with theirs at the top. In landscape your pits
are the bottom row with your store on the right. The last seed of the last move
is marked by corner brackets. The pill under the board says whose turn it is,
GO AGAIN after a seed in the store, and how many seeds a capture took.

## The computer

- **EASY** mostly picks a pit at random, and now and then one that ends in its
  store.
- **NORMAL** looks at its own move and the reply.
- **HARD** searches deeper with alpha-beta, deepening until a fixed number of
  positions is spent, so a move takes about the same short time on the device.

`host-tests/mancala` plays each level against the one below from both seats.
