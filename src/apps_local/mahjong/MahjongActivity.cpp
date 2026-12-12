#include "MahjongActivity.h"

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
constexpr char kSavePath[] = "/.crosspoint/mahjong.sav";
}  // namespace

std::unique_ptr<Activity> MahjongActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<MahjongActivity>(renderer, mappedInput);
}

void MahjongActivity::load() {
  game = mj4::Game{};
  if (!Storage.exists(kSavePath)) return;
  HalFile file;
  uint8_t bytes[mj4::kSaveBytes];
  if (!Storage.openFileForRead("MAHJONG", kSavePath, file) ||
      file.read(bytes, mj4::kSaveBytes) != static_cast<int>(mj4::kSaveBytes) || !mj4::decode(bytes, game)) {
    LOG_ERR("MAHJONG", "Save unreadable; starting fresh");
    game = mj4::Game{};
  }
}

void MahjongActivity::save() {
  if (!game.started) return;
  if (!Storage.ensureDirectoryExists("/.crosspoint")) {
    saveFailed = true;
    return;
  }
  uint8_t bytes[mj4::kSaveBytes];
  mj4::encode(game, bytes);
  HalFile file;
  saveFailed = !Storage.openFileForWrite("MAHJONG", kSavePath, file) ||
               file.write(bytes, mj4::kSaveBytes) != mj4::kSaveBytes;
  if (saveFailed) LOG_ERR("MAHJONG", "Could not write %s", kSavePath);
}

void MahjongActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  load();
  view = mj4ui::View::Menu;
  requestUpdate();
}

void MahjongActivity::prepareForSleep() { save(); }

void MahjongActivity::onExit() {
  save();
  Activity::onExit();
}

void MahjongActivity::goTo(const mj4ui::View next) {
  view = next;
  selected = -1;
  if (next == mj4ui::View::Table) playDevice();
  requestUpdate();
}

void MahjongActivity::goBack() {
  if (view == mj4ui::View::Menu) {
    save();
    shelf::leave(renderer, mappedInput);
    return;
  }
  save();
  goTo(mj4ui::View::Menu);
}

void MahjongActivity::newMatch() {
  mj4::newMatch(game, esp_random());
  save();
  goTo(mj4ui::View::Table);
}

void MahjongActivity::playDevice() {
  // A hand is at most a few hundred steps; the cap is only a guard.
  for (int i = 0; i < 1000 && mj4::step(game); ++i) {
  }
  selected = -1;
  save();
}

void MahjongActivity::tapHand(const int x, const int y) {
  uint8_t tiles[18];
  bool drawnLast = false;
  const int count = mj4ui::handTiles(game, tiles, drawnLast);
  const int slot = mj4ui::slotAt(mj4ui::tableGeometry(lastDevice), count, drawnLast, x, y);
  if (slot < 0) return;
  if (game.phase == mj4::Phase::Act && game.turn == 0 && slot == selected) {
    // A second tap on the picked tile discards it.
    if (mj4::playerDiscard(game, tiles[slot])) playDevice();
    requestUpdate();
    return;
  }
  selected = slot == selected ? -1 : slot;
  requestUpdate();
}

void MahjongActivity::claimChow() {
  const mj4::Options o = mj4::claimOptions(game);
  if (o.chowCount == 0) return;
  uint8_t base = o.chows[0];
  if (o.chowCount > 1 && selected >= 0) {
    // The picked tile chooses between chows: the first that uses it.
    uint8_t tiles[18];
    bool drawnLast = false;
    mj4ui::handTiles(game, tiles, drawnLast);
    const int kind = tiles[selected];
    for (int n = 0; n < o.chowCount; ++n) {
      if (kind >= o.chows[n] && kind < o.chows[n] + 3) {
        base = o.chows[n];
        break;
      }
    }
  }
  if (mj4::playerClaim(game, mj4::Claim::Chow, base)) playDevice();
}

void MahjongActivity::loop() {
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
    case mj4ui::ActionBack:
      goBack();
      return;
    case mj4ui::ActionHand:
      tapHand(tapX, tapY);
      return;
    case mj4ui::ActionDiscard: {
      uint8_t tiles[18];
      bool drawnLast = false;
      const int count = mj4ui::handTiles(game, tiles, drawnLast);
      if (selected >= 0 && selected < count && mj4::playerDiscard(game, tiles[selected])) playDevice();
      requestUpdate();
      return;
    }
    case mj4ui::ActionWin:
      if (game.phase == mj4::Phase::PlayerClaim) {
        mj4::playerClaim(game, mj4::Claim::Win);
      } else {
        mj4::playerSelfDraw(game);
      }
      save();
      selected = -1;
      requestUpdate();
      return;
    case mj4ui::ActionKong:
      if (game.phase == mj4::Phase::PlayerClaim) {
        if (mj4::playerClaim(game, mj4::Claim::Kong)) playDevice();
      } else if (mj4::playerKong(game, static_cast<uint8_t>(event.value))) {
        playDevice();
      }
      requestUpdate();
      return;
    case mj4ui::ActionPung:
      if (mj4::playerClaim(game, mj4::Claim::Pung)) playDevice();
      requestUpdate();
      return;
    case mj4ui::ActionChow:
      claimChow();
      requestUpdate();
      return;
    case mj4ui::ActionPass:
      if (mj4::playerClaim(game, mj4::Claim::Pass)) playDevice();
      requestUpdate();
      return;
    case mj4ui::ActionNextHand:
      mj4::startHand(game);
      playDevice();
      requestUpdate();
      return;
    case mj4ui::ActionMenuRow:
      switch (static_cast<mj4ui::MenuRow>(event.value)) {
        case mj4ui::MenuRow::Play:
          if (game.started) {
            goTo(mj4ui::View::Table);
          } else {
            newMatch();
          }
          return;
        case mj4ui::MenuRow::NewMatch:
          newMatch();
          return;
        case mj4ui::MenuRow::Level:
          game.level = game.level == mj4::Level::Easy ? mj4::Level::Normal : mj4::Level::Easy;
          save();
          requestUpdate();
          return;
        case mj4ui::MenuRow::HowTo:
          goTo(mj4ui::View::HowTo);
          return;
        case mj4ui::MenuRow::Count:
          return;
      }
      return;
    case mj4ui::ActionDone:
      goTo(mj4ui::View::Menu);
      return;
    default:
      return;
  }
}

void MahjongActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  lastDevice = device;
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  mj4ui::Model model;
  model.game = &game;
  model.view = view;
  model.selected = selected;
  model.saveFailed = saveFailed;
  mj4ui::build(surface, model);

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Mahjong");
  renderer.displayBuffer();
}
