// Tic-tac-toe's rules, its navigation, its tally and its two opponents.
//
// The test that matters is `testHardNeverLosesFromEitherSeat`, and it is
// exhaustive rather than a sample. Tic-tac-toe is a draw with perfect play, so
// "the hard brain is good" has exactly one honest statement: against EVERY legal
// sequence the other side can play, from either seat, it never loses. The board
// is small enough that the whole thing fits in a second, so there is no excuse
// for a spot check here -- and a spot-checked minimax passes just as happily
// with its evaluation negated.

#include <cstdio>
#include <cstdlib>
#include <string>

#include "TicTacToeBrain.h"
#include "TicTacToeCore.h"
#include "TicTacToeFlow.h"

using namespace tictactoe;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failures;                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

// A board from a picture, so a test position reads as the board it is.
// Rows are given top first, the way the screen draws them; '.' empty, 'X', 'O'.
// The caller sets turn and outcome, because most positions here are built to
// test exactly those two fields.
void paint(Game& game, const char* rows[kSide]) {
  start(game);
  for (int row = 0; row < kSide; ++row) {
    for (int column = 0; column < kSide; ++column) {
      const char c = rows[row][column];
      game.cell[row * kSide + column] = c == 'X' ? kCross : (c == 'O' ? kNought : kEmpty);
    }
  }
  game.lastCell = kNoCell;
  for (int i = kCells - 1; i >= 0; --i) {
    if (game.cell[i] != kEmpty) {
      game.lastCell = static_cast<int8_t>(i);
      break;
    }
  }
}

// Recompute turn and outcome from the marks, so a painted position is a
// position play could have reached rather than a picture with stale metadata.
void settle(Game& game) {
  int crosses = 0;
  int noughts = 0;
  for (int i = 0; i < kCells; ++i) {
    if (game.cell[i] == kCross) ++crosses;
    if (game.cell[i] == kNought) ++noughts;
  }
  if (winningLine(game, kCross, nullptr)) {
    game.outcome = Outcome::CrossWins;
    game.turn = kCross;
  } else if (winningLine(game, kNought, nullptr)) {
    game.outcome = Outcome::NoughtWins;
    game.turn = kNought;
  } else if (boardFull(game)) {
    game.outcome = Outcome::Draw;
    game.turn = crosses == noughts ? kCross : kNought;
  } else {
    game.outcome = Outcome::Running;
    game.turn = crosses == noughts ? kCross : kNought;
  }
}

void testTheOpeningBoardIsEmptyAndCrossOpens() {
  Game game{};
  start(game);
  CHECK(markCount(game) == 0);
  CHECK(game.turn == kCross);
  CHECK(!over(game));
  CHECK(game.outcome == Outcome::Running);
  CHECK(game.lastCell == kNoCell);
  CHECK(!boardFull(game));
  CHECK(plausible(game));
  for (int cell = 0; cell < kCells; ++cell) CHECK(canPlay(game, cell));
  CHECK(!canPlay(game, -1));
  CHECK(!canPlay(game, kCells));
  CHECK(!validCell(-1));
  CHECK(!validCell(kCells));
}

void testAMarkLandsWhereItWasPlayedAndNowhereElse() {
  Game game{};
  start(game);
  CHECK(play(game, 4));
  CHECK(game.cell[4] == kCross);
  CHECK(game.lastCell == 4);
  CHECK(game.turn == kNought);
  CHECK(markCount(game) == 1);
  // Every other cell is untouched: a 3x3 board is small enough to say so
  // exhaustively rather than trust the loop that wrote it.
  for (int cell = 0; cell < kCells; ++cell) {
    if (cell != 4) CHECK(game.cell[cell] == kEmpty);
  }
}

