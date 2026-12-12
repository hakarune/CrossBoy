#pragma once

// 2048 on the device. The thin layer: renderer, input, card, shelf.
// Ported from CrossNext (MIT); the rules are Gabriele Cirulli's (MIT).

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "Game2048Core.h"
#include "Game2048Screens.h"
#include "Game2048Store.h"

class Game2048Activity final : public Activity {
 public:
  Game2048Activity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("2048", renderer, mappedInput) {}
  ~Game2048Activity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(g2048ui::View next);
  void goBack();
  void move(game2048::Direction direction);
  void newGame();
  void save();

  game2048::State state;
  game2048::Repository repository;
  uint64_t best = 0;
  g2048ui::View view = g2048ui::View::Menu;
  game2048::Result result = game2048::Result::None;
  unsigned long lastSave = 0;
  bool dirty = false;
  bool saveFailed = false;
  bool winShown = false;

  // The device the last frame was built for, so a swipe is tested against the
  // board the panel is showing.
  freeink::ui::DeviceContext lastDevice{};
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
