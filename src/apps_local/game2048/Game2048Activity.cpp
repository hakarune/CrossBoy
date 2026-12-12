#include "Game2048Activity.h"

#include <Arduino.h>
#include <Memory.h>

#include <algorithm>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"

namespace g = game2048;

namespace {
// A move is cheap to lose and a card write is not cheap to make, so the board
// is written at most this often while playing, and always on the way out, on
// sleep and at the end of a game.
constexpr unsigned long kSaveEveryMs = 30000;
}  // namespace

std::unique_ptr<Activity> Game2048Activity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<Game2048Activity>(renderer, mappedInput);
}

void Game2048Activity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  saveFailed = !repository.load(state, best);
  if (g::highest(state) == 0) {
    g::start(state, toybox::seed());
    dirty = true;
  }
  winShown = g::highest(state) >= g::kWinExponent;
  lastSave = millis();
  view = g2048ui::View::Menu;
  requestUpdate();
}

void Game2048Activity::save() {
  if (!dirty) return;
  saveFailed = !repository.save(state, best);
  if (!saveFailed) dirty = false;
  lastSave = millis();
}

void Game2048Activity::prepareForSleep() { save(); }

void Game2048Activity::onExit() {
  save();
  Activity::onExit();
}

void Game2048Activity::goTo(const g2048ui::View next) {
  view = next;
  requestUpdate();
}

// One door out of every screen. An app never names where Back goes at the top
// level: the shelf puts it back in whichever folder opened it.
void Game2048Activity::goBack() {
  save();
  if (view == g2048ui::View::Menu) {
    shelf::leave(renderer, mappedInput);
    return;
  }
  goTo(g2048ui::View::Menu);
}

void Game2048Activity::newGame() {
  g::start(state, toybox::seed());
  winShown = false;
  result = g::Result::None;
  dirty = true;
  save();
  goTo(g2048ui::View::Board);
}

void Game2048Activity::move(const g::Direction direction) {
  if (view != g2048ui::View::Board) return;
  // A slide that changes nothing is not a move: no tile spawns and nothing
  // repaints, which is what the original does too.
  if (!g::move(state, direction)) return;
  best = std::max(best, state.score);
  dirty = true;
  result = g::afterMove(state, winShown);
  if (result != g::Result::None) {
    save();
    goTo(g2048ui::View::Result);
    return;
  }
  requestUpdate();
}

void Game2048Activity::loop() {
  namespace fui = freeink::ui;

  // The Back key, the left-edge back swipe and the header's own back target
  // all arrive here as Button::Back.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }

  if (dirty && millis() - lastSave >= kSaveEveryMs) {
    save();
    if (saveFailed) requestUpdate();
  }

  // A swipe that starts on the board moves the tiles. Anywhere else it is
  // left alone, so the shelf's edge gestures keep their meaning.
  // backgesture-ok: sideways swipes are tile moves on the board, read after Back
  if (view == g2048ui::View::Board && interactionsReady) {
    int startX = 0;
    int startY = 0;
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe(&startX, &startY);
    if (swipe != MappedInputManager::SwipeDir::None) {
      const fui::Rect board = g2048ui::boardRect(lastDevice);
      if (startX >= board.x && startX < board.right() && startY >= board.y && startY < board.bottom()) {
        switch (swipe) {
          case MappedInputManager::SwipeDir::Up:
            move(g::Direction::Up);
            return;
          case MappedInputManager::SwipeDir::Down:
            move(g::Direction::Down);
            return;
          case MappedInputManager::SwipeDir::Left:
            move(g::Direction::Left);
            return;
          case MappedInputManager::SwipeDir::Right:
            move(g::Direction::Right);
            return;
          case MappedInputManager::SwipeDir::None:
            break;
        }
      }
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
    case g2048ui::ActionBack:
      goBack();
      return;
    case g2048ui::ActionMenuRow:
      switch (static_cast<g2048ui::MenuRow>(event.value)) {
        case g2048ui::MenuRow::Continue:
          if (g::canMove(state)) {
            goTo(g2048ui::View::Board);
          } else {
            // A finished board has nothing to continue: show how it ended.
            result = g::Result::Lost;
            goTo(g2048ui::View::Result);
          }
          return;
        case g2048ui::MenuRow::NewGame:
          // Only ask when there is something to lose.
          if (state.moves > 0 && g::canMove(state)) {
            goTo(g2048ui::View::Confirm);
          } else {
            newGame();
          }
          return;
        case g2048ui::MenuRow::HowTo:
          goTo(g2048ui::View::HowTo);
          return;
        case g2048ui::MenuRow::Count:
          return;
      }
      return;
    case g2048ui::ActionMove:
      if (event.value >= 0 && event.value <= 3) move(static_cast<g::Direction>(event.value));
      return;
    case g2048ui::ActionNewGame:
    case g2048ui::ActionConfirmNew:
      newGame();
      return;
    case g2048ui::ActionKeepPlaying:
      result = g::Result::None;
      goTo(g2048ui::View::Board);
      return;
    case g2048ui::ActionMenu:
      goTo(g2048ui::View::Menu);
      return;
    default:
      return;
  }
}

void Game2048Activity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  g2048ui::Model model;
  model.state = &state;
  model.best = best;
  model.view = view;
  model.result = result;
  model.saveFailed = saveFailed;
  g2048ui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "2048");
  renderer.displayBuffer();
}