void testAnOccupiedCellIsRefusedAndChangesNothing() {
  Game game{};
  start(game);
  CHECK(play(game, 0));
  const Game before = game;
  CHECK(!play(game, 0));
  // Refused means UNCHANGED, not merely "returned false". A refusal that still
  // flipped the turn would hand the board to the other side on a bad tap.
  CHECK(game.turn == before.turn);
  CHECK(game.lastCell == before.lastCell);
  CHECK(game.outcome == before.outcome);
  for (int cell = 0; cell < kCells; ++cell) CHECK(game.cell[cell] == before.cell[cell]);
  CHECK(!play(game, -1));
  CHECK(!play(game, kCells));
  CHECK(markCount(game) == 1);
}

// A cell for the side to move that is NOT on `line` and does not hand it a line
// of its own, or kNoCell. The loser's filler marks have to be chosen this way
// rather than taken in index order: for the top row, the three lowest off-line
// cells are 3, 4 and 5, which is the middle row, so the "loser" would win first
// and the win being tested would never be reached.
int pickFiller(const Game& game, const int line[kLine]) {
  for (int cell = 0; cell < kCells; ++cell) {
    if (!canPlay(game, cell)) continue;
    bool onLine = false;
    for (int i = 0; i < kLine; ++i) {
      if (line[i] == cell) onLine = true;
    }
    if (onLine) continue;
    Game probe = game;
    play(probe, cell);
    if (over(probe)) continue;  // it would settle the game, which is not the point
    return cell;
  }
  return kNoCell;
}

void testThreeInALineWinsOnEveryLine() {
  // All eight lines, each played out for both marks, so no line is special and
  // none is missing from the table. Played through `play` rather than assigned,
  // because settling a win is what is under test here.
  for (int which = 0; which < kLineCount; ++which) {
    for (int pass = 0; pass < 2; ++pass) {
      const uint8_t winner = pass == 0 ? kCross : kNought;
      Game game{};
      start(game);
      if (winner == kNought) {
        // O needs X to have moved first, so X plays a harmless cell each turn.
        for (int i = 0; i < kLine; ++i) {
          const int filler = pickFiller(game, kLines[which]);
          CHECK(filler != kNoCell);
          CHECK(play(game, filler));
          CHECK(play(game, kLines[which][i]));
        }
      } else {
        for (int i = 0; i < kLine; ++i) {
          CHECK(play(game, kLines[which][i]));
          if (i == kLine - 1) break;
          const int filler = pickFiller(game, kLines[which]);
          CHECK(filler != kNoCell);
          CHECK(play(game, filler));
        }
      }
      CHECK(over(game));
      CHECK(game.outcome == (winner == kCross ? Outcome::CrossWins : Outcome::NoughtWins));
      CHECK(winningLine(game, winner, nullptr));
      CHECK(!winningLine(game, other(winner), nullptr));
      CHECK(plausible(game));
      // The win keeps the turn with whoever won: `turn` is what every screen
      // reads for "whose move", and handing it over after a win would put the
      // loser on the board as if they still had one.
      CHECK(game.turn == winner);
    }
  }
}

void testTheLineReportedIsTheLineThatWon() {
  for (int which = 0; which < kLineCount; ++which) {
    Game game{};
    start(game);
    for (int i = 0; i < kLine; ++i) game.cell[kLines[which][i]] = kCross;
    int line[kLine] = {-1, -1, -1};
    CHECK(winningLine(game, kCross, line));
    // Exactly the cells of that line, in its order, and every one of them
    // actually holds the winning mark.
    for (int i = 0; i < kLine; ++i) {
      CHECK(line[i] == kLines[which][i]);
      CHECK(game.cell[line[i]] == kCross);
    }
  }
}

void testAFailedLineSearchWritesNothing() {
  Game game{};
  start(game);
  game.cell[0] = kCross;
  int line[kLine] = {-7, -7, -7};
  CHECK(!winningLine(game, kCross, line));
  // A caller that asks about a mark with no line keeps what it passed in. The
  // result screen passes the array it is going to draw from.
  for (int i = 0; i < kLine; ++i) CHECK(line[i] == -7);
  CHECK(!winningLine(game, kNought, nullptr));
}

