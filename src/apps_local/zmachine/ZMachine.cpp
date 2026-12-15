#include "ZMachine.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace zmachine {

namespace {

constexpr uint32_t kHeaderVersion = 0x00;
constexpr uint32_t kHeaderFlags1 = 0x01;
constexpr uint32_t kHeaderRelease = 0x02;
constexpr uint32_t kHeaderInitialPc = 0x06;
constexpr uint32_t kHeaderDictionary = 0x08;
constexpr uint32_t kHeaderObjectTable = 0x0A;
constexpr uint32_t kHeaderGlobals = 0x0C;
constexpr uint32_t kHeaderStaticMemory = 0x0E;
constexpr uint32_t kHeaderSerial = 0x12;
constexpr uint32_t kHeaderAbbreviations = 0x18;
constexpr uint32_t kHeaderChecksum = 0x1C;
constexpr uint32_t kHeaderInterpreterNumber = 0x1E;
constexpr uint32_t kHeaderInterpreterVersion = 0x1F;
constexpr uint32_t kHeaderScreenHeight = 0x20;
constexpr uint32_t kHeaderScreenWidth = 0x21;
constexpr uint32_t kHeaderStandardRevision = 0x32;
constexpr uint32_t kHeaderAlphabet = 0x34;
constexpr uint32_t kHeaderExtension = 0x36;

constexpr char kDefaultAlphabet0[] = "abcdefghijklmnopqrstuvwxyz";
constexpr char kDefaultAlphabet1[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr char kDefaultAlphabet2[] = " \n0123456789.,!?_#'\"/\\-:()";

// The default Unicode translation table for ZSCII 155 to 223.
constexpr uint16_t kDefaultUnicode[69] = {
    0x00E4, 0x00F6, 0x00FC, 0x00C4, 0x00D6, 0x00DC, 0x00DF, 0x00BB, 0x00AB, 0x00EB, 0x00EF, 0x00FF, 0x00CB, 0x00CF,
    0x00E1, 0x00E9, 0x00ED, 0x00F3, 0x00FA, 0x00FD, 0x00C1, 0x00C9, 0x00CD, 0x00D3, 0x00DA, 0x00DD, 0x00E0, 0x00E8,
    0x00EC, 0x00F2, 0x00F9, 0x00C0, 0x00C8, 0x00CC, 0x00D2, 0x00D9, 0x00E2, 0x00EA, 0x00EE, 0x00F4, 0x00FB, 0x00C2,
    0x00CA, 0x00CE, 0x00D4, 0x00DB, 0x00E5, 0x00C5, 0x00F8, 0x00D8, 0x00E3, 0x00F1, 0x00F5, 0x00C3, 0x00D1, 0x00D5,
    0x00E6, 0x00C6, 0x00E7, 0x00C7, 0x00FE, 0x00F0, 0x00DE, 0x00D0, 0x00A3, 0x0153, 0x0152, 0x00A1, 0x00BF,
};

char approxUnicode(const uint16_t code) {
  if (code >= 32 && code <= 126) return static_cast<char>(code);
  switch (code) {
    case 0x00A1:
      return '!';
    case 0x00A3:
      return 'L';
    case 0x00A9:
      return 'c';
    case 0x00AB:
      return '<';
    case 0x00BB:
      return '>';
    case 0x00BF:
      return '?';
    case 0x00C0:
    case 0x00C1:
    case 0x00C2:
    case 0x00C3:
    case 0x00C4:
    case 0x00C5:
    case 0x00C6:
      return 'A';
    case 0x00C7:
      return 'C';
    case 0x00C8:
    case 0x00C9:
    case 0x00CA:
    case 0x00CB:
      return 'E';
    case 0x00CC:
    case 0x00CD:
    case 0x00CE:
    case 0x00CF:
      return 'I';
    case 0x00D0:
    case 0x00DE:
      return 'T';
    case 0x00D1:
      return 'N';
    case 0x00D2:
    case 0x00D3:
    case 0x00D4:
    case 0x00D5:
    case 0x00D6:
    case 0x00D8:
      return 'O';
    case 0x00D9:
    case 0x00DA:
    case 0x00DB:
    case 0x00DC:
      return 'U';
    case 0x00DD:
      return 'Y';
    case 0x00DF:
      return 's';
    case 0x00E0:
    case 0x00E1:
    case 0x00E2:
    case 0x00E3:
    case 0x00E4:
    case 0x00E5:
    case 0x00E6:
      return 'a';
    case 0x00E7:
      return 'c';
    case 0x00E8:
    case 0x00E9:
    case 0x00EA:
    case 0x00EB:
      return 'e';
    case 0x00EC:
    case 0x00ED:
    case 0x00EE:
    case 0x00EF:
      return 'i';
    case 0x00F1:
      return 'n';
    case 0x00F2:
    case 0x00F3:
    case 0x00F4:
    case 0x00F5:
    case 0x00F6:
    case 0x00F8:
      return 'o';
    case 0x00F9:
    case 0x00FA:
    case 0x00FB:
    case 0x00FC:
      return 'u';
    case 0x00FD:
    case 0x00FF:
      return 'y';
    case 0x00FE:
    case 0x00F0:
      return 't';
    case 0x0152:
      return 'O';
    case 0x0153:
      return 'o';
    default:
      return '?';
  }
}

void put8(uint8_t* out, size_t capacity, size_t& position, uint8_t value) {
  if (position < capacity) out[position] = value;
  ++position;
}

void put16(uint8_t* out, size_t capacity, size_t& position, uint16_t value) {
  put8(out, capacity, position, static_cast<uint8_t>(value >> 8));
  put8(out, capacity, position, static_cast<uint8_t>(value));
}

void put24(uint8_t* out, size_t capacity, size_t& position, uint32_t value) {
  put8(out, capacity, position, static_cast<uint8_t>(value >> 16));
  put8(out, capacity, position, static_cast<uint8_t>(value >> 8));
  put8(out, capacity, position, static_cast<uint8_t>(value));
}

void put32(uint8_t* out, size_t capacity, size_t& position, uint32_t value) {
  put8(out, capacity, position, static_cast<uint8_t>(value >> 24));
  put8(out, capacity, position, static_cast<uint8_t>(value >> 16));
  put8(out, capacity, position, static_cast<uint8_t>(value >> 8));
  put8(out, capacity, position, static_cast<uint8_t>(value));
}

void putBytes(uint8_t* out, size_t capacity, size_t& position, const uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; ++i) put8(out, capacity, position, data[i]);
}

void putAscii(uint8_t* out, size_t capacity, size_t& position, const char* text) {
  while (*text != '\0') put8(out, capacity, position, static_cast<uint8_t>(*text++));
}

uint16_t get16(const uint8_t* data, size_t size, size_t position) {
  if (position + 1 >= size) return 0;
  return static_cast<uint16_t>((static_cast<uint16_t>(data[position]) << 8) | data[position + 1]);
}

uint32_t get32(const uint8_t* data, size_t size, size_t position) {
  if (position + 3 >= size) return 0;
  return (static_cast<uint32_t>(data[position]) << 24) | (static_cast<uint32_t>(data[position + 1]) << 16) |
         (static_cast<uint32_t>(data[position + 2]) << 8) | data[position + 3];
}

}  // namespace

Machine::Machine() = default;

Machine::~Machine() { unload(); }

bool Machine::load(uint8_t* story, size_t size, uint8_t* pristine, size_t pristineCapacity, uint8_t* saveScratch,
                   size_t saveScratchCapacity, SaveHost* host) {
  unload();
  if (story == nullptr || size < 64) {
    setError("Story file is too small");
    return false;
  }
  version_ = story[kHeaderVersion];
  if (version_ != 3 && version_ != 5 && version_ != 8) {
    setError("Only Z-machine versions 3, 5 and 8 are supported");
    return false;
  }
  story_ = story;
  storySize_ = size;
  pristine_ = pristine;
  pristineCapacity_ = pristineCapacity;
  saveScratch_ = saveScratch;
  saveScratchCapacity_ = saveScratchCapacity;
  host_ = host;

  staticBase_ = read16(kHeaderStaticMemory);
  dictionaryAddress_ = read16(kHeaderDictionary);
  objectTable_ = read16(kHeaderObjectTable);
  globalsAddress_ = read16(kHeaderGlobals);
  abbreviationsAddress_ = read16(kHeaderAbbreviations);
  if (staticBase_ > storySize_ || staticBase_ < 64) {
    setError("Story header has an invalid static-memory base");
    return false;
  }
  if (pristine_ == nullptr || pristineCapacity_ < staticBase_) {
    setError("No scratch copy of dynamic memory");
    return false;
  }
  std::memcpy(pristine_, story_, staticBase_);

  // V3, V5 and V8 all keep a byte address at 0x06. Only V6 packs a main
  // routine there, and this core does not run V6.
  initialPc_ = read16(kHeaderInitialPc);

  buildZSCIIMap();
  applyInterpreterHeader();

  resetState();
  pc_ = initialPc_;
  status_ = RunStatus::Ok;
  return true;
}

bool Machine::loadPaged(StorySource* source, StoryPageCache* cache, uint8_t* dynamicMemory, size_t dynamicCapacity,
                        uint8_t* saveScratch, size_t saveScratchCapacity, SaveHost* host) {
  unload();
  if (source == nullptr || cache == nullptr || dynamicMemory == nullptr || source->size() < 64) {
    setError("Story file is too small");
    return false;
  }
  storySize_ = source->size();
  uint8_t header[64] = {};
  if (!source->read(0, header, sizeof(header))) {
    setError("Could not read the story header");
    return false;
  }
  version_ = header[kHeaderVersion];
  if (version_ != 3 && version_ != 5 && version_ != 8) {
    setError("Only Z-machine versions 3, 5 and 8 are supported");
    return false;
  }
  const uint32_t staticBase =
      (static_cast<uint32_t>(header[kHeaderStaticMemory]) << 8) | header[kHeaderStaticMemory + 1];
  if (staticBase < 64 || staticBase > storySize_) {
    setError("Story header has an invalid static-memory base");
    return false;
  }
  if (staticBase > dynamicCapacity) {
    setError("Story dynamic memory does not fit on this device");
    return false;
  }
  if (!source->read(0, dynamicMemory, staticBase)) {
    setError("The story file could not be read");
    return false;
  }
  source_ = source;
  pageCache_ = cache;
  dynamic_ = dynamicMemory;
  dynamicCapacity_ = dynamicCapacity;
  cacheClock_ = 0;
  for (size_t i = 0; i < StoryPageCache::kPageCount; ++i) {
    cache->tags[i] = UINT32_MAX;
    cache->stamps[i] = 0;
  }
  story_ = nullptr;
  staticBase_ = staticBase;
  saveScratch_ = saveScratch;
  saveScratchCapacity_ = saveScratchCapacity;
  host_ = host;
  dictionaryAddress_ = read16(kHeaderDictionary);
  objectTable_ = read16(kHeaderObjectTable);
  globalsAddress_ = read16(kHeaderGlobals);
  abbreviationsAddress_ = read16(kHeaderAbbreviations);
  initialPc_ = read16(kHeaderInitialPc);
  buildZSCIIMap();
  applyInterpreterHeader();
  resetState();
  pc_ = initialPc_;
  status_ = RunStatus::Ok;
  return true;
}

void Machine::unload() {
  story_ = nullptr;
  source_ = nullptr;
  pageCache_ = nullptr;
  dynamic_ = nullptr;
  dynamicCapacity_ = 0;
  cacheClock_ = 0;
  storySize_ = 0;
  pristine_ = nullptr;
  pristineCapacity_ = 0;
  saveScratch_ = nullptr;
  saveScratchCapacity_ = 0;
  host_ = nullptr;
  frameCount_ = 0;
  version_ = 0;
  pc_ = 0;
  status_ = RunStatus::Ok;
  transcriptLength_ = 0;
  transcript_[0] = '\0';
  transcriptTrimmed_ = false;
  clearUpper();
  waiting_ = WaitState::None;
  error_[0] = '\0';
}

