// Text decoding, abbreviations, the alphabet table, object names and the
// dictionary/tokeniser, through story code rather than by reaching inside.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "TestStory.h"
#include "ZMachine.h"

namespace {

int checks = 0;
int failures = 0;

#define CHECK(condition)                                               \
  do {                                                                 \
    ++checks;                                                          \
    if (!(condition)) {                                                \
      ++failures;                                                      \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); \
    }                                                                  \
  } while (0)

struct Host final : zmachine::SaveHost {
  std::vector<uint8_t> save;
  bool writeSave(const uint8_t* data, const size_t size, const bool) override {
    save.assign(data, data + size);
    return true;
  }
  bool readSave(uint8_t* data, const size_t capacity, size_t& size, const bool) override {
    if (save.size() > capacity) return false;
    std::memcpy(data, save.data(), save.size());
    size = save.size();
    return true;
  }
};

struct Runner {
  zmtest::Story story;
  std::vector<uint8_t> pristine;
  std::vector<uint8_t> scratch;
  Host host;
  zmachine::Machine machine;
  bool loaded = false;

  explicit Runner(const int version) : story(zmtest::buildStory(version)) { pristine.assign(0x800, 0); }

  bool load() {
    scratch.assign(262144, 0);
    loaded = machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                          scratch.size(), &host);
    return loaded;
  }

  zmachine::RunStatus start() { return machine.run(); }
};

void testPrintAndAlphabets() {
  Runner runner(3);
  runner.story.data[0x400] = 0;
  runner.story.data[0x401] = 1;  // global 0: the room, for the status line
  runner.story.data[0x402] = 0;
  runner.story.data[0x403] = 42;  // global 1: score
  runner.story.data[0x404] = 0;
  runner.story.data[0x405] = 7;    // global 2: moves
  runner.story.data[0x01] = 0x02;  // flags 1 bit 1: a time game
  zmtest::Code code(runner.story.data, zmtest::kCode, 3);
  code.op0(0x02);
  code.text("Hello ");
  code.op0(0x02);
  code.textZchars({1, 0});  // abbreviation 0: "ABBR "
  code.op0(0x02);
  code.text("A1 ");
  code.op0(0x02);
  code.text("z9,");
  code.op0(0x02);
  code.textZchars({5, 7});  // alphabet 2's newline
  code.op0(0x02);
  code.text("NL");
  code.op0(0x0B);
  code.op0(0x02);
  code.textZchars({5, 6, 3, 30});  // A2 escape for '~'
  code.op0(0x0B);
  code.oneSmall(0x0A, 1);  // print_obj 1
  code.op0(0x0B);
  code.var(0x06, {1}, {42});  // print_num 42
  code.op0(0x0A);             // quit
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  const zmachine::RunStatus status = runner.start();
  CHECK(status == zmachine::RunStatus::Quit);
  const std::string transcript = runner.machine.transcript();
  CHECK(transcript.find("Hello ABBR A1 z9,") != std::string::npos);
  CHECK(transcript.find("Test Room") != std::string::npos);
  CHECK(transcript.find("42") != std::string::npos);
  CHECK(transcript.find("~") != std::string::npos);
  CHECK(transcript.find("\nNL") != std::string::npos);
  char room[64];
  runner.machine.statusRoom(room, sizeof(room));
  CHECK(std::strcmp(room, "Test Room") == 0);
  CHECK(runner.machine.statusScore() == 42);
  CHECK(runner.machine.statusMoves() == 7);
  CHECK(runner.machine.isTimeGame());
}

