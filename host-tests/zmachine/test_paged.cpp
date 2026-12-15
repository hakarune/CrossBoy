// Paged story memory: only dynamic memory in RAM, the rest through a small
// page cache over the story source. Restart and restore read original bytes
// from the source instead of a second copy.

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

struct MemorySource final : zmachine::StorySource {
  explicit MemorySource(std::vector<uint8_t> bytes) : data(std::move(bytes)) {}
  std::vector<uint8_t> data;
  size_t reads = 0;
  size_t bytesRead = 0;
  uint32_t size() const override { return static_cast<uint32_t>(data.size()); }
  bool read(const uint32_t offset, uint8_t* out, const size_t length) override {
    if (offset > data.size() || length > data.size() - offset) return false;
    std::memcpy(out, data.data() + offset, length);
    ++reads;
    bytesRead += length;
    return true;
  }
};

struct PagedFixture {
  MemorySource source;
  std::vector<uint8_t> dynamic;
  zmachine::StoryPageCache cache{};
  std::vector<uint8_t> scratch;
  Host host;
  zmachine::Machine machine;

  explicit PagedFixture(const zmtest::Story& story, const size_t dynamicCapacity = zmtest::kDynamicEnd)
      : source(story.data), dynamic(dynamicCapacity, 0), scratch(262144, 0) {}

  bool load() {
    return machine.loadPaged(&source, &cache, dynamic.data(), dynamic.size(), scratch.data(), scratch.size(), &host);
  }
};

uint32_t chunkSize(const std::vector<uint8_t>& data, const size_t at) {
  return (static_cast<uint32_t>(data[at]) << 24) | (static_cast<uint32_t>(data[at + 1]) << 16) |
         (static_cast<uint32_t>(data[at + 2]) << 8) | data[at + 3];
}

void append32(std::vector<uint8_t>& out, const uint32_t value) {
  out.push_back(static_cast<uint8_t>(value >> 24));
  out.push_back(static_cast<uint8_t>(value >> 16));
  out.push_back(static_cast<uint8_t>(value >> 8));
  out.push_back(static_cast<uint8_t>(value));
}

// Rewrites a Quetzal save's UMem chunk as CMem against the original story
// bytes, so the restore path exercises reading the pristine bytes from the
// source.
std::vector<uint8_t> compressSaveToCmem(const std::vector<uint8_t>& save,
                                        const std::vector<uint8_t>& originalDynamic,
                                        const std::vector<uint8_t>& currentDynamic) {
  std::vector<uint8_t> out = {'F', 'O', 'R', 'M', 0, 0, 0, 0, 'I', 'F', 'Z', 'S'};
  std::vector<uint8_t> stacks;
  size_t position = 12;
  while (position + 8 <= save.size()) {
    const uint8_t* id = save.data() + position;
    const uint32_t length = chunkSize(save, position + 4);
    const size_t body = position + 8;
    if (std::memcmp(id, "IFhd", 4) == 0) {
      out.insert(out.end(), save.begin() + position, save.begin() + body + length + (length & 1u));
    } else if (std::memcmp(id, "Stks", 4) == 0) {
      stacks.assign(save.begin() + position, save.begin() + body + length + (length & 1u));
    }
    position = body + length + (length & 1u);
  }
  std::vector<uint8_t> cmem;
  for (size_t i = 0; i < originalDynamic.size();) {
    if (currentDynamic[i] != originalDynamic[i]) {
      cmem.push_back(static_cast<uint8_t>(currentDynamic[i] ^ originalDynamic[i]));
      ++i;
    } else {
      size_t run = 1;
      while (i + run < originalDynamic.size() && currentDynamic[i + run] == originalDynamic[i + run] && run < 256)
        ++run;
      cmem.push_back(0);
      cmem.push_back(static_cast<uint8_t>(run - 1));
      i += run;
    }
  }
  out.insert(out.end(), {'C', 'M', 'e', 'm'});
  append32(out, static_cast<uint32_t>(cmem.size()));
  out.insert(out.end(), cmem.begin(), cmem.end());
  if (cmem.size() & 1u) out.push_back(0);
  out.insert(out.end(), stacks.begin(), stacks.end());
  const uint32_t formSize = static_cast<uint32_t>(out.size() - 8);
  out[4] = static_cast<uint8_t>(formSize >> 24);
  out[5] = static_cast<uint8_t>(formSize >> 16);
  out[6] = static_cast<uint8_t>(formSize >> 8);
  out[7] = static_cast<uint8_t>(formSize);
  return out;
}