void testAFullBoardWithNoLineIsADraw() {
  // X O X
  // X O O
  // O X X
  Game game{};
  const char* rows[kSide] = {"XOX", "XOO", "OXX"};
  paint(game, rows);
  settle(game);
  CHECK(boardFull(game));
  CHECK(game.outcome == Outcome::Draw);
  CHECK(over(game));
  CHECK(!winningLine(game, kCross, nullptr));
  CHECK(!winningLine(game, kNought, nullptr));
  CHECK(plausible(game));
  CHECK(markCount(game) == kCells);
  for (int cell = 0; cell < kCells; ++cell) CHECK(!canPlay(game, cell));
  CHECK(openCells(game) == 0);
}

void testAWinOnTheLastMarkIsAWinNotADraw() {
  // The board fills and the final mark completes a line. Both terminal
  // conditions are true at once, and `play` settles the win first.
  // X X .   -> X plays 2
  // O O X
  // X O O
  Game game{};
  const char* rows[kSide] = {"XX.", "OOX", "XOO"};
  paint(game, rows);
  settle(game);
  CHECK(!over(game));
  CHECK(game.turn == kCross);
  CHECK(play(game, 2));
  CHECK(boardFull(game));
  CHECK(game.outcome == Outcome::CrossWins);
  CHECK(game.outcome != Outcome::Draw);
  CHECK(plausible(game));
}

void testEveryRandomGameEndsAndStaysPlausible() {
  // Random play, with the full invariant checked after every single mark. The
  // point is not that games end -- a 3x3 board guarantees that -- it is that no
  // reachable position fails `plausible`, which is the function the resume path
  // and every other test leans on.
  uint32_t state = 12345u;
  int crossWins = 0;
  int noughtWins = 0;
  int draws = 0;
  constexpr int kGames = 4000;
  for (int i = 0; i < kGames; ++i) {
    Game game{};
    start(game);
    int marks = 0;
    while (!over(game)) {
      const int cell = chooseEasy(game, state);
      CHECK(cell != kNoCell);
      CHECK(canPlay(game, cell));
      CHECK(play(game, cell));
      ++marks;
      CHECK(plausible(game));
      CHECK(markCount(game) == marks);
      CHECK(marks <= kCells);
    }
    // Shortest possible win is five marks (X's third); a draw is all nine.
    CHECK(marks >= 5);
    if (game.outcome == Outcome::Draw) CHECK(marks == kCells);
    if (game.outcome == Outcome::CrossWins) {
      ++crossWins;
      CHECK(marks % 2 == 1);  // X plays the odd-numbered marks
    } else if (game.outcome == Outcome::NoughtWins) {
      ++noughtWins;
      CHECK(marks % 2 == 0);
    } else {
      ++draws;
    }
  }
  CHECK(crossWins + noughtWins + draws == kGames);
  // Tight bounds, not loose ones. Under uniform random play the known figures
  // are about 58.5% X, 28.8% O, 12.7% drawn; a bound of "X wins sometimes"
  // would stay green for a brain that always played cell 0.
  CHECK(crossWins > kGames * 52 / 100 && crossWins < kGames * 65 / 100);
  CHECK(noughtWins > kGames * 23 / 100 && noughtWins < kGames * 35 / 100);
  CHECK(draws > kGames * 8 / 100 && draws < kGames * 18 / 100);
}

