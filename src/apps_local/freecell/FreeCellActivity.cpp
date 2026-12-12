#include "FreeCellActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace {
constexpr char kSavePath[] = "/.crosspoint/freecell.sav";
}  // namespace

std::unique_ptr<Activity> FreeCellActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<FreeCellActivity>(renderer, mappedInput);
}

void FreeCellActivity::load() {
  board = freecell::Board{};
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  // The save carries the undo history, too big for this task's stack.
  auto bytes = makeUniqueNoThrow<uint8_t[]>(freecell::kSaveBytes);
  if (!bytes) return;
  if (!Storage.openFileForRead("FREECELL", kSavePath, file) ||
      file.read(bytes.get(), freecell::kSaveBytes) != static_cast<int>(freecell::kSaveBytes) ||
      !freecell::decode(bytes.get(), board)) {
    LOG_ERR("FREECELL", "Save unreadable; starting fresh");
    board = freecell::Board{};
  }
}

void FreeCellActivity::save() {
  if (board.deal == 0) return;
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  auto bytes = makeUniqueNoThrow<uint8_t[]>(freecell::kSaveBytes);
  if (!bytes) {
    saveFailed = true;
    return;
  }
  freecell::encode(board, bytes.get());
  HalFile file;
  saveFailed = !Storage.openFileForWrite("FREECELL", kSavePath, file) ||
               file.write(bytes.get(), freecell::kSaveBytes) != freecell::kSaveBytes;
  if (saveFailed) LOG_ERR("FREECELL", "Could not write %s", kSavePath);
}

void FreeCellActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  load();
  view = freecellui::View::Menu;
  requestUpdate();
}

void FreeCellActivity::prepareForSleep() { save(); }

void FreeCellActivity::onExit() {
  save();
  Activity::onExit();
}

void FreeCellActivity::clearPick() {
  pickedPlace = -1;
  pickedCount = 0;
}

void FreeCellActivity::goTo(const freecellui::View next) {
  view = next;
  message = nullptr;
  clearPick();
  requestUpdate();
}

void FreeCellActivity::goBack() {
  if (view == freecellui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  save();
  goTo(freecellui::View::Menu);
}

void FreeCellActivity::newDeal() {
  freecell::deal(board, 1 + esp_random() % freecell::kMaxDeal);
  save();
  goTo(freecellui::View::Board);
}

void FreeCellActivity::afterMove() {
  clearPick();
  save();
  if (freecell::won(board)) {
    goTo(freecellui::View::Result);
    return;
  }
  message = freecell::anyMove(board) ? nullptr : "NO MOVES LEFT. UNDO, OR TRY A NEW DEAL";
  requestUpdate();
}

void FreeCellActivity::tapBoard(const int x, const int y) {
  namespace fc = freecell;
  const freecellui::Hit hit = freecellui::placeAt(freecellui::geometry(lastDevice), board, x, y);
  if (hit.place < 0) return;
  message = nullptr;

  if (pickedPlace >= 0) {
    // The picked cards themselves: send them to the best place there is.
    if (hit.place == pickedPlace &&
        (hit.place >= fc::kFirstCell || hit.index < 0 || hit.index >= board.heights[hit.place] - pickedCount)) {
      const int to = fc::bestTarget(board, pickedPlace, pickedCount);
      if (to >= 0 && fc::move(board, pickedPlace, to, pickedCount)) {
        afterMove();
        return;
      }
      message = "NOWHERE FOR THAT TO GO";
      clearPick();
      requestUpdate();
      return;
    }
    // Anywhere else: put them there. A long run into an empty column takes
    // as much of the run as may move.
    int count = pickedCount;
    if (hit.place < fc::kCascades && board.heights[hit.place] == 0) {
      const int most = fc::maxCarry(board, hit.place);
      if (count > most) count = most;
    }
    if (fc::move(board, pickedPlace, hit.place, count)) {
      afterMove();
      return;
    }
    if (hit.place >= fc::kFirstFoundation || fc::topOf(board, hit.place) == cards::kNoCard) {
      message = "THAT CANNOT GO THERE";
      clearPick();
      requestUpdate();
      return;
    }
    // Not a move: pick what was tapped instead, below.
  }

  if (hit.place >= fc::kFirstFoundation || fc::topOf(board, hit.place) == cards::kNoCard) {
    clearPick();
    requestUpdate();
    return;
  }
  int count = 1;
  if (hit.place < fc::kCascades && hit.index >= 0) {
    count = board.heights[hit.place] - hit.index;
    if (count > fc::runLength(board, hit.place)) {
      message = "ONLY A RUN CAN MOVE TOGETHER";
      clearPick();
      requestUpdate();
      return;
    }
  }
  pickedPlace = hit.place;
  pickedCount = count;
  requestUpdate();
}

void FreeCellActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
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
    case freecellui::ActionBack:
      goBack();
      return;
    case freecellui::ActionBoard:
      tapBoard(tapX, tapY);
      return;
    case freecellui::ActionUndo:
      clearPick();
      message = freecell::undo(board) ? nullptr : "NOTHING TO UNDO";
      save();
      requestUpdate();
      return;
    case freecellui::ActionMenuRow:
      switch (static_cast<freecellui::MenuRow>(event.value)) {
        case freecellui::MenuRow::Play:
          if (freecell::inProgress(board)) {
            goTo(freecellui::View::Board);
          } else {
            newDeal();
          }
          return;
        case freecellui::MenuRow::NewDeal:
          newDeal();
          return;
        case freecellui::MenuRow::HowTo:
          goTo(freecellui::View::HowTo);
          return;
        case freecellui::MenuRow::Count:
          return;
      }
      return;
    case freecellui::ActionNewDeal:
      newDeal();
      return;
    case freecellui::ActionDone:
      goTo(freecellui::View::Menu);
      return;
    default:
      return;
  }
}

void FreeCellActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  freecellui::Model model;
  model.board = &board;
  model.view = view;
  model.selectedPlace = pickedPlace;
  model.selectedCount = pickedCount;
  model.message = message;
  model.saveFailed = saveFailed;
  freecellui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "FreeCell");
  renderer.displayBuffer();
}
