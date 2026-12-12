#pragma once

// Othello on the device, against the device. The thin layer: renderer, input,
// card, shelf. Ported from CrossNext's pocket games (MIT).

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "OthelloCore.h"
#include "OthelloScreens.h"

class OthelloActivity final : public Activity {
 public:
  OthelloActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Othello", renderer, mappedInput) {}
  ~OthelloActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(othelloui::View next);
  void goBack();
  void newGame();
  void afterMove();
  bool awaitingTap() const;
  void load();
  void save();

  othello::State state;
  othelloui::View view = othelloui::View::Menu;
  // When the device's turn began, so its reply lands after the player's own
  // move has been on the panel long enough to be seen.
  unsigned long turnStartedAt = 0;
  bool saveFailed = false;

  freeink::ui::DeviceContext lastDevice{};
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
