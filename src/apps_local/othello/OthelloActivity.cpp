#include "OthelloActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace o = othello;

namespace {
constexpr char kSavePath[] = "/.crosspoint/othello.sav";
// Long enough for the player's disc and its flips to be on the panel before
// the reply changes the board again.
constexpr unsigned long kDeviceDelayMs = 700;
}  // namespace

std::unique_ptr<Activity> OthelloActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<OthelloActivity>(renderer, mappedInput);
}

void OthelloActivity::load() {
  o::start(state.game);
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[o::kSaveBytes];
  if (!Storage.openFileForRead("OTHELLO", kSavePath, file) ||
      file.read(bytes, o::kSaveBytes) != static_cast<int>(o::kSaveBytes) || !o::decode(bytes, state)) {
    LOG_ERR("OTHELLO", "Save unreadable; starting fresh");
    o::start(state.game);
  }
}

void OthelloActivity::save() {
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[o::kSaveBytes];
  o::encode(state, bytes);
  HalFile file;
  saveFailed =
      !Storage.openFileForWrite("OTHELLO", kSavePath, file) || file.write(bytes, o::kSaveBytes) != o::kSaveBytes;
  if (saveFailed) LOG_ERR("OTHELLO", "Could not write %s", kSavePath);
}

void OthelloActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  load();
  view = othelloui::View::Menu;
  requestUpdate();
}

void OthelloActivity::prepareForSleep() { save(); }

void OthelloActivity::onExit() {
  save();
  Activity::onExit();
}

bool OthelloActivity::awaitingTap() const {
  return view == othelloui::View::Board && !state.game.over && (state.twoPlayers || state.game.turn == state.human);
}

void OthelloActivity::goTo(const othelloui::View next) {
  view = next;
  requestUpdate();
}

void OthelloActivity::goBack() {
  if (view == othelloui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  goTo(othelloui::View::Menu);
}

void OthelloActivity::newGame() {
  o::start(state.game);
  state.twoPlayers = false;
  state.human = state.nextHuman;
  turnStartedAt = millis();
  goTo(othelloui::View::Board);
}

void OthelloActivity::afterMove() {
  if (state.game.over) {
    save();
    goTo(othelloui::View::Result);
    return;
  }
  turnStartedAt = millis();
  requestUpdate();
}

void OthelloActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }

  // The device's move: one per pass, after a beat, so the panel never freezes
  // on a half-drawn turn.
  if (view == othelloui::View::Board && !state.game.over && !state.twoPlayers && state.game.turn != state.human &&
      interactionsReady && millis() - turnStartedAt >= kDeviceDelayMs) {
    const int square = o::chooseMove(state.game, state.level);
    if (square != o::kNoSquare && o::play(state.game, square)) {
      afterMove();
    }
    return;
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
    case othelloui::ActionBack:
      goBack();
      return;
    case othelloui::ActionBoard: {
      if (!awaitingTap()) return;
      // play() is the gate: an illegal square takes nothing and repaints
      // nothing, the dots having already said where the moves are.
      const int square = othelloui::squareAt(lastDevice, tapX, tapY);
      if (square == o::kNoSquare || !o::play(state.game, square)) return;
      afterMove();
      return;
    }
    case othelloui::ActionMenuRow:
      switch (static_cast<othelloui::MenuRow>(event.value)) {
        case othelloui::MenuRow::Play:
          if (o::inProgress(state)) {
            turnStartedAt = millis();
            goTo(othelloui::View::Board);
          } else {
            newGame();
          }
          return;
        case othelloui::MenuRow::NewGame:
          newGame();
          return;
        case othelloui::MenuRow::TwoPlayers:
          newGame();
          state.twoPlayers = true;
          requestUpdate();
          return;
        case othelloui::MenuRow::Colour:
          state.nextHuman = o::other(state.nextHuman);
          requestUpdate();
          return;
        case othelloui::MenuRow::Level:
          state.level = static_cast<o::Level>((static_cast<int>(state.level) + 1) % 3);
          save();
          requestUpdate();
          return;
        case othelloui::MenuRow::HowTo:
          goTo(othelloui::View::HowTo);
          return;
        case othelloui::MenuRow::Count:
          return;
      }
      return;
    case othelloui::ActionAgain: {
      const bool two = state.twoPlayers;
      newGame();
      state.twoPlayers = two;
      requestUpdate();
      return;
    }
    case othelloui::ActionDone:
      goTo(othelloui::View::Menu);
      return;
    default:
      return;
  }
}

void OthelloActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  othelloui::Model model;
  model.state = &state;
  model.view = view;
  model.awaitingTap = awaitingTap();
  model.saveFailed = saveFailed;
  othelloui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Othello");
  renderer.displayBuffer();
}
