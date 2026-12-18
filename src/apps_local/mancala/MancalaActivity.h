#pragma once

// FORK CHANGE (CrossRetro): Mancala, against the device at three levels or two
// players passing it. The rules are MancalaCore, the computer is MancalaBrain
// and the screens are MancalaScreens; this is the device layer: input, the
// computer's turn, and the save in /.crosspoint/mancala.sav.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "MancalaCore.h"
#include "MancalaScreens.h"

class MancalaActivity final : public Activity {
 public:
  MancalaActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Mancala", renderer, mappedInput) {}
  ~MancalaActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(mancalaui::View next);
  void goBack();
  void newGame(bool twoPlayers);
  void playPit(int pit);
  void takeDeviceTurn();
  bool awaitingTap() const;
  uint8_t viewer() const;
  void load();
  void save();

  mancala::State state;
  mancalaui::View view = mancalaui::View::Menu;
  int howToPage = 0;
  unsigned long turnStartedAt = 0;
  bool saveFailed = false;
  uint32_t dice = 0;

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
