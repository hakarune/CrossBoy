#pragma once

// MAHJONG on the device: you and three device players. The rules and players
// are MahjongCore and the screens MahjongScreens, both host-tested.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "MahjongCore.h"
#include "MahjongScreens.h"

class MahjongActivity final : public Activity {
 public:
  MahjongActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Mahjong", renderer, mappedInput) {}
  ~MahjongActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(mj4ui::View next);
  void goBack();
  void newMatch();
  void tapHand(int x, int y);
  void claimChow();
  // The device players' moves, run until it is the player's turn or the hand
  // ends, then one refresh: a refresh per discard would take minutes a hand.
  void playDevice();
  void load();
  void save();

  mj4::Game game;
  mj4ui::View view = mj4ui::View::Menu;
  int selected = -1;
  bool saveFailed = false;

  freeink::ui::DeviceContext lastDevice{};
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
