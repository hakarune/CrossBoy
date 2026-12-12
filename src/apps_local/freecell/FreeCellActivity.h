#pragma once

// FREECELL on the device: renderer, taps, card, shelf. The rules are
// FreeCellCore and the screens FreeCellScreens, both host-tested.

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "FreeCellCore.h"
#include "FreeCellScreens.h"

class FreeCellActivity final : public Activity {
 public:
  FreeCellActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("FreeCell", renderer, mappedInput) {}
  ~FreeCellActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void goTo(freecellui::View next);
  void goBack();
  void newDeal();
  void tapBoard(int x, int y);
  void afterMove();
  void clearPick();
  void load();
  void save();

  freecell::Board board;
  freecellui::View view = freecellui::View::Menu;
  int pickedPlace = -1;
  int pickedCount = 0;
  const char* message = nullptr;
  bool saveFailed = false;

  freeink::ui::DeviceContext lastDevice{};
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