void testDictionaryAndTokens() {
  Runner runner(3);
  runner.story.data[0x700] = 40;  // text buffer maximum
  runner.story.data[0x720] = 8;   // parse buffer maximum words
  zmtest::Code code(runner.story.data, zmtest::kCode, 3);
  code.var(0x04, {0, 0}, {0x700, 0x720});  // sread
  code.op0(0x0A);                          // quit
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::NeedLine);
  CHECK(runner.machine.submitLine("take lamp") == zmachine::RunStatus::Quit);

  const uint8_t count = runner.machine.peek(0x721);
  CHECK(count == 2);
  const uint16_t first = runner.machine.peekWord(0x722);
  const uint16_t second = runner.machine.peekWord(0x726);
  CHECK(first == 0x506);   // "take": first dictionary entry
  CHECK(second == 0x50D);  // "lamp": second entry, 7 bytes each
  CHECK(runner.machine.peek(0x724) == 4);
  CHECK(runner.machine.peek(0x725) == 1);
  CHECK(runner.machine.peek(0x728) == 4);
  CHECK(runner.machine.peek(0x729) == 6);
  CHECK(std::string(runner.machine.transcript()).find("take lamp") != std::string::npos);
}

void testUnicodeTranslationTable() {
  Runner runner(5);
  // Header extension at 0x0C00 with word 3 pointing at the Unicode table.
  runner.story.data[0x36] = 0x0C;
  runner.story.data[0x37] = 0x00;
  runner.story.data[0x0C00] = 0x00;
  runner.story.data[0x0C01] = 0x03;
  runner.story.data[0x0C06] = 0x0C;
  runner.story.data[0x0C07] = 0x10;
  runner.story.data[0x0C10] = 70;  // ZSCII 155 through 224
  for (int i = 0; i < 70; ++i) {
    runner.story.data[0x0C11 + i * 2] = 0x00;
    runner.story.data[0x0C11 + i * 2 + 1] = 0x00;
  }
  runner.story.data[0x0C11 + 69 * 2] = 0x00;  // ZSCII 224 = U+00A9, copyright
  runner.story.data[0x0C11 + 69 * 2 + 1] = 0xA9;
  zmtest::Code code(runner.story.data, zmtest::kCode, 5);
  code.var(0x05, {1}, {155});  // default umlaut, transliterated
  code.var(0x05, {1}, {224});  // story-specific copyright sign
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::Quit);
  CHECK(std::string(runner.machine.transcript()) == "ac");
}

void testTokeniseFlagAppendsAndLeavesUnknownAlone() {
  Runner runner(3);
  runner.story.data[0x700] = 30;
  const char* text = "take zzz";
  for (size_t i = 0; text[i] != '\0'; ++i) runner.story.data[0x701 + i] = static_cast<uint8_t>(text[i]);
  runner.story.data[0x701 + 8] = 0;
  runner.story.data[0x720] = 4;  // max words
  runner.story.data[0x721] = 1;  // one slot already filled
  runner.story.data[0x722] = 0x11;
  runner.story.data[0x723] = 0x11;
  runner.story.data[0x724] = 2;
  runner.story.data[0x725] = 9;
  for (uint32_t i = 0x726; i < 0x732; ++i) runner.story.data[i] = 0xAA;
  zmtest::Code code(runner.story.data, zmtest::kCode, 3);
  code.var(0x1B, {0, 0, 1, 1}, {0x700, 0x720, 0, 1});  // tokenise flag = 1
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::Quit);
  CHECK(runner.machine.peek(0x721) == 2);
  CHECK(runner.machine.peekWord(0x722) == 0x1111);  // earlier slot untouched
  CHECK(runner.machine.peekWord(0x726) == 0x506);   // take, appended in slot 1
  CHECK(runner.machine.peek(0x728) == 4);
  CHECK(runner.machine.peek(0x729) == 1);
  CHECK(runner.machine.peekWord(0x72A) == 0xAAAA);  // zzz was unknown, slot 2 untouched
}