void testPlausibleRejectsWhatPlayCannotProduce() {
  Game good{};
  start(good);
  CHECK(play(good, 4));
  CHECK(play(good, 0));
  CHECK(plausible(good));

  // A cell holding something that is neither mark nor empty.
  {
    Game bad = good;
    bad.cell[8] = 9;
    CHECK(!plausible(bad));
  }
  // O ahead of X, which X opening makes impossible.
  {
    Game bad{};
    start(bad);
    bad.cell[0] = kNought;
    bad.cell[1] = kNought;
    bad.turn = kCross;
    CHECK(!plausible(bad));
  }
  // X two ahead of O.
  {
    Game bad{};
    start(bad);
    bad.cell[0] = kCross;
    bad.cell[1] = kCross;
    bad.cell[2] = kCross;
    bad.lastCell = 2;
    bad.turn = kNought;
    bad.outcome = Outcome::Running;  // and it holds a line, too
    CHECK(!plausible(bad));
  }
  // A turn that disagrees with the count.
  {
    Game bad = good;
    bad.turn = kNought;
    CHECK(!plausible(bad));
  }
  // A turn field that is neither mark.
  {
    Game bad = good;
    bad.turn = 7;
    CHECK(!plausible(bad));
  }
  // Both sides holding a line.
  {
    Game bad{};
    start(bad);
    for (int i = 0; i < kLine; ++i) bad.cell[kLines[0][i]] = kCross;
    for (int i = 0; i < kLine; ++i) bad.cell[kLines[2][i]] = kNought;
    bad.lastCell = kLines[2][0];
    bad.turn = kCross;
    bad.outcome = Outcome::CrossWins;
    CHECK(!plausible(bad));
  }
  // A full board still marked Running: the wedge the outcome check exists for.
  {
    Game bad{};
    const char* rows[kSide] = {"XOX", "XOO", "OXX"};
    paint(bad, rows);
    bad.turn = kCross;
    bad.outcome = Outcome::Running;
    CHECK(!plausible(bad));
  }
  // An outcome claiming a win nobody holds.
  {
    Game bad = good;
    bad.outcome = Outcome::CrossWins;
    bad.turn = kCross;
    CHECK(!plausible(bad));
  }
  {
    Game bad = good;
    bad.outcome = Outcome::NoughtWins;
    bad.turn = kNought;
    CHECK(!plausible(bad));
  }
  // A draw on a board that is not full.
  {
    Game bad = good;
    bad.outcome = Outcome::Draw;
    CHECK(!plausible(bad));
  }
  // A win recorded with the turn handed to the loser.
  {
    Game bad{};
    start(bad);
    for (int i = 0; i < kLine; ++i) bad.cell[kLines[0][i]] = kCross;
    bad.cell[3] = kNought;
    bad.cell[4] = kNought;
    bad.lastCell = kLines[0][2];
    bad.outcome = Outcome::CrossWins;
    bad.turn = kNought;
    CHECK(!plausible(bad));
  }
  // lastCell pointing at an empty cell: the board would mark a move that was
  // never played.
  {
    Game bad = good;
    bad.lastCell = 8;
    CHECK(!plausible(bad));
  }
  // lastCell out of range.
  {
    Game bad = good;
    bad.lastCell = 99;
    CHECK(!plausible(bad));
  }
  // Marks on the board but nothing recorded as the last move.
  {
    Game bad = good;
    bad.lastCell = kNoCell;
    CHECK(!plausible(bad));
  }
  // And the empty board, which is the one state where lastCell is rightly unset.
  {
    Game empty{};
    start(empty);
    CHECK(plausible(empty));
  }
}

void testBackIsTotalAndAlwaysReachesTheTop() {
  const Screen all[] = {Screen::Menu, Screen::HowTo, Screen::Board, Screen::Result};
  for (const Screen screen : all) {
    // Walking Back repeatedly reaches the Menu and stays there, from anywhere.
    Screen at = screen;
    for (int step = 0; step < 8; ++step) at = back(at);
    CHECK(at == Screen::Menu);
  }
  CHECK(back(Screen::Board) == Screen::Menu);
  CHECK(back(Screen::Result) == Screen::Menu);
  CHECK(back(Screen::HowTo) == Screen::Menu);
  // Exactly one screen leaves the app, and it is the one Back cannot climb
  // above.
  int leaves = 0;
  for (const Screen screen : all) {
    if (leavesApp(screen)) ++leaves;
  }
  CHECK(leaves == 1);
  CHECK(leavesApp(Screen::Menu));
  CHECK(!leavesApp(Screen::Board));
}

