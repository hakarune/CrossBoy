#pragma once

// A Z-machine interpreter core for Infocom-style story files, versions 3, 5
// and 8, written for CrossRetro from the Z-Machine Standards Document 1.1.
// Freestanding: no Arduino, no renderer, no SD card. The Activity supplies
// either the whole story in memory or a paged story source plus a save scratch
// block and a save file door; the host tests supply the same things from
// memory.
//
// The core runs until it needs a line or a character, so one e-ink repaint
// happens per turn rather than per character. The transcript, the upper window
// and the status fields are exposed for the Activity to draw.

#include <cstddef>
#include <cstdint>

namespace zmachine {

enum class RunStatus : uint8_t {
  Ok,        // a turn finished and the next can run
  NeedLine,  // sread/aread is waiting for a command
  NeedChar,  // read_char is waiting for one key
  Quit,      // the story called quit
  Error,     // the story stopped; lastError() says why
};

// The file door for SAVE and RESTORE. The Activity binds it to the SD card;
// the tests bind it to memory. Returning false is a failed save or restore and
// is reported to the story the way the opcode expects.
struct SaveHost {
  virtual ~SaveHost() = default;
  // `automatic` selects the autosave file rather than the player's Quetzal
  // file; the two live beside each other and mean different things.
  virtual bool writeSave(const uint8_t* data, size_t size, bool automatic) = 0;
  virtual bool readSave(uint8_t* data, size_t capacity, size_t& size, bool automatic) = 0;
};

// Original story bytes for the paged mode: dynamic memory lives in RAM and the
// rest is read through a small page cache. Restart and Quetzal restore read
// the original bytes from this source instead of keeping a second copy.
struct StorySource {
  virtual ~StorySource() = default;
  virtual uint32_t size() const = 0;
  virtual bool read(uint32_t offset, uint8_t* out, size_t length) = 0;
};

struct StoryPageCache {
  static constexpr size_t kPageSize = 1024;
  static constexpr size_t kPageCount = 8;
  uint32_t tags[kPageCount];
  uint32_t stamps[kPageCount];
  uint8_t data[kPageCount][kPageSize];
};

class Machine {
 public:
  // A Z-machine stack is bounded in practice; these are generous for story
  // files that are not deliberately pathological. The per-frame evaluation
  // stack is what push/pull uses.
  static constexpr int kMaxFrames = 32;
#if defined(CROSSRETRO_EDITION_X4) && CROSSRETRO_EDITION_X4
  // The X4 keeps the interpreter in internal RAM; the smaller evaluation stack
  // and transcript ring leave room for dynamic memory and a save scratch block.
  static constexpr int kMaxEval = 128;
  static constexpr int kMaxLocals = 15;
  static constexpr int kUpperRows = 24;
  static constexpr int kUpperCols = 80;
  static constexpr bool kSmallTranscript = true;
#else
  static constexpr int kMaxEval = 256;
  static constexpr int kMaxLocals = 15;
  static constexpr int kUpperRows = 24;
  static constexpr int kUpperCols = 80;
  static constexpr bool kSmallTranscript = false;
#endif
  // One definition, so host-tests/fmtwidth can size it: 8 KB on the X4, 24 KB
  // on the X4 Pro.
  static constexpr size_t kTranscriptCap = kSmallTranscript ? 8192 : 24576;

  Machine();
  ~Machine();

  Machine(const Machine&) = delete;
  Machine& operator=(const Machine&) = delete;

  // `story` is writable dynamic memory and is NOT freed here; `pristine` holds
  // a copy of the same bytes at load time for restart and is also not freed.
  // `saveScratch` is where SAVE writes its image before handing it to `host`.
  bool load(uint8_t* story, size_t size, uint8_t* pristine, size_t pristineCapacity, uint8_t* saveScratch,
            size_t saveScratchCapacity, SaveHost* host);
  // Paged mode for devices without PSRAM: `dynamicMemory` holds only bytes
  // [0, staticBase) and `source` supplies the rest plus the original bytes for
  // restart/restore. The buffers stay owned by the caller.
  bool loadPaged(StorySource* source, StoryPageCache* cache, uint8_t* dynamicMemory, size_t dynamicCapacity,
                 uint8_t* saveScratch, size_t saveScratchCapacity, SaveHost* host);
  void unload();