void Machine::resetState() {
  frameCount_ = 1;
  Frame& top = frames_[0];
  top = Frame{};
  top.returnPc = 0;
  top.storeVar = 0;
  top.discardResult = false;
  top.localCount = 0;
  top.suppliedArgs = 0;
  top.stackPointer = 0;
  for (uint16_t& local : top.locals) local = 0;
  window_ = Window::Lower;
  upperHeight_ = 0;
  upperRow_ = 0;
  upperColumn_ = 0;
  clearUpper();
  transcriptLength_ = 0;
  transcript_[0] = '\0';
  transcriptTrimmed_ = false;
  textStyle_ = 0;
  screenStream_ = true;
  transcriptStream_ = false;
  memoryStreamAddress_ = 0;
  memoryStreamCount_ = 0;
  currentFont_ = 1;
  waiting_ = WaitState::None;
  inputStoreVariable_ = -1;
  status_ = RunStatus::Ok;
}

// --- memory -----------------------------------------------------------------

bool Machine::inDynamic(const uint32_t address) const { return address < staticBase_; }

const uint8_t* Machine::dynamicBytes() const { return dynamic_ != nullptr ? dynamic_ : story_; }

uint8_t* Machine::dynamicBytesMutable() { return dynamic_ != nullptr ? dynamic_ : story_; }

uint8_t Machine::readSourceByte(const uint32_t address) const {
  if (pageCache_ == nullptr || source_ == nullptr || address >= storySize_) return 0;
  const uint32_t page = address / StoryPageCache::kPageSize;
  const uint32_t offset = address % StoryPageCache::kPageSize;
  int slot = -1;
  for (size_t i = 0; i < StoryPageCache::kPageCount; ++i) {
    if (pageCache_->tags[i] == page) {
      slot = static_cast<int>(i);
      break;
    }
  }
  if (slot < 0) {
    int victim = 0;
    uint32_t oldest = UINT32_MAX;
    for (size_t i = 0; i < StoryPageCache::kPageCount; ++i) {
      if (pageCache_->tags[i] == UINT32_MAX) {
        victim = static_cast<int>(i);
        break;
      }
      if (pageCache_->stamps[i] < oldest) {
        oldest = pageCache_->stamps[i];
        victim = static_cast<int>(i);
      }
    }
    const uint32_t base = page * StoryPageCache::kPageSize;
    const size_t length = std::min<size_t>(StoryPageCache::kPageSize, storySize_ - base);
    if (!source_->read(base, pageCache_->data[victim], length)) {
      pageCache_->tags[victim] = UINT32_MAX;
      return 0;
    }
    pageCache_->tags[victim] = page;
    slot = victim;
  }
  pageCache_->stamps[slot] = ++cacheClock_;
  return pageCache_->data[slot][offset];
}

uint8_t Machine::read8(const uint32_t address) const {
  if (!loaded() || address >= storySize_) return 0;
  if (address < staticBase_) {
    const uint8_t* bytes = dynamicBytes();
    return bytes != nullptr ? bytes[address] : 0;
  }
  if (dynamic_ != nullptr) return readSourceByte(address);
  return story_ != nullptr ? story_[address] : 0;
}

uint16_t Machine::read16(const uint32_t address) const {
  if (address + 1 >= storySize_) return 0;
  return static_cast<uint16_t>((static_cast<uint16_t>(read8(address)) << 8) | read8(address + 1));
}

void Machine::write8(const uint32_t address, const uint8_t value) {
  if (!inDynamic(address)) {
    setError("Story wrote outside dynamic memory");
    return;
  }
  uint8_t* bytes = dynamicBytesMutable();
  if (bytes == nullptr) {
    setError("Story memory is not loaded");
    return;
  }
  bytes[address] = value;
}

void Machine::write16(const uint32_t address, const uint16_t value) {
  if (address + 1 >= staticBase_) {
    setError("Story wrote outside dynamic memory");
    return;
  }
  uint8_t* bytes = dynamicBytesMutable();
  if (bytes == nullptr) {
    setError("Story memory is not loaded");
    return;
  }
  bytes[address] = static_cast<uint8_t>(value >> 8);
  bytes[address + 1] = static_cast<uint8_t>(value);
}

uint8_t Machine::originalByte(const uint32_t address) const {
  if (source_ != nullptr) return readSourceByte(address);
  if (pristine_ != nullptr && address < staticBase_ && address < pristineCapacity_) return pristine_[address];
  return story_ != nullptr && address < storySize_ ? story_[address] : 0;
}

bool Machine::matchesBytes(const uint32_t address, const uint8_t* bytes, const size_t length) const {
  for (size_t i = 0; i < length; ++i) {
    if (read8(address + static_cast<uint32_t>(i)) != bytes[i]) return false;
  }
  return true;
}

void Machine::applyInterpreterHeader() {
  // Tell the story what is reading it. IBM PC is the conservative choice:
  // Infocom games ask for an 80x24 screen and no sound.
  write8(kHeaderInterpreterNumber, 6);
  write8(kHeaderInterpreterVersion, 1);
  write8(kHeaderScreenHeight, kUpperRows);
  write8(kHeaderScreenWidth, kUpperCols);
  write8(kHeaderStandardRevision, 1);
  write8(kHeaderStandardRevision + 1, 1);
}

void Machine::buildZSCIIMap() {
  for (int i = 0; i < 256; ++i) zsciiMap_[i] = '?';
  zsciiMap_[0] = ' ';
  zsciiMap_[9] = ' ';
  zsciiMap_[10] = '\n';
  zsciiMap_[13] = '\n';
  for (int i = 32; i <= 126; ++i) zsciiMap_[i] = static_cast<char>(i);
  for (int i = 0; i < 69; ++i) zsciiMap_[155 + i] = approxUnicode(kDefaultUnicode[i]);

  if (version_ < 5) return;
  const uint32_t extension = read16(kHeaderExtension);
  if (extension != 0 && extension + 7 < storySize_) {
    const uint32_t extensionWords = read16(extension);
    if (extensionWords >= 3) {
      const uint32_t unicodeTable = read16(extension + 6);
      if (unicodeTable != 0 && unicodeTable < storySize_) {
        const int count = read8(unicodeTable);
        for (int i = 0; i < count && 155 + i <= 251; ++i) {
          const uint32_t entry = unicodeTable + 1 + static_cast<uint32_t>(i) * 2;
          if (entry + 1 >= storySize_) break;
          const uint16_t code = read16(entry);
          if (code != 0) zsciiMap_[155 + i] = approxUnicode(code);
        }
      }
    }
  }
}

void Machine::setError(const char* message) {
  if (error_[0] == '\0') {
    std::snprintf(error_, sizeof(error_), "%s", message != nullptr ? message : "Z-machine error");
  }
  status_ = RunStatus::Error;
}

void Machine::storeVar(const int variable, const uint16_t value) {
  if (variable == 0) {
    pushStack(value);
    return;
  }
  if (variable >= 1 && variable <= kMaxLocals) {
    if (frameCount_ <= 0) {
      setError("No frame for a local variable");
      return;
    }
    frames_[frameCount_ - 1].locals[variable - 1] = value;
    return;
  }
  if (variable >= 16) {
    const uint32_t address = globalsAddress_ + 2u * static_cast<uint32_t>(variable - 16);
    if (address + 1 >= staticBase_) {
      setError("Global variable is outside dynamic memory");
      return;
    }
    write16(address, value);
    return;
  }
  setError("Bad variable number");
}

uint16_t Machine::loadVariable(const int variable) {
  if (variable == 0) return popStack();
  if (variable >= 1 && variable <= kMaxLocals) {
    if (frameCount_ <= 0) return 0;
    return frames_[frameCount_ - 1].locals[variable - 1];
  }
  if (variable >= 16) {
    const uint32_t address = globalsAddress_ + 2u * static_cast<uint32_t>(variable - 16);
    if (address + 1 >= storySize_) return 0;
    return read16(address);
  }
  return 0;
}

void Machine::pushStack(const uint16_t value) {
  if (frameCount_ <= 0) {
    setError("Stack push without a frame");
    return;
  }
  Frame& frame = frames_[frameCount_ - 1];
  if (frame.stackPointer >= kMaxEval) {
    setError("Evaluation stack overflow");
    return;
  }
  frame.stack[frame.stackPointer++] = value;
}

uint16_t Machine::popStack() {
  if (frameCount_ <= 0) return 0;
  Frame& frame = frames_[frameCount_ - 1];
  if (frame.stackPointer <= 0) return 0;
  return frame.stack[--frame.stackPointer];
}

// --- text -------------------------------------------------------------------

void Machine::writeZSCII(char* out, const size_t outCapacity, size_t& used, const uint8_t zscii) const {
  if (used + 1 >= outCapacity) return;
  out[used++] = zsciiMap_[zscii];
}

uint32_t Machine::decodeTextDepth(const uint32_t address, char* out, const size_t outCapacity, const int depth) const {
  if (outCapacity == 0) return address;
  size_t used = 0;
  out[0] = '\0';
  if (depth > 3) return address;

  char alphabets[3][27] = {};
  std::memcpy(alphabets[0], kDefaultAlphabet0, 26);
  std::memcpy(alphabets[1], kDefaultAlphabet1, 26);
  std::memcpy(alphabets[2], kDefaultAlphabet2, 26);
  const uint32_t customAlphabet = version_ >= 5 ? read16(kHeaderAlphabet) : 0;
  if (customAlphabet != 0 && customAlphabet + 77 < storySize_) {
    for (int row = 0; row < 3; ++row) {
      for (int column = 0; column < 26; ++column) {
        alphabets[row][column] = static_cast<char>(read8(customAlphabet + row * 26 + column));
      }
    }
  }

  uint32_t cursor = address;
  uint16_t word = 0;
  int remaining = 0;
  int zindex = 0;
  bool ended = false;

  auto nextZchar = [&](uint8_t& value) -> bool {
    if (remaining == 0) {
      if (ended) return false;
      word = read16(cursor);
      cursor += 2;
      ended = (word & 0x8000u) != 0;
      remaining = 3;
      zindex = 3;
    }
    const int shift = (zindex - 1) * 5;
    value = static_cast<uint8_t>((word >> shift) & 0x1Fu);
    --zindex;
    --remaining;
    return true;
  };

  int alphabet = 0;
  int temporaryShift = 0;
  auto appendChar = [&](const char c) {
    if (used + 1 < outCapacity) out[used++] = c;
  };

  for (;;) {
    uint8_t z = 0;
    if (!nextZchar(z)) break;
    if (z == 0) {
      appendChar(' ');
    } else if (z >= 1 && z <= 3) {
      uint8_t index = 0;
      if (!nextZchar(index)) break;
      const int abbreviation = 32 * (z - 1) + index;
      const uint32_t tableEntry = abbreviationsAddress_ + 2u * static_cast<uint32_t>(abbreviation);
      if (abbreviationsAddress_ != 0 && tableEntry + 1 < storySize_) {
        const uint32_t abbreviationAddress = static_cast<uint32_t>(read16(tableEntry)) * 2u;
        char expanded[256];
        decodeTextDepth(abbreviationAddress, expanded, sizeof(expanded), depth + 1);
        for (const char* p = expanded; *p != '\0'; ++p) appendChar(*p);
      }
    } else if (z == 4) {
      if (version_ >= 5 && alphabet == 1) {
        alphabet = 2;
      } else {
        temporaryShift = 1;
      }
    } else if (z == 5) {
      if (version_ >= 5 && alphabet == 2) {
        alphabet = 1;
      } else {
        temporaryShift = 2;
      }
    } else if (z == 6 && (temporaryShift == 2 || (temporaryShift == 0 && alphabet == 2))) {
      uint8_t high = 0;
      uint8_t low = 0;
      if (!nextZchar(high) || !nextZchar(low)) break;
      const uint8_t zscii = static_cast<uint8_t>((high << 5) | low);
      writeZSCII(out, outCapacity, used, zscii);
      temporaryShift = 0;
    } else {
      const int row = temporaryShift != 0 ? temporaryShift : alphabet;
      const int index = z - 6;
      if (index >= 0 && index < 26) {
        const unsigned char c = static_cast<unsigned char>(alphabets[row][index]);
        writeZSCII(out, outCapacity, used, c);
      }
      temporaryShift = 0;
    }
  }
  out[used < outCapacity ? used : outCapacity - 1] = '\0';
  return cursor;
}

