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
  BasicActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("BASIC", renderer, mappedInput) {
    // The interpreter's only output path, wired at construction so no path
    // can reach it with the sink unset: a null io_ makes every PRINT a
    // silent no-op and the terminal stays blank.
    interpreter.setIo(&terminal);
    // CHAIN: the interpreter asks the host for the named program's source.
    terminal.setChainSource(&BasicActivity::chainRead, this);
  }
  ~BasicActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class Screen : uint8_t { Picker, Run };

  struct Entry {
    char name[48];
    char path[128];  // empty for a demo
    bool demo;
    int demoIndex;
  };

  // A whole collection fits (the 1973 101 BASIC Computer Games is 108 files),
  // in PSRAM: 400 rows is about 70 KB, allocated when the app opens.
  static constexpr int kMaxEntries = 400;
  static constexpr int kMaxSubfolders = 16;  // /Games/BASIC/<folder>/*.bas, one level down

  void scanFiles();
  void scanFolder(const char* folder);
  // CHAIN: read /Games/BASIC/<name>.BAS (either case, or the name as-is)
  // into the interpreter's allocator; null when no such file. The buffer
  // belongs to the interpreter, which frees it after chaining.
  static const char* chainRead(void* ctx, const char* name);
  int pickerRows() const;
  int terminalRows() const;
  void openEntry(int index);
  void startRun();
  void stopRun();
  void pumpOnce();
  void askInput();
  void drawChrome(const char* title);
  void drawPicker();
  void drawTerminal();
  void drawTerminalBody(int top, int bottom, int left, int width);
  // Scroll the transcript by delta lines (up is positive), clamped to what
  // there is to see; repaints only when the view moves.
  void scrollTranscript(int delta);
  // Body rect between the chrome and the button hints, in panel coordinates.
  void bodyRect(int& top, int& bottom, int& left, int& right) const;
  int rowAt(int tapY) const;

  Screen screen = Screen::Picker;
  Entry* entries = nullptr;  // kMaxEntries rows, from basic::allocBytes
  int entryCount = 0;
  int selected = 0;
  int pickerTop = 0;  // first visible row

  basic::Interpreter interpreter;
  basic::Terminal terminal;
  bool dirty = false;         // the terminal grew since the last paint
  int viewBack = 0;           // how many lines the view is scrolled back
  bool inputPending = false;  // the keyboard is open for INPUT
  // An INPUT is waiting, the terminal (with whatever instructions the
  // program just printed) is on screen, and the keyboard opens on Confirm.
  bool inputGate = false;
};