  RunStatus run(uint32_t maxSteps = 300000);
  RunStatus submitLine(const char* line);
  RunStatus submitChar(char character);

  bool loaded() const { return story_ != nullptr || source_ != nullptr; }
  int version() const { return version_; }
  RunStatus status() const { return status_; }
  const char* lastError() const { return error_; }

  // --- what the screen draws ------------------------------------------------
  const char* transcript() const { return transcript_; }
  size_t transcriptLength() const { return transcriptLength_; }
  bool transcriptWasTrimmed() const { return transcriptTrimmed_; }
  void clearTranscript();

  int upperHeight() const { return upperHeight_; }
  const char* upperLine(int row) const;
  bool isTimeGame() const;
  int statusObject() const;
  int statusScore() const;
  int statusMoves() const;
  // Writes the room's short name. Returns a pointer to `out`.
  const char* statusRoom(char* out, size_t outCapacity) const;

  // --- saves ---------------------------------------------------------------
  // The most bytes saveImage can ever need for this story.
  size_t maxSaveBytes() const;
  // Serialise the current state as Quetzal. Returns the byte count written, or
  // 0 when the image does not fit. `savedPc` is the address of the save point:
  // the branch bytes in V3 and the store-variable byte in V4+.
  size_t saveImage(uint8_t* out, size_t capacity, uint32_t savedPc = UINT32_MAX) const;
  // Restore a Quetzal image. This also moves the PC to the save point and
  // delivers the restored result the way the version expects: a taken branch
  // in V3, a stored 2 in V4+.
  bool restoreImage(const uint8_t* data, size_t size);
  // Write an autosave through the host, without changing the story's state.
  bool autoSave();
  bool autoRestore();
  // Direct access for tests and for the Activity's story browser.
  uint8_t peek(uint16_t address) const { return read8(address); }
  uint16_t peekWord(uint16_t address) const { return read16(address); }

  // Deterministic seeding for tests; the Activity leaves it to the story.
  void setRandomSeed(uint32_t seed) { randomState_ = seed ? seed : 1; }

 private:
  struct Frame {
    uint32_t returnPc = 0;
    uint8_t storeVar = 0;
    bool discardResult = false;
    uint8_t localCount = 0;
    uint8_t suppliedArgs = 0;
    uint16_t stack[kMaxEval] = {};
    int stackPointer = 0;
    uint16_t locals[kMaxLocals] = {};
  };

  enum class WaitState : uint8_t { None, Line, Character };
  enum class Window : uint8_t { Lower = 0, Upper = 1 };

  // --- memory --------------------------------------------------------------
  uint8_t read8(uint32_t address) const;
  uint16_t read16(uint32_t address) const;
  void write8(uint32_t address, uint8_t value);
  void write16(uint32_t address, uint16_t value);
  uint8_t readSourceByte(uint32_t address) const;
  uint8_t originalByte(uint32_t address) const;
  bool matchesBytes(uint32_t address, const uint8_t* bytes, size_t length) const;
  const uint8_t* dynamicBytes() const;
  uint8_t* dynamicBytesMutable();
  bool inDynamic(uint32_t address) const;
  void storeVar(int variable, uint16_t value);
  uint16_t loadVariable(int variable);

  // --- text ----------------------------------------------------------------
  // Decodes a Z-string at `address` into `out`. Stops at `outCapacity - 1`
  // characters or the end word. Returns the address of the first byte after
  // the string.
  uint32_t decodeText(uint32_t address, char* out, size_t outCapacity) const;
  uint32_t decodeTextDepth(uint32_t address, char* out, size_t outCapacity, int depth) const;
  void writeZSCII(char* out, size_t outCapacity, size_t& used, uint8_t zscii) const;
  void printText(uint32_t address);
  void printChar(uint8_t zscii);
  void printCString(const char* text);
  void appendTranscriptChar(char c);
  void clearUpper();
  void putUpperChar(char c);