uint32_t Machine::decodeText(const uint32_t address, char* out, const size_t outCapacity) const {
  return decodeTextDepth(address, out, outCapacity, 0);
}

void Machine::appendTranscriptChar(const char c) {
  if (transcriptLength_ + 1 >= kTranscriptCap) {
    const size_t drop = kTranscriptCap / 4;
    size_t cut = drop;
    while (cut < transcriptLength_ && transcript_[cut] != '\n') ++cut;
    if (cut < transcriptLength_) ++cut;
    std::memmove(transcript_, transcript_ + cut, transcriptLength_ - cut);
    transcriptLength_ -= cut;
    transcriptTrimmed_ = true;
  }
  transcript_[transcriptLength_++] = c;
  transcript_[transcriptLength_] = '\0';
}

void Machine::clearTranscript() {
  transcriptLength_ = 0;
  transcript_[0] = '\0';
  transcriptTrimmed_ = false;
}

const char* Machine::upperLine(const int row) const {
  if (row < 0 || row >= kUpperRows) return "";
  return upper_[row];
}

void Machine::clearUpper() {
  for (int row = 0; row < kUpperRows; ++row) {
    upper_[row][0] = '\0';
    upperLength_[row] = 0;
  }
  upperRow_ = 0;
  upperColumn_ = 0;
}

void Machine::putUpperChar(const char c) {
  if (upperHeight_ <= 0) return;
  if (c == '\n') {
    upperRow_ = upperRow_ + 1;
    upperColumn_ = 0;
    return;
  }
  if (upperRow_ < 0) upperRow_ = 0;
  if (upperColumn_ < 0) upperColumn_ = 0;
  if (upperColumn_ >= kUpperCols) {
    upperRow_ = upperRow_ + 1;
    upperColumn_ = 0;
  }
  // The upper window never scrolls; text past its last line is clipped.
  if (upperRow_ >= upperHeight_ || upperRow_ >= kUpperRows) return;
  upper_[upperRow_][upperColumn_] = c;
  if (upperColumn_ + 1 < kUpperCols) upper_[upperRow_][upperColumn_ + 1] = '\0';
  if (upperColumn_ + 1 > upperLength_[upperRow_]) upperLength_[upperRow_] = upperColumn_ + 1;
  ++upperColumn_;
}

void Machine::printChar(const uint8_t zscii) {
  const char c = zsciiMap_[zscii];

  if (memoryStreamAddress_ != 0) {
    const uint32_t address = memoryStreamAddress_ + 2u + static_cast<uint32_t>(memoryStreamCount_) * 2u;
    if (address + 1 < staticBase_) {
      write16(address, zscii);
      ++memoryStreamCount_;
      write16(memoryStreamAddress_, static_cast<uint16_t>(memoryStreamCount_));
    }
  }

  if (!screenStream_) return;
  if (window_ == Window::Upper && upperHeight_ > 0) {
    putUpperChar(c);
  } else {
    appendTranscriptChar(c);
  }
}

void Machine::printCString(const char* text) {
  if (text == nullptr) return;
  while (*text != '\0') printChar(static_cast<uint8_t>(*text++));
}

void Machine::printText(const uint32_t address) {
  char text[512];
  decodeText(address, text, sizeof(text));
  printCString(text);
}

// --- dictionary -------------------------------------------------------------

void Machine::readDictionary(Dictionary& dictionary) const {
  dictionary = Dictionary{};
  dictionary.address = dictionaryAddress_;
  if (dictionary.address + 3 >= storySize_) return;
  const int separators = read8(dictionary.address);
  dictionary.separatorCount = separators > 31 ? 31 : separators;
  for (int i = 0; i < dictionary.separatorCount; ++i) {
    dictionary.separators[i] = static_cast<char>(read8(dictionary.address + 1 + i));
  }
  const uint32_t lengthAddress = dictionary.address + 1 + dictionary.separatorCount;
  dictionary.entryLength = read8(lengthAddress);
  dictionary.entryCount = read16(lengthAddress + 1) & 0x7FFF;
}

bool Machine::encodeDictionaryWord(const char* text, const int length, uint8_t* out, const int outBytes) const {
  if (out == nullptr || outBytes < 4) return false;
  const int maxZchars = version_ <= 3 ? 6 : 9;
  uint8_t zchars[9] = {5, 5, 5, 5, 5, 5, 5, 5, 5};
  int count = 0;

  auto push = [&](const uint8_t value) {
    if (count < maxZchars) zchars[count++] = value;
  };

  for (int i = 0; i < length && count < maxZchars; ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == ' ') {
      push(0);
    } else if (c >= 'a' && c <= 'z') {
      push(static_cast<uint8_t>(6 + (c - 'a')));
    } else if (c >= 'A' && c <= 'Z') {
      push(4);
      push(static_cast<uint8_t>(6 + (c - 'A')));
    } else {
      int found = -1;
      for (int k = 0; k < 26; ++k) {
        if (static_cast<unsigned char>(kDefaultAlphabet2[k]) == c) {
          found = k;
          break;
        }
      }
      if (found >= 0) {
        push(5);
        push(static_cast<uint8_t>(6 + found));
      } else {
        push(5);
        push(6);
        push(static_cast<uint8_t>((c >> 5) & 0x1F));
        push(static_cast<uint8_t>(c & 0x1F));
      }
    }
  }

  const int words = version_ <= 3 ? 2 : 3;
  for (int word = 0; word < words; ++word) {
    const int base = word * 3;
    const uint16_t packed =
        static_cast<uint16_t>(((word == words - 1) ? 0x8000u : 0u) | (static_cast<uint16_t>(zchars[base]) << 10) |
                              (static_cast<uint16_t>(zchars[base + 1]) << 5) | zchars[base + 2]);
    out[word * 2] = static_cast<uint8_t>(packed >> 8);
    out[word * 2 + 1] = static_cast<uint8_t>(packed);
  }
  return true;
}

uint16_t Machine::lookupDictionary(const Dictionary& dictionary, const char* text, const int length) const {
  if (dictionary.address == 0 || dictionary.entryLength < 4) return 0;
  uint8_t encoded[6] = {};
  const int keyBytes = version_ <= 3 ? 4 : 6;
  if (!encodeDictionaryWord(text, length, encoded, sizeof(encoded))) return 0;
  const uint32_t first = dictionary.address + 4 + dictionary.separatorCount;
  const int entries = dictionary.entryCount;
  for (int i = 0; i < entries; ++i) {
    const uint32_t entry = first + static_cast<uint32_t>(i) * static_cast<uint32_t>(dictionary.entryLength);
    if (entry + keyBytes > storySize_) break;
    if (matchesBytes(entry, encoded, static_cast<size_t>(keyBytes))) return static_cast<uint16_t>(entry);
  }
  return 0;
}

void Machine::readInputBuffer(const uint32_t textAddress, char* out, const size_t outCapacity, int& textStart) const {
  out[0] = '\0';
  textStart = 0;
  if (outCapacity == 0) return;
  if (version_ <= 3) {
    textStart = 1;
    const int maximum = read8(textAddress);
    size_t i = 0;
    while (i < static_cast<size_t>(maximum) && i + 1 < outCapacity) {
      const char c = static_cast<char>(read8(textAddress + 1 + i));
      if (c == '\0') break;
      out[i++] = c;
    }
    out[i] = '\0';
  } else {
    textStart = 2;
    const int count = read8(textAddress + 1);
    size_t i = 0;
    while (i < static_cast<size_t>(count) && i + 1 < outCapacity) {
      out[i] = static_cast<char>(read8(textAddress + 2 + i));
      ++i;
    }
    out[i] = '\0';
  }
}

void Machine::writeInputBuffer(const uint32_t textAddress, const char* line) {
  const size_t length = line != nullptr ? std::strlen(line) : 0;
  if (version_ <= 3) {
    // Byte 0 is the buffer size after itself, including the terminator, so
    // n bytes leaves room for n-1 letters and the zero. Writing n letters and
    // a terminator would step on the byte after the game's buffer.
    const int maximum = read8(textAddress);
    if (maximum <= 0) return;
    const size_t limit = static_cast<size_t>(maximum - 1);
    size_t written = 0;
    for (size_t i = 0; i < length && written < limit; ++i) {
      char c = line[i];
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
      write8(textAddress + 1 + written, static_cast<uint8_t>(c));
      ++written;
    }
    write8(textAddress + 1 + written, 0);
  } else {
    const int maximum = read8(textAddress);
    int count = read8(textAddress + 1);
    if (count < 0) count = 0;
    for (size_t i = 0; i < length && count < maximum; ++i) {
      char c = line[i];
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
      write8(textAddress + 2 + static_cast<uint32_t>(count), static_cast<uint8_t>(c));
      ++count;
    }
    write8(textAddress + 1, static_cast<uint8_t>(count));
    write8(textAddress + 2 + static_cast<uint32_t>(count), 0);
  }
}

void Machine::echoInput(const char* line) {
  if (line == nullptr) return;
  for (const char* p = line; *p != '\0'; ++p) printChar(static_cast<uint8_t>(*p));
  printChar(13);
}

void Machine::tokenise(const uint32_t textAddress, const uint32_t parseAddress, const uint32_t dictionaryAddress,
                       const bool skipUnknown) {
  (void)skipUnknown;
  Dictionary dictionary;
  if (dictionaryAddress == 0) {
    readDictionary(dictionary);
  } else {
    dictionary.address = dictionaryAddress;
    if (dictionary.address + 3 < storySize_) {
      const int separators = read8(dictionary.address);
      dictionary.separatorCount = separators > 31 ? 31 : separators;
      for (int i = 0; i < dictionary.separatorCount; ++i) {
        dictionary.separators[i] = static_cast<char>(read8(dictionary.address + 1 + i));
      }
      const uint32_t lengthAddress = dictionary.address + 1 + dictionary.separatorCount;
      dictionary.entryLength = read8(lengthAddress);
      dictionary.entryCount = read16(lengthAddress + 1) & 0x7FFF;
    }
  }

  char text[256];
  int textStart = 0;
  readInputBuffer(textAddress, text, sizeof(text), textStart);
  const int length = static_cast<int>(std::strlen(text));
  if (parseAddress == 0) return;

  const int maximum = read8(parseAddress);
  int count = skipUnknown ? read8(parseAddress + 1) : 0;
  if (count > maximum) count = maximum;
  int i = 0;
  while (i < length && count < maximum) {
    if (text[i] == ' ') {
      ++i;
      continue;
    }
    bool isSeparator = false;
    for (int s = 0; s < dictionary.separatorCount; ++s) {
      if (text[i] == dictionary.separators[s]) {
        isSeparator = true;
        break;
      }
    }
    int tokenLength = 1;
    if (!isSeparator) {
      tokenLength = 0;
      while (i + tokenLength < length && text[i + tokenLength] != ' ') {
        bool separator = false;
        for (int s = 0; s < dictionary.separatorCount; ++s) {
          if (text[i + tokenLength] == dictionary.separators[s]) {
            separator = true;
            break;
          }
        }
        if (separator) break;
        ++tokenLength;
      }
    }
    if (tokenLength <= 0) break;
    const uint16_t entry = lookupDictionary(dictionary, text + i, tokenLength);
    if (skipUnknown && entry == 0) {
      i += tokenLength;
      continue;
    }
    const uint32_t slot = parseAddress + 2 + static_cast<uint32_t>(count) * 4;
    write16(slot, entry);
    write8(slot + 2, static_cast<uint8_t>(tokenLength));
    write8(slot + 3, static_cast<uint8_t>(textStart + i));
    ++count;
    i += tokenLength;
  }
  write8(parseAddress + 1, static_cast<uint8_t>(count));
}

