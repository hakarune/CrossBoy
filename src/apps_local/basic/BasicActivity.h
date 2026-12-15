#pragma once

// BASIC on the device. The thin layer: SD listing, drawing, taps, the keyboard.
//
// Everything that understands the language is in BasicInterpreter, which is
// freestanding; everything it says goes into BasicTerminal, which only holds
// text. What is left here is the picker for /Games/BASIC, drawing the
// terminal's rows onto the panel, and driving pump() between button presses,
// which is what makes BREAK possible without a second task.

#include <memory>

#include "../../activities/Activity.h"
#include "BasicInterpreter.h"
#include "BasicTerminal.h"

class GfxRenderer;
class MappedInputManager;

class BasicActivity final : public Activity {
 public:
  BasicActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("BASIC", renderer, mappedInput) {}
  ~BasicActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class Screen : uint8_t { Picker, Run, Memory };

  struct Entry {
    char name[64];
    char path[160];  // empty for a demo
    bool demo;
    int demoIndex;
  };

  static constexpr int kMaxEntries = 28;  // 24 card files plus the demos

  void scanFiles();
  void openEntry(int index);
  void startRun();
  void stopRun();
  void pumpOnce();
  void askInput();
  void drawChrome(const char* title);
  void drawPicker();
  void drawTerminal();
  void drawTerminalBody(int top, int bottom, int left, int width);
  // Body rect between the chrome and the button hints, in panel coordinates.
  void bodyRect(int& top, int& bottom, int& left, int& right) const;
  int rowAt(int tapY) const;

  Screen screen = Screen::Picker;
  Entry entries[kMaxEntries];
  int entryCount = 0;
  int selected = 0;
  int pickerTop = 0;  // first visible row

  basic::Interpreter interpreter;
  basic::Terminal terminal;
  bool dirty = false;         // the terminal grew since the last paint
  int viewBack = 0;           // how many lines the view is scrolled back
  bool inputPending = false;  // the keyboard is open for INPUT
};