  // --- dictionary ----------------------------------------------------------
  struct Dictionary {
    uint32_t address = 0;
    int separatorCount = 0;
    char separators[32] = {};
    int entryLength = 0;
    int entryCount = 0;
  };
  void readDictionary(Dictionary& dictionary) const;
  bool encodeDictionaryWord(const char* text, int length, uint8_t* out, int outBytes) const;
  uint16_t lookupDictionary(const Dictionary& dictionary, const char* text, int length) const;
  void tokenise(uint32_t textAddress, uint32_t parseAddress, uint32_t dictionaryAddress, bool skipUnknown);
  void readInputBuffer(uint32_t textAddress, char* out, size_t outCapacity, int& textStart) const;
  void writeInputBuffer(uint32_t textAddress, const char* line);
  void echoInput(const char* line);

  // --- objects -------------------------------------------------------------
  uint32_t objectEntry(uint16_t object) const;
  uint32_t propertyTable(uint16_t object) const;
  int propertyLength(uint32_t propertyAddress) const;
  uint32_t findProperty(uint16_t object, int property) const;
  uint16_t propertyDefault(int property) const;
  bool objectName(uint16_t object, char* out, size_t outCapacity) const;

  // --- calls and stack -----------------------------------------------------
  bool callRoutine(uint16_t packedAddress, const uint16_t* args, int argCount, int storeVariable, bool discard);
  bool returnValue(uint16_t value);
  uint16_t popStack();
  void pushStack(uint16_t value);
  void resetState();
  bool readBranch(bool condition, bool& didBranch);

  // --- instruction execution ----------------------------------------------
  RunStatus execute();
  RunStatus executeOpcode(int form, int opcode, const uint16_t* operands, int operandCount, bool hasStore,
                          int storeVariable, uint32_t storeVariableAddress);
  RunStatus executeExtended(int opcode, const uint16_t* operands, int operandCount, bool hasStore, int storeVariable,
                            uint32_t storeVariableAddress);
  bool readOperand(int type, uint16_t& value);

  // --- save ----------------------------------------------------------------
  bool parseImage(const uint8_t* data, size_t size, uint32_t& savedPc, bool applyResume);
  bool applyResume(uint32_t savedPc);
  void setError(const char* message);
  void applyInterpreterHeader();
  void buildZSCIIMap();

  // --- story ---------------------------------------------------------------
  uint8_t* story_ = nullptr;
  StorySource* source_ = nullptr;
  StoryPageCache* pageCache_ = nullptr;
  uint8_t* dynamic_ = nullptr;
  size_t dynamicCapacity_ = 0;
  mutable uint32_t cacheClock_ = 0;
  size_t storySize_ = 0;
  uint8_t* pristine_ = nullptr;
  size_t pristineCapacity_ = 0;
  uint8_t* saveScratch_ = nullptr;
  size_t saveScratchCapacity_ = 0;
  SaveHost* host_ = nullptr;
  int version_ = 0;
  uint32_t pc_ = 0;
  uint32_t initialPc_ = 0;
  uint32_t staticBase_ = 0;
  uint32_t dictionaryAddress_ = 0;
  uint32_t objectTable_ = 0;
  uint32_t globalsAddress_ = 0;
  uint32_t abbreviationsAddress_ = 0;

  Frame frames_[kMaxFrames];
  int frameCount_ = 0;
  Window window_ = Window::Lower;
  int upperHeight_ = 0;
  int upperRow_ = 0;
  int upperColumn_ = 0;
  char upper_[kUpperRows][kUpperCols + 1] = {};
  int upperLength_[kUpperRows] = {};

  char transcript_[kTranscriptCap] = {};
  size_t transcriptLength_ = 0;
  bool transcriptTrimmed_ = false;

  WaitState waiting_ = WaitState::None;
  uint32_t inputTextAddress_ = 0;
  uint32_t inputParseAddress_ = 0;
  uint32_t inputDictionaryAddress_ = 0;
  int inputStoreVariable_ = -1;
  // The address of the read instruction itself. Autosave stores this so a
  // resume re-enters the opcode and asks for a command again, instead of
  // continuing after a read that never happened.
  uint32_t inputInstructionPc_ = 0;
  uint32_t currentInstructionPc_ = 0;

  int textStyle_ = 0;
  bool screenStream_ = true;
  bool transcriptStream_ = false;
  uint32_t memoryStreamAddress_ = 0;
  int memoryStreamCount_ = 0;

  uint8_t currentFont_ = 1;
  uint32_t randomState_ = 1;
  RunStatus status_ = RunStatus::Ok;
  char error_[96] = {};
  char zsciiMap_[256] = {};
};

}  // namespace zmachine