void testV3TextBufferFitsItsLengthByte() {
  Runner runner(3);
  runner.story.data[0x700] = 6;     // room for five letters and the terminator
  runner.story.data[0x707] = 0xA5;  // the byte just past the buffer must survive
  runner.story.data[0x720] = 8;
  zmtest::Code code(runner.story.data, zmtest::kCode, 3);
  code.var(0x04, {0, 0}, {0x700, 0x720});
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::NeedLine);
  CHECK(runner.machine.submitLine("ABCDEFGH") == zmachine::RunStatus::Quit);
  CHECK(runner.machine.peek(0x701) == 'a');
  CHECK(runner.machine.peek(0x705) == 'e');
  CHECK(runner.machine.peek(0x706) == 0);
  CHECK(runner.machine.peek(0x707) == 0xA5);
}

void testSeparatorsAreTokens() {
  Runner runner(3);
  runner.story.data[0x700] = 40;
  runner.story.data[0x720] = 8;
  zmtest::Code code(runner.story.data, zmtest::kCode, 3);
  code.var(0x04, {0, 0}, {0x700, 0x720});
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::NeedLine);
  CHECK(runner.machine.submitLine("look, north.") == zmachine::RunStatus::Quit);
  CHECK(runner.machine.peek(0x721) == 4);
  CHECK(runner.machine.peekWord(0x722) == 0x514);  // look: third entry
  CHECK(runner.machine.peek(0x726) == 0x0000);     // the comma is a separator, not a dictionary word
  CHECK(runner.machine.peekWord(0x72A) == 0x522);  // north: fifth entry
  CHECK(runner.machine.peek(0x72E) == 0x0000);     // the full stop
  CHECK(runner.machine.peek(0x724) == 4);
  CHECK(runner.machine.peek(0x725) == 1);
  CHECK(runner.machine.peek(0x728) == 1);
  CHECK(runner.machine.peek(0x729) == 5);
  CHECK(runner.machine.peek(0x72C) == 5);
  CHECK(runner.machine.peek(0x72D) == 7);
  CHECK(runner.machine.peek(0x730) == 1);
  CHECK(runner.machine.peek(0x731) == 12);
}

void testVersion8Runs() {
  Runner runner(8);
  zmtest::Code code(runner.story.data, zmtest::kCode, 8);
  code.op0(0x02);
  code.text("V8");
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::Quit);
  CHECK(std::string(runner.machine.transcript()) == "V8\n");
}

void testV5ObjectNamesAndLowercaseInput() {
  Runner runner(5);
  runner.story.data[0x700] = 40;
  runner.story.data[0x720] = 8;
  zmtest::Code code(runner.story.data, zmtest::kCode, 5);
  code.oneSmall(0x0A, 2);  // print_obj 2
  code.op0(0x0B);
  code.var(0x04, {0, 0}, {0x700, 0x720});  // aread
  code.store(0x10);                        // store into local 0
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(runner.story, zmtest::kCode);
  CHECK(runner.load());
  CHECK(runner.start() == zmachine::RunStatus::NeedLine);
  CHECK(std::string(runner.machine.transcript()).find("Lamp") != std::string::npos);
  CHECK(runner.machine.submitLine("TAKE Lamp") == zmachine::RunStatus::Quit);
  CHECK(runner.machine.peek(0x702) == 't');  // V5 lower-cases the input buffer too
  CHECK(runner.machine.peek(0x701) == 9);    // text buffer length
  CHECK(runner.machine.peek(0x721) == 2);    // two tokens
  CHECK(runner.machine.peekWord(0x722) == 0x506);
  CHECK(runner.machine.peekWord(0x726) == 0x50F);  // V5 entries are nine bytes
}

}  // namespace

int main() {
  testPrintAndAlphabets();
  testDictionaryAndTokens();
  testSeparatorsAreTokens();
  testV3TextBufferFitsItsLengthByte();
  testUnicodeTranslationTable();
  testTokeniseFlagAppendsAndLeavesUnknownAlone();
  testV5ObjectNamesAndLowercaseInput();
  testVersion8Runs();
  std::printf("zmachine text: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
