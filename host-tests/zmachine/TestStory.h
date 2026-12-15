#pragma once

// Builds the small story files the Z-machine tests run. Everything is
// generated here, so no copyrighted story file is stored in the tree.

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace zmtest {

constexpr uint32_t kAbbrevTable = 0x40;
constexpr uint32_t kObjectTable = 0x100;
constexpr uint32_t kGlobals = 0x400;
constexpr uint32_t kDictionary = 0x500;
constexpr uint32_t kPropertyTables = 0x600;
constexpr uint32_t kDynamicEnd = 0x800;
constexpr uint32_t kCode = 0x1000;

inline void put8(std::vector<uint8_t>& data, const uint32_t address, const uint8_t value) {
  if (address >= data.size()) data.resize(address + 1, 0);
  data[address] = value;
}

inline void put16(std::vector<uint8_t>& data, const uint32_t address, const uint16_t value) {
  put8(data, address, static_cast<uint8_t>(value >> 8));
  put8(data, address + 1, static_cast<uint8_t>(value));
}

inline void put24(std::vector<uint8_t>& data, const uint32_t address, const uint32_t value) {
  put8(data, address, static_cast<uint8_t>(value >> 16));
  put8(data, address + 1, static_cast<uint8_t>(value >> 8));
  put8(data, address + 2, static_cast<uint8_t>(value));
}

inline uint16_t read16(const std::vector<uint8_t>& data, const uint32_t address) {
  if (address + 1 >= data.size()) return 0;
  return static_cast<uint16_t>((static_cast<uint16_t>(data[address]) << 8) | data[address + 1]);
}

// The default alphabet 2, exactly as the interpreter's own table.
inline int alphabet2Index(const char c) {
  static constexpr char kAlphabet2[] = " \n0123456789.,!?_#'\"/\\-:()";
  for (int i = 0; i < 26; ++i) {
    if (kAlphabet2[i] == c) return i;
  }
  return -1;
}

inline std::vector<uint8_t> zcharsForText(const std::string& text) {
  std::vector<uint8_t> zchars;
  for (const char c : text) {
    if (c == ' ') {
      zchars.push_back(0);
    } else if (c >= 'a' && c <= 'z') {
      zchars.push_back(static_cast<uint8_t>(6 + (c - 'a')));
    } else if (c >= 'A' && c <= 'Z') {
      zchars.push_back(4);
      zchars.push_back(static_cast<uint8_t>(6 + (c - 'A')));
    } else if (const int index = alphabet2Index(c); index >= 0) {
      zchars.push_back(5);
      zchars.push_back(static_cast<uint8_t>(6 + index));
    } else {
      zchars.push_back(5);
      zchars.push_back(6);
      zchars.push_back(static_cast<uint8_t>((static_cast<unsigned char>(c) >> 5) & 0x1F));
      zchars.push_back(static_cast<uint8_t>(c & 0x1F));
    }
  }
  while (zchars.size() % 3 != 0) zchars.push_back(5);
  return zchars;
}

inline std::vector<uint8_t> ztextBytesFromZchars(const std::vector<uint8_t>& source) {
  std::vector<uint8_t> zchars = source;
  while (zchars.size() % 3 != 0) zchars.push_back(5);
  if (zchars.empty()) zchars = {5, 5, 5};
  std::vector<uint8_t> out;
  for (size_t i = 0; i < zchars.size(); i += 3) {
    const bool last = i + 3 >= zchars.size();
    const uint16_t word = static_cast<uint16_t>((last ? 0x8000u : 0u) | (static_cast<uint16_t>(zchars[i]) << 10) |
                                                (static_cast<uint16_t>(zchars[i + 1]) << 5) | zchars[i + 2]);
    out.push_back(static_cast<uint8_t>(word >> 8));
    out.push_back(static_cast<uint8_t>(word));
  }
  return out;
}

inline std::vector<uint8_t> ztextBytes(const std::string& text) { return ztextBytesFromZchars(zcharsForText(text)); }

inline std::vector<uint8_t> dictionaryWord(const std::string& word, const int version) {
  std::vector<uint8_t> zchars = zcharsForText(word);
  const size_t words = version <= 3 ? 2 : 3;
  const size_t wanted = words * 3;
  while (zchars.size() < wanted) zchars.push_back(5);
  if (zchars.size() > wanted) zchars.resize(wanted);
  std::vector<uint8_t> out;
  for (size_t i = 0; i < words; ++i) {
    const uint16_t wordBits =
        static_cast<uint16_t>((i == words - 1 ? 0x8000u : 0u) | (static_cast<uint16_t>(zchars[i * 3]) << 10) |
                              (static_cast<uint16_t>(zchars[i * 3 + 1]) << 5) | zchars[i * 3 + 2]);
    out.push_back(static_cast<uint8_t>(wordBits >> 8));
    out.push_back(static_cast<uint8_t>(wordBits));
  }
  return out;
}

class Code {
 public:
  Code(std::vector<uint8_t>& data, const uint32_t base, const int version)
      : data_(data), base_(base), version_(version) {}

  uint32_t address() const { return base_ + static_cast<uint32_t>(position_); }
  uint32_t base() const { return base_; }

  void byte(const uint8_t value) {
    if (base_ + position_ >= data_.size()) data_.resize(base_ + position_ + 1, 0);
    data_[base_ + position_++] = value;
  }

  void word(const uint16_t value) {
    byte(static_cast<uint8_t>(value >> 8));
    byte(static_cast<uint8_t>(value));
  }

  void text(const std::string& value) {
    for (const uint8_t b : ztextBytes(value)) byte(b);
  }

  void textZchars(const std::vector<uint8_t>& zchars) {
    for (const uint8_t b : ztextBytesFromZchars(zchars)) byte(b);
  }

  void op0(const uint8_t opcode) { byte(static_cast<uint8_t>(0xB0 | opcode)); }

  void op0Branch(const uint8_t opcode, const bool onTrue, const std::string& target) {
    byte(static_cast<uint8_t>(0xB0 | opcode));
    branch(onTrue, target);
  }

  void oneSmall(const uint8_t opcode, const uint8_t value) {
    byte(static_cast<uint8_t>(0x90 | opcode));
    byte(value);
  }

  void oneLarge(const uint8_t opcode, const uint16_t value) {
    byte(static_cast<uint8_t>(0x80 | opcode));
    word(value);
  }

  void oneVariable(const uint8_t opcode, const uint8_t variable) {
    byte(static_cast<uint8_t>(0xA0 | opcode));
    byte(variable);
  }

  void oneSmallBranch(const uint8_t opcode, const uint8_t value, const bool onTrue, const std::string& target) {
    byte(static_cast<uint8_t>(0x90 | opcode));
    byte(value);
    branch(onTrue, target);
  }

  void oneVariableBranch(const uint8_t opcode, const uint8_t variable, const bool onTrue, const std::string& target) {
    byte(static_cast<uint8_t>(0xA0 | opcode));
    byte(variable);
    branch(onTrue, target);
  }

  void twoVariableSmallBranch(const uint8_t opcode, const uint8_t variable, const uint8_t value, const bool onTrue,
                              const std::string& target) {
    byte(static_cast<uint8_t>(0x40 | opcode));
    byte(variable);
    byte(value);
    branch(onTrue, target);
  }

  void twoVariableVariableBranch(const uint8_t opcode, const uint8_t a, const uint8_t b, const bool onTrue,
                                 const std::string& target) {
    byte(static_cast<uint8_t>(0x60 | opcode));
    byte(a);
    byte(b);
    branch(onTrue, target);
  }

  void twoSmallSmallBranch(const uint8_t opcode, const uint8_t a, const uint8_t b, const bool onTrue,
                           const std::string& target) {
    byte(opcode);
    byte(a);
    byte(b);
    branch(onTrue, target);
  }

  void twoVariableForm(const uint8_t opcode, const std::vector<uint8_t>& types, const std::vector<uint16_t>& values) {
    byte(static_cast<uint8_t>(0xC0 | opcode));
    uint8_t typeByte = 0xFF;
    for (size_t i = 0; i < types.size() && i < 4; ++i) {
      const int shift = 6 - static_cast<int>(i) * 2;
      typeByte = static_cast<uint8_t>((typeByte & ~(3u << shift)) | (types[i] << shift));
    }
    byte(typeByte);
    for (size_t i = 0; i < types.size() && i < values.size(); ++i) {
      if (types[i] == 0) {
        word(values[i]);
      } else {
        byte(static_cast<uint8_t>(values[i]));
      }
    }
  }

  void twoSmall(const uint8_t opcode, const uint8_t a, const uint8_t b) {
    byte(static_cast<uint8_t>(opcode));
    byte(a);
    byte(b);
  }

  void twoVarVar(const uint8_t opcode, const uint8_t a, const uint8_t b) {
    byte(static_cast<uint8_t>(0x60 | opcode));
    byte(a);
    byte(b);
  }

  void twoLarge(const uint8_t opcode, const uint16_t a, const uint16_t b) {
    byte(static_cast<uint8_t>(0xC0 | opcode));
    byte(0x00);
    word(a);
    word(b);
  }

  void store(const uint8_t variable) { byte(variable); }

  void var(const uint8_t opcode, const std::vector<uint8_t>& types, const std::vector<uint16_t>& values) {
    byte(static_cast<uint8_t>(0xE0 | opcode));
    uint8_t typeByte = 0xFF;
    for (size_t i = 0; i < types.size() && i < 4; ++i) {
      const int shift = 6 - static_cast<int>(i) * 2;
      typeByte = static_cast<uint8_t>((typeByte & ~(3u << shift)) | (types[i] << shift));
    }
    byte(typeByte);
    for (size_t i = 0; i < types.size() && i < values.size(); ++i) {
      if (types[i] == 0) {
        word(values[i]);
      } else {
        byte(static_cast<uint8_t>(values[i]));
      }
    }
  }

  void extended(const uint8_t opcode, const std::vector<uint8_t>& types, const std::vector<uint16_t>& values) {
    byte(0xBE);
    byte(opcode);
    uint8_t typeByte = 0xFF;
    for (size_t i = 0; i < types.size() && i < 4; ++i) {
      const int shift = 6 - static_cast<int>(i) * 2;
      typeByte = static_cast<uint8_t>((typeByte & ~(3u << shift)) | (types[i] << shift));
    }
    byte(typeByte);
    for (size_t i = 0; i < types.size() && i < values.size(); ++i) {
      if (types[i] == 0) {
        word(values[i]);
      } else {
        byte(static_cast<uint8_t>(values[i]));
      }
    }
  }

  void branch(const bool onTrue, const std::string& target) {
    const size_t at = position_;
    word(0);
    branches_.push_back({at, onTrue, target});
  }

  void jump(const std::string& target) {
    byte(0x8C);  // 1OP jump with a large constant
    const size_t at = position_;
    word(0);
    jumps_.push_back({at, target});
  }

  void label(const std::string& name) { labels_[name] = address(); }

  void routineHeader(const int locals) {
    byte(static_cast<uint8_t>(locals));
    if (version_ == 3) {
      for (int i = 0; i < locals; ++i) word(0);
    }
  }

  uint16_t packed(const uint32_t address) const {
    if (version_ == 3) return static_cast<uint16_t>(address / 2);
    if (version_ == 4 || version_ == 5) return static_cast<uint16_t>(address / 4);
    return static_cast<uint16_t>(address / 8);
  }

  void finish() {
    for (const auto& fix : branches_) {
      const int64_t target = labels_.at(fix.target);
      const int64_t after = base_ + fix.at + 2;
      const int64_t offset = target - after + 2;
      const uint16_t encoded = static_cast<uint16_t>(offset) & 0x3FFFu;
      uint8_t first = static_cast<uint8_t>(fix.onTrue ? 0x80 : 0x00);
      first = static_cast<uint8_t>(first | ((encoded >> 8) & 0x3F));
      data_[base_ + fix.at] = first;
      data_[base_ + fix.at + 1] = static_cast<uint8_t>(encoded);
    }
    for (const auto& fix : jumps_) {
      const int64_t target = labels_.at(fix.target);
      const int64_t after = base_ + fix.at + 2;
      const int64_t offset = target - after + 2;
      const uint16_t encoded = static_cast<uint16_t>(offset);
      data_[base_ + fix.at] = static_cast<uint8_t>(encoded >> 8);
      data_[base_ + fix.at + 1] = static_cast<uint8_t>(encoded);
    }
  }

 private:
  struct BranchFix {
    size_t at;
    bool onTrue;
    std::string target;
  };
  struct JumpFix {
    size_t at;
    std::string target;
  };
  std::vector<uint8_t>& data_;
  uint32_t base_;
  int version_;
  size_t position_ = 0;
  std::map<std::string, uint32_t> labels_;
  std::vector<BranchFix> branches_;
  std::vector<JumpFix> jumps_;
};

struct Story {
  std::vector<uint8_t> data;
  int version = 3;
  uint32_t entry = 0;
  std::map<std::string, uint32_t> addresses;
};

inline void writeObject(std::vector<uint8_t>& data, const int version, const uint16_t object, const uint16_t parent,
                        const uint16_t sibling, const uint16_t child, const uint32_t propertyAddress) {
  const uint32_t defaults = version == 3 ? 62 : 126;
  const uint32_t entrySize = version == 3 ? 9 : 14;
  const uint32_t entry = kObjectTable + defaults + (static_cast<uint32_t>(object) - 1) * entrySize;
  if (version == 3) {
    put8(data, entry + 4, static_cast<uint8_t>(parent));
    put8(data, entry + 5, static_cast<uint8_t>(sibling));
    put8(data, entry + 6, static_cast<uint8_t>(child));
    put16(data, entry + 7, static_cast<uint16_t>(propertyAddress));
  } else {
    // Six attribute bytes come before the three word links.
    put16(data, entry + 6, parent);
    put16(data, entry + 8, sibling);
    put16(data, entry + 10, child);
    put16(data, entry + 12, static_cast<uint16_t>(propertyAddress));
  }
}

inline uint32_t writePropertyTable(std::vector<uint8_t>& data, const int version, const uint32_t address,
                                   const std::string& name,
                                   const std::vector<std::pair<int, std::vector<uint8_t>>>& props) {
  uint32_t position = address;
  const std::vector<uint8_t> nameBytes = ztextBytes(name);
  put8(data, position++, static_cast<uint8_t>(nameBytes.size() / 2));
  for (const uint8_t b : nameBytes) put8(data, position++, b);
  for (const auto& [number, value] : props) {
    if (version == 3) {
      put8(data, position++, static_cast<uint8_t>(32 * (value.size() - 1) + number));
    } else if (value.size() <= 2) {
      put8(data, position++, static_cast<uint8_t>((value.size() == 2 ? 0x40 : 0x00) | number));
    } else {
      put8(data, position++, static_cast<uint8_t>(0x80 | number));
      put8(data, position++, static_cast<uint8_t>(0x80 | value.size()));
    }
    for (const uint8_t b : value) put8(data, position++, b);
  }
  put8(data, position++, 0);
  return position;
}

inline uint32_t writeDictionary(std::vector<uint8_t>& data, const int version, const uint32_t address,
                                const std::vector<std::string>& words) {
  const int keyBytes = version == 3 ? 4 : 6;
  const int entryLength = keyBytes + 3;
  uint32_t position = address;
  put8(data, position++, 2);
  put8(data, position++, ',');
  put8(data, position++, '.');
  put8(data, position++, static_cast<uint8_t>(entryLength));
  put16(data, position, static_cast<uint16_t>(words.size()));
  position += 2;
  for (size_t i = 0; i < words.size(); ++i) {
    const std::vector<uint8_t> encoded = dictionaryWord(words[i], version);
    for (int k = 0; k < keyBytes; ++k) put8(data, position++, encoded[k]);
    put8(data, position++, static_cast<uint8_t>(i));
    put8(data, position++, 0);
    put8(data, position++, 0);
  }
  return position;
}

inline Story buildStory(const int version) {
  Story story;
  story.version = version;
  const uint32_t total = kCode + 0x2000;
  story.data.assign(total, 0);
  put8(story.data, 0x00, static_cast<uint8_t>(version));
  put8(story.data, 0x01, 0);
  put16(story.data, 0x02, 1);
  put16(story.data, 0x04, static_cast<uint16_t>(kDynamicEnd));
  const char* serial = "TESTSERIAL";
  for (uint32_t i = 0; i < 6; ++i) put8(story.data, 0x12 + i, static_cast<uint8_t>(serial[i]));
  put16(story.data, 0x0A, static_cast<uint16_t>(kObjectTable));
  put16(story.data, 0x0C, static_cast<uint16_t>(kGlobals));
  put16(story.data, 0x08, static_cast<uint16_t>(kDictionary));
  put16(story.data, 0x0E, static_cast<uint16_t>(kDynamicEnd));
  put16(story.data, 0x18, static_cast<uint16_t>(kAbbrevTable));
  put8(story.data, 0x1E, 6);
  put8(story.data, 0x1F, 1);
  put8(story.data, 0x20, 24);
  put8(story.data, 0x21, 80);
  put8(story.data, 0x32, 1);
  put8(story.data, 0x33, 1);

  // Abbreviation 0 expands to a short string stored in high memory.
  const uint32_t abbreviationAddress = kCode - 32;
  const std::vector<uint8_t> abbreviationBytes = ztextBytes("ABBR ");
  for (size_t i = 0; i < abbreviationBytes.size(); ++i) put8(story.data, abbreviationAddress + i, abbreviationBytes[i]);
  put16(story.data, kAbbrevTable, static_cast<uint16_t>(abbreviationAddress / 2));

  // Three objects: a room, a lamp and a key. The lamp and key are the room's
  // children, so sibling and child opcodes have something to walk.
  const uint32_t roomProps = kPropertyTables;
  uint32_t nextProperty = writePropertyTable(story.data, version, roomProps, "Test Room",
                                             {{3, {7}}, {2, {static_cast<uint8_t>(0x04), static_cast<uint8_t>(0xD2)}}});
  const uint32_t lampProps = nextProperty;
  nextProperty = writePropertyTable(story.data, version, lampProps, "Lamp", {{2, {0x16, 0x2E}}});
  const uint32_t keyProps = nextProperty;
  writePropertyTable(story.data, version, keyProps, "Key", {{2, {0x00, 0x2A}}});
  writeObject(story.data, version, 1, 0, 0, 2, roomProps);
  writeObject(story.data, version, 2, 1, 3, 0, lampProps);
  writeObject(story.data, version, 3, 1, 0, 0, keyProps);

  writeDictionary(story.data, version, kDictionary, {"take", "lamp", "look", "drop", "north", "save", "restore"});

  story.addresses["abbrev"] = abbreviationAddress;
  story.addresses["objects"] = kObjectTable;
  story.addresses["dictionary"] = kDictionary;
  return story;
}

inline uint16_t finishStory(Story& story, const uint32_t entry) {
  story.entry = entry;
  const uint32_t size = static_cast<uint32_t>(story.data.size());
  put16(story.data, 0x06, static_cast<uint16_t>(entry));
  const uint32_t lengthField = size / (story.version == 3 ? 2u : story.version <= 5 ? 4u : 8u);
  put16(story.data, 0x1A, static_cast<uint16_t>(lengthField));
  uint32_t sum = 0;
  for (size_t i = 0x40; i < story.data.size(); ++i) sum += story.data[i];
  put16(story.data, 0x1C, static_cast<uint16_t>(sum));
  return static_cast<uint16_t>(sum);
}

}  // namespace zmtest
