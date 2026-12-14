// Arithmetic, branching, the stack, memory, objects, properties, routines and
// random, all through a V3 story's own instructions.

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

void printGlobal(zmtest::Code& code, const uint8_t variable) {
  code.var(0x06, {2}, {variable});  // print_num with the variable's value
  code.op0(0x0B);                   // new_line
}

void printText(zmtest::Code& code, const std::string& text) {
  code.op0(0x02);
  code.text(text);
}

void testOpcodes() {
  zmtest::Story story = zmtest::buildStory(3);
  story.data[0x740] = 0;
  story.data[0x741] = 1;
  story.data[0x742] = 0;
  story.data[0x743] = 2;
  story.data[0x744] = 0;
  story.data[0x745] = 3;
  story.data[0x746] = 0;
  story.data[0x747] = 4;

  zmtest::Code code(story.data, zmtest::kCode, 3);
  code.twoSmall(0x0D, 0x10, 10);  // global 0 = 10
  code.twoSmall(0x0D, 0x11, 5);   // global 1 = 5
  code.twoVarVar(0x14, 0x10, 0x11);  // add -> global 2
  code.store(0x12);
  printGlobal(code, 0x12);
  code.twoVarVar(0x15, 0x10, 0x11);  // sub
  code.store(0x12);
  printGlobal(code, 0x12);
  code.twoVarVar(0x16, 0x10, 0x11);  // mul
  code.store(0x12);
  printGlobal(code, 0x12);
  code.twoVarVar(0x17, 0x10, 0x11);  // div
  code.store(0x12);
  printGlobal(code, 0x12);
  code.twoVarVar(0x18, 0x10, 0x11);  // mod
  code.store(0x12);
  printGlobal(code, 0x12);

  code.op0(0x0D);  // verify, after dynamic memory has changed
  code.branch(true, "verified");
  printText(code, "BAD");
  code.jump("afterVerify");
  code.label("verified");
  printText(code, "V");
  code.op0(0x0B);
  code.label("afterVerify");

  code.oneVariableBranch(0x00, 0x14, true, "zero");  // jz global 4 (zero)
  printText(code, "BAD");
  code.jump("afterZero");
  code.label("zero");
  printText(code, "Z");
  code.op0(0x0B);
  code.label("afterZero");

  code.twoSmallSmallBranch(0x02, 5, 10, true, "less");  // jl
  printText(code, "BAD");
  code.jump("afterLess");
  code.label("less");
  printText(code, "L");
  code.op0(0x0B);
  code.label("afterLess");

  code.twoSmallSmallBranch(0x03, 10, 5, true, "greater");  // jg
  printText(code, "BAD");
  code.jump("afterGreater");
  code.label("greater");
  printText(code, "G");
  code.op0(0x0B);
  code.label("afterGreater");

  code.twoSmallSmallBranch(0x01, 7, 7, true, "equal");  // je
  printText(code, "BAD");
  code.jump("afterEqual");
  code.label("equal");
  printText(code, "E");
  code.op0(0x0B);
  code.label("afterEqual");

  code.var(0x08, {1}, {7});           // push 7
  code.var(0x09, {1}, {0x15});        // pull into global 5
  printGlobal(code, 0x15);

  code.var(0x01, {0, 1, 0}, {0x740, 1, 0x1234});  // storew
  code.twoVariableForm(0x0F, {0, 1}, {0x740, 1});  // loadw
  code.store(0x16);
  printGlobal(code, 0x16);
  code.var(0x02, {0, 1, 1}, {0x750, 2, 0xAB});  // storeb
  code.twoVariableForm(0x10, {0, 1}, {0x750, 2});  // loadb
  code.store(0x16);
  printGlobal(code, 0x16);

  code.twoSmall(0x11, 1, 2);  // get_prop room 2
  code.store(0x16);
  printGlobal(code, 0x16);
  code.var(0x03, {1, 1, 0}, {1, 2, 4321});  // put_prop
  code.twoSmall(0x11, 1, 2);
  code.store(0x16);
  printGlobal(code, 0x16);
  code.twoSmall(0x12, 1, 2);  // get_prop_addr
  code.store(0x16);
  printGlobal(code, 0x16);
  code.twoSmall(0x13, 1, 0);  // get_next_prop from 0
  code.store(0x16);
  printGlobal(code, 0x16);

  code.twoSmallSmallBranch(0x0A, 1, 3, true, "attrSet");  // test_attr room 3
  printText(code, "N");
  code.jump("attrDone");
  code.label("attrSet");
  printText(code, "BAD");
  code.label("attrDone");
  code.op0(0x0B);
  code.twoSmall(0x0B, 1, 3);  // set_attr
  code.twoSmallSmallBranch(0x0A, 1, 3, true, "attrSet2");
  printText(code, "BAD");
  code.jump("attrDone2");
  code.label("attrSet2");
  printText(code, "A");
  code.label("attrDone2");
  code.twoSmall(0x0C, 1, 3);  // clear_attr
  code.op0(0x0B);

  code.oneSmall(0x02, 1);  // get_child room
  code.store(0x16);
  code.branch(true, "child1");
  code.label("child1");
  printGlobal(code, 0x16);
  code.oneSmall(0x01, 2);  // get_sibling lamp
  code.store(0x16);
  code.branch(true, "sibling1");
  code.label("sibling1");
  printGlobal(code, 0x16);
  code.oneSmall(0x03, 3);  // get_parent key
  code.store(0x16);
  printGlobal(code, 0x16);
  code.twoSmall(0x0E, 3, 1);  // insert_obj key room
  code.oneSmall(0x02, 1);
  code.store(0x16);
  code.branch(true, "child2");
  code.label("child2");
  printGlobal(code, 0x16);

  code.var(0x07, {0}, {0xFFFB});  // random -5: seed
  code.store(0x17);
  code.var(0x07, {1}, {10});  // random 10 -> global 7
  code.store(0x17);

  code.var(0x17, {1, 0, 1}, {3, 0x740, 4});  // scan_table 3 in 0x740, 4 words
  code.store(0x18);
  code.branch(true, "found");
  printText(code, "BAD");
  code.jump("afterScan");
  code.label("found");
  printGlobal(code, 0x18);
  code.label("afterScan");

  const uint32_t addRoutine = zmtest::kCode + 0x800;
  const uint32_t oneRoutine = zmtest::kCode + 0x810;
  code.var(0x00, {0, 1, 1}, {static_cast<uint16_t>(addRoutine / 2), 20, 22});  // call_vs add(20,22)
  code.store(0x1A);
  printGlobal(code, 0x1A);
  code.var(0x00, {0}, {static_cast<uint16_t>(oneRoutine / 2)});  // call_vs one()
  code.store(0x1B);
  printGlobal(code, 0x1B);

  printText(code, "DONE");
  code.op0(0x0A);  // quit
  code.finish();

  zmtest::Code add(story.data, addRoutine, 3);
  add.routineHeader(3);
  add.twoVarVar(0x14, 1, 2);  // variable 1 = variable 1 + variable 2
  add.store(3);
  add.oneVariable(0x0B, 3);  // ret variable 3
  add.finish();

  zmtest::Code one(story.data, oneRoutine, 3);
  one.routineHeader(0);
  one.oneSmall(0x0B, 7);  // ret 7
  one.finish();

  zmtest::finishStory(story, zmtest::kCode);

  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  const zmachine::RunStatus runStatus = machine.run();
  const std::string transcript = machine.transcript();
  CHECK(runStatus == zmachine::RunStatus::Quit);
  CHECK(transcript.find("15\n5\n50\n2\n0\n") == 0);
  CHECK(transcript.find("V\n") != std::string::npos);
  CHECK(transcript.find("Z\n") != std::string::npos);
  CHECK(transcript.find("L\n") != std::string::npos);
  CHECK(transcript.find("G\n") != std::string::npos);
  CHECK(transcript.find("E\n") != std::string::npos);
  CHECK(transcript.find("7\n") != std::string::npos);
  CHECK(transcript.find("4660\n") != std::string::npos);
  CHECK(transcript.find("171\n") != std::string::npos);
  CHECK(transcript.find("1234\n") != std::string::npos);
  CHECK(transcript.find("4321\n") != std::string::npos);
  CHECK(transcript.find("1548\n") != std::string::npos);
  CHECK(transcript.find("3\n") != std::string::npos);
  CHECK(transcript.find("N\n") != std::string::npos);
  CHECK(transcript.find("A\n") != std::string::npos);
  CHECK(transcript.find("2\n3\n1\n3\n") != std::string::npos);
  CHECK(transcript.find("1860\n") != std::string::npos);
  CHECK(transcript.find("42\n7\nDONE") != std::string::npos);
  const uint16_t random = machine.peekWord(0x400 + 7 * 2);
  CHECK(random >= 1 && random <= 10);
  // The dictionary and object table were left alone by these opcodes.
  CHECK(machine.peekWord(0x400) == 10);
  CHECK(machine.peekWord(0x402) == 5);
}

}  // namespace

int main() {
  testOpcodes();
  std::printf("zmachine opcodes: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
