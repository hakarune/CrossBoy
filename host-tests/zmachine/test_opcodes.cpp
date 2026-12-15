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
  code.twoSmall(0x0D, 0x10, 10);     // global 0 = 10
  code.twoSmall(0x0D, 0x11, 5);      // global 1 = 5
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

  code.var(0x08, {1}, {7});     // push 7
  code.var(0x09, {1}, {0x15});  // pull into global 5
  printGlobal(code, 0x15);

  code.var(0x01, {0, 1, 0}, {0x740, 1, 0x1234});   // storew
  code.twoVariableForm(0x0F, {0, 1}, {0x740, 1});  // loadw
  code.store(0x16);
  printGlobal(code, 0x16);
  code.var(0x02, {0, 1, 1}, {0x750, 2, 0xAB});     // storeb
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

void testV5ObjectTree() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.oneSmall(0x02, 1);  // get_child room
  code.store(0x10);
  code.branch(true, "c1");
  code.label("c1");
  printGlobal(code, 0x10);
  code.oneSmall(0x01, 2);  // get_sibling lamp
  code.store(0x10);
  code.branch(true, "s1");
  code.label("s1");
  printGlobal(code, 0x10);
  code.oneSmall(0x03, 3);  // get_parent key
  code.store(0x10);
  printGlobal(code, 0x10);
  code.twoSmallSmallBranch(0x06, 3, 1, true, "jin");  // jin key room
  printText(code, "BAD");
  code.jump("afterJin");
  code.label("jin");
  printText(code, "J");
  code.op0(0x0B);
  code.label("afterJin");
  code.twoSmall(0x0E, 3, 1);  // insert_obj key room
  code.oneSmall(0x02, 1);
  code.store(0x10);
  code.branch(true, "c2");
  code.label("c2");
  printGlobal(code, 0x10);
  code.oneSmall(0x09, 3);  // remove_obj key
  code.oneSmall(0x02, 1);
  code.store(0x10);
  code.branch(true, "c3");
  code.label("c3");
  printGlobal(code, 0x10);
  code.oneSmall(0x03, 3);  // key now has no parent
  code.store(0x10);
  printGlobal(code, 0x10);
  code.twoSmall(0x0B, 1, 40);  // set_attr room 40 (top bit of byte 5)
  code.twoSmallSmallBranch(0x0A, 1, 40, true, "a1");
  printText(code, "BAD");
  code.jump("afterA1");
  code.label("a1");
  printText(code, "A");
  code.op0(0x0B);
  code.label("afterA1");
  code.twoSmall(0x0C, 1, 40);  // clear_attr
  code.twoSmallSmallBranch(0x0A, 1, 40, true, "a2");
  printText(code, "B");
  code.op0(0x0B);
  code.label("a2");
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  CHECK(machine.run() == zmachine::RunStatus::Quit);
  const std::string transcript = machine.transcript();
  CHECK(transcript.find("2\n3\n1\nJ\n3\n2\n0\n") != std::string::npos);
  CHECK(transcript.find("A\n") != std::string::npos);
  CHECK(transcript.find("B\n") != std::string::npos);
}

void testTables() {
  zmtest::Story story = zmtest::buildStory(5);
  const uint8_t table[] = {'A', 'B', 'C', 0, 0, 'D', 'E', 'F'};
  for (size_t i = 0; i < sizeof(table); ++i) story.data[0x760 + i] = table[i];
  for (uint32_t i = 0; i < 6; ++i) story.data[0x780 + i] = static_cast<uint8_t>('A' + i);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.var(0x0A, {1}, {3});
  code.var(0x0B, {1}, {1});
  code.var(0x0F, {1, 1}, {2, 2});
  code.var(0x1E, {0, 1, 1, 1}, {0x760, 3, 2, 2});     // print_table
  code.var(0x1D, {0, 0, 0}, {0x780, 0x782, 0xFFFC});  // copy_table size -4
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  CHECK(machine.run() == zmachine::RunStatus::Quit);
  const char* row1 = machine.upperLine(1);
  CHECK(row1[1] == 'A' && row1[2] == 'B' && row1[3] == 'C');
  const char* row2 = machine.upperLine(2);
  CHECK(row2[1] == 'D' && row2[2] == 'E' && row2[3] == 'F');
  CHECK(machine.peek(0x780) == 'A');
  CHECK(machine.peek(0x781) == 'B');
  CHECK(machine.peek(0x782) == 'A');
  CHECK(machine.peek(0x783) == 'B');
  CHECK(machine.peek(0x784) == 'A');
  CHECK(machine.peek(0x785) == 'B');
}