void testTheScreenAndTheTurnAreDerivedNotStored() {
  Game game{};
  start(game);
  CHECK(screenFor(game) == Screen::Board);
  CHECK(awaitingTap(game, Mode::Device));
  CHECK(awaitingTap(game, Mode::PassAndPlay));

  // O to move: the device's turn in one mode, a person's in the other.
  CHECK(play(game, 4));
  CHECK(game.turn == kNought);
  CHECK(!awaitingTap(game, Mode::Device));
  CHECK(awaitingTap(game, Mode::PassAndPlay));
  CHECK(screenFor(game) == Screen::Board);

  // A settled game waits for nobody, in either mode.
  for (int i = 0; i < kLine; ++i) game.cell[kLines[0][i]] = kCross;
  settle(game);
  CHECK(over(game));
  CHECK(screenFor(game) == Screen::Result);
  CHECK(!awaitingTap(game, Mode::Device));
  CHECK(!awaitingTap(game, Mode::PassAndPlay));
  CHECK(kPlayerMark != kDeviceMark);
}

void testOpenCellsAgreeWithWhatTheBoardAccepts() {
  uint32_t state = 777u;
  for (int i = 0; i < 400; ++i) {
    Game game{};
    start(game);
    while (!over(game)) {
      const uint16_t mask = openCells(game);
      for (int cell = 0; cell < kCells; ++cell) {
        const bool inMask = (mask & (1u << cell)) != 0;
        // The mask is the hit-test's own answer about which cells are targets,
        // so it has to be the rules' answer and not a second opinion.
        CHECK(inMask == canPlay(game, cell));
      }
      CHECK(play(game, chooseEasy(game, state)));
    }
    // A settled board offers nothing, even where cells are still empty.
    CHECK(openCells(game) == 0);
  }
}

void testTheTallyCountsSettledGamesOnly() {
  Tally tally;
  CHECK(played(tally) == 0);
  record(tally, Outcome::Running);
  // A running game is not a result. The activity hands this every board it
  // sees, so ignoring Running is what lets it do that safely.
  CHECK(played(tally) == 0);
  CHECK(tally.crossWins == 0 && tally.noughtWins == 0 && tally.draws == 0);

  record(tally, Outcome::CrossWins);
  record(tally, Outcome::CrossWins);
  record(tally, Outcome::NoughtWins);
  record(tally, Outcome::Draw);
  CHECK(tally.crossWins == 2);
  CHECK(tally.noughtWins == 1);
  CHECK(tally.draws == 1);
  CHECK(played(tally) == 4);
}

void testTheHeadlineNamesTheRightWinnerInBothModes() {
  CHECK(headline(Outcome::Draw, Mode::Device) == headline(Outcome::Draw, Mode::PassAndPlay));
  // Against the device the sentence is about you; between two people it names
  // the mark, because nothing on the device knows which chair won.
  const char* youWin = headline(Outcome::CrossWins, Mode::Device);
  const char* deviceWins = headline(Outcome::NoughtWins, Mode::Device);
  CHECK(youWin != deviceWins);
  CHECK(std::string(youWin) == "YOU WIN");
  CHECK(std::string(deviceWins) == "DEVICE WINS");
  CHECK(std::string(headline(Outcome::CrossWins, Mode::PassAndPlay)) == "X WINS");
  CHECK(std::string(headline(Outcome::NoughtWins, Mode::PassAndPlay)) == "O WINS");
  CHECK(std::string(headline(Outcome::Draw, Mode::Device)) == "A DRAW");
  // The player's own mark is what decides which way round the device sentence
  // reads, so this must follow kPlayerMark rather than spelling X.
  CHECK(std::string(headline(kPlayerMark == kCross ? Outcome::CrossWins : Outcome::NoughtWins, Mode::Device)) ==
        "YOU WIN");
}

