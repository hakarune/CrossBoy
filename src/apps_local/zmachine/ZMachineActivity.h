#pragma once

// TEXT ADVENTURE on the device. The thin layer: memory, the SD card, the
// renderer, input and the shelf. The interpreter itself is ZMachine.{h,cpp}.

#include <HalStorage.h>

#include <memory>
#include <string>

#include "../../activities/Activity.h"
#include "ZMachine.h"
#include "ZMachineLibrary.h"

class ZMachineActivity final : public Activity, public zmachine::StorySource {
 public:
  ZMachineActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("ZMachine", renderer, mappedInput) {}
  ~ZMachineActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  void prepareForSleep() override;
  uint32_t size() const override;
  bool read(uint32_t offset, uint8_t* out, size_t length) override;

 private:
  class SaveHostImpl final : public zmachine::SaveHost {
   public:
    std::string savePath;
    std::string autoSavePath;
    bool writeSave(const uint8_t* data, size_t size, bool automatic) override;
    bool readSave(uint8_t* data, size_t capacity, size_t& size, bool automatic) override;
  };

  struct WrappedLine {
    uint16_t start = 0;
    uint16_t length = 0;
  };
  struct Hit {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
  };

  enum class Screen : uint8_t { Library, Game };

  // Wrapping is redone when the transcript grows or the panel/font changes.
  // 2600 lines is more than 24KB of transcript can produce at this width.
  static constexpr int kWrappedMax = 2600;
  static constexpr int kShortcutCount = 8;

  void scanLibrary();
  void openStory(int index);
  void closeStory();
  void runMachine();
  void handleStatus(zmachine::RunStatus status);
  void submit(const std::string& command);
  void openKeyboard();
  void saveAuto();
  bool loadLastStory(char* out, size_t outCapacity);
  bool rememberLastStory();
  void leaveGame();

  void drawHeader(const char* rightLabel);
  void drawLibrary();
  void drawGame();
  void layoutGame(int screenWidth, int screenHeight);
  void layoutLibrary(int screenWidth, int screenHeight);
  void wrapTranscript(int width, int fontId);
  void handleGameTap(int x, int y);
  void handleLibraryTap(int x, int y);
  int libraryRowsPerPage() const;
  // FORK CHANGE (CrossRetro): page buttons, and a highlighted row for the X4.
  void stepLibraryPage(int step);
  void moveLibrarySelection(int step);
  bool storyEndedOrFailed() const;
  static bool hitRect(const Hit& rect, int x, int y);

  Screen screen = Screen::Library;
  zmachine::Library library;
  int libraryTopRow = 0;
  int libraryPageRows = 8;
  int libraryRowHeight = 0;
  int libraryFirstRowY = 0;
  // The row Left/Right highlight and Confirm opens, or -1 for none. Only the
  // X4's front keys set it; on the X4 Pro a row is tapped.
  int librarySelected = -1;
  Hit prevPageRect;
  Hit nextPageRect;

  std::string storyName;
  std::string storyPath;
  std::string savePath;
  std::string autoSavePath;

  uint8_t* storyBuffer = nullptr;
  size_t storySize = 0;
  uint8_t* pristineBuffer = nullptr;
  size_t pristineSize = 0;
  uint8_t* scratchBuffer = nullptr;
  size_t scratchSize = 0;
  HalFile storyFile;
  bool storyFileOpen = false;
  uint32_t storyFileSize = 0;
  uint8_t* dynamicBuffer = nullptr;
  size_t dynamicSize = 0;
  zmachine::StoryPageCache* storyCache = nullptr;
  zmachine::Machine* machine = nullptr;
  SaveHostImpl host;
  bool storyLoaded = false;
  bool ended = false;
  char errorText[128] = {};
  zmachine::RunStatus waitStatus = zmachine::RunStatus::Ok;

  int scrollLines = 0;
  bool flashOnNextPaint = true;
  int turnsSinceFlash = 0;
  WrappedLine wrapped[kWrappedMax];
  int wrappedCount = 0;
  int wrappedWidth = -1;
  int wrappedFont = 0;
  size_t wrappedLength = 0;
  int transcriptTop = 0;
  int transcriptBottom = 0;
  int visibleLines = 1;
  Hit typeRect;
  Hit backRect;
  Hit shortcutRect[kShortcutCount];
  int shortcutCount = 0;
};