void testPagedRunAndCache() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.twoSmall(0x0D, 0x10, 77);  // global 0 = 77
  code.op0(0x02);
  code.text("PAGED");
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  PagedFixture fixture(story);
  CHECK(fixture.load());
  CHECK(fixture.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(fixture.machine.transcript()) == "PAGED\n");
  CHECK(fixture.machine.peekWord(0x400) == 77);
  CHECK(fixture.source.data[0x400] == 0 && fixture.source.data[0x401] == 0);
  // The whole story is larger than what the paged load reads: dynamic memory
  // plus the pages the running code touched.
  CHECK(fixture.source.bytesRead < fixture.source.data.size());
  CHECK(fixture.source.bytesRead >= zmtest::kDynamicEnd);

  zmtest::Story small = zmtest::buildStory(5);
  zmtest::finishStory(small, zmtest::kCode);
  PagedFixture tooSmall(small, 0x400);
  CHECK(!tooSmall.load());
  CHECK(std::strstr(tooSmall.machine.lastError(), "dynamic memory does not fit") != nullptr);
}

void testPagedSaveRestoreAndCompressedRestore() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.twoSmall(0x0D, 0x10, 41);  // global 0 = 41
  code.extended(0x00, {}, {});    // save
  code.store(0x1A);               // -> global 10
  code.twoVariableSmallBranch(0x01, 0x1A, 2, true, "restored");
  code.op0(0x02);
  code.text("SAVED");
  code.op0(0x0B);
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

  PagedFixture first(story);
  CHECK(first.load());
  CHECK(first.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(first.machine.transcript()) == "SAVED\n");
  CHECK(!first.host.save.empty());

  PagedFixture second(story);
  CHECK(second.load());
  CHECK(second.machine.restoreImage(first.host.save.data(), first.host.save.size()));
  CHECK(second.machine.peekWord(0x400) == 41);
  CHECK(second.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(second.machine.transcript()) == "RESTORED\n41\n");

  std::vector<uint8_t> originalDynamic(story.data.begin(), story.data.begin() + zmtest::kDynamicEnd);
  std::vector<uint8_t> currentDynamic(first.dynamic.begin(), first.dynamic.end());
  CHECK(std::memcmp(originalDynamic.data(), currentDynamic.data(), originalDynamic.size()) != 0);
  const std::vector<uint8_t> compressed = compressSaveToCmem(first.host.save, originalDynamic, currentDynamic);

  PagedFixture compressedRestore(story);
  CHECK(compressedRestore.load());
  CHECK(compressedRestore.machine.restoreImage(compressed.data(), compressed.size()));
  CHECK(compressedRestore.machine.peekWord(0x400) == 41);
  CHECK(compressedRestore.machine.peekWord(0x400 + 10 * 2) == 2);
  // The compressed restore rebuilt the saved global from the encoded bytes
  // against the original story bytes.
  CHECK(compressedRestore.dynamic[0x400] == currentDynamic[0x400]);
  CHECK(compressedRestore.dynamic[0x401] == currentDynamic[0x401]);
  CHECK(compressedRestore.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(compressedRestore.machine.transcript()) == "RESTORED\n41\n");
}

void testPagedRestartRereadsSource() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::put16(story.data, 0x400, 41);  // original global 0
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.twoVariableSmallBranch(0x01, 0x10, 41, true, "ok");
  code.twoSmall(0x0D, 0x10, 99);  // global 0 = 99
  code.var(0x04, {0, 0}, {0x700, 0x720});  // aread: pause for a line
  code.store(0x10);
  code.op0(0x07);  // restart
  code.op0(0x0B);
  code.op0(0x0A);
  code.label("ok");
  code.op0(0x02);
  code.text("OK");
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  PagedFixture fixture(story);
  CHECK(fixture.load());
  // Simulate a running story that changed dynamic memory before restarting.
  fixture.dynamic[0x400] = 0;
  fixture.dynamic[0x401] = 0;
  CHECK(fixture.machine.run() == zmachine::RunStatus::NeedLine);
  const size_t readsBefore = fixture.source.reads;
  CHECK(fixture.machine.submitLine("x") == zmachine::RunStatus::Quit);
  CHECK(fixture.source.reads > readsBefore);
  CHECK(std::string(fixture.machine.transcript()) == "OK\n");
}

void testPagedVerifyReadsOriginalBytes() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.twoSmall(0x0D, 0x10, 77);  // mutate dynamic memory
  code.op0(0x0D);                 // verify checksum
  code.branch(true, "ok");
  code.op0(0x02);
  code.text("BAD");
  code.op0(0x0B);
  code.op0(0x0A);
  code.label("ok");
  code.op0(0x02);
  code.text("OK");
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  PagedFixture fixture(story);
  CHECK(fixture.load());
  CHECK(fixture.machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(fixture.machine.transcript()) == "OK\n");
}

}  // namespace

int main() {
  testPagedRunAndCache();
  testPagedSaveRestoreAndCompressedRestore();
  testPagedRestartRereadsSource();
  testPagedVerifyReadsOriginalBytes();
  std::printf("zmachine paged: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
