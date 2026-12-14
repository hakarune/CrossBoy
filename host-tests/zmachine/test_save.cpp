// Quetzal save and restore round trips, the version-specific resume rules, and
// the autosave wrapper that keeps a waiting read waiting.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "TestStory.h"
#include "ZMachine.h"

namespace {

int checks = 0;
int failures = 0;

#define CHECK(condition)                                             \
  do {                                                               \
    ++checks;                                                        \
    if (!(condition)) {                                              \
      ++failures;                                                    \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); \
    }                                                                \
  } while (0)

struct Host final : zmachine::SaveHost {
  std::vector<uint8_t> save;
  std::vector<uint8_t> autoSave;
  bool writeSave(const uint8_t* data, const size_t size, const bool automatic) override {
    (automatic ? autoSave : save).assign(data, data + size);
    return true;
  }
  bool readSave(uint8_t* data, const size_t capacity, size_t& size, const bool automatic) override {
    const std::vector<uint8_t>& source = automatic ? autoSave : save;
    if (source.size() > capacity) return false;
    std::memcpy(data, source.data(), source.size());
    size = source.size();
    return true;
  }
};

struct Fixture {
  std::vector<uint8_t> story;
  std::vector<uint8_t> pristine;
  std::vector<uint8_t> scratch;
  Host host;
  zmachine::Machine machine;

  explicit Fixture(const zmtest::Story& source) : story(source.data), pristine(0x800, 0), scratch(262144, 0) {}

  bool load() {
    return machine.load(story.data(), story.size(), pristine.data(), pristine.size(), scratch.data(), scratch.size(),
                        &host);
  }
};

void testV5SaveAndRestore() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.twoSmall(0x0D, 0x10, 41);  // global 0 = 41
  code.extended(0x00, {}, {});    // save
  code.store(0x1A);               // -> global 10
  code.twoVariableSmallBranch(0x01, 0x1A, 2, true, "restored");
  code.op0(0x02);
  code.text("SAVED");
  code.op0(0x0B);
  code.twoSmall(0x0D, 0x10, 99);
  code.op0(0x0A);
  code.label("restored");
  code.op0(0x02);
  code.text("RESTORED");
  code.op0(0x0B);
  code.var(0x06, {2}, {0x10});
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  Fixture first(story);
  CHECK(first.load());
  CHECK(first.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(first.machine.transcript()) == "SAVED\n");
  CHECK(first.host.save.size() > 16);
  CHECK(first.machine.peekWord(0x400) == 99);
  CHECK(std::memcmp(first.host.save.data(), "FORM", 4) == 0);
  CHECK(std::memcmp(first.host.save.data() + 8, "IFZS", 4) == 0);
  bool sawIfhd = false;
  bool sawUm = false;
  bool sawStks = false;
  size_t position = 12;
  while (position + 8 <= first.host.save.size()) {
    const uint8_t* id = first.host.save.data() + position;
    const uint32_t length = (static_cast<uint32_t>(first.host.save[position + 4]) << 24) |
                            (static_cast<uint32_t>(first.host.save[position + 5]) << 16) |
                            (static_cast<uint32_t>(first.host.save[position + 6]) << 8) |
                            first.host.save[position + 7];
    if (std::memcmp(id, "IFhd", 4) == 0) sawIfhd = true;
    if (std::memcmp(id, "UMem", 4) == 0) sawUm = true;
    if (std::memcmp(id, "Stks", 4) == 0) sawStks = true;
    position += 8 + length + (length & 1u);
  }
  CHECK(sawIfhd && sawUm && sawStks);

  Fixture second(story);
  CHECK(second.load());
  CHECK(second.machine.restoreImage(first.host.save.data(), first.host.save.size()));
  CHECK(second.machine.peekWord(0x400) == 41);
  CHECK(second.machine.peekWord(0x400 + 10 * 2) == 2);
  CHECK(second.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(second.machine.transcript()) == "RESTORED\n41\n");

  // A rejected restore must not have copied half of memory into the running
  // game. The UMem chunk parses before Stks, so truncating Stks exercises the
  // deferred-write path.
  Fixture victim(story);
  CHECK(victim.load());
  CHECK(victim.machine.run() == zmachine::RunStatus::Quit);
  CHECK(victim.machine.peekWord(0x400) == 99);
  std::vector<uint8_t> broken = first.host.save;
  broken.resize(broken.size() - 8);
  CHECK(!victim.machine.restoreImage(broken.data(), broken.size()));
  CHECK(victim.machine.peekWord(0x400) == 99);
  CHECK(victim.machine.status() == zmachine::RunStatus::Quit);

  // A short buffer is a failed save, not a truncated file.
  uint8_t small[32] = {};
  CHECK(first.machine.saveImage(small, sizeof(small)) == 0);
  CHECK(first.machine.saveImage(nullptr, 0) == 0);

  // The exact size the image needs must succeed too: the Stks chunk length is
  // patched after the chunk is written, and an off-by-one there produces a
  // save whose stack length is still zero.
  std::vector<uint8_t> exact(first.machine.maxSaveBytes());
  const size_t needed = first.machine.saveImage(exact.data(), exact.size());
  CHECK(needed != 0);
  exact.resize(needed);
  CHECK(first.machine.saveImage(exact.data(), exact.size()) == needed);
  Fixture exactRestore(story);
  CHECK(exactRestore.load());
  CHECK(exactRestore.machine.restoreImage(exact.data(), exact.size()));

  // A save from a different story is refused.
  zmtest::Story other = zmtest::buildStory(5);
  other.data[0x12] = 'X';  // serial
  zmtest::finishStory(other, zmtest::kCode);
  Fixture third(other);
  CHECK(third.load());
  CHECK(!third.machine.restoreImage(first.host.save.data(), first.host.save.size()));
}