void testOutputStreamThree() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.var(0x13, {1, 0}, {3, 0x760});  // output_stream 3, table 0x760
  code.op0(0x02);
  code.text("ABC");
  code.var(0x13, {0}, {0xFFFD});  // output_stream -3
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);
  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  CHECK(machine.run() == zmachine::RunStatus::Quit);
  CHECK(machine.peekWord(0x760) == 3);
  CHECK(machine.peekWord(0x762) == 'A');
  CHECK(machine.peekWord(0x764) == 'B');
  CHECK(machine.peekWord(0x766) == 'C');
  CHECK(std::string(machine.transcript()) == "ABC");
}

void testEncodeTextAndArgCount() {
  zmtest::Story story = zmtest::buildStory(5);
  const char* word = "take";
  for (size_t i = 0; i < 4; ++i) story.data[0x780 + i] = static_cast<uint8_t>(word[i]);
  const uint32_t routineAddress = zmtest::kCode + 0x800;
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.var(0x1C, {0, 1, 1, 0}, {0x780, 4, 0, 0x790});                // encode_text
  code.var(0x00, {0}, {static_cast<uint16_t>(routineAddress / 4)});  // call with no args
  code.store(0x10);
  code.var(0x00, {0, 1}, {static_cast<uint16_t>(routineAddress / 4), 7});  // call with one arg
  code.store(0x11);
  code.op0(0x0A);
  code.finish();

  zmtest::Code routine(story.data, routineAddress, 5);
  routine.routineHeader(0);
  routine.var(0x1F, {1}, {1});  // check_arg_count 1
  routine.branch(true, "has");
  routine.op0(0x02);
  routine.text("N");
  routine.oneSmall(0x0B, 0);
  routine.label("has");
  routine.op0(0x02);
  routine.text("Y");
  routine.oneSmall(0x0B, 0);
  routine.finish();
  zmtest::finishStory(story, zmtest::kCode);

  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  CHECK(machine.run() == zmachine::RunStatus::Quit);
  CHECK(std::string(machine.transcript()) == "NY");
  const uint8_t expected[6] = {0x64, 0xD0, 0x28, 0xA5, 0x94, 0xA5};
  for (uint32_t i = 0; i < 6; ++i) CHECK(machine.peek(0x790 + i) == expected[i]);
}

void testReadChar() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.var(0x16, {}, {});  // read_char
  code.store(0x10);
  code.var(0x06, {2}, {0x10});
  code.op0(0x0B);
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);
  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  CHECK(machine.run() == zmachine::RunStatus::NeedChar);
  CHECK(machine.submitChar('A') == zmachine::RunStatus::Quit);
  CHECK(std::string(machine.transcript()) == "65\n");
}