// --- objects ----------------------------------------------------------------

uint32_t Machine::objectEntry(const uint16_t object) const {
  if (object == 0) return 0;
  const uint32_t defaults = version_ <= 3 ? 62 : 126;
  const uint32_t size = version_ <= 3 ? 9 : 14;
  const uint32_t address = objectTable_ + defaults + (static_cast<uint32_t>(object) - 1) * size;
  return address + size <= storySize_ ? address : 0;
}

uint32_t Machine::propertyTable(const uint16_t object) const {
  const uint32_t entry = objectEntry(object);
  if (entry == 0) return 0;
  return version_ <= 3 ? read16(entry + 7) : read16(entry + 12);
}

int Machine::propertyLength(const uint32_t propertyAddress) const {
  if (propertyAddress == 0 || propertyAddress < 1) return 0;
  const uint8_t size = read8(propertyAddress - 1);
  if (version_ <= 3) {
    return size == 0 ? 0 : (size / 32) + 1;
  }
  if ((size & 0x80u) != 0) {
    const int length = size & 0x3F;
    return length == 0 ? 64 : length;
  }
  return (size & 0x40u) != 0 ? 2 : 1;
}

uint32_t Machine::findProperty(const uint16_t object, const int property) const {
  const uint32_t table = propertyTable(object);
  if (table == 0) return 0;
  const int nameWords = read8(table);
  uint32_t cursor = table + 1 + static_cast<uint32_t>(nameWords) * 2;
  if (cursor >= storySize_) return 0;
  while (cursor < storySize_) {
    const uint8_t size = read8(cursor);
    if (size == 0) break;
    int number = 0;
    int length = 0;
    uint32_t header = 1;
    if (version_ <= 3) {
      number = size & 0x1F;
      length = (size / 32) + 1;
    } else if ((size & 0x80u) != 0) {
      number = size & 0x3F;
      const uint8_t lengthByte = read8(cursor + 1);
      length = lengthByte & 0x3F;
      if (length == 0) length = 64;
      header = 2;
    } else {
      number = size & 0x3F;
      length = (size & 0x40u) != 0 ? 2 : 1;
    }
    const uint32_t data = cursor + header;
    if (number == property) return data;
    cursor = data + static_cast<uint32_t>(length);
  }
  return 0;
}

uint16_t Machine::propertyDefault(const int property) const {
  if (property < 1) return 0;
  const int maximum = version_ <= 3 ? 31 : 63;
  if (property > maximum) return 0;
  const uint32_t address = objectTable_ + 2u * static_cast<uint32_t>(property - 1);
  return read16(address);
}

bool Machine::objectName(const uint16_t object, char* out, const size_t outCapacity) const {
  if (outCapacity == 0) return false;
  out[0] = '\0';
  const uint32_t table = propertyTable(object);
  if (table == 0) return false;
  const int nameWords = read8(table);
  if (nameWords <= 0) return false;
  decodeText(table + 1, out, outCapacity);
  return out[0] != '\0';
}

// --- calls ------------------------------------------------------------------

bool Machine::callRoutine(const uint16_t packedAddress, const uint16_t* args, const int argCount,
                          const int storeVariable, const bool discard) {
  uint32_t address = packedAddress;
  if (version_ == 3) {
    address *= 2;
  } else if (version_ == 4 || version_ == 5) {
    address *= 4;
  } else {
    address *= 8;
  }
  if (address + 1 >= storySize_) {
    setError("Call to an address outside the story");
    return false;
  }
  if (frameCount_ >= kMaxFrames) {
    setError("Call stack overflow");
    return false;
  }
  const int localCount = read8(address);
  if (localCount > kMaxLocals) {
    setError("Routine has too many locals");
    return false;
  }
  Frame& frame = frames_[frameCount_++];
  frame = Frame{};
  frame.returnPc = pc_;
  frame.storeVar = static_cast<uint8_t>(storeVariable < 0 ? 0 : storeVariable);
  frame.discardResult = discard;
  frame.localCount = static_cast<uint8_t>(localCount);
  frame.stackPointer = 0;
  frame.suppliedArgs = 0;
  for (int i = 0; i < argCount && i < 8; ++i) frame.suppliedArgs |= static_cast<uint8_t>(1u << i);
  for (int i = 0; i < localCount; ++i) {
    if (version_ == 3) {
      frame.locals[i] = read16(address + 1 + static_cast<uint32_t>(i) * 2);
    } else {
      frame.locals[i] = 0;
    }
  }
  for (int i = 0; i < argCount && i < localCount; ++i) frame.locals[i] = args[i];
  pc_ = address + 1 + (version_ == 3 ? static_cast<uint32_t>(localCount) * 2 : 0);
  return true;
}

bool Machine::returnValue(const uint16_t value) {
  if (frameCount_ <= 1) {
    status_ = RunStatus::Quit;
    return false;
  }
  Frame& finished = frames_[frameCount_ - 1];
  const uint32_t returnPc = finished.returnPc;
  const uint8_t storeVariable = finished.storeVar;
  const bool discard = finished.discardResult;
  --frameCount_;
  pc_ = returnPc;
  if (!discard) storeVar(storeVariable, value);
  return true;
}

// --- branches ---------------------------------------------------------------

bool Machine::readBranch(const bool condition, bool& didBranch) {
  if (pc_ >= storySize_) {
    setError("Branch outside the story");
    didBranch = false;
    return false;
  }
  const uint8_t first = read8(pc_++);
  const bool branchOnTrue = (first & 0x80u) != 0;
  int offset = 0;
  if ((first & 0x40u) != 0) {
    offset = first & 0x3F;
  } else {
    const uint8_t second = read8(pc_++);
    offset = (static_cast<int>(first & 0x3F) << 8) | second;
    if ((offset & 0x2000) != 0) offset -= 0x4000;
  }
  const bool take = condition == branchOnTrue;
  didBranch = take;
  if (!take) return true;
  if (offset == 0) {
    returnValue(0);
  } else if (offset == 1) {
    returnValue(1);
  } else {
    pc_ = static_cast<uint32_t>(static_cast<int32_t>(pc_) + offset - 2);
  }
  return true;
}

// --- status -----------------------------------------------------------------

bool Machine::isTimeGame() const { return (read8(kHeaderFlags1) & 0x02u) != 0; }

int Machine::statusObject() const { return read16(globalsAddress_); }
int Machine::statusScore() const { return static_cast<int16_t>(read16(globalsAddress_ + 2)); }
int Machine::statusMoves() const { return static_cast<int16_t>(read16(globalsAddress_ + 4)); }

const char* Machine::statusRoom(char* out, const size_t outCapacity) const {
  if (out == nullptr || outCapacity == 0) return out;
  out[0] = '\0';
  const uint16_t object = static_cast<uint16_t>(statusObject());
  if (object != 0) objectName(object, out, outCapacity);
  return out;
}

// --- instruction fetch ------------------------------------------------------

bool Machine::readOperand(const int type, uint16_t& value) {
  switch (type) {
    case 0:
      value = read16(pc_);
      pc_ += 2;
      return true;
    case 1:
      value = read8(pc_);
      pc_ += 1;
      return true;
    case 2: {
      const int variable = read8(pc_);
      pc_ += 1;
      value = loadVariable(variable);
      return true;
    }
    default:
      value = 0;
      return false;
  }
}

RunStatus Machine::execute() {
  currentInstructionPc_ = pc_;
  uint16_t operands[8] = {};
  int operandCount = 0;
  int storeVariable = -1;
  uint32_t storeVariableAddress = 0;
  bool hasStore = false;

  if (pc_ >= storySize_) {
    setError("Program counter outside the story");
    return RunStatus::Error;
  }
  const uint8_t first = read8(pc_++);

  if (version_ >= 5 && first == 0xBE) {
    const int opcode = read8(pc_++);
    const uint8_t typeByte = read8(pc_++);
    for (int i = 0; i < 4; ++i) {
      int type = (typeByte >> (6 - i * 2)) & 0x03;
      if (typeByte == 0) type = 0;
      if (type == 3) continue;
      if (operandCount >= 8) break;
      readOperand(type, operands[operandCount]);
      ++operandCount;
    }
    hasStore = opcode == 0 || opcode == 1 || opcode == 2 || opcode == 3 || opcode == 4 || opcode == 9 || opcode == 10 ||
               opcode == 12;
    if (hasStore) {
      storeVariableAddress = pc_;
      storeVariable = read8(pc_++);
    }
    return executeExtended(opcode, operands, operandCount, hasStore, storeVariable, storeVariableAddress);
  }

  // form: 0 = 0OP, 1 = 1OP, 2 = 2OP long, 3 = 2OP variable, 4 = VAR.
  int form = 0;
  int opcode = 0;
  if (first < 0x80u) {
    form = 2;
    opcode = first & 0x1F;
    const int type1 = (first & 0x40u) != 0 ? 2 : 1;
    const int type2 = (first & 0x20u) != 0 ? 2 : 1;
    readOperand(type1, operands[operandCount++]);
    readOperand(type2, operands[operandCount++]);
  } else if ((first & 0xC0u) == 0x80u) {
    if ((first & 0x30u) == 0x30u) {
      form = 0;
      opcode = first & 0x0F;
    } else {
      form = 1;
      opcode = first & 0x0F;
      const int type = (first & 0x30u) == 0x00u ? 0 : (first & 0x30u) == 0x10u ? 1 : 2;
      readOperand(type, operands[operandCount++]);
    }
  } else if (first < 0xE0u) {
    form = 3;
    opcode = first & 0x1F;
    const uint8_t typeByte = read8(pc_++);
    for (int i = 0; i < 4; ++i) {
      const int type = (typeByte >> (6 - i * 2)) & 0x03;
      if (type == 3) continue;
      if (operandCount >= 8) break;
      readOperand(type, operands[operandCount++]);
    }
  } else {
    form = 4;
    opcode = first & 0x1F;
    const uint8_t typeByte = read8(pc_++);
    uint8_t secondTypeByte = 0;
    int fields = 4;
    if (opcode == 0x0C || opcode == 0x1A) {
      secondTypeByte = read8(pc_++);
      fields = 8;
    }
    for (int i = 0; i < fields; ++i) {
      const uint8_t source = i < 4 ? typeByte : secondTypeByte;
      const int type = (source >> (6 - (i & 3) * 2)) & 0x03;
      if (type == 3) continue;
      if (operandCount >= 8) break;
      readOperand(type, operands[operandCount++]);
    }
  }

  if (form == 2 || form == 3) {
    switch (opcode) {
      case 0x08:
      case 0x09:
      case 0x0F:
      case 0x10:
      case 0x11:
      case 0x12:
      case 0x13:
      case 0x14:
      case 0x15:
      case 0x16:
      case 0x17:
      case 0x18:
      case 0x19:
        hasStore = true;
        break;
      default:
        break;
    }
  } else if (form == 1) {
    switch (opcode) {
      case 0x01:
      case 0x02:
      case 0x03:
      case 0x04:
      case 0x08:
      case 0x0E:
        hasStore = true;
        break;
      case 0x0F:
        hasStore = version_ <= 4;
        break;
      default:
        break;
    }
  } else if (form == 0) {
    switch (opcode) {
      case 0x05:
      case 0x06:
        hasStore = version_ >= 4;
        break;
      case 0x09:
        hasStore = version_ >= 5;
        break;
      default:
        break;
    }
  } else if (form == 4) {
    switch (opcode) {
      case 0x00:
      case 0x07:
      case 0x0C:
      case 0x16:
      case 0x17:
      case 0x18:
        hasStore = true;
        break;
      case 0x04:
        hasStore = version_ >= 5;
        break;
      default:
        break;
    }
  }

  if (hasStore) {
    storeVariableAddress = pc_;
    storeVariable = read8(pc_++);
  }
  return executeOpcode(form, opcode, operands, operandCount, hasStore, storeVariable, storeVariableAddress);
}

