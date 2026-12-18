// FORK CHANGE (CrossRetro): Mancala's device layer. See MancalaActivity.h.

#include "MancalaActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "MancalaBrain.h"

namespace m = mancala;

namespace {
constexpr char kSavePath[] = "/.crosspoint/mancala.sav";
// Long enough to see the last move land before the device's lands on top.
constexpr unsigned long kDeviceDelayMs = 900;
}  // namespace

std::unique_ptr<Activity> MancalaActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<MancalaActivity>(renderer, mappedInput);
}

void MancalaActivity::load() {
  state = m::State{};
  m::start(state.game);
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[m::kSaveBytes];
  if (!Storage.openFileForRead("MANCALA", kSavePath, file) ||
      file.read(bytes, m::kSaveBytes) != static_cast<int>(m::kSaveBytes) || !m::decode(bytes, state)) {
    LOG_ERR("MANCALA", "Save unreadable; starting fresh");
    state = m::State{};
    m::start(state.game);
  }
}

void MancalaActivity::save() {
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[m::kSaveBytes];
  m::encode(state, bytes);
  HalFile file;
  saveFailed =
      !Storage.openFileForWrite("MANCALA", kSavePath, file) || file.write(bytes, m::kSaveBytes) != m::kSaveBytes;
  if (saveFailed) LOG_ERR("MANCALA", "Could not write %s", kSavePath);
}

void MancalaActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  dice = esp_random();
  load();
  view = mancalaui::View::Menu;
  requestUpdate();
}

void MancalaActivity::prepareForSleep() { save(); }

void MancalaActivity::onExit() {
  save();
  Activity::onExit();
}

uint8_t MancalaActivity::viewer() const {
  // Two players: the board turns to whoever moves, so their pits are nearest
  // them. Against the device: the player's side is nearest.
  return state.twoPlayers ? state.game.turn : state.human;
}

bool MancalaActivity::awaitingTap() const {
  return view == mancalaui::View::Board && !m::over(state.game) && (state.twoPlayers || state.game.turn == state.human);
}

void MancalaActivity::goTo(const mancalaui::View next) {
  view = next;
  requestUpdate();
}

void MancalaActivity::goBack() {
  if (view == mancalaui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  goTo(mancalaui::View::Menu);
}

void MancalaActivity::newGame(const bool twoPlayers) {
  {
    RenderLock lock;
    m::start(state.game);
    state.twoPlayers = twoPlayers;
    state.human = twoPlayers ? 0 : state.nextHuman;
  }
  save();
  turnStartedAt = millis();
  goTo(mancalaui::View::Board);
}

void MancalaActivity::playPit(const int pit) {
  bool played = false;
  {
    RenderLock lock;
    played = m::play(state.game, pit);
  }
  if (!played) return;
  if (m::over(state.game)) {
    save();
    goTo(mancalaui::View::Result);
    return;
  }
  turnStartedAt = millis();
  requestUpdate();
}

void MancalaActivity::takeDeviceTurn() {
  // A copy: the search reads its own position while the render task may be
  // drawing state.game.
  const m::Game position = state.game;
  const m::Choice choice = m::chooseMove(position, state.level, dice);
  LOG_DBG("MANCALA", "device: pit %d, depth %d, %u nodes", choice.pit, choice.depth,
          static_cast<unsigned>(choice.nodes));
  if (choice.found) playPit(choice.pit);
}

void MancalaActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }

  if (view == mancalaui::View::Board && !m::over(state.game) && !state.twoPlayers && state.game.turn != state.human &&
      interactionsReady && millis() - turnStartedAt >= kDeviceDelayMs) {
    takeDeviceTurn();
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
    case mancalaui::ActionBack:
      goBack();
      return;
    case mancalaui::ActionPit:
      if (awaitingTap()) playPit(event.value);
      return;
    case mancalaui::ActionMenuRow:
      switch (static_cast<mancalaui::MenuRow>(event.value)) {
        case mancalaui::MenuRow::Play:
          if (m::inProgress(state)) {
            turnStartedAt = millis();
            goTo(mancalaui::View::Board);
          } else {
            newGame(false);
          }
          return;
        case mancalaui::MenuRow::NewGame:
          newGame(false);
          return;
        case mancalaui::MenuRow::TwoPlayers:
          newGame(true);
          return;
        case mancalaui::MenuRow::First:
          state.nextHuman = m::other(state.nextHuman);
          save();
          requestUpdate();
          return;
        case mancalaui::MenuRow::Level:
          state.level = static_cast<m::Level>((static_cast<int>(state.level) + 1) % 3);
          save();
          requestUpdate();
          return;
        case mancalaui::MenuRow::HowTo:
          howToPage = 0;
          goTo(mancalaui::View::HowTo);
          return;
        case mancalaui::MenuRow::Count:
          return;
      }
      return;
    case mancalaui::ActionHowToNext:
      if (howToPage + 1 < mancalaui::kHowToPages) {
        ++howToPage;
        requestUpdate();
      } else {
        goTo(mancalaui::View::Menu);
      }
      return;
    case mancalaui::ActionAgain:
      newGame(state.twoPlayers);
      return;
    case mancalaui::ActionDone:
      goTo(mancalaui::View::Menu);
      return;
    default:
      return;
  }
}

void MancalaActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  mancalaui::Model model;
  model.state = &state;
  model.view = view;
  model.howToPage = howToPage;
  model.viewer = viewer();
  model.awaitingTap = awaitingTap();
  model.saveFailed = saveFailed;
  mancalaui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Mancala");
  renderer.displayBuffer();
}