void testUpperWindow() {
  zmtest::Story story = zmtest::buildStory(5);
  zmtest::Code code(story.data, zmtest::kCode, 5);
  code.var(0x0A, {1}, {3});        // split_window 3
  code.var(0x0B, {1}, {1});        // set_window 1
  code.var(0x0F, {1, 1}, {1, 1});  // set_cursor 1,1
  code.var(0x05, {1}, {65});       // print_char 'A'
  code.var(0x0F, {1, 1}, {1, 2});  // set_cursor 1,2
  code.var(0x0E, {1}, {1});        // erase_line 1
  code.var(0x0F, {1, 1}, {2, 3});  // set_cursor 2,3
  code.var(0x05, {1}, {88});       // print_char 'X'
  code.var(0x10, {0}, {0x740});    // get_cursor 0x740
  code.op0(0x0A);
  code.finish();
  zmtest::finishStory(story, zmtest::kCode);

  std::vector<uint8_t> pristine(0x800, 0);
  std::vector<uint8_t> scratch(262144, 0);
  Host host;
  zmachine::Machine machine;
  CHECK(machine.load(story.data.data(), story.data.size(), pristine.data(), pristine.size(), scratch.data(),
                     scratch.size(), &host));
  CHECK(machine.run() == zmachine::RunStatus::Quit);
  CHECK(machine.upperHeight() == 3);
  const char* row0 = machine.upperLine(0);
  CHECK(row0[0] == 'A');
  CHECK(row0[1] == ' ');
  CHECK(row0[79] == ' ');
  CHECK(row0[80] == '\0');
  const char* row1 = machine.upperLine(1);
  CHECK(row1[2] == 'X');
  CHECK(machine.peekWord(0x740) == 2);  // rows and columns are 1-based
  CHECK(machine.peekWord(0x742) == 4);  // X was written at column 3, then the cursor moved

  // Version 3 clears the upper window when split_window is called.
  zmtest::Story v3 = zmtest::buildStory(3);
  zmtest::Code v3code(v3.data, zmtest::kCode, 3);
  v3code.var(0x0A, {1}, {2});
  v3code.var(0x0B, {1}, {1});
  v3code.var(0x0F, {1, 1}, {1, 1});
  v3code.var(0x05, {1}, {65});
  v3code.var(0x0A, {1}, {2});
  v3code.op0(0x0A);
  v3code.finish();
  zmtest::finishStory(v3, zmtest::kCode);
  std::vector<uint8_t> pristine3(0x800, 0);
  std::vector<uint8_t> scratch3(262144, 0);
  Host host3;
  zmachine::Machine machine3;
  CHECK(machine3.load(v3.data.data(), v3.data.size(), pristine3.data(), pristine3.size(), scratch3.data(),
                      scratch3.size(), &host3));
  CHECK(machine3.run() == zmachine::RunStatus::Quit);
  CHECK(machine3.upperLine(0)[0] == '\0');

  // A newline at the bottom of a one-line upper window does not scroll the
  // line away, and set_cursor below the split grows the split instead of
  // silently dropping a menu.
  zmtest::Story clip = zmtest::buildStory(5);
  zmtest::Code clipCode(clip.data, zmtest::kCode, 5);
  clipCode.var(0x0A, {1}, {1});        // split_window 1
  clipCode.var(0x0B, {1}, {1});        // set_window 1
  clipCode.var(0x0F, {1, 1}, {1, 1});  // set_cursor 1,1
  clipCode.var(0x05, {1}, {65});       // 'A'
  clipCode.op0(0x0B);                  // new_line
  clipCode.var(0x05, {1}, {66});       // 'B' clips below the window
  clipCode.var(0x0F, {1, 1}, {3, 1});  // set_cursor 3,1 grows the split
  clipCode.var(0x05, {1}, {67});       // 'C'
  clipCode.var(0x0B, {1}, {0});        // set_window 0
  clipCode.var(0x0B, {1}, {1});        // selecting upper again resets to (1,1)
  clipCode.var(0x05, {1}, {68});       // 'D' overwrites the first line's first cell
  clipCode.op0(0x0A);
  clipCode.finish();
  zmtest::finishStory(clip, zmtest::kCode);
  std::vector<uint8_t> pristineClip(0x800, 0);
  std::vector<uint8_t> scratchClip(262144, 0);
  Host hostClip;
  zmachine::Machine clipMachine;
  CHECK(clipMachine.load(clip.data.data(), clip.data.size(), pristineClip.data(), pristineClip.size(),
                         scratchClip.data(), scratchClip.size(), &hostClip));
  CHECK(clipMachine.run() == zmachine::RunStatus::Quit);
  CHECK(clipMachine.upperHeight() == 3);
  CHECK(clipMachine.upperLine(0)[0] == 'D');
  CHECK(clipMachine.upperLine(0)[1] == '\0');
  CHECK(clipMachine.upperLine(2)[0] == 'C');
}

}  // namespace

int main() {
  testOpcodes();
  testV5ObjectTree();
  testTables();
  testOutputStreamThree();
  testEncodeTextAndArgCount();
  testReadChar();
  testUpperWindow();
  std::printf("zmachine opcodes: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