// --- opcodes ----------------------------------------------------------------

namespace {

int16_t signed16(const uint16_t value) { return static_cast<int16_t>(value); }

}  // namespace

RunStatus Machine::executeOpcode(const int form, const int opcode, const uint16_t* operands, const int operandCount,
                                 const bool hasStore, const int storeVariable, const uint32_t storeVariableAddress) {
  (void)storeVariableAddress;
  (void)form;
  (void)hasStore;

  if ((form == 2 || form == 3) && opcode >= 1 && opcode <= 28) {
    switch (opcode) {
      case 0x01: {
        bool condition = false;
        for (int i = 1; i < operandCount; ++i) {
          if (operands[0] == operands[i]) condition = true;
        }
        bool did = false;
        readBranch(condition, did);
        return status_;
      }
      case 0x02: {
        bool did = false;
        readBranch(signed16(operands[0]) < signed16(operands[1]), did);
        return status_;
      }
      case 0x03: {
        bool did = false;
        readBranch(signed16(operands[0]) > signed16(operands[1]), did);
        return status_;
      }
      case 0x04: {
        const int variable = operands[0];
        const uint16_t next = static_cast<uint16_t>(loadVariable(variable) - 1);
        storeVar(variable, next);
        bool did = false;
        readBranch(signed16(next) < signed16(operands[1]), did);
        return status_;
      }
      case 0x05: {
        const int variable = operands[0];
        const uint16_t next = static_cast<uint16_t>(loadVariable(variable) + 1);
        storeVar(variable, next);
        bool did = false;
        readBranch(signed16(next) > signed16(operands[1]), did);
        return status_;
      }
      case 0x06: {
        uint16_t parent = 0;
        const uint32_t entry = objectEntry(operands[0]);
        if (entry != 0) parent = version_ <= 3 ? read8(entry + 4) : read16(entry + 6);
        bool did = false;
        readBranch(parent == operands[1], did);
        return status_;
      }
      case 0x07: {
        bool did = false;
        readBranch((operands[0] & operands[1]) == operands[1], did);
        return status_;
      }
      case 0x08:
        storeVar(storeVariable, static_cast<uint16_t>(operands[0] | operands[1]));
        return status_;
      case 0x09:
        storeVar(storeVariable, static_cast<uint16_t>(operands[0] & operands[1]));
        return status_;
      case 0x0A:
      case 0x0B:
      case 0x0C: {
        const uint32_t entry = objectEntry(operands[0]);
        if (entry == 0) {
          bool did = false;
          if (opcode == 0x0A) readBranch(false, did);
          return status_;
        }
        const uint32_t attribute = operands[1];
        const uint32_t byteAddress = entry + attribute / 8;
        const uint8_t mask = static_cast<uint8_t>(0x80u >> (attribute & 7));
        if (opcode == 0x0A) {
          bool did = false;
          readBranch((read8(byteAddress) & mask) != 0, did);
        } else if (opcode == 0x0B) {
          write8(byteAddress, static_cast<uint8_t>(read8(byteAddress) | mask));
        } else {
          write8(byteAddress, static_cast<uint8_t>(read8(byteAddress) & ~mask));
        }
        return status_;
      }
      case 0x0D:
        storeVar(operands[0], operands[1]);
        return status_;
      case 0x0E: {
        const uint16_t object = operands[0];
        const uint16_t destination = operands[1];
        uint32_t sourceEntry = objectEntry(object);
        uint32_t destinationEntry = objectEntry(destination);
        if (sourceEntry == 0 || destinationEntry == 0) return status_;

        // V3 links are bytes after four attribute bytes; V4+ links are words
        // after six attribute bytes.
        auto parentOf = [&](const uint32_t entry) -> uint16_t {
          return version_ <= 3 ? read8(entry + 4) : read16(entry + 6);
        };
        auto siblingOf = [&](const uint32_t entry) -> uint16_t {
          return version_ <= 3 ? read8(entry + 5) : read16(entry + 8);
        };
        auto childOf = [&](const uint32_t entry) -> uint16_t {
          return version_ <= 3 ? read8(entry + 6) : read16(entry + 10);
        };
        auto setParent = [&](const uint32_t entry, const uint16_t value) {
          if (version_ <= 3) {
            write8(entry + 4, static_cast<uint8_t>(value));
          } else {
            write16(entry + 6, value);
          }
        };
        auto setSibling = [&](const uint32_t entry, const uint16_t value) {
          if (version_ <= 3) {
            write8(entry + 5, static_cast<uint8_t>(value));
          } else {
            write16(entry + 8, value);
          }
        };
        auto setChild = [&](const uint32_t entry, const uint16_t value) {
          if (version_ <= 3) {
            write8(entry + 6, static_cast<uint8_t>(value));
          } else {
            write16(entry + 10, value);
          }
        };

        const uint16_t oldParent = parentOf(sourceEntry);
        if (oldParent != 0) {
          const uint32_t oldEntry = objectEntry(oldParent);
          if (oldEntry != 0 && childOf(oldEntry) == object) {
            setChild(oldEntry, siblingOf(sourceEntry));
          } else if (oldEntry != 0) {
            uint16_t sibling = childOf(oldEntry);
            while (sibling != 0) {
              const uint32_t siblingEntry = objectEntry(sibling);
              if (siblingEntry == 0) break;
              if (siblingOf(siblingEntry) == object) {
                setSibling(siblingEntry, siblingOf(sourceEntry));
                break;
              }
              sibling = siblingOf(siblingEntry);
            }
          }
        }
        setParent(sourceEntry, destination);
        setSibling(sourceEntry, childOf(destinationEntry));
        setChild(destinationEntry, object);
        return status_;
      }
      case 0x0F: {
        const uint32_t address = operands[0] + 2u * operands[1];
        storeVar(storeVariable, read16(address));
        return status_;
      }
      case 0x10:
        storeVar(storeVariable, read8(operands[0] + operands[1]));
        return status_;
      case 0x11: {
        const uint32_t property = findProperty(operands[0], operands[1]);
        uint16_t value = property == 0 ? propertyDefault(operands[1]) : 0;
        if (property != 0) {
          value = propertyLength(property) == 1 ? read8(property) : read16(property);
        }
        storeVar(storeVariable, value);
        return status_;
      }
      case 0x12:
        storeVar(storeVariable, static_cast<uint16_t>(findProperty(operands[0], operands[1])));
        return status_;
      case 0x13: {
        const uint32_t table = propertyTable(operands[0]);
        uint16_t found = 0;
        if (table != 0) {
          const int nameWords = read8(table);
          uint32_t cursor = table + 1 + static_cast<uint32_t>(nameWords) * 2;
          int previous = 0;
          while (cursor < storySize_) {
            const uint8_t size = read8(cursor);
            if (size == 0) break;
            int number = 0;
            int length = 0;
            uint32_t header = 1;
            if (version_ <= 3) {
              number = size & 0x1F;
              length = (size / 32) + 1;
            } else if ((size & 0x80u) != 0) {
              number = size & 0x3F;
              const uint8_t lengthByte = read8(cursor + 1);
              length = lengthByte & 0x3F;
              if (length == 0) length = 64;
              header = 2;
            } else {
              number = size & 0x3F;
              length = (size & 0x40u) != 0 ? 2 : 1;
            }
            if (operands[1] == 0) {
              found = static_cast<uint16_t>(number);
              break;
            }
            if (previous == operands[1]) {
              found = static_cast<uint16_t>(number);
              break;
            }
            previous = number;
            cursor += header + static_cast<uint32_t>(length);
          }
        }
        storeVar(storeVariable, found);
        return status_;
      }
      case 0x14:
        storeVar(storeVariable, static_cast<uint16_t>(operands[0] + operands[1]));
        return status_;
      case 0x15:
        storeVar(storeVariable, static_cast<uint16_t>(operands[0] - operands[1]));
        return status_;
      case 0x16:
        storeVar(storeVariable,
                 static_cast<uint16_t>(static_cast<int16_t>(operands[0]) * static_cast<int16_t>(operands[1])));
        return status_;
      case 0x17: {
        const int16_t divisor = signed16(operands[1]);
        if (divisor == 0) {
          setError("Division by zero");
          return status_;
        }
        storeVar(storeVariable, static_cast<uint16_t>(static_cast<int16_t>(signed16(operands[0]) / divisor)));
        return status_;
      }
      case 0x18: {
        const int16_t divisor = signed16(operands[1]);
        if (divisor == 0) {
          setError("Division by zero");
          return status_;
        }
        storeVar(storeVariable, static_cast<uint16_t>(signed16(operands[0]) % divisor));
        return status_;
      }
      case 0x19:
        callRoutine(operands[0], operands + 1, operandCount - 1, storeVariable, false);
        return status_;
      case 0x1A:
        callRoutine(operands[0], operands + 1, operandCount - 1, 0, true);
        return status_;
      case 0x1B:
      case 0x1C:
        return status_;
      default:
        break;
    }
  }

  if (form == 1) {
    switch (opcode) {
      case 0x00: {
        bool did = false;
        readBranch(operands[0] == 0, did);
        return status_;
      }
      case 0x01:
      case 0x02: {
        const uint32_t entry = objectEntry(operands[0]);
        uint16_t value = 0;
        if (entry != 0) {
          value = opcode == 0x01 ? (version_ <= 3 ? read8(entry + 5) : read16(entry + 8))
                                 : (version_ <= 3 ? read8(entry + 6) : read16(entry + 10));
        }
        storeVar(storeVariable, value);
        bool did = false;
        readBranch(value != 0, did);
        return status_;
      }
      case 0x03: {
        const uint32_t entry = objectEntry(operands[0]);
        uint16_t value = 0;
        if (entry != 0) value = version_ <= 3 ? read8(entry + 4) : read16(entry + 6);
        storeVar(storeVariable, value);
        return status_;
      }
      case 0x04:
        storeVar(storeVariable, static_cast<uint16_t>(propertyLength(operands[0])));
        return status_;
      case 0x05:
        storeVar(operands[0], static_cast<uint16_t>(loadVariable(operands[0]) + 1));
        return status_;
      case 0x06:
        storeVar(operands[0], static_cast<uint16_t>(loadVariable(operands[0]) - 1));
        return status_;
      case 0x07:
        printText(operands[0]);
        return status_;
      case 0x08:
        callRoutine(operands[0], nullptr, 0, storeVariable, false);
        return status_;
      case 0x09: {
        const uint16_t object = operands[0];
        const uint32_t entry = objectEntry(object);
        if (entry == 0) return status_;
        const uint16_t parent = version_ <= 3 ? read8(entry + 4) : read16(entry + 6);
        if (parent != 0) {
          const uint32_t parentEntry = objectEntry(parent);
          const uint16_t child = version_ <= 3 ? read8(parentEntry + 6) : read16(parentEntry + 10);
          const uint16_t sibling = version_ <= 3 ? read8(entry + 5) : read16(entry + 8);
          if (child == object) {
            if (version_ <= 3) {
              write8(parentEntry + 6, static_cast<uint8_t>(sibling));
            } else {
              write16(parentEntry + 10, sibling);
            }
          } else {
            uint16_t current = child;
            while (current != 0) {
              const uint32_t currentEntry = objectEntry(current);
              if (currentEntry == 0) break;
              const uint16_t next = version_ <= 3 ? read8(currentEntry + 5) : read16(currentEntry + 8);
              if (next == object) {
                if (version_ <= 3) {
                  write8(currentEntry + 5, static_cast<uint8_t>(sibling));
                } else {
                  write16(currentEntry + 8, sibling);
                }
                break;
              }
              current = next;
            }
          }
        }
        if (version_ <= 3) {
          write8(entry + 4, 0);
          write8(entry + 5, 0);
        } else {
          write16(entry + 6, 0);
          write16(entry + 8, 0);
        }
        return status_;
      }
      case 0x0A: {
        char name[256];
        objectName(operands[0], name, sizeof(name));
        printCString(name);
        return status_;
      }
      case 0x0B:
        returnValue(operands[0]);
        return status_;
      case 0x0C:
        pc_ = static_cast<uint32_t>(static_cast<int32_t>(pc_) + signed16(operands[0]) - 2);
        return status_;
      case 0x0D: {
        uint32_t address = operands[0];
        if (version_ == 3) {
          address *= 2;
        } else if (version_ == 4 || version_ == 5) {
          address *= 4;
        } else {
          address *= 8;
        }
        printText(address);
        return status_;
      }
      case 0x0E:
        storeVar(storeVariable, loadVariable(operands[0]));
        return status_;
      case 0x0F:
        if (version_ <= 4) {
          storeVar(storeVariable, static_cast<uint16_t>(~operands[0]));
        } else {
          callRoutine(operands[0], nullptr, 0, 0, true);
        }
        return status_;
      default:
        break;
    }
  }

  if (form == 0) {
    switch (opcode) {
      case 0x00:
        returnValue(1);
        return status_;
      case 0x01:
        returnValue(0);
        return status_;
      case 0x02:
      case 0x03: {
        char text[512];
        const uint32_t after = decodeText(pc_, text, sizeof(text));
        printCString(text);
        pc_ = after;
        if (opcode == 0x03) {
          printChar(13);
          returnValue(1);
        }
        return status_;
      }
      case 0x04:
        return status_;
      case 0x05: {
        if (version_ <= 3) {
          const uint32_t savedPc = pc_;
          bool saved = false;
          if (host_ != nullptr && saveScratch_ != nullptr) {
            const size_t bytes = saveImage(saveScratch_, saveScratchCapacity_, savedPc);
            if (bytes != 0) saved = host_->writeSave(saveScratch_, bytes, false);
          }
          bool did = false;
          readBranch(saved, did);
        } else {
          bool saved = false;
          if (host_ != nullptr && saveScratch_ != nullptr) {
            const size_t bytes = saveImage(saveScratch_, saveScratchCapacity_, storeVariableAddress);
            if (bytes != 0) saved = host_->writeSave(saveScratch_, bytes, false);
          }
          storeVar(storeVariable, saved ? 1 : 0);
        }
        return status_;
      }
      case 0x06: {
        if (version_ <= 3) {
          bool restored = false;
          if (host_ != nullptr && saveScratch_ != nullptr) {
            size_t bytes = 0;
            if (host_->readSave(saveScratch_, saveScratchCapacity_, bytes, false)) {
              restored = restoreImage(saveScratch_, bytes);
            }
          }
          if (!restored) {
            bool did = false;
            readBranch(false, did);
          }
        } else {
          bool restored = false;
          if (host_ != nullptr && saveScratch_ != nullptr) {
            size_t bytes = 0;
            if (host_->readSave(saveScratch_, saveScratchCapacity_, bytes, false)) {
              restored = restoreImage(saveScratch_, bytes);
            }
          }
          if (!restored) storeVar(storeVariable, 0);
        }
        return status_;
      }
      case 0x07:
        if (dynamic_ != nullptr) {
          if (source_ == nullptr || !source_->read(0, dynamic_, staticBase_)) {
            setError("Could not read the story file");
            return status_;
          }
        } else if (story_ != nullptr && pristine_ != nullptr) {
          std::memcpy(story_, pristine_, staticBase_);
        }
        resetState();
        applyInterpreterHeader();
        pc_ = initialPc_;
        return status_;
      case 0x08:
        returnValue(popStack());
        return status_;
      case 0x09:
        if (version_ <= 4) {
          popStack();
        } else {
          storeVar(storeVariable, 0);
        }
        return status_;
      case 0x0A:
        status_ = RunStatus::Quit;
        return status_;
      case 0x0B:
        printChar(13);
        return status_;
      case 0x0C:
        return status_;
      case 0x0D: {
        // The checksum is over the story as loaded. Dynamic memory changes as
        // the game runs, so the original bytes answer for that range.
        uint32_t sum = 0;
        for (size_t i = 0x40; i < staticBase_; ++i) sum += originalByte(static_cast<uint32_t>(i));
        for (size_t i = staticBase_; i < storySize_; ++i) sum += originalByte(static_cast<uint32_t>(i));
        bool did = false;
        readBranch(static_cast<uint16_t>(sum) == read16(kHeaderChecksum), did);
        return status_;
      }
      case 0x0E:
        setError("Illegal opcode");
        return status_;
      case 0x0F: {
        // The story is not known to be a pirate copy. Taking this branch is
        // what makes some releases print their anti-piracy notice.
        bool did = false;
        readBranch(false, did);
        return status_;
      }
      default:
        break;
    }
  }

  if (form != 4) {
    setError("Unsupported opcode");
    return status_;
  }

  // Variable form.
  switch (opcode) {
    case 0x00:
      callRoutine(operands[0], operands + 1, operandCount - 1, storeVariable, false);
      return status_;
    case 0x01:
      write16(operands[0] + 2u * operands[1], operands[2]);
      return status_;
    case 0x02:
      write8(operands[0] + operands[1], static_cast<uint8_t>(operands[2]));
      return status_;
    case 0x03: {
      const uint32_t property = findProperty(operands[0], operands[1]);
      if (property == 0) return status_;
      if (propertyLength(property) == 1) {
        write8(property, static_cast<uint8_t>(operands[2]));
      } else {
        write16(property, operands[2]);
      }
      return status_;
    }
    case 0x04: {
      inputInstructionPc_ = currentInstructionPc_;
      inputTextAddress_ = operands[0];
      inputParseAddress_ = operandCount > 1 ? operands[1] : 0;
      inputDictionaryAddress_ = 0;
      inputStoreVariable_ = version_ >= 5 ? storeVariable : -1;
      waiting_ = WaitState::Line;
      return RunStatus::NeedLine;
    }
    case 0x05:
      printChar(static_cast<uint8_t>(operands[0]));
      return status_;
    case 0x06: {
      char number[16];
      std::snprintf(number, sizeof(number), "%d", static_cast<int>(signed16(operands[0])));
      printCString(number);
      return status_;
    }
    case 0x07: {
      const int16_t value = signed16(operands[0]);
      uint16_t result = 0;
      if (value == 0) {
        randomState_ = randomState_ * 1103515245u + 12345u;
        result = 0;
      } else if (value > 0) {
        randomState_ = randomState_ * 1103515245u + 12345u;
        const uint32_t range = static_cast<uint32_t>(value);
        result = static_cast<uint16_t>(1 + (randomState_ % range));
      } else {
        randomState_ = static_cast<uint32_t>(-value) != 0 ? static_cast<uint32_t>(-value) : 1;
        result = 0;
      }
      storeVar(storeVariable, result);
      return status_;
    }
    case 0x08:
      pushStack(operands[0]);
      return status_;
    case 0x09:
      storeVar(operands[0], popStack());
      return status_;
    case 0x0A: {
      const int height = std::min<int>(operands[0], kUpperRows);
      upperHeight_ = std::max(0, height);
      if (version_ == 3) clearUpper();
      upperRow_ = 0;
      upperColumn_ = 0;
      return status_;
    }
    case 0x0B:
      window_ = operands[0] == 1 ? Window::Upper : Window::Lower;
      if (window_ == Window::Upper) {
        if (upperHeight_ <= 0) upperHeight_ = 1;
        // Selecting the upper window always puts its cursor back at (1,1).
        upperRow_ = 0;
        upperColumn_ = 0;
      }
      return status_;
    case 0x0C:
      callRoutine(operands[0], operands + 1, operandCount - 1, storeVariable, false);
      return status_;
    case 0x0D: {
      const int window = signed16(operands[0]);
      if (window == 0) {
        clearTranscript();
      } else if (window == 1) {
        clearUpper();
      } else if (window == -1 || window == -2) {
        clearTranscript();
        clearUpper();
        if (window == -1) {
          upperHeight_ = 0;
          window_ = Window::Lower;
        }
      }
      return status_;
    }
    case 0x0E:
      if (operands[0] == 1 && window_ == Window::Upper && upperRow_ >= 0 && upperRow_ < upperHeight_ &&
          upperRow_ < kUpperRows) {
        const int start = upperColumn_;
        if (start < kUpperCols) {
          std::memset(upper_[upperRow_] + start, ' ', static_cast<size_t>(kUpperCols - start));
          upper_[upperRow_][kUpperCols] = '\0';
          upperLength_[upperRow_] = kUpperCols;
        }
      }
      return status_;
    case 0x0F: {
      if (window_ != Window::Upper) return status_;
      const int line = signed16(operands[0]);
      const int column = signed16(operands[1]);
      if (line > 0) {
        // Some games move the cursor below the current split expecting the
        // interpreter to grow the upper window, so do that rather than
        // clipping the menu they are about to draw.
        if (line > upperHeight_ && line <= kUpperRows) upperHeight_ = line;
        upperRow_ = std::clamp<int>(line - 1, 0, kUpperRows - 1);
        upperColumn_ = std::clamp<int>(column > 0 ? column - 1 : 0, 0, kUpperCols - 1);
      }
      return status_;
    }
    case 0x10:
      write16(operands[0], static_cast<uint16_t>(upperRow_ + 1));
      write16(operands[0] + 2, static_cast<uint16_t>(upperColumn_ + 1));
      return status_;
    case 0x11:
      textStyle_ = operands[0];
      return status_;
    case 0x12:
      return status_;
    case 0x13: {
      const int stream = signed16(operands[0]);
      if (stream == 1) {
        screenStream_ = true;
      } else if (stream == -1) {
        screenStream_ = false;
      } else if (stream == 2) {
        transcriptStream_ = true;
      } else if (stream == -2) {
        transcriptStream_ = false;
      } else if (stream == 3) {
        memoryStreamAddress_ = operands[1];
        memoryStreamCount_ = 0;
        // V6's optional width is formatted-text justification; these
        // versions write ordinary characters.
        if (memoryStreamAddress_ + 1 < staticBase_) write16(memoryStreamAddress_, 0);
      } else if (stream == -3) {
        memoryStreamAddress_ = 0;
      }
      return status_;
    }
    case 0x14:
      return status_;
    case 0x15:
      return status_;
    case 0x16:
      inputInstructionPc_ = currentInstructionPc_;
      inputStoreVariable_ = storeVariable;
      waiting_ = WaitState::Character;
      return RunStatus::NeedChar;
    case 0x17: {
      const uint16_t value = operands[0];
      const uint32_t table = operands[1];
      const int count = operands[2];
      const uint16_t form = operandCount > 3 ? operands[3] : 0x82;
      const bool words = (form & 0x80u) != 0;
      const int stride = form & 0x7F;
      uint32_t found = 0;
      for (int i = 0; i < count; ++i) {
        const uint32_t address = table + static_cast<uint32_t>(i) * static_cast<uint32_t>(stride);
        const uint16_t candidate = words ? read16(address) : read8(address);
        if (candidate == value) {
          found = address;
          break;
        }
      }
      storeVar(storeVariable, static_cast<uint16_t>(found));
      bool did = false;
      readBranch(found != 0, did);
      return status_;
    }
    case 0x18:
      storeVar(storeVariable, static_cast<uint16_t>(~operands[0]));
      return status_;
    case 0x19:
      callRoutine(operands[0], operands + 1, operandCount - 1, 0, true);
      return status_;
    case 0x1A:
      callRoutine(operands[0], operands + 1, operandCount - 1, 0, true);
      return status_;
    case 0x1B: {
      const uint32_t dictionary = operandCount > 2 ? operands[2] : 0;
      const bool skipUnknown = operandCount > 3 && operands[3] != 0;
      tokenise(operands[0], operands[1], dictionary, skipUnknown);
      return status_;
    }
    case 0x1C: {
      const uint32_t text = operands[0];
      const int length = operands[1];
      const int from = operands[2];
      const uint32_t coded = operands[3];
      char buffer[16];
      int used = 0;
      for (int i = 0; i < length && used < static_cast<int>(sizeof(buffer) - 1); ++i) {
        buffer[used++] = static_cast<char>(read8(text + static_cast<uint32_t>(from) + static_cast<uint32_t>(i)));
      }
      buffer[used] = '\0';
      uint8_t encoded[6] = {};
      if (encodeDictionaryWord(buffer, used, encoded, sizeof(encoded))) {
        const int bytes = version_ <= 3 ? 4 : 6;
        for (int i = 0; i < bytes; ++i) write8(coded + static_cast<uint32_t>(i), encoded[i]);
      }
      return status_;
    }
    case 0x1D: {
      const uint32_t first = operands[0];
      const uint32_t second = operands[1];
      const int signedSize = signed16(operands[2]);
      const uint32_t length = static_cast<uint32_t>(signedSize < 0 ? -signedSize : signedSize);
      if (second == 0) {
        for (uint32_t i = 0; i < length; ++i) write8(first + i, 0);
      } else if (signedSize > 0 && second > first && second < first + length) {
        for (int i = static_cast<int>(length) - 1; i >= 0; --i) {
          write8(second + static_cast<uint32_t>(i), read8(first + static_cast<uint32_t>(i)));
        }
      } else {
        for (uint32_t i = 0; i < length; ++i) write8(second + i, read8(first + i));
      }
      return status_;
    }
    case 0x1E: {
      // The table is a byte array of ZSCII characters, not a Z-string.
      const uint32_t table = operands[0];
      const int width = operands[1];
      const int height = operandCount > 2 ? operands[2] : 1;
      const int skip = operandCount > 3 ? operands[3] : 0;
      uint32_t cursor = table;
      const int startColumn = upperColumn_;
      for (int row = 0; row < height; ++row) {
        if (row > 0) {
          if (window_ == Window::Upper && upperHeight_ > 0) {
            upperRow_ = upperRow_ + 1;
            upperColumn_ = startColumn;
          } else {
            printChar(13);
          }
        }
        for (int column = 0; column < width; ++column) {
          printChar(read8(cursor++));
        }
        cursor += static_cast<uint32_t>(std::max(0, skip));
      }
      return status_;
    }
    case 0x1F: {
      const int argument = operands[0];
      const bool supplied = frameCount_ > 0 && argument >= 1 && argument <= 8 &&
                            (frames_[frameCount_ - 1].suppliedArgs & static_cast<uint8_t>(1u << (argument - 1))) != 0;
      bool did = false;
      readBranch(supplied, did);
      return status_;
    }
    default:
      break;
  }

  setError("Unsupported opcode");
  return status_;
}

