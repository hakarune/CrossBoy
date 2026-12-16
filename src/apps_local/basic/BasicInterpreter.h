#pragma once

#include <cstddef>
#include <cstdint>

#include "BasicIo.h"

namespace basic {

// The interpreter's allocation hook. The Activity points it at
// appmem::alloc/appmem::release (PSRAM where present, internal RAM with the
// smaller Internal profile on the X4); the host tests leave it at plain
// malloc/free. Everything the interpreter keeps -- the program text pool, the
// token array, every variable and string -- goes through it.
void setAllocator(void* (*allocFn)(size_t), void (*freeFn)(void*));
void* allocBytes(size_t n);
void freeBytes(void* p);
char* dupBytes(const char* s, size_t n);

// On the X4 the interpreter's memory comes from internal RAM. Full is the
// PSRAM-sized profile; Internal caps the program at 16KB and shrinks the
// variable, array, DATA and literal-pool limits to match.
enum class MemoryProfile : uint8_t { Full, Internal };
void setMemoryProfile(MemoryProfile profile);
MemoryProfile memoryProfile();
size_t maxProgramBytes();
int maxArrayElements();
size_t maxPoolBytes();

// How a pump() call ended. Running means the statement budget ran out with
// the program still going: call pump() again. NeedInput means an INPUT
// statement is waiting for the handshake below.
enum class Status : uint8_t {
  Idle,       // nothing loaded
  Running,    // still executing; pump() again
  NeedInput,  // an INPUT statement wants a line
  Finished,   // END, or the last line ran; "READY." is on the terminal
  Error,      // "?SOMETHING ERROR IN n" is on the terminal
  Break,      // the button or a STOP; "BREAK IN n" is on the terminal
};

constexpr int kMaxName = 18;  // variable / array / FN name cap, $ or % included
constexpr int kMaxInputVars = 12;  // several 1973 games INPUT 9 or 10 at once
constexpr int kMaxDims = 4;
constexpr int kMaxGosub = 24;
constexpr int kMaxFor = 8;
constexpr size_t kMaxProgramBytes = 64 * 1024;
constexpr size_t kMaxProgramBytesInternal = 16 * 1024;
constexpr int kMaxLines = 4096;
constexpr int kMaxExpressionDepth = 32;

// A growable array over the allocator hook. No std::vector: its allocations
// would bypass the hook and land in internal DRAM, and with -fno-exceptions
// its growth would abort() the device on OOM. push() reports failure instead.
template <typename T>
struct Buf {
  T* p = nullptr;
  int n = 0;
  int cap = 0;

  bool push(const T& v) {
    if (n >= cap) {
      const int next = cap > 0 ? cap * 2 : 16;
      T* grown = static_cast<T*>(allocBytes(static_cast<size_t>(next) * sizeof(T)));
      if (grown == nullptr) return false;
      for (int i = 0; i < n; ++i) grown[i] = p[i];
      freeBytes(p);
      p = grown;
      cap = next;
    }
    p[n++] = v;
    return true;
  }
  void clear() {
    freeBytes(p);
    p = nullptr;
    n = 0;
    cap = 0;
  }
};

class Interpreter {
 public:
  Interpreter() = default;
  ~Interpreter();
  Interpreter(const Interpreter&) = delete;
  Interpreter& operator=(const Interpreter&) = delete;

  void setIo(BasicIo* io) { io_ = io; }

  // Load a program from plain text (a .bas file or the READY console).
  // Tokenises every line up front. Returns false on a line that cannot be
  // tokenised, with the error info set.
  bool load(const char* text);

  // Reset variables, stacks and the data pointer, and start executing from
  // the first line. MS BASIC's RUN.
  void run();

  Status status() const { return status_; }

  // Execute up to maxStatements statements and return the resulting status.
  // A long program is driven by calling pump() again while it answers
  // Running; that is what lets the Activity check the BREAK button without a
  // second task.
  Status pump(int maxStatements);

  // The INPUT handshake, valid while status() == NeedInput.
  int inputVarCount() const { return inputCount_; }
  const char* inputVar(int i) const;
  const char* inputPrompt() const { return inputPrompt_; }
  // Echo the line to the terminal, assign what it holds, and resume. Fewer
  // values than the statement asked for, or a value that is not a number
  // where a number was wanted, re-prompts instead of resuming.
  void provideInput(const char* line);

  // Stop a running program at the next statement boundary, as the BREAK
  // button does.
  void requestBreak() { breakRequested_ = true; }

