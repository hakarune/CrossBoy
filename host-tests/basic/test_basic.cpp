// The BASIC suite. Whole programs in, exact transcripts out. The sink is the
// real Terminal the device draws, so the wrap, zone and scrollback rules are
// checked here too, not just the language.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "BasicFormat.h"
#include "BasicInterpreter.h"
#include "BasicPrograms.h"
#include "BasicTerminal.h"
#include "../../src/apps_local/AppMemory.h"

static int checks = 0;
static int failed = 0;

static void check(const bool ok, const char* what, const std::string& detail = "") {
  ++checks;
  if (!ok) {
    ++failed;
    std::printf("FAIL %s", what);
    if (!detail.empty()) std::printf("  got: %s", detail.c_str());
    std::printf("\n");
  }
}

// The whole transcript: every committed line with its newline, then the line
// still being typed, if any.
static std::string transcript(const basic::Terminal& t) {
  std::string s;
  for (int i = 0; i < t.count(); ++i) {
    s += t.line(i);
    s += "\n";
  }
  if (t.currentLen() > 0) s += t.current();
  return s;
}

// Load, run to the end, return what the terminal holds.
static std::string run(const char* program) {
  basic::Interpreter in;
  basic::Terminal term;
  in.setIo(&term);
  if (!in.load(program)) return std::string("<load failed: ") + in.errorMessage() + ">";
  in.run();
  while (in.pump(100000) == basic::Status::Running) {
  }
  return transcript(term);
}

// Load, run until INPUT, feed one line, run to the end.
static std::string runWithInput(const char* program, const char* line1, const char* line2 = nullptr) {
  basic::Interpreter in;
  basic::Terminal term;
  in.setIo(&term);
  if (!in.load(program)) return std::string("<load failed: ") + in.errorMessage() + ">";
  in.run();
  basic::Status st = in.pump(100000);
  check(st == basic::Status::NeedInput, "program waits for INPUT");
  in.provideInput(line1);
  st = in.pump(100000);
  if (line2 != nullptr) {
    check(st == basic::Status::NeedInput, "program waits for a second INPUT");
    in.provideInput(line2);
    st = in.pump(100000);
  }
  check(st == basic::Status::Finished, "program with input finishes");
  return transcript(term);
}

static void checkStatus(const char* program, const basic::Status want, const int wantLine, const char* wantMessage) {
  basic::Interpreter in;
  basic::Terminal term;
  in.setIo(&term);
  in.load(program);
  in.run();
  const basic::Status st = in.pump(100000);
  ++checks;
  if (st != want || (wantLine >= 0 && in.errorLine() != wantLine) ||
      (wantMessage != nullptr && std::strcmp(in.errorMessage(), wantMessage) != 0)) {
    ++failed;
    std::printf("FAIL status of %s  got status=%d line=%d msg=%s\n", program, static_cast<int>(st), in.errorLine(),
                in.errorMessage());
  }
}