RunStatus Machine::executeExtended(const int opcode, const uint16_t* operands, const int operandCount,
                                   const bool hasStore, const int storeVariable, const uint32_t storeVariableAddress) {
  (void)operandCount;
  switch (opcode) {
    case 0x00: {
      bool saved = false;
      if (host_ != nullptr && saveScratch_ != nullptr) {
        const size_t bytes = saveImage(saveScratch_, saveScratchCapacity_, storeVariableAddress);
        if (bytes != 0) saved = host_->writeSave(saveScratch_, bytes, false);
      }
      if (hasStore) storeVar(storeVariable, saved ? 1 : 0);
      return status_;
    }
    case 0x01: {
      bool restored = false;
      if (host_ != nullptr && saveScratch_ != nullptr) {
        size_t bytes = 0;
        if (host_->readSave(saveScratch_, saveScratchCapacity_, bytes, false)) {
          restored = restoreImage(saveScratch_, bytes);
        }
      }
      if (!restored && hasStore) storeVar(storeVariable, 0);
      return status_;
    }
    case 0x02: {
      const int places = signed16(operands[1]);
      uint16_t value = 0;
      if (places >= 0) {
        value = places >= 16 ? 0 : static_cast<uint16_t>(operands[0] << places);
      } else {
        const int shift = -places;
        value = shift >= 16 ? 0 : static_cast<uint16_t>(operands[0] >> shift);
      }
      storeVar(storeVariable, value);
      return status_;
    }
    case 0x03: {
      const int places = signed16(operands[1]);
      uint16_t value = 0;
      if (places >= 0) {
        value = places >= 16 ? 0 : static_cast<uint16_t>(operands[0] << places);
      } else {
        const int shift = -places;
        value = shift >= 16 ? (signed16(operands[0]) < 0 ? 0xFFFF : 0)
                            : static_cast<uint16_t>(signed16(operands[0]) >> shift);
      }
      storeVar(storeVariable, value);
      return status_;
    }
    case 0x04: {
      const int font = operands[0];
      if (font == 0) {
        storeVar(storeVariable, currentFont_);
      } else if (font == 1) {
        currentFont_ = 1;
        storeVar(storeVariable, 1);
      } else {
        storeVar(storeVariable, 0);
      }
      return status_;
    }
    case 0x05:
    case 0x07:
    case 0x08:
    case 0x0E:
    case 0x0F:
    case 0x10:
    case 0x11:
    case 0x12:
    case 0x13:
    case 0x14:
    case 0x15:
    case 0x16:
    case 0x17:
    case 0x18:
    case 0x19:
    case 0x1A:
    case 0x1B:
    case 0x1C:
    case 0x1D:
      return status_;
    case 0x06:
      return status_;
    case 0x09:
    case 0x0A:
      if (hasStore) storeVar(storeVariable, 0);
      return status_;
    case 0x0B: {
      const char c = approxUnicode(operands[0]);
      printChar(static_cast<uint8_t>(c));
      return status_;
    }
    case 0x0C: {
      const uint16_t character = operands[0];
      storeVar(storeVariable, character >= 32 && character <= 126 ? 3 : 0);
      return status_;
    }
    case 0x0D:
      return status_;
    default:
      if (hasStore) storeVar(storeVariable, 0);
      return status_;
  }
}