void testV3SaveBranchesBack() {
  zmtest::Story story = zmtest::buildStory(3);
  zmtest::Code code(story.data, zmtest::kCode, 3);
  code.twoSmall(0x0D, 0x10, 5);  // global 0 = 5
  code.op0(0x05);                 // save ?saved
  code.branch(true, "saved");
  code.op0(0x02);
  code.text("FAIL");
  code.op0(0x0A);
  code.label("saved");
  code.op0(0x02);
  code.text("OK");
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  Fixture first(story);
  CHECK(first.load());
  CHECK(first.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(first.machine.transcript()) == "OK\n");
  CHECK(!first.host.save.empty());

  Fixture second(story);
  CHECK(second.load());
  CHECK(second.machine.restoreImage(first.host.save.data(), first.host.save.size()));
  CHECK(second.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(second.machine.transcript()) == "OK\n");
  CHECK(second.machine.peekWord(0x400) == 5);
}

void testAutoSaveKeepsTheReadWaiting() {
  zmtest::Story story = zmtest::buildStory(5);
  story.data[0x700] = 40;
  story.data[0x720] = 8;
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.op0(0x02);
  code.text("READY");
  code.op0(0x0B);
  code.var(0x0A, {1}, {2});        // split_window 2
  code.var(0x0B, {1}, {1});        // set_window 1
  code.var(0x0F, {1, 1}, {1, 1});  // set_cursor 1,1
  code.op0(0x02);
  code.text("STATUS");
  code.var(0x0B, {1}, {0});        // set_window 0
  code.var(0x04, {0, 0}, {0x700, 0x720});  // aread
  code.store(0x10);                         // -> local 0
  code.op0(0x02);
  code.text("TURN");
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  Fixture first(story);
  CHECK(first.load());
  CHECK(first.machine.run() == zmachine::RunStatus::NeedLine);
  CHECK(first.machine.autoSave());
  CHECK(!first.host.autoSave.empty());
  CHECK(first.host.autoSave[0] == 'C' && first.host.autoSave[1] == 'R' && first.host.autoSave[2] == 'Z' &&
        first.host.autoSave[3] == 'A');
  CHECK(first.host.autoSave[4] == 2);

  Fixture second(story);
  CHECK(second.load());
  second.host.autoSave = first.host.autoSave;
  CHECK(second.machine.autoRestore());
  CHECK(std::string(second.machine.transcript()) == "READY\n");
  CHECK(std::string(second.machine.upperLine(0)) == "STATUS");
  CHECK(second.machine.upperHeight() == 2);
  // Resuming re-enters the read opcode: the story asks for a command again
  // rather than continuing with an input that never happened.
  CHECK(second.machine.run() == zmachine::RunStatus::NeedLine);
  CHECK(second.machine.submitLine("look") == zmachine::RunStatus::Quit);
  CHECK(std::string(second.machine.transcript()).find("READY\nlook\nTURN") != std::string::npos);
  CHECK(second.machine.peek(0x702) == 'l');

  // A corrupt autosave is refused rather than half loaded.
  second.host.autoSave[0] = 'X';
  Fixture third(story);
  CHECK(third.load());
  third.host.autoSave = second.host.autoSave;
  CHECK(!third.machine.autoRestore());
}

void testRestoreRejectsAnotherSerial() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.extended(0x00, {}, {});
  code.store(0x1A);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);
  Fixture first(story);
  CHECK(first.load());
  CHECK(first.machine.run() == zmachine::RunStatus::Quit);
  CHECK(!first.host.save.empty());

  zmtest::Story other = zmtest::buildStory(5);
  other.data[0x12] = 'Z';
  zmtest::finishStory(other, zmtest::kCode);
  Fixture second(other);
  CHECK(second.load());
  CHECK(!second.machine.restoreImage(first.host.save.data(), first.host.save.size()));
}

}  // namespace

int main() {
  testV5SaveAndRestore();
  testV3SaveBranchesBack();
  testAutoSaveKeepsTheReadWaiting();
  testRestoreRejectsAnotherSerial();
  std::printf("zmachine save: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