void testEveryBrainOnlyEverPlaysALegalCell() {
  uint32_t state = 4242u;
  for (int i = 0; i < 600; ++i) {
    Game game{};
    start(game);
    while (!over(game)) {
      const Difficulty difficulty = (i % 2 == 0) ? Difficulty::Easy : Difficulty::Hard;
      const int cell = chooseMove(game, difficulty, state);
      CHECK(cell != kNoCell);
      CHECK(validCell(cell));
      CHECK(canPlay(game, cell));
      CHECK(play(game, cell));
    }
  }
  // A settled board has nothing to play, at either strength, and neither brain
  // may invent a cell for it.
  Game done{};
  const char* rows[kSide] = {"XOX", "XOO", "OXX"};
  paint(done, rows);
  settle(done);
  CHECK(chooseHard(done) == kNoCell);
  CHECK(chooseEasy(done, state) == kNoCell);
  CHECK(chooseMove(done, Difficulty::Hard, state) == kNoCell);
  CHECK(chooseMove(done, Difficulty::Easy, state) == kNoCell);
}

void testHardIsDeterministicAndPure() {
  uint32_t state = 1u;
  for (int i = 0; i < 200; ++i) {
    Game game{};
    start(game);
    while (!over(game)) {
      const Game before = game;
      const int first = chooseHard(game);
      // Same position, same answer, and the position is not touched by being
      // asked. The brain searches on copies, and a search that mutated its
      // argument would corrupt the live board it was handed.
      for (int again = 0; again < 3; ++again) CHECK(chooseHard(game) == first);
      for (int cell = 0; cell < kCells; ++cell) CHECK(game.cell[cell] == before.cell[cell]);
      CHECK(game.turn == before.turn);
      CHECK(game.outcome == before.outcome);
      CHECK(game.lastCell == before.lastCell);
      CHECK(play(game, first));
    }
    (void)chooseEasy(game, state);
  }
}

void testHardTakesAWinAndBlocksALoss() {
  // An immediate win is taken rather than merely played around.
  // X X .
  // O O .
  // . . .
  {
    Game game{};
    const char* rows[kSide] = {"XX.", "OO.", "..."};
    paint(game, rows);
    settle(game);
    CHECK(game.turn == kCross);
    // Cell 2 wins now; cell 5 would only block. A brain that prefers blocking
    // its own loss over finishing has its scores the wrong way round.
    CHECK(chooseHard(game) == 2);
  }
  // With no win available, the opponent's win is blocked.
  // X . .
  // O O .
  // . . X
  {
    Game game{};
    const char* rows[kSide] = {"X..", "OO.", "..X"};
    paint(game, rows);
    settle(game);
    CHECK(game.turn == kCross);
    CHECK(chooseHard(game) == 5);
  }
  // And it blocks as O too, so neither seat is special.
  // X X .
  // . O .
  // . . .
  {
    Game game{};
    const char* rows[kSide] = {"XX.", ".O.", "..."};
    paint(game, rows);
    settle(game);
    CHECK(game.turn == kNought);
    CHECK(chooseHard(game) == 2);
  }
}

// Play every legal opponent sequence against the hard brain. `brainMark` is the
// seat the brain holds; the other side branches over every free cell at every
// one of its turns.
void walkEveryOpponentLine(Game game, const uint8_t brainMark, int& games, int& brainLosses, int& brainWins,
                           int& draws) {
  while (!over(game) && game.turn == brainMark) {
    const int cell = chooseHard(game);
    if (cell == kNoCell) break;
    play(game, cell);
  }
  if (over(game)) {
    ++games;
    const bool brainLost = (game.outcome == Outcome::CrossWins && brainMark == kNought) ||
                           (game.outcome == Outcome::NoughtWins && brainMark == kCross);
    const bool brainWon = (game.outcome == Outcome::CrossWins && brainMark == kCross) ||
                          (game.outcome == Outcome::NoughtWins && brainMark == kNought);
    if (brainLost) ++brainLosses;
    if (brainWon) ++brainWins;
    if (game.outcome == Outcome::Draw) ++draws;
    return;
  }
  for (int cell = 0; cell < kCells; ++cell) {
    if (!canPlay(game, cell)) continue;
    Game next = game;
    play(next, cell);
    walkEveryOpponentLine(next, brainMark, games, brainLosses, brainWins, draws);
  }
}