// --- run --------------------------------------------------------------------

RunStatus Machine::run(const uint32_t maxSteps) {
  if (!loaded()) return RunStatus::Error;
  if (status_ == RunStatus::Error) return status_;
  for (uint32_t step = 0; step < maxSteps; ++step) {
    if (waiting_ != WaitState::None) {
      return waiting_ == WaitState::Line ? RunStatus::NeedLine : RunStatus::NeedChar;
    }
    if (status_ != RunStatus::Ok) return status_;
    if (pc_ >= storySize_) {
      setError("Program counter left the story");
      return status_;
    }
    const RunStatus result = execute();
    if (result != RunStatus::Ok) return result;
  }
  setError("Story did not yield");
  return status_;
}

RunStatus Machine::submitLine(const char* line) {
  if (waiting_ != WaitState::Line) {
    return waiting_ == WaitState::Character ? RunStatus::NeedChar : status_;
  }
  writeInputBuffer(inputTextAddress_, line);
  if (version_ >= 5 && inputParseAddress_ != 0) {
    tokenise(inputTextAddress_, inputParseAddress_, 0, false);
    if (inputStoreVariable_ >= 0) storeVar(inputStoreVariable_, 13);
  } else if (version_ <= 4 && inputParseAddress_ != 0) {
    tokenise(inputTextAddress_, inputParseAddress_, 0, false);
  }
  echoInput(line);
  waiting_ = WaitState::None;
  return run();
}

RunStatus Machine::submitChar(const char character) {
  if (waiting_ != WaitState::Character) return status_;
  if (inputStoreVariable_ >= 0) storeVar(inputStoreVariable_, static_cast<uint8_t>(character));
  waiting_ = WaitState::None;
  return run();
}

// --- Quetzal ----------------------------------------------------------------

size_t Machine::maxSaveBytes() const {
  const size_t frames = static_cast<size_t>(kMaxFrames) * (3 + 1 + 1 + 1 + 2 + kMaxLocals * 2 + kMaxEval * 2);
  return staticBase_ + frames + 128;
}

size_t Machine::saveImage(uint8_t* out, const size_t capacity, const uint32_t savedPc) const {
  const uint8_t* dynamic = dynamicBytes();
  if (out == nullptr || dynamic == nullptr) return 0;
  size_t position = 0;
  putAscii(out, capacity, position, "FORM");
  const size_t formSizePosition = position;
  put32(out, capacity, position, 0);
  putAscii(out, capacity, position, "IFZS");

  putAscii(out, capacity, position, "IFhd");
  put32(out, capacity, position, 13);
  put16(out, capacity, position, read16(kHeaderRelease));
  for (uint32_t i = 0; i < 6; ++i) put8(out, capacity, position, read8(kHeaderSerial + i));
  put16(out, capacity, position, read16(kHeaderChecksum));
  put24(out, capacity, position, savedPc == UINT32_MAX ? pc_ : savedPc);
  put8(out, capacity, position, 0);

  putAscii(out, capacity, position, "UMem");
  put32(out, capacity, position, static_cast<uint32_t>(staticBase_));
  putBytes(out, capacity, position, dynamic, staticBase_);
  if (staticBase_ & 1u) put8(out, capacity, position, 0);

  const size_t stacksStart = position;
  putAscii(out, capacity, position, "Stks");
  const size_t stacksLengthPosition = position;
  put32(out, capacity, position, 0);
  const size_t stacksDataStart = position;

  // Dummy frame.
  put24(out, capacity, position, 0);
  put8(out, capacity, position, 0);
  put8(out, capacity, position, 0);
  put8(out, capacity, position, 0);
  put16(out, capacity, position, 0);

  for (int i = 0; i < frameCount_; ++i) {
    const Frame& frame = frames_[i];
    put24(out, capacity, position, frame.returnPc);
    put8(out, capacity, position,
         static_cast<uint8_t>((frame.discardResult ? 0x10u : 0u) | (frame.localCount & 0x0Fu)));
    put8(out, capacity, position, frame.storeVar);
    put8(out, capacity, position, frame.suppliedArgs);
    put16(out, capacity, position, static_cast<uint16_t>(frame.stackPointer));
    for (int local = 0; local < frame.localCount; ++local) put16(out, capacity, position, frame.locals[local]);
    for (int stack = 0; stack < frame.stackPointer; ++stack) put16(out, capacity, position, frame.stack[stack]);
  }

  const size_t stacksLength = position - stacksDataStart;
  if (stacksLength != 0 && stacksLengthPosition + 3 < capacity) {
    out[stacksLengthPosition] = static_cast<uint8_t>(stacksLength >> 24);
    out[stacksLengthPosition + 1] = static_cast<uint8_t>(stacksLength >> 16);
    out[stacksLengthPosition + 2] = static_cast<uint8_t>(stacksLength >> 8);
    out[stacksLengthPosition + 3] = static_cast<uint8_t>(stacksLength);
  }
  (void)stacksStart;
  if (stacksLength & 1u) put8(out, capacity, position, 0);

  if (position > capacity) return 0;
  const size_t formSize = position - 8;
  out[formSizePosition] = static_cast<uint8_t>(formSize >> 24);
  out[formSizePosition + 1] = static_cast<uint8_t>(formSize >> 16);
  out[formSizePosition + 2] = static_cast<uint8_t>(formSize >> 8);
  out[formSizePosition + 3] = static_cast<uint8_t>(formSize);
  return position;
}