  // Valid while status() == Error.
  int errorLine() const { return errorLine_; }
  const char* errorMessage() const { return errorMessage_; }

  // For the picker and the READY console: the program's line count, the
  // line number at index i, and the first line number (or -1 when empty).
  int lineCount() const { return lineCount_; }
  int lineNoAt(int i) const;
  int firstLine() const;

  // Token kinds. Public because the keyword and function tables in the .cpp
  // are free functions speaking this vocabulary.
  enum class Tok : uint8_t { End, Num, Str, Ident, Kw, Punct };
  enum class Kw : uint8_t {
    None = 0,
    // statements
    Print,
    Input,
    Let,
    If,
    Then,
    Else,
    Goto,
    Gosub,
    Return,
    For,
    To,
    Step,
    Next,
    On,
    Dim,
    Data,
    Read,
    Restore,
    Def,
    End,
    Stop,
    Rem,
    Randomize,
    Chain,
    Change,  // DEC: CHANGE A$ TO A, CHANGE A TO A$
    Mat,     // DEC: MAT READ, MAT A=ZER, MAT A=CON
    // operators
    And,
    Or,
    Not,
    // PRINT controls
    Tab,
    Spc,
    Using,  // PRINT USING fmt; args
    // string functions
    Left,
    Mid,
    Right,
    Len,
    Str,
    Val,
    Chr,
    Asc,
    // numeric functions
    Int,
    Abs,
    Sgn,
    Sqr,
    Rnd,
    Sin,
    Cos,
    Tan,
    Atn,
    Log,
    Exp,
  };

 private:
  struct Token {
    uint8_t type = 0;  // Tok
    uint8_t kw = 0;    // Kw, or the Punct character
    uint32_t off = 0;  // pool offset, Ident and Str
    uint16_t len = 0;
    double num = 0;
  };
  struct Line {
    int no;
    int start;  // token range [start, end)
    int end;
  };

  // ---- values and storage -------------------------------------------------
  struct Value {
    double num = 0;
    char* str = nullptr;  // owned; freed by clearValue
    bool isStr = false;
  };
  struct Var {
    char name[kMaxName + 1];
    Value val;
    bool used;
  };
  struct Array {
    char name[kMaxName + 1];
    uint8_t dims;
    int size[kMaxDims];  // per-dimension element count (DIM A(5) holds 0..5)
    Value* data;         // `total` elements, zeroed on allocation
    int total;
  };
  struct ForFrame {
    char name[kMaxName + 1];
    double limit;
    double step;
    int line;  // body start: the statement after the FOR
    int tok;
  };
  struct FnDef {
    char name[kMaxName + 1];  // e.g. "FNA"
    char param[kMaxName + 1];
    int line;  // body token range in the program
    int tokStart;
    int tokEnd;
  };

  // ---- execution ----------------------------------------------------------
  void resetState(bool clearProgram);
  bool tokenizeSource(const char* text);
  bool tokenizeDataRest(const char*& p);
  void collectData();
  void step();
  void printLine(const char* s);
  void finishReady(Status s);
  void errorAt(int lineNo, const char* message);

  // statement helpers
  void execKw(int lineNo);
  void execAssign(int lineNo);  // implied LET
  void doPrint(int lineNo);
  // PRINT USING: pos stands on the format expression, after the USING word.
  void doPrintUsing(int lineNo, int pos);
  static void usingRender(const char* fmt, const Value* args, int argCount, BasicIo* io);
  void doInput(int lineNo);
  void doGoto(int lineNo);
  void doGosub(int lineNo);
  void doReturn(int lineNo);
  void doIf(int lineNo);
  void doFor(int lineNo);
  void doNext(int lineNo);
  void doOn(int lineNo);
  void doDim(int lineNo);
  void doRead(int lineNo);
  void doRestore(int lineNo);
  void doDef(int lineNo);
  void doRandomize(int lineNo);
  void doChain(int lineNo);
  // CHAIN's program swap: tokenize the new source keeping every variable and
  // array, restart the stacks and the DATA pointer, and continue from the
  // first line. False (with the error set) when the source cannot load.
  bool chainTo(const char* source);
  void printZone();
  bool nextStatement();  // advance pc past ':' / end of line
  void skipLine();       // pc to the next line (REM, false IF, DATA)
  void nextStatementFrom(int line, int tok, int& outLine, int& outTok) const;
  int findLine(int no) const;  // binary search; -1 when absent
  // The NEXT closing the FOR at (line, tok), honouring nesting. Token index,
  // or -1; *outLine gets the line it sits on.
  int findMatchingNext(int line, int tok, const char* var, int* outLine) const;