void testHardNeverLosesFromEitherSeat() {
  // The whole claim, exhaustively. Not a sample: every sequence the other side
  // can play, from both seats.
  for (int pass = 0; pass < 2; ++pass) {
    const uint8_t brainMark = pass == 0 ? kCross : kNought;
    Game game{};
    start(game);
    int games = 0;
    int brainLosses = 0;
    int brainWins = 0;
    int draws = 0;
    walkEveryOpponentLine(game, brainMark, games, brainLosses, brainWins, draws);
    CHECK(brainLosses == 0);
    std::printf("  hard as %c: %d games, %d won, %d drawn, %d lost\n", brainMark == kCross ? 'X' : 'O', games,
                brainWins, draws, brainLosses);
    // And the search actually ran over a real tree. Without this the test would
    // pass just as well on a brain that was never asked for a move, and on a
    // walk that explored one line. The bound is taken from the real figure
    // rather than guessed: as X the brain's own moves are forced, so the tree is
    // the opponent's branching alone, pruned wherever the brain finishes early.
    CHECK(games > 40);
    CHECK(games == brainWins + draws + brainLosses);
    // It must also be able to WIN: an unbeatable brain that only ever drew would
    // satisfy "never loses" while refusing every mistake handed to it.
    CHECK(brainWins > 0);
    CHECK(draws > 0);
  }
}

void testHardAlwaysTakesAWinAvailableNow() {
  // What the depth term in negamax actually buys, asserted rather than
  // described. Without it every winning line scores alike, so a brain holding a
  // win can wander and finish two marks later than it needed to -- and it still
  // never loses, so `testHardNeverLosesFromEitherSeat` stays green. A mutation
  // that removed the term survived until this test existed.
  //
  // The property is exhaustive over every position random play reaches: whenever
  // the side to move can win with THIS mark, the brain plays a cell that does.
  uint32_t state = 31337u;
  int tested = 0;
  for (int i = 0; i < 2000; ++i) {
    Game game{};
    start(game);
    while (!over(game)) {
      bool winsNow[kCells] = {};
      bool any = false;
      for (int cell = 0; cell < kCells; ++cell) {
        if (!canPlay(game, cell)) continue;
        Game probe = game;
        play(probe, cell);
        const bool won = (probe.outcome == Outcome::CrossWins && game.turn == kCross) ||
                         (probe.outcome == Outcome::NoughtWins && game.turn == kNought);
        winsNow[cell] = won;
        if (won) any = true;
      }
      if (any) {
        const int chosen = chooseHard(game);
        CHECK(chosen != kNoCell);
        CHECK(chosen != kNoCell && winsNow[chosen]);
        ++tested;
      }
      CHECK(play(game, chooseEasy(game, state)));
    }
  }
  // The walk has to have found the situation often enough to mean something.
  CHECK(tested > 500);
}

void testHardNeverLosesToTheEasyBrain() {
  // The same promise through the door the device actually uses, with the easy
  // brain supplying the opponent. Cheap, and it exercises chooseMove rather
  // than chooseHard alone.
  uint32_t state = 99u;
  int hardWins = 0;
  int draws = 0;
  constexpr int kGames = 500;
  for (int i = 0; i < kGames; ++i) {
    const uint8_t hardMark = (i % 2 == 0) ? kCross : kNought;
    Game game{};
    start(game);
    while (!over(game)) {
      const Difficulty difficulty = game.turn == hardMark ? Difficulty::Hard : Difficulty::Easy;
      CHECK(play(game, chooseMove(game, difficulty, state)));
    }
    const bool hardLost = (game.outcome == Outcome::CrossWins && hardMark == kNought) ||
                          (game.outcome == Outcome::NoughtWins && hardMark == kCross);
    CHECK(!hardLost);
    if (game.outcome == Outcome::Draw)
      ++draws;
    else
      ++hardWins;
  }
  CHECK(hardWins + draws == kGames);
  // It should be beating a random mover most of the time, not scraping draws.
  CHECK(hardWins > kGames * 70 / 100);
}