bool Machine::parseImage(const uint8_t* data, const size_t size, uint32_t& savedPc, const bool applyRestore) {
  if (data == nullptr || size < 12) return false;
  if (std::memcmp(data, "FORM", 4) != 0 || std::memcmp(data + 8, "IFZS", 4) != 0) return false;

  bool haveHeader = false;
  bool haveMemory = false;
  bool haveStacks = false;
  const uint8_t* memorySource = nullptr;
  size_t memoryLength = 0;
  bool memoryCompressed = false;
  const uint8_t* stacksData = nullptr;
  size_t stacksLength = 0;
  savedPc = 0;
  int restoredCount = 0;

  size_t position = 12;
  while (position + 8 <= size) {
    const uint8_t* id = data + position;
    const uint32_t length = get32(data, size, position + 4);
    const size_t body = position + 8;
    if (body + length > size) return false;
    if (std::memcmp(id, "IFhd", 4) == 0) {
      if (length < 13) return false;
      if (get16(data, size, body) != read16(kHeaderRelease)) return false;
      for (uint32_t i = 0; i < 6; ++i) {
        if (data[body + 2 + i] != read8(kHeaderSerial + i)) return false;
      }
      if (get16(data, size, body + 8) != read16(kHeaderChecksum)) return false;
      savedPc = (static_cast<uint32_t>(data[body + 10]) << 16) | (static_cast<uint32_t>(data[body + 11]) << 8) |
                data[body + 12];
      if (savedPc >= storySize_) return false;
      haveHeader = true;
    } else if (std::memcmp(id, "UMem", 4) == 0) {
      if (length != staticBase_) return false;
      // Validation only; memory is written after every chunk checks out.
      memorySource = data + body;
      memoryLength = length;
      memoryCompressed = false;
      haveMemory = true;
    } else if (std::memcmp(id, "CMem", 4) == 0) {
      if (pristine_ == nullptr && source_ == nullptr) return false;
      memorySource = data + body;
      memoryLength = length;
      memoryCompressed = true;
      haveMemory = true;
    } else if (std::memcmp(id, "Stks", 4) == 0) {
      size_t cursor = body;
      const size_t end = body + length;
      bool first = true;
      while (cursor + 8 <= end) {
        const uint8_t flags = data[cursor + 3];
        const int stackCount = get16(data, size, cursor + 6);
        const int localCount = flags & 0x0F;
        cursor += 8;
        const size_t needed = static_cast<size_t>(localCount) * 2u + static_cast<size_t>(stackCount) * 2u;
        if (cursor + needed > end) return false;
        if (!first && restoredCount++ >= kMaxFrames) return false;
        first = false;
        cursor += needed;
      }
      stacksData = data + body;
      stacksLength = length;
      haveStacks = true;
    }
    position = body + length + (length & 1u);
  }

  if (!haveHeader || !haveMemory || !haveStacks || restoredCount <= 0) return false;
  if (savedPc >= storySize_) return false;

  // Everything validated. Only now touch the running machine: a rejected
  // restore leaves the game exactly as it was.
  uint8_t* dynamic = dynamicBytesMutable();
  if (dynamic == nullptr) return false;
  if (!memoryCompressed) {
    std::memcpy(dynamic, memorySource, staticBase_);
  } else {
    size_t produced = 0;
    size_t read = 0;
    while (produced < staticBase_ && read < memoryLength) {
      const uint8_t byte = memorySource[read++];
      if (byte != 0) {
        dynamic[produced] = static_cast<uint8_t>(byte ^ originalByte(static_cast<uint32_t>(produced)));
        ++produced;
      } else {
        if (read >= memoryLength) break;
        const int runLength = memorySource[read++] + 1;
        for (int i = 0; i < runLength && produced < staticBase_; ++i) {
          dynamic[produced] = originalByte(static_cast<uint32_t>(produced));
          ++produced;
        }
      }
    }
    while (produced < staticBase_) {
      dynamic[produced] = originalByte(static_cast<uint32_t>(produced));
      ++produced;
    }
  }
  {
    size_t cursor = 0;
    bool first = true;
    int applied = 0;
    while (cursor + 8 <= stacksLength && applied < restoredCount) {
      const uint8_t* entry = stacksData + cursor;
      const uint32_t returnPc = (static_cast<uint32_t>(entry[0]) << 16) |
                                (static_cast<uint32_t>(entry[1]) << 8) | entry[2];
      const uint8_t flags = entry[3];
      const uint8_t storeVar = entry[4];
      const uint8_t supplied = entry[5];
      const int stackCount = get16(stacksData, stacksLength, cursor + 6);
      const int localCount = flags & 0x0F;
      cursor += 8;
      if (!first) {
        Frame& frame = frames_[applied++];
        frame = Frame{};
        frame.returnPc = returnPc;
        frame.discardResult = (flags & 0x10u) != 0;
        frame.localCount = static_cast<uint8_t>(localCount);
        frame.storeVar = storeVar;
        frame.suppliedArgs = supplied;
        frame.stackPointer = stackCount > kMaxEval ? kMaxEval : stackCount;
        for (int i = 0; i < localCount && i < kMaxLocals; ++i) {
          frame.locals[i] = get16(stacksData, stacksLength, cursor + static_cast<size_t>(i) * 2);
        }
        const size_t stackBase = cursor + static_cast<size_t>(localCount) * 2;
        for (int i = 0; i < frame.stackPointer; ++i) {
          frame.stack[i] = get16(stacksData, stacksLength, stackBase + static_cast<size_t>(i) * 2);
        }
      }
      first = false;
      cursor += static_cast<size_t>(localCount) * 2u + static_cast<size_t>(stackCount) * 2u;
    }
    if (applied != restoredCount) return false;
    frameCount_ = applied;
  }
  status_ = RunStatus::Ok;
  if (applyRestore) {
    if (!applyResume(savedPc)) return false;
  }
  return true;
}

bool Machine::applyResume(const uint32_t savedPc) {
  if (version_ <= 3) {
    pc_ = savedPc;
    bool did = false;
    readBranch(true, did);
    return status_ == RunStatus::Ok;
  }
  pc_ = savedPc;
  const int variable = read8(pc_++);
  storeVar(variable, 2);
  return status_ == RunStatus::Ok;
}

bool Machine::restoreImage(const uint8_t* data, const size_t size) {
  uint32_t savedPc = 0;
  if (!parseImage(data, size, savedPc, true)) return false;
  return true;
}

bool Machine::autoSave() {
  if (host_ == nullptr || saveScratch_ == nullptr || saveScratchCapacity_ < 64) return false;
  uint8_t* buffer = saveScratch_;
  size_t position = 0;
  putAscii(buffer, saveScratchCapacity_, position, "CRZA");
  put8(buffer, saveScratchCapacity_, position, 2);
  put8(buffer, saveScratchCapacity_, position, static_cast<uint8_t>(waiting_));
  put16(buffer, saveScratchCapacity_, position, 0);
  const uint32_t resumePc = waiting_ != WaitState::None ? inputInstructionPc_ : pc_;
  put32(buffer, saveScratchCapacity_, position, inputTextAddress_);
  put32(buffer, saveScratchCapacity_, position, inputParseAddress_);
  put32(buffer, saveScratchCapacity_, position, inputDictionaryAddress_);
  put32(buffer, saveScratchCapacity_, position, static_cast<uint32_t>(inputStoreVariable_));
  put32(buffer, saveScratchCapacity_, position, resumePc);
  if (saveScratchCapacity_ < 32) return false;
  const size_t imageLength = saveImage(buffer + 32, saveScratchCapacity_ - 32, resumePc);
  if (imageLength == 0) return false;
  buffer[position] = static_cast<uint8_t>(imageLength >> 24);
  buffer[position + 1] = static_cast<uint8_t>(imageLength >> 16);
  buffer[position + 2] = static_cast<uint8_t>(imageLength >> 8);
  buffer[position + 3] = static_cast<uint8_t>(imageLength);
  position += 4 + imageLength;
  // Keep the screen too when the scratch block has room, so resuming shows the
  // conversation and upper window. Format 1 omits the screen and still restores
  // the story state on the smaller X4 scratch block.
  const size_t screenBytes = 4u + transcriptLength_ + 1u + 1u + 4u + 4u + 1u + sizeof(upper_);
  if (position + screenBytes <= saveScratchCapacity_) {
    put32(buffer, saveScratchCapacity_, position, static_cast<uint32_t>(transcriptLength_));
    putBytes(buffer, saveScratchCapacity_, position, reinterpret_cast<const uint8_t*>(transcript_), transcriptLength_);
    put8(buffer, saveScratchCapacity_, position, transcriptTrimmed_ ? 1 : 0);
    put8(buffer, saveScratchCapacity_, position, static_cast<uint8_t>(upperHeight_));
    put32(buffer, saveScratchCapacity_, position, static_cast<uint32_t>(upperRow_));
    put32(buffer, saveScratchCapacity_, position, static_cast<uint32_t>(upperColumn_));
    put8(buffer, saveScratchCapacity_, position, static_cast<uint8_t>(window_));
    putBytes(buffer, saveScratchCapacity_, position, reinterpret_cast<const uint8_t*>(upper_), sizeof(upper_));
  } else {
    buffer[4] = 1;
  }
  if (position > saveScratchCapacity_) return false;
  return host_->writeSave(buffer, position, true);
}

bool Machine::autoRestore() {
  if (host_ == nullptr || saveScratch_ == nullptr) return false;
  size_t bytes = 0;
  if (!host_->readSave(saveScratch_, saveScratchCapacity_, bytes, true)) return false;
  if (bytes < 32 || std::memcmp(saveScratch_, "CRZA", 4) != 0) return false;
  const uint8_t format = saveScratch_[4];
  if (format != 1 && format != 2) return false;
  const uint8_t wait = saveScratch_[5];
  const uint32_t textAddress = get32(saveScratch_, bytes, 8);
  const uint32_t parseAddress = get32(saveScratch_, bytes, 12);
  const uint32_t dictionaryAddress = get32(saveScratch_, bytes, 16);
  const uint32_t storeVariable = get32(saveScratch_, bytes, 20);
  const uint32_t resumePc = get32(saveScratch_, bytes, 24);
  const uint32_t imageLength = get32(saveScratch_, bytes, 28);
  if (imageLength == 0 || 32u + imageLength > bytes) return false;
  size_t screenPosition = 32u + imageLength;
  uint32_t screenTranscriptLength = 0;
  if (format >= 2) {
    if (screenPosition + 4 > bytes) return false;
    screenTranscriptLength = get32(saveScratch_, bytes, screenPosition);
    screenPosition += 4;
    const size_t screenBytes = 1 + 1 + 4 + 4 + 1 + sizeof(upper_);
    if (screenTranscriptLength >= kTranscriptCap || screenPosition + screenTranscriptLength + screenBytes > bytes) {
      return false;
    }
  }
  uint32_t savedPc = 0;
  if (!parseImage(saveScratch_ + 32, imageLength, savedPc, false)) return false;
  if (format >= 2) {
    size_t position = screenPosition;
    std::memcpy(transcript_, saveScratch_ + position, screenTranscriptLength);
    transcript_[screenTranscriptLength] = '\0';
    transcriptLength_ = screenTranscriptLength;
    position += screenTranscriptLength;
    transcriptTrimmed_ = saveScratch_[position++] != 0;
    upperHeight_ = std::clamp<int>(saveScratch_[position++], 0, kUpperRows);
    upperRow_ = std::clamp<int>(static_cast<int32_t>(get32(saveScratch_, bytes, position)), 0, kUpperRows - 1);
    position += 4;
    upperColumn_ = std::clamp<int>(static_cast<int32_t>(get32(saveScratch_, bytes, position)), 0, kUpperCols - 1);
    position += 4;
    window_ = saveScratch_[position++] == 1 ? Window::Upper : Window::Lower;
    std::memcpy(upper_, saveScratch_ + position, sizeof(upper_));
  }
  pc_ = resumePc;
  inputTextAddress_ = textAddress;
  inputParseAddress_ = parseAddress;
  inputDictionaryAddress_ = dictionaryAddress;
  inputStoreVariable_ = static_cast<int>(static_cast<int32_t>(storeVariable));
  (void)wait;
  // Resume at the read instruction with no wait latched: run() re-executes it,
  // which re-reads its operands and asks for a command again. Latching the wait
  // here would make the next submitLine resume after an instruction that never
  // ran.
  waiting_ = WaitState::None;
  inputInstructionPc_ = resumePc;
  status_ = RunStatus::Ok;
  return true;
}

}  // namespace zmachine
