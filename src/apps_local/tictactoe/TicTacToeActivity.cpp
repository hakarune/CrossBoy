#include "TicTacToeActivity.h"

#include <Memory.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"
#include "TicTacToeScreens.h"

namespace ttt = tictactoe;

std::unique_ptr<Activity> TicTacToeActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<TicTacToeActivity>(renderer, mappedInput);
}

void TicTacToeActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  screen = ttt::Screen::Menu;
  menuSelected = -1;
  randomState = toybox::seed();
  requestUpdate();
}

ttt::Tally& TicTacToeActivity::tallyFor(const ttt::Mode which) {
  return which == ttt::Mode::PassAndPlay ? passTally : deviceTally;
}

void TicTacToeActivity::goTo(const ttt::Screen next) {
  screen = next;
  requestUpdate();
}

void TicTacToeActivity::beginGame(const ttt::Mode next) {
  ttt::start(game);
  mode = next;
  lastMode = next;
  resultRecorded = false;
  goTo(ttt::Screen::Board);
}

void TicTacToeActivity::recordResult() {
  if (resultRecorded) return;
  resultRecorded = true;

  ttt::record(tallyFor(mode), game.outcome);

  // The board as it was played, plus the three that ended it, for the menu's
  // ornament. Taken from the rules' own search, so the cells recorded ARE the
  // winning cells rather than a second opinion about where they were.
  for (int i = 0; i < ttt::kCells; ++i) lastCells[i] = game.cell[i];
  for (int i = 0; i < ttt::kLine; ++i) lastLine[i] = -1;
  if (game.outcome == ttt::Outcome::CrossWins)
    ttt::winningLine(game, ttt::kCross, lastLine);
  else if (game.outcome == ttt::Outcome::NoughtWins)
    ttt::winningLine(game, ttt::kNought, lastLine);
  lastMode = mode;
  hasHistory = true;
}

void TicTacToeActivity::takeDeviceTurn() {
  // One mark per pass, not a loop to the end. The repaint showing the player's
  // move lands before the search starts, so the panel never freezes mid-think:
  // the capsule reads THINKING on a screen that already shows the move it is
  // thinking about.
  if (ttt::over(game) || mode != ttt::Mode::Device || game.turn == ttt::kPlayerMark) return;
  const int cell = ttt::chooseMove(game, difficulty, randomState);
  if (cell == ttt::kNoCell) return;
  ttt::play(game, cell);
  requestUpdate();
}

void TicTacToeActivity::loop() {
  namespace fui = freeink::ui;

  // An app never names where Back goes; the shelf puts it back in whichever
  // folder opened it. See docs/shelf.md. The global back-swipe gesture arrives
  // as Button::Back too, and on the X4 Pro it is the only way out.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (ttt::leavesApp(screen)) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    goTo(ttt::back(screen));
    return;
  }

  // HOW TO PLAY pages on the two side keys. They are the device's only physical
  // buttons and the case labels them previous and next page. NEXT stays
  // tappable: a button is never the only route.
  if (screen == ttt::Screen::HowTo) {
    const bool forward = mappedInput.wasReleased(MappedInputManager::Button::Down);
    const bool backward = mappedInput.wasReleased(MappedInputManager::Button::Up);
    if (forward || backward) {
      const int pages = tttui::howToPages();
      howToPage = (howToPage + (forward ? 1 : pages - 1)) % pages;
      requestUpdate();
      return;
    }
  }

  if (screen == ttt::Screen::Board) {
    if (ttt::over(game)) {
      recordResult();
      goTo(ttt::Screen::Result);
      return;
    }
    if (!ttt::awaitingTap(game, mode)) {
      takeDeviceTurn();
      return;
    }
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case tttui::ActionCell: {
      // The board's cells are registered by the screen builder from the rects
      // that drew them, and only while this screen is waiting for a tap, so
      // reaching here already means the tap was on a free cell on a live board.
      // play() is still the gate: it is the rules' answer, and routing a tap
      // straight at it is what keeps the two from disagreeing.
      if (!ttt::play(game, event.value)) return;
      requestUpdate();
      return;
    }

    case tttui::ActionMenuRow:
      switch (static_cast<tttui::MenuRow>(event.value)) {
        case tttui::MenuRow::Play:
          beginGame(ttt::Mode::Device);
          return;
        case tttui::MenuRow::Difficulty:
          difficulty = difficulty == ttt::Difficulty::Hard ? ttt::Difficulty::Easy : ttt::Difficulty::Hard;
          menuSelected = static_cast<int>(tttui::MenuRow::Difficulty);
          requestUpdate();
          return;
        case tttui::MenuRow::TwoPlayers:
          beginGame(ttt::Mode::PassAndPlay);
          return;
        case tttui::MenuRow::HowTo:
          howToPage = 0;
          goTo(ttt::Screen::HowTo);
          return;
        case tttui::MenuRow::Count:
          return;
      }
      return;

    case tttui::ActionHowToNext:
      if (howToPage + 1 < tttui::howToPages()) {
        ++howToPage;
        requestUpdate();
        return;
      }
      goTo(ttt::Screen::Menu);
      return;

    case tttui::ActionAgain:
      // The same mode again, not whatever the menu last had selected: PLAY
      // AGAIN after a pass-and-play game means another pass-and-play game.
      beginGame(mode);
      return;

    case tttui::ActionDone:
      goTo(ttt::Screen::Menu);
      return;

    default:
      return;
  }
}

void TicTacToeActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  switch (screen) {
    case ttt::Screen::Menu: {
      tttui::MenuModel model;
      model.selected = menuSelected;
      // The record belongs to the mode last played, so the front door reports
      // the game you were actually playing rather than always the same half of
      // the app.
      model.mode = lastMode;
      model.difficulty = difficulty;
      model.tally = tallyFor(lastMode);
      model.hasHistory = hasHistory;
      model.lastCells = lastCells;
      model.lastLine = lastLine;
      tttui::buildMenu(surface, model);
      break;
    }
    case ttt::Screen::HowTo: {
      tttui::HowToModel model;
      model.page = howToPage;
      tttui::buildHowTo(surface, model);
      break;
    }
    case ttt::Screen::Board: {
      tttui::BoardModel model;
      model.game = game;
      model.open = ttt::openCells(game);
      model.mode = mode;
      model.difficulty = difficulty;
      model.awaitingTap = ttt::awaitingTap(game, mode);
      model.tally = tallyFor(mode);
      tttui::buildBoard(surface, model);
      break;
    }
    case ttt::Screen::Result: {
      tttui::ResultModel model;
      model.game = game;
      model.outcome = game.outcome;
      model.mode = mode;
      if (game.outcome == ttt::Outcome::CrossWins)
        ttt::winningLine(game, ttt::kCross, model.line);
      else if (game.outcome == ttt::Outcome::NoughtWins)
        ttt::winningLine(game, ttt::kNought, model.line);
      model.tally = tallyFor(mode);
      tttui::buildResult(surface, model);
      break;
    }
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "TicTacToe");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