void testEasyIsReplayableFromItsSeedAndSpreadsOverTheBoard() {
  // Same seed, same game. This is what makes a "random" opponent usable in a
  // screenshot recipe or a regression test.
  const auto playOut = [](uint32_t seed, int* moves) {
    Game game{};
    start(game);
    int count = 0;
    while (!over(game)) {
      const int cell = chooseEasy(game, seed);
      moves[count++] = cell;
      play(game, cell);
    }
    return count;
  };
  int first[kCells] = {};
  int second[kCells] = {};
  const int a = playOut(20260101u, first);
  const int b = playOut(20260101u, second);
  CHECK(a == b);
  for (int i = 0; i < a; ++i) CHECK(first[i] == second[i]);

  // A different seed gives a different game. Not guaranteed for any single
  // pair, so this asks over many seeds that the openings are not all the same
  // cell -- which is what a broken generator looks like.
  int openings[kCells] = {};
  for (uint32_t seed = 1; seed <= 400; ++seed) {
    Game game{};
    start(game);
    uint32_t state = seed;
    ++openings[chooseEasy(game, state)];
  }
  for (int cell = 0; cell < kCells; ++cell) {
    // Nine cells, 400 draws: ~44 each. A generator stuck on one cell, or one
    // that never reaches a cell, fails here.
    CHECK(openings[cell] > 10);
  }

  // The zero state is xorshift's fixed point, and a caller may well seed from
  // something that is zero on a cold boot. It must still produce a sequence
  // rather than the same cell forever.
  uint32_t zero = 0;
  int distinct = 0;
  int seen[kCells] = {};
  for (int i = 0; i < 200; ++i) {
    Game game{};
    start(game);
    const int cell = chooseEasy(game, zero);
    if (seen[cell]++ == 0) ++distinct;
  }
  CHECK(distinct > 1);
}

void testEasyAdvancesItsStateOnlyWhenItChose() {
  Game game{};
  start(game);
  uint32_t state = 5u;
  const uint32_t before = state;
  CHECK(chooseEasy(game, state) != kNoCell);
  CHECK(state != before);

  // A settled board makes no choice, so it must burn no randomness: otherwise
  // two runs that differ only in how often the finished board was polled would
  // diverge, and the replay promise above would be false.
  Game done{};
  const char* rows[kSide] = {"XOX", "XOO", "OXX"};
  paint(done, rows);
  settle(done);
  const uint32_t held = state;
  CHECK(chooseEasy(done, state) == kNoCell);
  CHECK(state == held);
}

}  // namespace

int main() {
  testTheOpeningBoardIsEmptyAndCrossOpens();
  testAMarkLandsWhereItWasPlayedAndNowhereElse();
  testAnOccupiedCellIsRefusedAndChangesNothing();
  testThreeInALineWinsOnEveryLine();
  testTheLineReportedIsTheLineThatWon();
  testAFailedLineSearchWritesNothing();
  testAFullBoardWithNoLineIsADraw();
  testAWinOnTheLastMarkIsAWinNotADraw();
  testEveryRandomGameEndsAndStaysPlausible();
  testPlausibleRejectsWhatPlayCannotProduce();
  testBackIsTotalAndAlwaysReachesTheTop();
  testTheScreenAndTheTurnAreDerivedNotStored();
  testOpenCellsAgreeWithWhatTheBoardAccepts();
  testTheTallyCountsSettledGamesOnly();
  testTheHeadlineNamesTheRightWinnerInBothModes();
  testEveryBrainOnlyEverPlaysALegalCell();
  testHardIsDeterministicAndPure();
  testHardTakesAWinAndBlocksALoss();
  testHardNeverLosesFromEitherSeat();
  testHardAlwaysTakesAWinAvailableNow();
  testHardNeverLosesToTheEasyBrain();
  testEasyIsReplayableFromItsSeedAndSpreadsOverTheBoard();
  testEasyAdvancesItsStateOnlyWhenItChose();

  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