int main() {
  using basic::Status;

  // ---- PRINT --------------------------------------------------------------
  check(run("10 PRINT \"HELLO\"\n") == "HELLO\nREADY.\n", "PRINT a string");
  check(run("10 PRINT 1\n20 PRINT -5\n30 PRINT 0\n") == " 1\n-5\n 0\nREADY.\n", "PRINT whole numbers");
  check(run("10 PRINT 3.5\n20 PRINT .5\n30 PRINT -0.25\n") == " 3.5\n .5\n-.25\nREADY.\n", "PRINT fractions");
  check(run("10 PRINT 10000000\n20 PRINT 9999999\n30 PRINT 1234567890\n") == " 1E+07\n 9999999\n 1.23457E+09\nREADY.\n",
        "PRINT big numbers");
  check(run("10 PRINT 0.01\n20 PRINT 0.005\n") == " .01\n 5E-03\nREADY.\n", "PRINT small numbers");
  check(run("10 PRINT 1;2;3\n") == " 1 2 3\nREADY.\n", "PRINT with semicolons");
  {
    const std::string want = " 1" + std::string(12, ' ') + " 2\nREADY.\n";
    check(run("10 PRINT 1,2\n") == want, "PRINT with a comma jumps zones");
  }
  check(run("10 PRINT \"A\"; \"B\"\n") == "AB\nREADY.\n", "PRINT without separators");
  check(run("10 ? \"Q\"\n") == "Q\nREADY.\n", "? is PRINT");
  check(run("10 PRINT TAB(10); \"X\"\n") == std::string(9, ' ') + "X\nREADY.\n", "TAB");
  check(run("10 PRINT \"A\"; SPC(3); \"B\"\n") == "A   B\nREADY.\n", "SPC");
  check(run("10 PRINT \"NO NEWLINE\";\n") == "NO NEWLINE\nREADY.\n", "trailing semicolon still ends at READY");

  // ---- operator precedence ------------------------------------------------
  check(run("10 PRINT 2+3*4\n") == " 14\nREADY.\n", "* before +");
  check(run("10 PRINT (2+3)*4\n") == " 20\nREADY.\n", "parentheses");
  check(run("10 PRINT 2^3^2\n") == " 512\nREADY.\n", "^ is right associative");
  check(run("10 PRINT -2^2\n") == "-4\nREADY.\n", "unary minus binds looser than ^");
  check(run("10 PRINT 7/2\n20 PRINT 2*-3\n") == " 3.5\n-6\nREADY.\n", "division and unary minus");
  check(run("10 PRINT 6 AND 3\n20 PRINT 6 OR 3\n30 PRINT NOT 0\n40 PRINT NOT 1\n50 PRINT 1 AND 2\n") ==
            " 2\n 7\n-1\n-2\n 0\nREADY.\n",
        "AND OR NOT bitwise");
  check(run("10 PRINT (3>2) AND (2>1)\n20 PRINT 1=2\n") == "-1\n 0\nREADY.\n", "comparisons yield -1 and 0");
  check(run("10 PRINT 3<>4\n20 PRINT 3<=3\n30 PRINT 4>=5\n") == "-1\n-1\n 0\nREADY.\n", "<> <= >=");
  check(run("10 PRINT \"ABC\" < \"ABD\"\n") == "-1\nREADY.\n", "string comparison");

  // ---- functions ----------------------------------------------------------
  check(run("10 PRINT INT(3.99)\n20 PRINT INT(-1.5)\n30 PRINT ABS(-3)\n40 PRINT SGN(-9)\n50 PRINT SGN(0)\n") ==
            " 3\n-2\n 3\n-1\n 0\nREADY.\n",
        "INT ABS SGN");
  check(run("10 PRINT SQR(16)\n20 PRINT SQR(2)\n") == " 4\n 1.41421\nREADY.\n", "SQR");
  check(run("10 PRINT SIN(0)\n20 PRINT COS(0)\n30 PRINT TAN(0)\n40 PRINT ATN(1)\n50 PRINT LOG(1)\n60 PRINT EXP(0)\n") ==
            " 0\n 1\n 0\n .785398\n 0\n 1\nREADY.\n",
        "trig, LOG, EXP at nice values");
  check(run("10 PRINT LOG(EXP(1))\n") == " 1\nREADY.\n", "LOG(EXP(1)) is 1");
  check(run("10 PRINT LEN(\"ABC\")\n") == " 3\nREADY.\n", "LEN");
  check(run("10 PRINT LEFT$(\"ABCDEF\", 2)\n20 PRINT RIGHT$(\"ABCDEF\", 2)\n30 PRINT LEFT$(\"AB\", 9)\n") ==
            "AB\nEF\nAB\nREADY.\n",
        "LEFT$ RIGHT$");
  check(run("10 PRINT MID$(\"ABCDEF\", 2, 3)\n20 PRINT MID$(\"ABCDEF\", 3)\n30 PRINT MID$(\"ABC\", 9)\n") ==
            "BCD\nCDEF\n\nREADY.\n",
        "MID$, two and three arguments");
  check(run("10 PRINT STR$(42)\n20 PRINT VAL(\" 12.5\")\n30 PRINT VAL(\"X5\")\n") == " 42\n 12.5\n 0\nREADY.\n",
        "STR$ VAL");
  check(run("10 PRINT CHR$(65)\n20 PRINT ASC(\"A\")\n") == "A\n 65\nREADY.\n", "CHR$ ASC");
  check(run("10 A$ = \"FOO\" + \"BAR\"\n20 PRINT A$\n") == "FOOBAR\nREADY.\n", "string concatenation");

  // ---- LET, variables, arrays --------------------------------------------
  check(run("10 LET X = 5\n20 X = X + 1\n30 PRINT X\n") == " 6\nREADY.\n", "LET and implied LET");
  check(run("10 DIM A(5)\n20 A(0) = 1\n30 A(5) = 6\n40 PRINT A(0) + A(5)\n") == " 7\nREADY.\n", "DIM A(5) holds 0..5");
  check(run("10 PRINT B(3)\n") == " 0\nREADY.\n", "undimensioned array reads 0");
  check(run("10 DIM M(2,3)\n20 M(1,2) = 9\n30 PRINT M(1,2)\n") == " 9\nREADY.\n", "two dimensions");
  check(run("10 DIM A(5)\n20 A(6) = 1\n") == "?SUBSCRIPT OUT OF RANGE IN 20\nREADY.\n", "subscript out of range");
  check(run("10 DIM A(5)\n20 DIM A(9)\n") == "?REDIM'D ARRAY IN 20\nREADY.\n", "double DIM");

  // ---- FOR / NEXT ---------------------------------------------------------
  check(run("10 FOR I = 1 TO 3\n20 PRINT I;\n30 NEXT I\n") == " 1 2 3\nREADY.\n", "FOR with NEXT I");
  check(run("10 FOR I = 1 TO 3 : PRINT I; : NEXT I\n") == " 1 2 3\nREADY.\n", "FOR on one line");
  check(run("10 FOR I = 5 TO 1\n20 PRINT \"X\"\n30 NEXT I\n40 PRINT \"DONE\"\n") == "DONE\nREADY.\n",
        "a FOR whose first pass does not run is skipped");
  check(run("10 FOR I = 10 TO 1 STEP -3\n20 PRINT I;\n30 NEXT I\n") == " 10 7 4 1\nREADY.\n", "negative STEP");
  check(run("10 FOR I = 1 TO 10 STEP 3\n20 PRINT I;\n30 NEXT I\n") == " 1 4 7 10\nREADY.\n", "STEP 3");
  check(run("10 FOR I = 1 TO 3\n20 NEXT I\n30 PRINT I\n") == " 4\nREADY.\n", "the loop variable after NEXT");
  check(
      run("10 FOR I = 1 TO 2\n20 FOR J = 1 TO 2\n30 PRINT I*10+J;\n40 NEXT J\n50 NEXT I\n") == " 11 12 21 22\nREADY.\n",
      "nested FOR");
  check(run("10 NEXT I\n") == "?NEXT WITHOUT FOR IN 10\nREADY.\n", "NEXT without FOR");
  // A program that runs past its last line stops there; the FOR frame dies
  // with it, so a missing NEXT is not an error.
  check(run("10 FOR I = 1 TO 2\n20 PRINT I;\n") == " 1\nREADY.\n", "falling off the end stops the program");
  // A GOTO out of a FOR loop dies quietly at the NEXT it can no longer reach.
  check(run("10 FOR I = 1 TO 10\n20 IF I = 3 THEN 50\n30 NEXT I\n50 PRINT \"OUT\"; I\n") == "OUT 3\nREADY.\n",
        "GOTO out of a FOR");

  // ---- IF / GOTO ----------------------------------------------------------
  check(run("10 X = 5\n20 IF X = 5 THEN 100\n30 PRINT \"NO\"\n40 END\n100 PRINT \"YES\"\n") == "YES\nREADY.\n",
        "IF...THEN with a line number");
  check(run("10 IF 1 > 2 THEN PRINT \"BIG\"\n20 PRINT \"SMALL\"\n") == "SMALL\nREADY.\n",
        "a false IF skips the whole line");
  check(run("10 IF 2 > 1 THEN PRINT \"A\" : PRINT \"B\"\n") == "A\nB\nREADY.\n", "THEN runs the rest of the line");
  check(run("10 GOTO 30\n20 PRINT \"SKIPPED\"\n30 PRINT \"HERE\"\n") == "HERE\nREADY.\n", "GOTO");
  check(run("10 GOTO 99\n") == "?UNDEFINED LINE NUMBER IN 10\nREADY.\n", "GOTO a line that is not there");

  // ---- GOSUB --------------------------------------------------------------
  check(run("10 GOSUB 100\n20 PRINT \"MAIN\"\n30 END\n100 GOSUB 200\n110 PRINT \"SUB1\"\n120 RETURN\n"
            "200 PRINT \"SUB2\"\n210 RETURN\n") == "SUB2\nSUB1\nMAIN\nREADY.\n",
        "nested GOSUB");
  check(run("10 RETURN\n") == "?RETURN WITHOUT GOSUB IN 10\nREADY.\n", "RETURN without GOSUB");

  // ---- ON ... GOTO / GOSUB ------------------------------------------------
  check(run("10 N = 2\n20 ON N GOTO 100, 200, 300\n30 PRINT \"FALL\"\n40 END\n100 PRINT \"ONE\" : END\n"
            "200 PRINT \"TWO\" : END\n300 PRINT \"THREE\" : END\n") == "TWO\nREADY.\n",
        "ON GOTO picks the second");
  check(run("10 N = 5\n20 ON N GOTO 100, 200\n30 PRINT \"FALL\"\n40 END\n100 PRINT \"ONE\" : END\n"
            "200 PRINT \"TWO\" : END\n") == "FALL\nREADY.\n",
        "ON GOTO out of range falls through");
  check(run("10 ON 1 GOSUB 100\n20 PRINT \"BACK\"\n30 END\n100 PRINT \"SUB\"\n110 RETURN\n") == "SUB\nBACK\nREADY.\n",
        "ON GOSUB returns");

  // ---- DATA / READ / RESTORE ---------------------------------------------
  check(run("10 DATA 1, TWO, \"THREE, FOUR\"\n20 READ A, B$, C$\n30 PRINT A; \" \"; B$; \" \"; C$\n40 RESTORE\n"
            "50 READ D\n60 PRINT D\n") == " 1 TWO THREE, FOUR\n 1\nREADY.\n",
        "DATA, READ, RESTORE");
  check(run("10 DATA 10, 20, 30\n20 READ A\n30 RESTORE 10\n40 READ B\n50 PRINT A; B\n") == " 10 10\nREADY.\n",
        "RESTORE to a line number");
  check(run("10 READ A\n") == "?OUT OF DATA IN 10\nREADY.\n", "READ past the data");
  check(run("10 DATA 5\n20 READ A$\n") == "?SYNTAX ERROR IN 20\nREADY.\n", "READ a number into a string");
  check(run("10 FOR I = 1 TO 3\n20 READ V\n30 PRINT V;\n40 NEXT I\n50 DATA 7, 8, 9\n") == " 7 8 9\nREADY.\n",
        "READ inside a FOR");

  // ---- DEF FN -------------------------------------------------------------
  check(run("10 DEF FNF(X) = X*X + 1\n20 PRINT FNF(3)\n") == " 10\nREADY.\n", "DEF FN");
  check(run("10 DEF FNA(X) = X + 1\n20 X = 100\n30 PRINT FNA(1); X\n") == " 2 100\nREADY.\n",
        "the FN parameter does not clobber the program's variable");
  check(run("10 PRINT FNF(1)\n") == "?UNDEFINED FUNCTION IN 10\nREADY.\n", "an undefined FN");

  // ---- END / STOP / REM ---------------------------------------------------
  check(run("10 PRINT \"A\"\n20 END\n30 PRINT \"B\"\n") == "A\nREADY.\n", "END stops");
  check(run("10 REM NOTHING\n20 PRINT \"A\" ' short remark\n") == "A\nREADY.\n", "REM and '");
  {
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    in.load("10 STOP\n");
    in.run();
    const Status st = in.pump(1000);
    check(st == Status::Break, "STOP breaks", transcript(term));
    check(transcript(term) == "BREAK IN 10\nREADY.\n", "STOP prints BREAK IN", transcript(term));
  }

  // ---- INPUT --------------------------------------------------------------
  check(runWithInput("10 INPUT \"NAME\"; N$\n20 PRINT \"HI \"; N$\n", "JO") == "NAME? JO\nHI JO\nREADY.\n",
        "INPUT with a prompt");
  check(runWithInput("10 INPUT A, B\n20 PRINT A + B\n", "3,4") == "? 3,4\n 7\nREADY.\n",
        "INPUT with two variables, no prompt");
  {
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    in.load("10 INPUT A\n20 PRINT A\n");
    in.run();
    (void)in.pump(1000);
    in.provideInput("XYZ");
    // A value that is not a number where a number was wanted re-prompts.
    const Status st = in.pump(1000);
    check(st == Status::NeedInput, "bad input re-prompts");
    const std::string got = transcript(term);
    check(got == "? XYZ\n?REDO FROM START\n? ", "REDO FROM START", got);
    in.provideInput("7");
    const Status st2 = in.pump(1000);
    check(st2 == Status::Finished, "input after redo finishes");
    check(transcript(term) == "? XYZ\n?REDO FROM START\n? 7\n 7\nREADY.\n", "input after redo", transcript(term));
  }

  // ---- RND ---------------------------------------------------------------
  check(run("10 X = INT(RND(1)*6) + 1\n20 IF X < 1 THEN 10\n30 IF X > 6 THEN 10\n40 PRINT \"OK\"\n") == "OK\nREADY.\n",
        "RND stays in range");
  check(run("10 A = RND(0)\n20 B = RND(0)\n30 PRINT A = B\n") == "-1\nREADY.\n", "RND(0) repeats the last");
  {
    // Two fresh interpreters roll the same dice: the run is reproducible.
    const std::string a = run("10 FOR I = 1 TO 5\n20 PRINT INT(RND(1)*100);\n30 NEXT I\n");
    const std::string b = run("10 FOR I = 1 TO 5\n20 PRINT INT(RND(1)*100);\n30 NEXT I\n");
    check(a == b && a != "", "RND is reproducible across runs", a + " vs " + b);
  }

  // ---- pump, BREAK --------------------------------------------------------
  {
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    in.load("10 I = 0\n20 I = I + 1\n30 GOTO 20\n");
    in.run();
    const Status st = in.pump(500);
    check(st == Status::Running, "an endless loop keeps returning Running");
    in.requestBreak();
    const Status st2 = in.pump(500);
    check(st2 == Status::Break, "the BREAK request stops it");
    const std::string got = transcript(term);
    check(got == "BREAK IN 30\nREADY.\n", "BREAK IN the line it stopped on", got);
  }
  {
    // BREAK also reaches a program stopped at INPUT.
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    in.load("10 INPUT A\n20 PRINT A\n");
    in.run();
    (void)in.pump(100);
    check(in.status() == Status::NeedInput, "INPUT waits");
    in.requestBreak();
    const Status st = in.pump(1);
    check(st == Status::Break, "BREAK during INPUT");
    // The BREAK lands on the line the prompt started, the way MS BASIC's
    // Ctrl-C message did.
    check(transcript(term) == "? BREAK IN 10\nREADY.\n", "BREAK during INPUT prints", transcript(term));
  }

  // ---- OCR compatibility: the Ahl type-in transcriptions ------------------
  check(run("10 PRINT\n20 PRINT \"X\"\n") == "\nX\nREADY.\n", "an empty line as the first line commits clean");
  check(run("10 PRI \"HI\"\n") == "HI\nREADY.\n", "PRI is PRINT");
  check(run("10 GOT 30\n20 PRI \"NO\"\n30 PRI \"YES\"\n") == "YES\nREADY.\n", "GOT is GOTO");
  check(run("10 PRI \"A\" \\ PRI \"B\"\n") == "A\nB\nREADY.\n", "backslash separates statements");
  check(runWithInput("10 INPL\n20 PRI L\n", "42") == "? 42\n 42\nREADY.\n", "INPL is INPUT L");
  check(runWithInput("10 INPUTZ$\n20 PRI Z$\n", "JO") == "? JO\nJO\nREADY.\n", "INPUTZ$ keeps working");
  check(run("10 PRINT \"OK\"\n") == "OK\nREADY.\n", "the rewrite leaves standard sources alone");
  check(run("10 REM USE A \\ HERE\n20 PRI \"DONE\"\n") == "DONE\nREADY.\n", "the rewrite survives REM lines");

  // ---- IF ... THEN ... ELSE ------------------------------------------------
  check(run("10 IF 1 THEN 30 ELSE 40\n20 PRINT \"NO\"\n30 PRINT \"YES\"\n40 PRINT \"END\"\n") == "YES\nEND\nREADY.\n",
        "true IF takes the THEN line number");
  check(run("10 IF 0 THEN 30 ELSE 40\n20 PRINT \"NO\"\n30 PRINT \"NO\"\n40 PRINT \"YES\"\n") == "YES\nREADY.\n",
        "false IF takes the ELSE line number");
  check(run("10 IF 1 THEN PRINT \"A\" ELSE PRINT \"B\"\n20 PRINT \"C\"\n") == "A\nC\nREADY.\n",
        "true IF skips the ELSE clause");
  check(run("10 IF 0 THEN PRINT \"A\" ELSE PRINT \"B\"\n20 PRINT \"C\"\n") == "B\nC\nREADY.\n",
        "false IF runs the ELSE clause");

  // ---- FOR slot reuse: a loop abandoned by GOTO dies when re-entered ------
  check(run("10 FOR I=1 TO 20\n20 IF I>3 THEN 50\n30 NEXT I\n50 PRINT I\n") == " 4\nREADY.\n",
        "GOTO out of a FOR does not leak its slot");

  // ---- implicit arrays take their shape from the first reference ----------
  check(run("10 A(3,4)=7\n20 PRINT A(3,4)\n") == " 7\nREADY.\n", "an implicit two-dimensional array works");
  check(run("10 A(11,1)=7\n20 PRINT A(11,1)\n") == "?SUBSCRIPT OUT OF RANGE IN 10\nREADY.\n",
        "an implicit array still holds 0..10 per dimension");

  // ---- errors -------------------------------------------------------------
  checkStatus("10 PRINT 1/0\n", Status::Error, 10, "DIVISION BY ZERO");
  checkStatus("10 X$ = 5\n", Status::Error, 10, "TYPE MISMATCH");
  checkStatus("10 PRINT SQR(-1)\n", Status::Error, 10, "ILLEGAL QUANTITY");
  checkStatus("10 PRINT LOG(0)\n", Status::Error, 10, "ILLEGAL QUANTITY");
  check(run("10 PRINT 1\n20 PRINT 2/0\n30 PRINT 3\n") == " 1\n?DIVISION BY ZERO IN 20\nREADY.\n",
        "an error prints its line and stops");
  {
    // A line the tokeniser cannot read refuses the load; the caller sees
    // false and the message, and nothing executes.
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    check(!in.load("PRINT \"NO NUMBER\"\n"), "a line without a number fails to load");
    check(std::strcmp(in.errorMessage(), "SYNTAX ERROR") == 0, "the load failure names SYNTAX ERROR");
  }
  check(run("10 PRINT \"B\"") == "B\nREADY.\n", "a program without a trailing newline still loads");

  // ---- lines: order, duplicates, count ------------------------------------
  {
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    in.load("30 PRINT \"THIRD\"\n10 PRINT \"FIRST\"\n20 PRINT \"SECOND\"\n");
    check(in.lineCount() == 3, "lineCount");
    check(in.lineNoAt(0) == 10 && in.lineNoAt(1) == 20 && in.lineNoAt(2) == 30, "lines sort by number");
    check(in.firstLine() == 10, "firstLine");
  }
  {
    basic::Interpreter in;
    in.load("10 PRINT \"OLD\"\n10 PRINT \"NEW\"\n");
    in.setIo(nullptr);
    in.run();
    check(in.lineCount() == 1, "a duplicate line number keeps one line");
    check(in.lineNoAt(0) == 10, "the survivor keeps the number");
  }
  {
    basic::Terminal term;
    basic::Interpreter in;
    in.setIo(&term);
    in.load("10 PRINT \"LAST WINS\"\n10 PRINT \"FIRST WINS\"\n");
    in.run();
    (void)in.pump(100);
    check(transcript(term) == "FIRST WINS\nREADY.\n", "the LAST duplicate in the source wins", transcript(term));
  }

  // ---- the terminal itself ------------------------------------------------
  {
    basic::Terminal t;
    t.write("0123456789012345678901234567890123456789");  // exactly 40
    check(t.count() == 0 && t.currentLen() == 40, "40 columns fill the current line");
    t.write("X");
    check(t.count() == 1 && std::strcmp(t.line(0), "0123456789012345678901234567890123456789") == 0,
          "the 41st character wraps");
    check(std::strcmp(t.current(), "X") == 0, "the wrapped character starts the next line");
  }
  {
    basic::Terminal t;
    t.write("AB");
    t.tab(5);
    check(std::strcmp(t.current(), "AB   ") == 0, "tab pads to the column");
    t.tab(1);
    check(std::strcmp(t.current(), "AB   ") == 0, "tab never moves backwards");
    t.write("\n");
    t.write("\x01\x7F");
    check(std::strcmp(t.current(), "??") == 0, "non-printing bytes become ?");
    t.write("A\"B");
    check(std::strcmp(t.current(), "??A\"B") == 0, "a quote is an ordinary character here");
  }
  {
    // Scrollback: 130 committed lines leave the oldest 10 evicted.
    basic::Terminal t;
    for (int i = 0; i < 130; ++i) {
      char buf[16];
      std::snprintf(buf, sizeof(buf), "L%d", i);
      t.write(buf);
      t.write("\n");
    }
    check(t.count() == basic::Terminal::kLines, "the ring holds its cap");
    check(std::strcmp(t.line(0), "L10") == 0, "the oldest evicted lines are gone");
    check(std::strcmp(t.line(t.count() - 1), "L129") == 0, "the newest line is last");
  }

  // ---- formatNumber, directly ---------------------------------------------
  {
    char buf[48];
    basic::formatNumber(1.0, buf, sizeof(buf));
    check(std::strcmp(buf, " 1") == 0, "formatNumber 1", buf);
    basic::formatNumber(-1000000.0, buf, sizeof(buf));
    check(std::strcmp(buf, "-1000000") == 0, "formatNumber -1000000", buf);
    basic::formatNumber(0.5, buf, sizeof(buf));
    check(std::strcmp(buf, " .5") == 0, "formatNumber .5 has no leading zero", buf);
    basic::formatNumber(2.5e8, buf, sizeof(buf));
    check(std::strcmp(buf, " 2.5E+08") == 0, "formatNumber 2.5e8", buf);
    basic::formatNumber(-0.0, buf, sizeof(buf));
    check(std::strcmp(buf, " 0") == 0, "formatNumber -0 has no sign", buf);
    basic::formatNumberBare(42.0, buf, sizeof(buf));
    check(std::strcmp(buf, "42") == 0, "formatNumberBare drops the sign column", buf);
  }

  // ---- shared app allocation helper, internal RAM only --------------------
  {
    check(!appmem::hasPsram(), "host tests exercise the no-PSRAM path");
    check(appmem::deviceLimit() == appmem::kInternalLimit, "device limit is the internal ceiling");
    check(appmem::limitFor(true) == appmem::kPsramLimit, "PSRAM ceiling is generous");
    check(appmem::alloc(appmem::kInternalLimit + 1) == nullptr, "allocation above the ceiling is refused");
    void* block = appmem::alloc(1024);
    check(block != nullptr, "allocation under the ceiling succeeds");
    appmem::release(block);
    auto* zeroed = static_cast<uint8_t*>(appmem::calloc(64, 4));
    check(zeroed != nullptr && zeroed[0] == 0 && zeroed[255] == 0, "calloc returns zeroed memory");
    appmem::release(zeroed);
    check(appmem::calloc(SIZE_MAX / 2, 4) == nullptr, "calloc refuses an overflowing size");
  }

  // ---- the internal-RAM profile (X4) --------------------------------------
  {
    basic::setMemoryProfile(basic::MemoryProfile::Internal);
    check(basic::maxProgramBytes() == basic::kMaxProgramBytesInternal, "internal profile program cap");
    check(basic::maxPoolBytes() == 16 * 1024, "internal profile pool cap");
    check(basic::maxArrayElements() == 2048, "internal profile array cap");
    check(run("10 PRINT \"OK\"\n") == "OK\nREADY.\n", "internal profile runs a program");
    check(run("10 DIM A(100)\n20 A(100)=7\n30 PRINT A(100)\n") == " 7\nREADY.\n",
          "internal profile keeps small arrays");
    checkStatus("10 DIM A(2048)\n", Status::Error, 10, "OUT OF MEMORY");
    for (int i = 0; i < basic::demoCount(); ++i) {
      basic::Interpreter in;
      basic::Terminal term;
      in.setIo(&term);
      check(in.load(basic::demoAt(i).source), "an internal-profile demo loads", basic::demoAt(i).name);
    }
    basic::setMemoryProfile(basic::MemoryProfile::Full);
    check(basic::maxProgramBytes() == basic::kMaxProgramBytes, "full profile restored");
  }

  // ---- the built-in demos --------------------------------------------------
  check(basic::demoCount() >= 3, "there are built-in demos");
  for (int i = 0; i < basic::demoCount(); ++i) {
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    check(in.load(basic::demoAt(i).source), "a demo loads", basic::demoAt(i).name);
    // PRIMES runs to the end on its own; the demos that read INPUT are only
    // loaded here, their run paths are covered by the INPUT cases above.
  }
  {
    basic::Interpreter in;
    basic::Terminal term;
    in.setIo(&term);
    for (int i = 0; i < basic::demoCount(); ++i) {
      if (std::strcmp(basic::demoAt(i).name, "PRIMES") == 0) {
        in.load(basic::demoAt(i).source);
        in.run();
        const Status st = in.pump(100000);
        check(st == Status::Finished, "PRIMES finishes");
        const std::string out = transcript(term);
        check(out.find("DONE") != std::string::npos, "PRIMES prints DONE", out);
        check(out.find(" 2 ") != std::string::npos && out.find(" 97") != std::string::npos, "PRIMES finds the primes",
              out);
        check(out.find(" 4 ") == std::string::npos && out.find(" 9 ") == std::string::npos, "PRIMES skips composites",
              out);
      }
    }
  }

  // ---- the 1973 DEC listings (101 BASIC Computer Games) --------------------
  check(run("10 FORI=1TO3STEP1:PRINTI;:NEXTI\n") == " 1 2 3\nREADY.\n", "TO and STEP glued in a FOR");
  check(run("10 TOTAL=5\n20 PRINT TOTAL\n") == " 5\nREADY.\n", "TOTAL stays a variable");
  check(run("10 X=1\n20 IF X=1 GOTO 40\n30 PRINT \"NO\"\n40 PRINT \"YES\"\n") == "YES\nREADY.\n", "IF without THEN");
  check(run("10 M=3:IFM<7THENIFM>0THENPRINT\"IN\"\n") == "IN\nREADY.\n", "THEN glued to a number");
  check(run("10 PRINT 1 ! a remark\n20 REMARKABLE\n30 PRINT 2\n") == " 1\n 2\nREADY.\n", "! and REMARK");
  check(run("10 RANDOM\n20 PRINT 1\n") == " 1\nREADY.\n", "RANDOM");
  check(run("10 DIM A[3]\n20 A[2]=7\n30 PRINT A[2]\n") == " 7\nREADY.\n", "[ ] subscripts");
  check(run("10 PRINT 31%\n99999 END\n") == " 31\nREADY.\n", "% literal and line 99999");
  check(run("10. PRINT 4\n") == " 4\nREADY.\n", "a dot after the line number");
  check(run("10 X=2\n20 IF X#1 THEN 40\n30 PRINT \"NO\"\n40 PRINT \"YES\"\n") == "YES\nREADY.\n", "# for not-equal");
  check(run("10 PRINT INT(2.5\n") == " 2\nREADY.\n", "a dropped last paren");
  check(run("10 GOTO 25\n20 PRINT \"NO\"\n30 PRINT \"YES\"\n") == "YES\nREADY.\n", "a missing line runs on");
  check(run("10 GO SUB 30\n20 END\n30 PRINT \"SUB\"\n40 RETURN\n") == "SUB\nREADY.\n", "GO SUB");
  check(run("10 PRINT FNA(2)\n20 DEF FNA(X)=X*3\n") == " 6\nREADY.\n", "DEF below its use");
  check(run("10 DIM A(5)\n20 A(1)=3\n30 DIM A(5)\n40 PRINT A(1)\n") == " 0\nREADY.\n", "same-shape DIM again");
  {
    const std::string out = run("10 R,M=4\n20 PRINT R;M\n");
    check(out == " 4 4\nREADY.\n", "assign two at once", out);
  }
  check(run("10 A$=\"HI\"\n20 CHANGE A$ TO A\n30 PRINT A(0);A(1);A(2)\n40 A(1)=72:A(2)=79\n50 CHANGE A TO B$\n60 "
            "PRINT B$\n") == " 2 72 73\nHO\nREADY.\n",
        "CHANGE both ways");
  check(run("10 MAT A=CON(2,2)\n20 PRINT A(1,1);A(2,2);A(0,0)\n30 MAT A=ZER\n40 PRINT A(1,1)\n") ==
            " 1 1 0\n 0\nREADY.\n",
        "MAT CON and ZER");
  check(run("10 DIM B(3)\n20 MAT READ B\n30 PRINT B(1);B(3)\n40 DATA 5,6,7\n") == " 5 7\nREADY.\n", "MAT READ");

  // ---- PRINT USING (1973: 1CHECK, BLKJAC, SPCWAR) ---------------------------
  check(run("10 PRINT USING \"##.##\"; 3.14159\n") == " 3.14\nREADY.\n", "USING a numeric field");
  check(run("10 PRINT USING \"TOTAL: ###\"; 42\n") == "TOTAL:  42\nREADY.\n", "USING literals around a field");
  check(run("10 PRINT USING \"$**##,.##\"; 1234.5\n") == "$1,234.50\nREADY.\n", "USING dollar and star fill");
  check(run("10 PRINT USING \"-##.##\"; -2.5\n") == "- 2.50\nREADY.\n", "USING a negative value");
  check(run("10 PRINT USING \"-----\"\n") == "-----\nREADY.\n", "USING with no arguments");
  check(run("10 PRINT USING \"\\  \\\"; \"ABCDE\"\n") == "ABCD\nREADY.\n", "USING a string field");
  check(run("10 PRINT USING \"!\"; \"XY\"\n") == "X\nREADY.\n", "USING the ! first-char field");
  check(run("10 PRINT USING \"##\";1;:PRINT 2\n") == " 1 2\nREADY.\n", "USING trailing semicolon joins");
  {
    // two values against a two-field format, then the format repeats
    const std::string out = run("10 PRINT USING \"## ##\"; 1, 2, 3, 4\n");
    check(out == " 1  2\n 3  4\nREADY.\n", "USING repeats for extra arguments", out);
  }

  // ---- no-$ LEFT/MID/RIGHT (DEC spelling, SPCWAR) ---------------------------
  check(run("10 PRINT MID(\"ABCDE\",2,3)\n") == "BCD\nREADY.\n", "MID without the dollar");
  check(run("10 A$=\"ABCDEF\"\n20 PRINT LEFT(A$,3)\n") == "ABC\nREADY.\n", "LEFT without the dollar");

  // ---- MAT PRINT / TRN / IDN / INPUT (1973: BATTLE, CANAM) ------------------
  check(run("10 DIM A(2,2)\n20 MAT A=CON\n30 MAT PRINT A;\n") == " 1 1\n 1 1\nREADY.\n", "MAT PRINT");
  check(run("10 DIM B(2,3)\n20 B(1,2)=5:B(2,3)=7\n30 MAT C=TRN(B)\n40 PRINT C(2,1);C(3,2)\n") == " 5 7\nREADY.\n",
        "MAT TRN");
  check(run("10 MAT I=IDN(3,3)\n20 PRINT I(1,1);I(2,2);I(1,2)\n") == " 1 1 0\nREADY.\n", "MAT IDN");
  {
    const std::string out = runWithInput("10 MAT INPUT A\n20 PRINT A(1);A(2);A(3)\n", "3,4,5");
    check(out == "? 3,4,5\n 3 4 5\nREADY.\n", "MAT INPUT reshapes and fills", out);
  }

  // ---- CHAIN ----------------------------------------------------------------
  // No host file source: a chain to a program that is not there ends the run
  // cleanly, the way the RSTS menu returns.
  check(run("10 PRINT \"BYE\"\n20 CHAIN \"NOSUCH \"\n") == "BYE\nREADY.\n", "CHAIN to a missing program ends");

  std::printf("%d checks, %d failed\n", checks, failed);
  return failed == 0 ? 0 : 1;
}