  // expressions, in MS BASIC's precedence order (NOT above AND above OR)
  bool evalExpression(int& pos, Value& out);
  bool evalOr(int& pos, Value& out);
  bool evalAnd(int& pos, Value& out);
  bool evalBitwise(int op, Value& a, const Value& b);
  bool evalNot(int& pos, Value& out);
  bool evalRel(int& pos, Value& out);
  bool evalAdd(int& pos, Value& out);
  bool evalMul(int& pos, Value& out);
  bool evalNeg(int& pos, Value& out);
  bool evalPow(int& pos, Value& out);
  bool evalAtom(int& pos, Value& out);
  bool evalFunction(int& pos, Value& out);
  bool callFn(const char* name, Value& arg, Value& out);
  bool toNumber(const Value& v, double& out) const;
  bool toInt32(double d, int32_t& out);
  bool wantString(Value& v);
  bool wantNumber(Value& v, double& d);
  double nextRnd(double x);

  // variables
  bool growVars(int newCap);
  Var* findVar(const char* name, bool create);
  Array* findArray(const char* name, bool create);
  FnDef* findFn(const char* name);
  bool ensureVar(const char* name);         // create a scalar slot, false on OOM
  bool arrayData(Array& a);                 // allocate an array's storage, false on OOM
  bool implicitShape(Array& a, int count);  // shape an implicit 11-per-dim array
  bool arrayIndex(Array& a, const int* subs, int count, int& out);
  bool parseSubscripts(int& pos, int* subs, int& count);
  bool readArrayElement(const char* name, int& pos, Value& out);
  bool storeArrayElement(const char* name, const int* subs, int count, const Value& v);
  static void clearValue(Value& v);
  static bool valueAssign(Value& dst, const Value& src);  // deep-copies strings
  static void copyValue(Value& dst, const Value& src);
  bool typeOk(const char* name, const Value& v) const;

  bool pushPool(char c);
  bool pushToken(const Token& t);

  // token readers
  const Token& tok(int pos) const { return toks_.p[pos]; }
  bool isPunct(int pos, char c) const;
  bool atStatementEnd(int pos) const;
  void predefineFunctions();
  Array* shapeArray(const char* name, const int* subs, int count, int lineNo);
  void doChange(int lineNo);
  void doMat(int lineNo);
  bool kwIs(int pos, Kw k) const;
  bool nameAt(int pos, char* out) const;
  const char* poolAt(int pos) const { return pool_.p + toks_.p[pos].off; }

  // ---- state --------------------------------------------------------------
  BasicIo* io_ = nullptr;
  Status status_ = Status::Idle;

  Buf<Token> toks_;
  Buf<Line> lines_;
  int lineCount_ = 0;  // lines in force after dedup, <= lines_.n
  Buf<char> pool_;     // identifiers and string literals, NUL after each entry

  // program counter
  int pcLine_ = 0;
  int pcTok_ = 0;
  int curLine_ = 0;    // the line being executed, for errors from deep inside
  int evalDepth_ = 0;  // FN recursion and paren nesting guard

  Buf<Value> data_;  // every DATA value, in program order, with its line
  Buf<int> dataLine_;
  int dataPtr_ = 0;

  Buf<FnDef> fns_;

  Var* vars_ = nullptr;
  int varCap_ = 0;
  int varCount_ = 0;

  Array* arrays_ = nullptr;
  int arrayCap_ = 0;
  int arrayCount_ = 0;

  ForFrame forStack_[kMaxFor];
  int forDepth_ = 0;
  struct RetFrame {
    int line;
    int tok;
  };
  RetFrame gosubStack_[kMaxGosub];
  int gosubDepth_ = 0;

  // INPUT handshake
  char inputVars_[kMaxInputVars][kMaxName + 1];
  int inputCount_ = 0;
  char inputPrompt_[8];
  int inputLine_ = 0;  // the line to report if the user BREAKs here
  // MAT INPUT: one target array, reshaped to the number of values typed.
  bool inputIsMat_ = false;
  char inputMatName_[kMaxName + 1];

  bool breakRequested_ = false;
  int errorLine_ = 0;
  char errorMessage_[24];

  // RND: a linear congruential generator with a fixed seed, so a run is
  // reproducible until RANDOMIZE reseeds it.
  uint32_t rndState_ = 0x2A5F1E3Du;
  double rndLast_ = 0;
};

}  // namespace basic
