#include "BasicInterpreter.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "BasicFormat.h"
#include "BasicTerminal.h"

namespace basic {

// The keyword vocabulary is the class's own; the tables below speak it.
using Kw = Interpreter::Kw;
using Tok = Interpreter::Tok;

// ---------------------------------------------------------------------------
// allocator hook
// ---------------------------------------------------------------------------

namespace {

void* (*gAlloc)(size_t) = [](size_t n) { return std::malloc(n); };
void (*gFree)(void*) = [](void* p) { std::free(p); };

struct Limits {
  size_t programBytes;
  size_t poolBytes;
  int vars;
  int arrays;
  int arrayElements;
  int dataValues;
  int fns;
  int tokens;
};
constexpr Limits kFullLimits{64 * 1024, 128 * 1024, 8192, 256, 200000, 16384, 64, 65536 - 4};
constexpr Limits kInternalLimits{16 * 1024, 16 * 1024, 512, 64, 2048, 512, 16, 2048};
Limits gLimits = kFullLimits;
MemoryProfile gProfile = MemoryProfile::Full;

// punct codes above the ASCII range
constexpr uint8_t kPLe = 200;
constexpr uint8_t kPGe = 201;
constexpr uint8_t kPNe = 202;

struct KwName {
  const char* name;
  Kw kw;
};

// Statements and operators. Checked before the function table, which shares
// the same shape; the two never overlap.
constexpr KwName kKeywords[] = {
    {"PRINT", Kw::Print},
    {"INPUT", Kw::Input},
    {"LET", Kw::Let},
    {"IF", Kw::If},
    {"THEN", Kw::Then},
    {"ELSE", Kw::Else},
    {"GOTO", Kw::Goto},
    {"GOSUB", Kw::Gosub},
    {"RETURN", Kw::Return},
    {"FOR", Kw::For},
    {"TO", Kw::To},
    {"STEP", Kw::Step},
    {"NEXT", Kw::Next},
    {"ON", Kw::On},
    {"DIM", Kw::Dim},
    {"DATA", Kw::Data},
    {"READ", Kw::Read},
    {"RESTORE", Kw::Restore},
    {"DEF", Kw::Def},
    {"END", Kw::End},
    {"STOP", Kw::Stop},
    {"REM", Kw::Rem},
    {"RANDOMIZE", Kw::Randomize},
    {"RANDOM", Kw::Randomize},  // DEC BASIC-PLUS spelling (101 BASIC Computer Games)
    {"CHAIN", Kw::Chain},
    {"CHANGE", Kw::Change},
    {"MAT", Kw::Mat},
    {"USING", Kw::Using},  // only consumed right after PRINT
    {"AND", Kw::And},
    {"OR", Kw::Or},
    {"NOT", Kw::Not},
};

// Reserved function names. In MS BASIC these cannot be variables, so a token
// that matches here is a function wherever it appears, '(' or not.
constexpr KwName kFunctions[] = {
    {"LEFT$", Kw::Left}, {"MID$", Kw::Mid}, {"RIGHT$", Kw::Right}, {"LEN", Kw::Len}, {"STR$", Kw::Str},
    {"VAL", Kw::Val},    {"CHR$", Kw::Chr}, {"ASC", Kw::Asc},      {"INT", Kw::Int}, {"ABS", Kw::Abs},
    {"SGN", Kw::Sgn},    {"SQR", Kw::Sqr},  {"RND", Kw::Rnd},      {"SIN", Kw::Sin}, {"COS", Kw::Cos},
    {"TAN", Kw::Tan},    {"ATN", Kw::Atn},  {"LOG", Kw::Log},      {"EXP", Kw::Exp},
};

Kw keywordFor(const char* name) {
  for (const KwName& k : kKeywords) {
    if (std::strcmp(k.name, name) == 0) return k.kw;
  }
  return Kw::None;
}

Kw functionFor(const char* name) {
  for (const KwName& k : kFunctions) {
    if (std::strcmp(k.name, name) == 0) return k.kw;
  }
  return Kw::None;
}

uint32_t hashName(const char* s) {
  uint32_t h = 2166136261u;
  while (*s != '\0') {
    h ^= static_cast<uint8_t>(*s++);
    h *= 16777619u;
  }
  return h;
}

char upper(const char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; }

bool isNameChar(const char c) {
  const char u = upper(c);
  return (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '$' || u == '%';
}

// The Ahl type-in transcriptions that circulate are OCR scans: keywords come
// out truncated (PRI, GOT, INP), ':' comes out as '\', INPUT runs into its
// variable (INPL, INPUTZ$), and LINPUT appears where a string INPUT was
// meant. Rewrite the known ones outside string literals before tokenising;
// anything the OCR mangled further still fails the load with SYNTAX ERROR.
bool compatRewrite(const char* const src, char* const out, const size_t cap) {
  size_t o = 0;
  bool inQuote = false;
  for (const char* p = src; *p != '\0';) {
    if (o + 8 >= cap) return false;
    if (*p == '\n' || *p == '\r') {
      inQuote = false;
      out[o++] = *p++;
      continue;
    }
    if (*p == '"') {
      inQuote = !inQuote;
      out[o++] = *p++;
      continue;
    }
    if (!inQuote) {
      if (p[0] == '\\') {  // OCR for the ':' statement separator
        out[o++] = ':';
        ++p;
        continue;
      }
      if (p[0] == 'L' && p[1] == 'I' && p[2] == 'N' && p[3] == 'P' && p[4] == 'U' && p[5] == 'T') {
        out[o++] = 'I';
        out[o++] = 'N';
        out[o++] = 'P';
        out[o++] = 'U';
        out[o++] = 'T';
        p += 6;
        continue;
      }
      if (p[0] == 'P' && p[1] == 'R' && p[2] == 'I' && !isNameChar(p[3])) {
        out[o++] = 'P';
        out[o++] = 'R';
        out[o++] = 'I';
        out[o++] = 'N';
        out[o++] = 'T';
        p += 3;
        continue;
      }
      if (p[0] == 'N' && p[1] == 'E' && p[2] == 'X' && p[3] != 'T') {
        if (isNameChar(p[3])) {  // NEXTR: NEXT with its variable run together
          out[o++] = 'N';
          out[o++] = 'E';
          out[o++] = 'X';
          out[o++] = 'T';
          out[o++] = ' ';
          p += 3;
          continue;
        }
        if (p[3] == '\0' || p[3] == ' ' || p[3] == '\t' || p[3] == ':' || p[3] == '\\') {
          out[o++] = 'N';
          out[o++] = 'E';
          out[o++] = 'X';
          out[o++] = 'T';
          p += 3;
          continue;
        }
      }
      if (p[0] == '&') {  // OCR for a PRINT statement in some transcriptions
        out[o++] = 'P';
        out[o++] = 'R';
        out[o++] = 'I';
        out[o++] = 'N';
        out[o++] = 'T';
        ++p;
        continue;
      }
      if (p[0] == 'G' && p[1] == 'O' && p[2] == ' ' && p[3] == 'T' && p[4] == 'O' &&
          !isNameChar(p[5])) {  // MS also writes the keyword as GO TO
        out[o++] = 'G';
        out[o++] = 'O';
        out[o++] = 'T';
        out[o++] = 'O';
        p += 5;
        continue;
      }
      if (p[0] == 'G' && p[1] == 'O' && p[2] == ' ' && p[3] == 'S' && p[4] == 'U' && p[5] == 'B' &&
          !isNameChar(p[6])) {  // and GO SUB
        out[o++] = 'G';
        out[o++] = 'O';
        out[o++] = 'S';
        out[o++] = 'U';
        out[o++] = 'B';
        p += 6;
        continue;
      }
      if (p[0] == 'G' && p[1] == 'O' && p[2] == 'T' && !isNameChar(p[3])) {
        out[o++] = 'G';
        out[o++] = 'O';
        out[o++] = 'T';
        out[o++] = 'O';
        p += 3;
        continue;
      }
      if (p[0] == 'I' && p[1] == 'N' && p[2] == 'P') {
        const bool fullInput = (p[3] == 'U' && p[4] == 'T');
        const char* after = fullInput ? p + 5 : p + 3;
        if (isNameChar(*after)) {  // INPUT with its variable run together
          out[o++] = 'I';
          out[o++] = 'N';
          out[o++] = 'P';
          out[o++] = 'U';
          out[o++] = 'T';
          out[o++] = ' ';
          p = after;
          continue;
        }
        if (!fullInput && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t' || p[3] == ':' || p[3] == '\\')) {
          out[o++] = 'I';
          out[o++] = 'N';
          out[o++] = 'P';
          out[o++] = 'U';
          out[o++] = 'T';
          p += 3;
          continue;
        }
      }
    }
    out[o++] = *p++;
  }
  out[o] = '\0';
  return true;
}

}  // namespace

void setMemoryProfile(const MemoryProfile profile) {
  gProfile = profile;
  gLimits = profile == MemoryProfile::Internal ? kInternalLimits : kFullLimits;
}

MemoryProfile memoryProfile() { return gProfile; }
size_t maxProgramBytes() { return gLimits.programBytes; }
int maxArrayElements() { return gLimits.arrayElements; }
size_t maxPoolBytes() { return gLimits.poolBytes; }

bool Interpreter::pushPool(const char c) {
  if (pool_.n >= static_cast<int>(gLimits.poolBytes)) {
    std::snprintf(errorMessage_, sizeof(errorMessage_), "OUT OF MEMORY");
    return false;
  }
  if (!pool_.push(c)) {
    std::snprintf(errorMessage_, sizeof(errorMessage_), "OUT OF MEMORY");
    return false;
  }
  return true;
}

bool Interpreter::pushToken(const Token& t) {
  if (toks_.n >= gLimits.tokens || !toks_.push(t)) {
    std::snprintf(errorMessage_, sizeof(errorMessage_), "OUT OF MEMORY");
    return false;
  }
  return true;
}

void setAllocator(void* (*allocFn)(size_t), void (*freeFn)(void*)) {
  if (allocFn != nullptr) gAlloc = allocFn;
  if (freeFn != nullptr) gFree = freeFn;
}

void* allocBytes(const size_t n) { return gAlloc(n); }
void freeBytes(void* p) { gFree(p); }

char* dupBytes(const char* s, const size_t n) {
  char* d = static_cast<char*>(gAlloc(n + 1));
  if (d == nullptr) return nullptr;
  std::memcpy(d, s, n);
  d[n] = '\0';
  return d;
}

// ---------------------------------------------------------------------------
// lifetime
// ---------------------------------------------------------------------------

Interpreter::~Interpreter() { resetState(true); }

void Interpreter::clearValue(Interpreter::Value& v) {
  if (v.str != nullptr) {
    freeBytes(v.str);
    v.str = nullptr;
  }
  v.num = 0;
  v.isStr = false;
}

bool Interpreter::valueAssign(Interpreter::Value& dst, const Value& src) {
  if (&dst == &src) return true;
  if (src.isStr) {
    char* copy = src.str != nullptr ? dupBytes(src.str, std::strlen(src.str)) : nullptr;
    if (src.str != nullptr && copy == nullptr) return false;
    freeBytes(dst.str);
    dst.str = copy;
  } else {
    freeBytes(dst.str);
    dst.str = nullptr;
    dst.num = src.num;
  }
  dst.isStr = src.isStr;
  return true;
}

void Interpreter::resetState(const bool clearProgram) {
  // Values inside the tables own their strings; free them before the tables go.
  if (vars_ != nullptr) {
    for (int i = 0; i < varCap_; ++i) {
      if (vars_[i].used) clearValue(vars_[i].val);
    }
    freeBytes(vars_);
    vars_ = nullptr;
  }
  varCap_ = 0;
  varCount_ = 0;

  if (arrays_ != nullptr) {
    for (int i = 0; i < arrayCount_; ++i) {
      Array& a = arrays_[i];
      if (a.data != nullptr) {
        for (int j = 0; j < a.total; ++j) clearValue(a.data[j]);
        freeBytes(a.data);
      }
    }
    freeBytes(arrays_);
    arrays_ = nullptr;
  }
  arrayCap_ = 0;
  arrayCount_ = 0;

  // The DATA values belong to the program, like the token stream: they stay
  // alive across run() and are only freed with the program.
  if (clearProgram) {
    for (int i = 0; i < data_.n; ++i) clearValue(data_.p[i]);
    data_.clear();
    dataLine_.clear();
  }
  dataPtr_ = 0;

  fns_.clear();
  forDepth_ = 0;
  gosubDepth_ = 0;
  inputCount_ = 0;
  inputIsMat_ = false;
  breakRequested_ = false;
  errorLine_ = 0;
  errorMessage_[0] = '\0';

  if (clearProgram) {
    toks_.clear();
    lines_.clear();
    lineCount_ = 0;
    pool_.clear();
    status_ = Status::Idle;
    pcLine_ = 0;
    pcTok_ = 0;
  }
}

// ---------------------------------------------------------------------------
// loading and tokenising
// ---------------------------------------------------------------------------

int Interpreter::lineNoAt(const int i) const { return (i >= 0 && i < lineCount_) ? lines_.p[i].no : -1; }
int Interpreter::firstLine() const { return lineCount_ > 0 ? lines_.p[0].no : -1; }

bool Interpreter::nameAt(const int pos, char* out) const {
  const Token& t = toks_.p[pos];
  if (t.type != static_cast<uint8_t>(Tok::Ident)) return false;
  const char* s = pool_.p + t.off;
  size_t i = 0;
  while (i < kMaxName && s[i] != '\0') {
    out[i] = s[i];
    ++i;
  }
  out[i] = '\0';
  return true;
}

// Tokenize the whole source into toks_, building lines_. Every line's token
// range ends with an End token, which is the barrier every scan stops at.
bool Interpreter::tokenizeSource(const char* text) {
  const char* p = text;
  while (*p != '\0') {
    while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
    if (*p == '\0') break;
    if (*p == '\n') {
      ++p;
      continue;
    }

    // line number, required
    if (*p < '0' || *p > '9') {
      std::snprintf(errorMessage_, sizeof(errorMessage_), "SYNTAX ERROR");
      return false;
    }
    int lineNo = 0;
    while (*p >= '0' && *p <= '9') {
      lineNo = lineNo * 10 + (*p - '0');
      // 99999, not MS's 65529: the 1973 DEC listings end on 99999 END
      if (lineNo > 99999) {
        std::snprintf(errorMessage_, sizeof(errorMessage_), "SYNTAX ERROR");
        return false;
      }
      ++p;
    }
    if (lines_.n >= kMaxLines || toks_.n >= gLimits.tokens) {
      std::snprintf(errorMessage_, sizeof(errorMessage_), "OUT OF MEMORY");
      return false;
    }

    // "115. PRINT": a DEC listing's line number may carry a full stop
    if (*p == '.' && (p[1] == ' ' || p[1] == '\t')) ++p;

    Line line;
    line.no = lineNo;
    line.start = toks_.n;
    bool dataDone = false;
    // Where the current statement stands, read back from the tokens so far:
    // inside a FOR after its '=' (forTo) or after its TO (forStep), and
    // whether the last token ends an operand. Older listings glue TO and STEP
    // to what follows (FORI=0TON-1, FORJ=1TO9STEPS); splitting only where an
    // operand has just ended keeps a variable named TOTAL whole everywhere a
    // name may stand.
    auto statementState = [&](bool& forTo, bool& forStep, bool& afterOperand, bool& atStart, bool& inIf, bool& inOn) {
      forTo = forStep = afterOperand = inIf = inOn = false;
      atStart = toks_.n == line.start;
      if (!atStart) {
        const Token& last = toks_.p[toks_.n - 1];
        atStart = last.type == static_cast<uint8_t>(Tok::Punct) && last.kw == ':';
        afterOperand = last.type == static_cast<uint8_t>(Tok::Num) || last.type == static_cast<uint8_t>(Tok::Ident) ||
                       last.type == static_cast<uint8_t>(Tok::Str) ||
                       (last.type == static_cast<uint8_t>(Tok::Punct) && last.kw == ')');
      }
      bool sawFor = false, sawEq = false, sawTo = false;
      for (int i = toks_.n - 1; i >= line.start; --i) {
        const Token& t = toks_.p[i];
        if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == ':') break;
        if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::To)) sawTo = true;
        if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == '=') sawEq = true;
        if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::If)) inIf = true;
        if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::On)) inOn = true;
        if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::For)) {
          sawFor = true;
          break;
        }
      }
      forTo = sawFor && sawEq && !sawTo;
      forStep = sawFor && sawTo;
    };

    for (;;) {
      while (*p == ' ' || *p == '\t') ++p;
      if (*p == '\n' || *p == '\r' || *p == '\0' || dataDone) break;
      const char c = *p;

      if (c == '"') {
        ++p;
        const uint32_t begin = static_cast<uint32_t>(pool_.n);
        while (*p != '\0' && *p != '\n' && *p != '\r') {
          if (*p == '"') {
            if (p[1] == '"') {
              if (!pushPool('"')) return false;
              p += 2;
              continue;
            }
            ++p;
            break;
          }
          if (!pushPool(*p)) return false;
          ++p;
        }
        if (!pushPool('\0')) return false;
        Token t;
        t.type = static_cast<uint8_t>(Tok::Str);
        t.off = begin;
        t.len = static_cast<uint16_t>(pool_.n - 1 - begin);
        if (!pushToken(t)) return false;
        continue;
      }

      if ((c >= '0' && c <= '9') || (c == '.' && p[1] >= '0' && p[1] <= '9')) {
        char num[40];
        size_t n = 0;
        while (((*p >= '0' && *p <= '9') || *p == '.') && n < sizeof(num) - 4) num[n++] = *p++;
        if ((*p == 'E' || *p == 'D' || *p == 'e' || *p == 'd') && n < sizeof(num) - 5) {
          num[n++] = 'E';
          ++p;
          if (*p == '+' || *p == '-') num[n++] = *p++;
          while (*p >= '0' && *p <= '9' && n < sizeof(num) - 1) num[n++] = *p++;
        }
        num[n] = '\0';
        if (*p == '%') ++p;  // DEC's integer literal, 31%: the value is the same
        Token t;
        t.type = static_cast<uint8_t>(Tok::Num);
        t.num = std::strtod(num, nullptr);
        if (!pushToken(t)) return false;
        continue;
      }

      if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
        char name[kMaxName + 4];
        size_t n = 0;
        while (isNameChar(*p) && n < sizeof(name) - 1) name[n++] = upper(*p++);
        name[n] = '\0';
        // TAB( and SPC( are keywords only in front of their parenthesis;
        // the '(' itself stays a separate token for doPrint to consume.
        if ((std::strcmp(name, "TAB") == 0 || std::strcmp(name, "SPC") == 0) && *p == '(') {
          Token t;
          t.type = static_cast<uint8_t>(Tok::Kw);
          t.kw = static_cast<uint8_t>(name[1] == 'A' ? Kw::Tab : Kw::Spc);
          if (!pushToken(t)) return false;
          continue;
        }
        // DEC writes the string functions without the dollar (MID(Q$,1,3),
        // LEFT(X$,2)); as functions only, in front of their parenthesis, so
        // a variable named MID stays a variable.
        if (*p == '(' && (std::strcmp(name, "LEFT") == 0 || std::strcmp(name, "MID") == 0 ||
                          std::strcmp(name, "RIGHT") == 0)) {
          Token t;
          t.type = static_cast<uint8_t>(Tok::Kw);
          t.kw = static_cast<uint8_t>(name[0] == 'L' ? Kw::Left : (name[0] == 'M' ? Kw::Mid : Kw::Right));
          if (!pushToken(t)) return false;
          continue;
        }
        Kw kw = keywordFor(name);
        if (kw == Kw::None) kw = functionFor(name);
        if (kw == Kw::None) {
          bool forTo = false, forStep = false, afterOperand = false, atStart = false, inIf = false, inOn = false;
          statementState(forTo, forStep, afterOperand, atStart, inIf, inOn);
          // A keyword glued to the operand before it: 0TON-1 and 9STEPS in a
          // FOR, 7THENIFM and 1GOTO130 in an IF. Only the keywords that may
          // follow an operand in that statement, so PRINT "SCORE"TOTAL keeps
          // its variable.
          struct Glue {
            const char* word;
            Kw kw;
            bool ok;
          };
          const Glue glues[] = {{"THEN", Kw::Then, inIf},
                                {"GOTO", Kw::Goto, inIf || inOn},
                                {"GOSUB", Kw::Gosub, inOn},
                                {"STEP", Kw::Step, forStep},
                                {"TO", Kw::To, forTo}};
          bool glued = false;
          for (const Glue& g : glues) {
            const size_t len = std::strlen(g.word);
            if (!g.ok || !afterOperand || n <= len || std::strncmp(name, g.word, len) != 0) continue;
            Token t;
            t.type = static_cast<uint8_t>(Tok::Kw);
            t.kw = static_cast<uint8_t>(g.kw);
            toks_.push(t);
            p -= static_cast<long>(n - len);
            glued = true;
            break;
          }
          if (glued) continue;
          // REMARK, REMARKS: a DEC remark spelled out, at a statement's start
          if (atStart && n > 3 && std::strncmp(name, "REM", 3) == 0) {
            Token t;
            t.type = static_cast<uint8_t>(Tok::Kw);
            t.kw = static_cast<uint8_t>(Kw::Rem);
            toks_.push(t);
            while (*p != '\0' && *p != '\n' && *p != '\r') ++p;
            break;
          }
        }
        if (kw == Kw::None) {
          // OCR and type-ins glue keywords to what follows: GOTO600,
          // THEN160, GOSUB500, TO18, FORR, DIMX, NEXTR. Split off the
          // longest keyword prefix when the remainder is a number (any
          // keyword) or a variable name (FOR, DIM and NEXT are always
          // followed by one). The remainder is re-read from the source.
          bool split = false;
          for (size_t cut = n - 1; cut >= 2; --cut) {
            char head[kMaxName + 4];
            std::memcpy(head, name, cut);
            head[cut] = '\0';
            const Kw hk = keywordFor(head);
            if (hk == Kw::None) continue;
            const char r0 = name[cut];
            const bool digit = r0 >= '0' && r0 <= '9';
            // keywords that take a variable operand are glued in OCR texts
            // (IFX=9, LETH$=, READR(R), ONX GOTO): MS splits them greedily
            const bool varName = (hk == Kw::For || hk == Kw::Dim || hk == Kw::Next || hk == Kw::If || hk == Kw::On ||
                                  hk == Kw::Read || hk == Kw::Let || hk == Kw::Input || hk == Kw::Print) &&
                                 isNameChar(r0);
            if (!digit && !varName) continue;
            Token t;
            t.type = static_cast<uint8_t>(Tok::Kw);
            t.kw = static_cast<uint8_t>(hk);
            if (!pushToken(t)) return false;
            p -= static_cast<long>(n - cut);
            if (hk == Kw::Data) {
              // the glue split bypassed the keyword dispatch below, so the
              // DATA-owns-the-line handling must happen here
              if (!tokenizeDataRest(p)) return false;
              dataDone = true;
              break;
            }
            split = true;
            break;
          }
          if (split) continue;
        }
        Token t;
        if (kw == Kw::Data) {
          // DATA owns the rest of its line, colons included, and its bare
          // strings obey different rules; parse the raw remainder here and
          // stop tokenising the line.
          t.type = static_cast<uint8_t>(Tok::Kw);
          t.kw = static_cast<uint8_t>(Kw::Data);
          if (!pushToken(t)) return false;
          if (!tokenizeDataRest(p)) return false;
          break;
        }
        if (kw == Kw::Rem) {
          // REM owns its line: nothing after it is tokenised, so OCR junk
          // inside a remark cannot fail the load.
          t.type = static_cast<uint8_t>(Tok::Kw);
          t.kw = static_cast<uint8_t>(Kw::Rem);
          if (!pushToken(t)) return false;
          while (*p != '\0' && *p != '\n' && *p != '\r') ++p;
          break;
        }
        if (kw != Kw::None) {
          t.type = static_cast<uint8_t>(Tok::Kw);
          t.kw = static_cast<uint8_t>(kw);
          if (!pushToken(t)) return false;
          continue;
        }
        const uint32_t begin = static_cast<uint32_t>(pool_.n);
        for (size_t i = 0; i < n; ++i) {
          if (!pushPool(name[i])) return false;
        }
        if (!pushPool('\0')) return false;
        t.type = static_cast<uint8_t>(Tok::Ident);
        t.off = begin;
        t.len = static_cast<uint16_t>(n);
        if (!pushToken(t)) return false;
        continue;
      }

      if (c == '\'' || c == '!') {
        // the short REM (DEC writes it '!'): the rest of the line is comment
        while (*p != '\0' && *p != '\n' && *p != '\r') ++p;
        break;
      }

      Token t;
      if (c == '<') {
        if (p[1] == '=') {
          t.kw = kPLe;
          p += 2;
        } else if (p[1] == '>') {
          t.kw = kPNe;
          p += 2;
        } else {
          t.kw = '<';
          ++p;
        }
      } else if (c == '>') {
        if (p[1] == '=') {
          t.kw = kPGe;
          p += 2;
        } else {
          t.kw = '>';
          ++p;
        }
      } else if (c == '?') {
        t.type = static_cast<uint8_t>(Tok::Kw);
        t.kw = static_cast<uint8_t>(Kw::Print);
        if (!pushToken(t)) return false;
        ++p;
        continue;
      } else if (c == '#' && toks_.n > line.start &&
                 (toks_.p[toks_.n - 1].type == static_cast<uint8_t>(Tok::Num) ||
                  toks_.p[toks_.n - 1].type == static_cast<uint8_t>(Tok::Ident) ||
                  toks_.p[toks_.n - 1].type == static_cast<uint8_t>(Tok::Str) ||
                  (toks_.p[toks_.n - 1].type == static_cast<uint8_t>(Tok::Punct) && toks_.p[toks_.n - 1].kw == ')'))) {
        // HP BASIC's not-equal, IF T#1 THEN 1990
        t.kw = kPNe;
        ++p;
      } else if (c == '[' || c == ']') {
        // HP BASIC's subscript brackets, DIM F[6,6]
        t.kw = static_cast<uint8_t>(c == '[' ? '(' : ')');
        ++p;
      } else if (c == '+' || c == '-' || c == '*' || c == '/' || c == '^' || c == '(' || c == ')' || c == ',' ||
                 c == ';' || c == ':' || c == '=') {
        t.kw = static_cast<uint8_t>(c);
        ++p;
      } else {
        std::snprintf(errorMessage_, sizeof(errorMessage_), "SYNTAX ERROR");
        return false;
      }
      t.type = static_cast<uint8_t>(Tok::Punct);
      if (!pushToken(t)) return false;
    }

    const Token endTok;
    if (!pushToken(endTok)) return false;
    line.end = toks_.n - 1;
    if (!lines_.push(line)) {
      std::snprintf(errorMessage_, sizeof(errorMessage_), "OUT OF MEMORY");
      return false;
    }
  }
  return true;
}

// The rest of a DATA statement, from the raw source. Items are separated by
// ','; a quoted string may hold anything ("" is a quote), a bare item ends at
// ',' or ':' and loses its surrounding spaces. A bare item that parses as a
// number becomes a Num token; anything else stays a string for READ to type-
// check against the variable it fills.
bool Interpreter::tokenizeDataRest(const char*& p) {
  for (;;) {
    while (*p == ' ' || *p == '\t') ++p;
    if (*p == '\0' || *p == '\n' || *p == '\r') break;
    if (*p == ':') break;  // an empty trailing item

    Token t;
    if (*p == '"') {
      ++p;
      const uint32_t begin = static_cast<uint32_t>(pool_.n);
      while (*p != '\0' && *p != '\n' && *p != '\r') {
        if (*p == '"') {
          if (p[1] == '"') {
            if (!pushPool('"')) return false;
            p += 2;
            continue;
          }
          ++p;
          break;
        }
        if (!pushPool(*p)) return false;
        ++p;
      }
      if (!pushPool('\0')) return false;
      t.type = static_cast<uint8_t>(Tok::Str);
      t.off = begin;
      t.len = static_cast<uint16_t>(pool_.n - 1 - begin);
      if (!pushToken(t)) return false;
    } else {
      const uint32_t begin = static_cast<uint32_t>(pool_.n);
      while (*p != '\0' && *p != '\n' && *p != '\r' && *p != ',' && *p != ':') {
        if (!pushPool(*p)) return false;
        ++p;
      }
      if (!pushPool('\0')) return false;
      const int rawLen = static_cast<int>(pool_.n - 1 - begin);
      // trim spaces for the numeric probe and for the stored string
      int b = 0;
      int e = rawLen;
      const char* raw = pool_.p + begin;
      while (b < e && (raw[b] == ' ' || raw[b] == '\t')) ++b;
      while (e > b && (raw[e - 1] == ' ' || raw[e - 1] == '\t')) --e;
      char probe[40];
      const int n = e - b;
      bool numeric = n > 0 && n < static_cast<int>(sizeof(probe));
      if (numeric) {
        for (int i = 0; i < n; ++i) {
          const char ch = raw[b + i];
          probe[i] = (ch == 'D' || ch == 'd') ? 'E' : ch;
        }
        probe[n] = '\0';
        char* stop = nullptr;
        std::strtod(probe, &stop);
        if (stop == nullptr || *stop != '\0') numeric = false;
      }
      if (numeric) {
        t.type = static_cast<uint8_t>(Tok::Num);
        t.num = std::strtod(probe, nullptr);
      } else {
        // store the trimmed bare string
        const uint32_t strBegin = static_cast<uint32_t>(pool_.n);
        for (int i = b; i < e; ++i) {
          if (!pushPool(raw[i])) return false;
        }
        if (!pushPool('\0')) return false;
        t.type = static_cast<uint8_t>(Tok::Str);
        t.off = strBegin;
        t.len = static_cast<uint16_t>(e - b);
      }
      if (!pushToken(t)) return false;
    }

    while (*p == ' ' || *p == '\t') ++p;
    if (*p == ',') {
      ++p;
      continue;
    }
    break;  // ':' or end of line; the End token below fences it
  }
  return true;
}

bool Interpreter::load(const char* text) {
  resetState(true);
  if (text == nullptr) return false;
  size_t len = 0;
  while (text[len] != '\0' && len < gLimits.programBytes) ++len;
  if (len == 0) return true;  // an empty program loads and runs to nothing

  // The OCR repair pass; standard sources come out unchanged apart from
  // literal '\' bytes, which no MS BASIC statement uses.
  char* rw = static_cast<char*>(allocBytes(len * 2 + 64));
  if (rw == nullptr || !compatRewrite(text, rw, len * 2 + 64)) {
    freeBytes(rw);
    std::snprintf(errorMessage_, sizeof(errorMessage_), "OUT OF MEMORY");
    return false;
  }

  // The pool bound: identifiers and literals are copied through it.
  // (Token offsets are 32-bit; this is a sanity cap, not a hard need.)
  if (!tokenizeSource(rw)) {
    // Keep the tokenizer's message: resetState clears errorMessage_.
    char msg[sizeof(errorMessage_)];
    std::snprintf(msg, sizeof(msg), "%s", errorMessage_);
    resetState(true);
    freeBytes(rw);
    std::snprintf(errorMessage_, sizeof(errorMessage_), "%s", msg);
    return false;
  }
  freeBytes(rw);

  // Sort by line number (a card may hold lines out of order), then keep the
  // LAST definition of a duplicated number, which is what MS BASIC does when
  // a line is re-entered.
  const int n = lines_.n;
  for (int i = 1; i < n; ++i) {
    const Line key = lines_.p[i];
    int j = i - 1;
    while (j >= 0 && lines_.p[j].no > key.no) {
      lines_.p[j + 1] = lines_.p[j];
      --j;
    }
    lines_.p[j + 1] = key;
  }
  int w = 0;
  for (int i = 0; i < n; ++i) {
    if (i + 1 < n && lines_.p[i + 1].no == lines_.p[i].no) continue;  // a later line wins
    lines_.p[w++] = lines_.p[i];
  }
  lineCount_ = w;

  collectData();
  status_ = Status::Idle;
  return true;
}

// Walk the token stream gathering every DATA statement's values, in program
// order, with the line each came from (RESTORE n needs it).
void Interpreter::collectData() {
  for (int l = 0; l < lineCount_; ++l) {
    const Line& line = lines_.p[l];
    for (int t = line.start; t < line.end; ++t) {
      if (!kwIs(t, Kw::Data)) continue;
      for (int v = t + 1; v < line.end; ++v) {
        const Token& dt = toks_.p[v];
        Value val;
        if (dt.type == static_cast<uint8_t>(Tok::Num)) {
          val.num = dt.num;
        } else if (dt.type == static_cast<uint8_t>(Tok::Str)) {
          val.isStr = true;
          val.str = dupBytes(pool_.p + dt.off, dt.len);
          if (val.str == nullptr) {
            errorAt(line.no, "OUT OF MEMORY");
            return;
          }
        } else {
          break;  // End or junk; nothing after it belongs to this DATA
        }
        if (!data_.push(val)) {
          clearValue(val);
          errorAt(line.no, "OUT OF MEMORY");
          return;
        }
        if (data_.n > gLimits.dataValues) {
          errorAt(line.no, "OUT OF MEMORY");
          return;
        }
        (void)dataLine_.push(line.no);
      }
      break;  // a DATA statement owns its line; one per line is all there is
    }
  }
}

// CHAIN "PROG": swap this program for another, keeping the variables — what
// the 1973 RSTS games use to reach a second listing (BASBAL to BASBL1) and to
// come back from a chained one. The host supplies the source through
// chainProgram(); a missing program ends the run cleanly, which is how the
// RSTS menu behaves when DEMON is not on disk.
void Interpreter::doChain(const int lineNo) {
  int pos = pcTok_ + 1;
  Value v;
  if (!evalExpression(pos, v)) return;
  char name[64];
  name[0] = '\0';
  if (v.isStr && v.str != nullptr) {
    std::snprintf(name, sizeof(name), "%s", v.str);
  } else {
    clearValue(v);
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  clearValue(v);
  int n = static_cast<int>(std::strlen(name));
  while (n > 0 && name[n - 1] == ' ') name[--n] = '\0';  // "DEMON " is on file
  const char* source = io_ != nullptr ? io_->chainProgram(name) : nullptr;
  if (source == nullptr) {
    finishReady(Status::Finished);
    return;
  }
  // The host buffer is the interpreter's allocator's; chainTo copies the
  // program into the token stream, so the source is spent either way.
  char* owned = const_cast<char*>(source);
  const bool ok = chainTo(owned);
  freeBytes(owned);
  if (!ok) {
    errorAt(lineNo, "OUT OF MEMORY");
  }
}

// The CHAIN target: replace the program, keep the variables. Like load() but
// with resetState(false), and the new program's DATA replaces the old's.
bool Interpreter::chainTo(const char* source) {
  if (source == nullptr) return false;
  size_t len = 0;
  while (source[len] != '\0' && len < gLimits.programBytes) ++len;
  if (len == 0) return false;

  char* rw = static_cast<char*>(allocBytes(len * 2 + 64));
  if (rw == nullptr || !compatRewrite(source, rw, len * 2 + 64)) {
    freeBytes(rw);
    return false;
  }

  // The old program's DATA values own their strings; free them with the
  // program, before the new token stream replaces the pool they came from.
  for (int i = 0; i < data_.n; ++i) clearValue(data_.p[i]);
  data_.clear();
  dataLine_.clear();
  dataPtr_ = 0;
  toks_.clear();
  lines_.clear();
  lineCount_ = 0;
  pool_.clear();

  if (!tokenizeSource(rw)) {
    char msg[sizeof(errorMessage_)];
    std::snprintf(msg, sizeof(msg), "%s", errorMessage_);
    resetState(true);
    freeBytes(rw);
    std::snprintf(errorMessage_, sizeof(errorMessage_), "%s", msg);
    return false;
  }
  freeBytes(rw);

  const int cnt = lines_.n;
  for (int i = 1; i < cnt; ++i) {
    const Line key = lines_.p[i];
    int j = i - 1;
    while (j >= 0 && lines_.p[j].no > key.no) {
      lines_.p[j + 1] = lines_.p[j];
      --j;
    }
    lines_.p[j + 1] = key;
  }
  int w = 0;
  for (int i = 0; i < cnt; ++i) {
    if (i + 1 < cnt && lines_.p[i + 1].no == lines_.p[i].no) continue;
    lines_.p[w++] = lines_.p[i];
  }
  lineCount_ = w;

  fns_.clear();
  forDepth_ = 0;
  gosubDepth_ = 0;
  breakRequested_ = false;
  collectData();
  pcLine_ = 0;
  pcTok_ = lineCount_ > 0 ? lines_.p[0].start : 0;
  status_ = lineCount_ > 0 ? Status::Running : Status::Idle;
  if (lineCount_ > 0) predefineFunctions();
  return true;
}

void Interpreter::run() {
  resetState(false);  pcLine_ = 0;
  pcTok_ = lineCount_ > 0 ? lines_.p[0].start : 0;
  breakRequested_ = false;
  status_ = lineCount_ > 0 ? Status::Running : Status::Idle;
  if (io_ != nullptr && lineCount_ == 0) io_->write("READY.\n");
  if (lineCount_ > 0) predefineFunctions();
}

// DEC BASIC's DEF is a declaration: FNA may be called above the line that
// defines it, and the 1973 listings do (BULL calls FNA(K) at 1880, defined
// later). MS defines a function when its DEF runs. Defining every DEF before
// the first statement covers both: running the DEF again later redefines the
// same function to the same thing.
void Interpreter::predefineFunctions() {
  const int saveLine = pcLine_;
  const int saveTok = pcTok_;
  BasicIo* const saveIo = io_;
  io_ = nullptr;  // quiet: a bad DEF reports itself when it runs
  for (int li = 0; li < lineCount_ && status_ == Status::Running; ++li) {
    for (int ti = lines_.p[li].start; ti < lines_.p[li].end; ++ti) {
      const Token& t = toks_.p[ti];
      const bool atStart = ti == lines_.p[li].start || isPunct(ti - 1, ':');
      if (!atStart || t.type != static_cast<uint8_t>(Tok::Kw) || t.kw != static_cast<uint8_t>(Kw::Def)) continue;
      pcLine_ = li;
      pcTok_ = ti;
      doDef(lines_.p[li].no);
    }
  }
  if (status_ != Status::Running) {
    // a DEF that fails here fails again, with its line, when it runs
    status_ = Status::Running;
    errorLine_ = 0;
    errorMessage_[0] = '\0';
  }
  io_ = saveIo;
  pcLine_ = saveLine;
  pcTok_ = saveTok;
}

// ---------------------------------------------------------------------------
// output helpers
// ---------------------------------------------------------------------------

void Interpreter::printLine(const char* s) {
  if (io_ == nullptr) return;
  io_->write(s);
  io_->write("\n");
}

void Interpreter::finishReady(const Status s) {
  if (io_ != nullptr) {
    if (io_->col() > 0) io_->newline();
    io_->write("READY.\n");
  }
  status_ = s;
}

void Interpreter::errorAt(const int lineNo, const char* message) {
  errorLine_ = lineNo;
  std::snprintf(errorMessage_, sizeof(errorMessage_), "%s", message);
  if (io_ != nullptr) {
    char buf[64];
    if (lineNo > 0) {
      std::snprintf(buf, sizeof(buf), "?%s IN %d\n", message, lineNo);
    } else {
      std::snprintf(buf, sizeof(buf), "?%s\n", message);
    }
    if (io_->col() > 0) io_->newline();
    io_->write(buf);
  }
  finishReady(Status::Error);
}

// ---------------------------------------------------------------------------
// the run loop
// ---------------------------------------------------------------------------

Status Interpreter::pump(const int maxStatements) {
  if (breakRequested_) {
    // The BREAK button works against a program stopped at INPUT, too; it then
    // names the line whose INPUT is waiting, not the one after it.
    breakRequested_ = false;
    if (status_ == Status::Running || status_ == Status::NeedInput) {
      const int brkLine = (status_ == Status::NeedInput) ? inputLine_ : lines_.p[pcLine_].no;
      char buf[32];
      std::snprintf(buf, sizeof(buf), "BREAK IN %d", brkLine);
      printLine(buf);
      finishReady(Status::Break);
      return status_;
    }
  }
  if (status_ != Status::Running) return status_;

  int n = 0;
  while (n < maxStatements) {
    if (breakRequested_) {
      breakRequested_ = false;
      char buf[32];
      std::snprintf(buf, sizeof(buf), "BREAK IN %d", lines_.p[pcLine_].no);
      printLine(buf);
      finishReady(Status::Break);
      return status_;
    }
    step();
    if (status_ != Status::Running) return status_;
    ++n;
  }
  return Status::Running;
}

void Interpreter::step() {
  if (pcLine_ >= lineCount_) {
    // fell off the last line
    finishReady(Status::Finished);
    return;
  }
  const int lineNo = lines_.p[pcLine_].no;
  curLine_ = lineNo;
  const Token& t = toks_.p[pcTok_];

  switch (static_cast<Tok>(t.type)) {
    case Tok::Kw:
      execKw(lineNo);
      return;
    case Tok::Ident:
      execAssign(lineNo);
      return;
    case Tok::Punct:
      // ':' alone, an empty statement
      nextStatement();
      return;
    case Tok::End:
      // a line holding only a remark (110 ') runs as nothing
      nextStatement();
      return;
    case Tok::Num:
    case Tok::Str:
    default:
      errorAt(lineNo, "SYNTAX ERROR");
      return;
  }
}

// The end of the statement, where a listing that dropped its last ')' stops:
// 110 V=5+INT(35*RND(0) is the 1973 listing as printed, and the old BASICs
// that ran it closed the parentheses at the end of the line.
bool Interpreter::atStatementEnd(const int pos) const {
  return toks_.p[pos].type == static_cast<uint8_t>(Tok::End) || isPunct(pos, ':');
}

bool Interpreter::isPunct(const int pos, const char c) const {
  const Token& t = toks_.p[pos];
  return t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(c);
}

bool Interpreter::kwIs(const int pos, const Kw k) const {
  const Token& t = toks_.p[pos];
  return t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(k);
}

bool Interpreter::nextStatement() {
  for (;;) {
    const Token& t = toks_.p[pcTok_];
    if (t.type == static_cast<uint8_t>(Tok::End)) {
      ++pcLine_;
      if (pcLine_ >= lineCount_) return false;
      pcTok_ = lines_.p[pcLine_].start;
      return true;
    }
    // ELSE ends the clause an IF put us in, not a statement separator
    if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::Else)) {
      skipLine();
      return pcLine_ < lineCount_;
    }
    // mid-line: we stand on a ':' separator
    ++pcTok_;
    if (toks_.p[pcTok_].type != static_cast<uint8_t>(Tok::End)) return true;
  }
}

void Interpreter::skipLine() {
  ++pcLine_;
  pcTok_ = pcLine_ < lineCount_ ? lines_.p[pcLine_].start : 0;
}

int Interpreter::findLine(const int no) const {
  int lo = 0;
  int hi = lineCount_ - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    if (lines_.p[mid].no == no) return mid;
    if (lines_.p[mid].no < no) {
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  // No such line. The 1973 DEC listings jump to lines that were renumbered
  // away (GOTO 58 where the line is 60), and DEC BASIC ran on from the next
  // line up; MS stops with UNDEFINED LINE NUMBER. Take the next line, and
  // fail only past the end of the program.
  return lo < lineCount_ ? lo : -1;
}

// The NEXT that closes the FOR at (line, tok), honouring nesting, searching
// for `var` (nullptr = a varless NEXT). Returns the token index of the
// matching NEXT, or -1. Used when a FOR's first pass does not run.
int Interpreter::findMatchingNext(int line, int tok, const char* var, int* outLine) const {
  int depth = 0;
  for (int l = line; l < lineCount_; ++l) {
    const Line& ln = lines_.p[l];
    // On the FOR's own line, start after the FOR keyword so the loop does
    // not count itself as a nested one.
    const int begin = (l == line) ? tok + 1 : ln.start;
    for (int t = begin; t < ln.end; ++t) {
      if (kwIs(t, Kw::For)) {
        ++depth;
        continue;
      }
      if (!kwIs(t, Kw::Next)) continue;
      if (depth > 0) {
        --depth;
        continue;
      }
      if (var == nullptr) {
        if (outLine != nullptr) *outLine = l;
        return t;
      }
      char name[kMaxName + 1];
      const int after = t + 1;
      if (after >= ln.end || toks_.p[after].type != static_cast<uint8_t>(Tok::Ident)) {
        if (outLine != nullptr) *outLine = l;
        return t;
      }
      if (!nameAt(after, name)) {
        if (outLine != nullptr) *outLine = l;
        return t;
      }
      if (std::strcmp(name, var) == 0) {
        if (outLine != nullptr) *outLine = l;
        return t;
      }
    }
  }
  return -1;
}

// ---------------------------------------------------------------------------
// variables
// ---------------------------------------------------------------------------

bool Interpreter::growVars(const int newCap) {
  Var* fresh = static_cast<Var*>(allocBytes(sizeof(Var) * static_cast<size_t>(newCap)));
  if (fresh == nullptr) return false;
  for (int i = 0; i < newCap; ++i) {
    fresh[i].used = false;
    fresh[i].name[0] = '\0';
    fresh[i].val = Value{};
  }
  for (int i = 0; i < varCap_; ++i) {
    if (!vars_[i].used) continue;
    uint32_t h = hashName(vars_[i].name);
    int idx = static_cast<int>(h & static_cast<uint32_t>(newCap - 1));
    while (fresh[idx].used) idx = (idx + 1) & (newCap - 1);
    fresh[idx] = vars_[i];
  }
  freeBytes(vars_);
  vars_ = fresh;
  varCap_ = newCap;
  return true;
}

Interpreter::Var* Interpreter::findVar(const char* name, const bool create) {
  if (varCap_ == 0 && !growVars(64)) return nullptr;
  if (create && (varCount_ + 1) * 4 > varCap_ * 3) {
    if (varCap_ >= gLimits.vars) return nullptr;
    if (!growVars(varCap_ * 2)) return nullptr;
  }
  int idx = static_cast<int>(hashName(name) & static_cast<uint32_t>(varCap_ - 1));
  for (int probe = 0; probe < varCap_; ++probe) {
    Var& v = vars_[idx];
    if (!v.used) {
      if (!create) return nullptr;
      v.used = true;
      size_t i = 0;
      while (i < kMaxName && name[i] != '\0') {
        v.name[i] = name[i];
        ++i;
      }
      v.name[i] = '\0';
      ++varCount_;
      return &v;
    }
    if (std::strcmp(v.name, name) == 0) return &v;
    idx = (idx + 1) & (varCap_ - 1);
  }
  return nullptr;
}

bool Interpreter::ensureVar(const char* name) { return findVar(name, true) != nullptr; }

Interpreter::Array* Interpreter::findArray(const char* name, const bool create) {
  for (int i = 0; i < arrayCount_; ++i) {
    if (std::strcmp(arrays_[i].name, name) == 0) return &arrays_[i];
  }
  if (!create) return nullptr;
  if (arrayCount_ >= gLimits.arrays) return nullptr;
  if (arrayCount_ >= arrayCap_) {
    const int newCap = arrayCap_ > 0 ? arrayCap_ * 2 : 16;
    Array* fresh = static_cast<Array*>(allocBytes(sizeof(Array) * static_cast<size_t>(newCap)));
    if (fresh == nullptr) return nullptr;
    if (arrays_ != nullptr) {
      std::memcpy(fresh, arrays_, sizeof(Array) * static_cast<size_t>(arrayCount_));
      freeBytes(arrays_);
    }
    arrays_ = fresh;
    arrayCap_ = newCap;
  }
  Array& a = arrays_[arrayCount_];
  size_t i = 0;
  while (i < kMaxName && name[i] != '\0') {
    a.name[i] = name[i];
    ++i;
  }
  a.name[i] = '\0';
  // dims 0 marks an implicit array: its shape is set on first element access
  a.dims = 0;
  a.size[0] = 0;
  a.total = 0;
  a.data = nullptr;
  ++arrayCount_;
  return &a;
}

// MS's default: an undimensioned array holds 0..10 per dimension, shaped by
// the first reference to it.
bool Interpreter::implicitShape(Interpreter::Array& a, const int count) {
  if (a.dims != 0 || count < 1 || count > kMaxDims) return a.dims != 0;
  int total = 1;
  for (int d = 0; d < count; ++d) {
    a.size[d] = 11;
    total *= 11;
  }
  if (total > gLimits.arrayElements) return false;
  a.dims = static_cast<uint8_t>(count);
  a.total = total;
  return true;
}

bool Interpreter::arrayData(Interpreter::Array& a) {
  if (a.data != nullptr) return true;
  if (a.total <= 0 || a.total > gLimits.arrayElements) return false;
  a.data = static_cast<Value*>(allocBytes(sizeof(Value) * static_cast<size_t>(a.total)));
  if (a.data == nullptr) return false;
  for (int i = 0; i < a.total; ++i) a.data[i] = Value{};
  return true;
}

Interpreter::FnDef* Interpreter::findFn(const char* name) {
  for (int i = 0; i < fns_.n; ++i) {
    if (std::strcmp(fns_.p[i].name, name) == 0) return &fns_.p[i];
  }
  return nullptr;
}

bool Interpreter::typeOk(const char* name, const Value& v) const {
  const size_t n = std::strlen(name);
  const bool isStrName = n > 0 && name[n - 1] == '$';
  return isStrName == v.isStr;
}

bool Interpreter::toInt32(const double d, int32_t& out) {
  if (!std::isfinite(d)) {
    errorAt(curLine_, "OVERFLOW");
    return false;
  }
  const double r = d + (d >= 0 ? 0.5 : -0.5);  // MS rounds to nearest
  if (r < -2147483648.0 || r > 2147483647.0) {
    errorAt(curLine_, "OVERFLOW");
    return false;
  }
  out = static_cast<int32_t>(r);
  return true;
}

void Interpreter::copyValue(Interpreter::Value& dst, const Value& src) {
  dst = Value{};
  if (src.isStr) {
    dst.isStr = true;
    dst.str = src.str != nullptr ? dupBytes(src.str, std::strlen(src.str)) : nullptr;
  } else {
    dst.num = src.num;
  }
}

// ---------------------------------------------------------------------------
// expressions
// ---------------------------------------------------------------------------

bool Interpreter::evalExpression(int& pos, Value& out) {
  if (evalDepth_ >= kMaxExpressionDepth) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  ++evalDepth_;
  const bool ok = evalOr(pos, out);
  --evalDepth_;
  return ok;
}

bool Interpreter::evalOr(int& pos, Value& out) {
  if (!evalAnd(pos, out)) return false;
  while (kwIs(pos, Kw::Or)) {
    ++pos;
    Value rhs;
    if (!evalAnd(pos, rhs)) {
      clearValue(out);
      return false;
    }
    if (!evalBitwise(1, out, rhs)) {
      clearValue(rhs);
      return false;
    }
    clearValue(rhs);
  }
  return true;
}

bool Interpreter::evalAnd(int& pos, Value& out) {
  if (!evalNot(pos, out)) return false;
  while (kwIs(pos, Kw::And)) {
    ++pos;
    Value rhs;
    if (!evalNot(pos, rhs)) {
      clearValue(out);
      return false;
    }
    if (!evalBitwise(0, out, rhs)) {
      clearValue(rhs);
      return false;
    }
    clearValue(rhs);
  }
  return true;
}

// op 1 = OR, op 0 = AND. MS semantics: round each side to a 32-bit integer,
// combine bitwise. The comparisons that feed an IF produce -1 and 0, so
// (A=1) AND (B=2) does what a 1978 program expects.
bool Interpreter::evalBitwise(const int op, Value& a, const Value& b) {
  int32_t x;
  int32_t y;
  if (!toNumber(a, a.num)) {
    errorAt(curLine_, "TYPE MISMATCH");
    return false;
  }
  double yn = 0;
  if (!toNumber(b, yn)) {
    errorAt(curLine_, "TYPE MISMATCH");
    return false;
  }
  if (!toInt32(a.num, x) || !toInt32(yn, y)) return false;
  a.num = static_cast<double>(op != 0 ? (x | y) : (x & y));
  return true;
}

bool Interpreter::evalNot(int& pos, Value& out) {
  if (kwIs(pos, Kw::Not)) {
    ++pos;
    Value v;
    if (!evalNot(pos, v)) return false;
    double d;
    bool ok = toNumber(v, d);
    if (ok) {
      int32_t x;
      ok = toInt32(d, x);
      if (ok) out.num = static_cast<double>(~x);
    }
    if (!ok && status_ == Status::Running) errorAt(curLine_, "TYPE MISMATCH");
    return ok;
  }
  return evalRel(pos, out);
}

bool Interpreter::evalRel(int& pos, Value& out) {
  if (!evalAdd(pos, out)) return false;
  const Token& t = toks_.p[pos];
  if (t.type != static_cast<uint8_t>(Tok::Punct)) return true;
  uint8_t op = t.kw;
  if (op != '<' && op != '>' && op != '=' && op != kPLe && op != kPGe && op != kPNe) return true;
  ++pos;
  Value rhs;
  if (!evalAdd(pos, rhs)) {
    clearValue(out);
    return false;
  }
  bool res = false;
  if (out.isStr != rhs.isStr) {
    clearValue(out);
    clearValue(rhs);
    errorAt(curLine_, "TYPE MISMATCH");
    return false;
  }
  if (out.isStr) {
    const int cmp = std::strcmp(out.str != nullptr ? out.str : "", rhs.str != nullptr ? rhs.str : "");
    res = (op == '<' && cmp < 0) || (op == '>' && cmp > 0) || (op == '=' && cmp == 0) || (op == kPLe && cmp <= 0) ||
          (op == kPGe && cmp >= 0) || (op == kPNe && cmp != 0);
  } else {
    res = (op == '<' && out.num < rhs.num) || (op == '>' && out.num > rhs.num) || (op == '=' && out.num == rhs.num) ||
          (op == kPLe && out.num <= rhs.num) || (op == kPGe && out.num >= rhs.num) ||
          (op == kPNe && out.num != rhs.num);
  }
  clearValue(out);
  clearValue(rhs);
  out.num = res ? -1.0 : 0.0;
  return true;
}

bool Interpreter::evalAdd(int& pos, Value& out) {
  if (!evalMul(pos, out)) return false;
  for (;;) {
    char op = 0;
    if (isPunct(pos, '+'))
      op = '+';
    else if (isPunct(pos, '-'))
      op = '-';
    else
      return true;
    ++pos;
    Value rhs;
    if (!evalMul(pos, rhs)) {
      clearValue(out);
      return false;
    }
    if (out.isStr && rhs.isStr) {
      // A$ + B$ concatenates.
      const char* l = out.str != nullptr ? out.str : "";
      const char* r = rhs.str != nullptr ? rhs.str : "";
      const size_t ln = std::strlen(l);
      const size_t rn = std::strlen(r);
      char* joined = static_cast<char*>(allocBytes(ln + rn + 1));
      if (joined == nullptr) {
        clearValue(out);
        clearValue(rhs);
        errorAt(curLine_, "OUT OF MEMORY");
        return false;
      }
      std::memcpy(joined, l, ln);
      std::memcpy(joined + ln, r, rn);
      joined[ln + rn] = '\0';
      clearValue(out);
      clearValue(rhs);
      out.isStr = true;
      out.str = joined;
      continue;
    }
    if (out.isStr || rhs.isStr) {
      clearValue(out);
      clearValue(rhs);
      errorAt(curLine_, "TYPE MISMATCH");
      return false;
    }
    out.num = (op == '+') ? out.num + rhs.num : out.num - rhs.num;
    clearValue(rhs);
    if (!std::isfinite(out.num)) {
      errorAt(curLine_, "OVERFLOW");
      return false;
    }
  }
}

bool Interpreter::evalMul(int& pos, Value& out) {
  if (!evalNeg(pos, out)) return false;
  for (;;) {
    char op = 0;
    if (isPunct(pos, '*'))
      op = '*';
    else if (isPunct(pos, '/'))
      op = '/';
    else
      return true;
    ++pos;
    Value rhs;
    if (!evalNeg(pos, rhs)) {
      clearValue(out);
      return false;
    }
    if (out.isStr || rhs.isStr) {
      clearValue(out);
      clearValue(rhs);
      errorAt(curLine_, "TYPE MISMATCH");
      return false;
    }
    if (op == '*') {
      out.num = out.num * rhs.num;
    } else {
      if (rhs.num == 0.0) {
        clearValue(out);
        clearValue(rhs);
        errorAt(curLine_, "DIVISION BY ZERO");
        return false;
      }
      out.num = out.num / rhs.num;
    }
    clearValue(rhs);
    if (!std::isfinite(out.num)) {
      errorAt(curLine_, "OVERFLOW");
      return false;
    }
  }
}

bool Interpreter::evalNeg(int& pos, Value& out) {
  if (isPunct(pos, '+')) {
    ++pos;
    return evalNeg(pos, out);
  }
  if (isPunct(pos, '-')) {
    ++pos;
    Value v;
    if (!evalNeg(pos, v)) return false;
    double d;
    const bool ok = toNumber(v, d);
    clearValue(v);
    if (!ok) {
      errorAt(curLine_, "TYPE MISMATCH");
      return false;
    }
    out.num = -d;
    return true;
  }
  return evalPow(pos, out);
}

bool Interpreter::evalPow(int& pos, Value& out) {
  if (!evalAtom(pos, out)) return false;
  if (!isPunct(pos, '^')) return true;
  ++pos;
  Value rhs;
  if (!evalNeg(pos, rhs)) {  // right associative; admits 2^-2
    clearValue(out);
    return false;
  }
  if (out.isStr || rhs.isStr) {
    clearValue(out);
    clearValue(rhs);
    errorAt(curLine_, "TYPE MISMATCH");
    return false;
  }
  if (out.num == 0.0 && rhs.num < 0.0) {
    clearValue(out);
    clearValue(rhs);
    errorAt(curLine_, "DIVISION BY ZERO");
    return false;
  }
  if (out.num < 0.0 && rhs.num != std::floor(rhs.num)) {
    clearValue(out);
    clearValue(rhs);
    errorAt(curLine_, "ILLEGAL QUANTITY");
    return false;
  }
  out.num = std::pow(out.num, rhs.num);
  clearValue(rhs);
  if (!std::isfinite(out.num)) {
    errorAt(curLine_, "OVERFLOW");
    return false;
  }
  return true;
}

bool Interpreter::evalAtom(int& pos, Value& out) {
  const Token& t = toks_.p[pos];
  switch (static_cast<Tok>(t.type)) {
    case Tok::Num:
      out.num = t.num;
      ++pos;
      return true;
    case Tok::Str:
      out.isStr = true;
      out.str = dupBytes(pool_.p + t.off, t.len);
      if (out.str == nullptr) {
        errorAt(curLine_, "OUT OF MEMORY");
        return false;
      }
      ++pos;
      return true;
    case Tok::Punct:
      if (t.kw == static_cast<uint8_t>('(')) {
        ++pos;
        if (!evalExpression(pos, out)) return false;
        if (!isPunct(pos, ')') && !atStatementEnd(pos)) {
          clearValue(out);
          errorAt(curLine_, "SYNTAX ERROR");
          return false;
        }
        if (isPunct(pos, ')')) ++pos;
        return true;
      }
      errorAt(curLine_, "SYNTAX ERROR");
      return false;
    case Tok::Kw:
      return evalFunction(pos, out);
    case Tok::Ident: {
      char name[kMaxName + 1];
      if (!nameAt(pos, name)) {
        errorAt(curLine_, "SYNTAX ERROR");
        return false;
      }
      ++pos;
      if (!isPunct(pos, '(')) {
        // a plain scalar; an unset one reads as 0 or ""
        const Var* v = findVar(name, false);
        if (v == nullptr || !v->used) {
          if (name[std::strlen(name) - 1] == '$') {
            out.isStr = true;
            out.str = dupBytes("", 0);
            if (out.str == nullptr) {
              errorAt(curLine_, "OUT OF MEMORY");
              return false;
            }
          }
          return true;
        }
        copyValue(out, v->val);
        return true;
      }
      if (findFn(name) != nullptr) {
        ++pos;  // '('
        Value arg;
        if (!evalExpression(pos, arg)) return false;
        if (!isPunct(pos, ')') && !atStatementEnd(pos)) {
          clearValue(arg);
          errorAt(curLine_, "SYNTAX ERROR");
          return false;
        }
        if (isPunct(pos, ')')) ++pos;
        return callFn(name, arg, out);
      }
      // FNx names are reserved for user functions; an undefined one is an
      // error, not an array read.
      if (name[0] == 'F' && name[1] == 'N' && name[2] != '\0') {
        errorAt(curLine_, "UNDEFINED FUNCTION");
        return false;
      }
      return readArrayElement(name, pos, out);
    }
    case Tok::End:
    default:
      errorAt(curLine_, "SYNTAX ERROR");
      return false;
  }
}

// ---- the built-in functions ------------------------------------------------

double Interpreter::nextRnd(const double x) {
  if (x < 0) rndState_ = static_cast<uint32_t>(static_cast<long>(x)) ^ 0x5DEECE66Du;
  if (x != 0) {
    rndState_ = rndState_ * 1664525u + 1013904223u;
    rndLast_ = static_cast<double>(rndState_) / 4294967296.0;
  }
  return rndLast_;
}

bool Interpreter::wantString(Value& v) {
  if (v.isStr) return true;
  clearValue(v);
  errorAt(curLine_, "TYPE MISMATCH");
  return false;
}

bool Interpreter::wantNumber(Value& v, double& d) {
  const bool ok = toNumber(v, d);
  if (!ok) errorAt(curLine_, "TYPE MISMATCH");
  return ok;
}

// A value is a number when it is one; a string never coerces here, so the
// callers can say TYPE MISMATCH where a number was required.
bool Interpreter::toNumber(const Value& v, double& out) const {
  if (v.isStr) return false;
  out = v.num;
  return true;
}

// Evaluate the function whose keyword stands at `pos`. LEFT$( through EXP
// take their arguments in parentheses; RND may also appear bare, which is
// the way Ahl-era programs usually write it.
bool Interpreter::evalFunction(int& pos, Value& out) {
  const Kw kw = static_cast<Kw>(toks_.p[pos].kw);
  if (kw == Kw::Rnd) {
    double x = 1.0;
    ++pos;
    if (isPunct(pos, '(')) {
      ++pos;
      Value v;
      if (!evalExpression(pos, v)) return false;
      if (!wantNumber(v, x)) {
        clearValue(v);
        return false;
      }
      clearValue(v);
      if (!isPunct(pos, ')') && !atStatementEnd(pos)) {
        errorAt(curLine_, "SYNTAX ERROR");
        return false;
      }
      if (isPunct(pos, ')')) ++pos;
    }
    out.num = nextRnd(x);
    return true;
  }

  ++pos;  // past the keyword
  if (!isPunct(pos, '(')) {
    errorAt(curLine_, "SYNTAX ERROR");
    return false;
  }
  ++pos;
  Value a;
  Value b;
  Value c;
  bool haveB = false;
  bool haveC = false;

  if (!evalExpression(pos, a)) return false;
  if (isPunct(pos, ',')) {
    ++pos;
    haveB = true;
    if (!evalExpression(pos, b)) {
      clearValue(a);
      return false;
    }
    if (isPunct(pos, ',')) {
      ++pos;
      haveC = true;
      if (!evalExpression(pos, c)) {
        clearValue(a);
        clearValue(b);
        return false;
      }
    }
  }
  if (!isPunct(pos, ')') && !atStatementEnd(pos)) {
    clearValue(a);
    clearValue(b);
    clearValue(c);
    errorAt(curLine_, "SYNTAX ERROR");
    return false;
  }
  if (isPunct(pos, ')')) ++pos;

  bool ok = true;
  switch (kw) {
    case Kw::Left:
    case Kw::Right: {
      if (!wantString(a)) {
        ok = false;
        break;
      }
      double n = 0;
      if (!haveB || !wantNumber(b, n)) {
        ok = false;
        break;
      }
      const int32_t ni = static_cast<int32_t>(n + (n >= 0 ? 0.5 : -0.5));
      if (ni < 0) {
        errorAt(curLine_, "ILLEGAL QUANTITY");
        ok = false;
        break;
      }
      const int len = static_cast<int>(std::strlen(a.str != nullptr ? a.str : ""));
      const int take = kw == Kw::Left ? (ni < len ? ni : len) : (ni < len ? ni : len);
      out.isStr = true;
      const char* src = a.str != nullptr ? a.str : "";
      const int from = kw == Kw::Left ? 0 : (len - take);
      out.str = dupBytes(src + from, static_cast<size_t>(take));
      if (out.str == nullptr) {
        errorAt(curLine_, "OUT OF MEMORY");
        ok = false;
      }
      break;
    }
    case Kw::Mid: {
      if (!wantString(a)) {
        ok = false;
        break;
      }
      double start = 0;
      if (!haveB || !wantNumber(b, start)) {
        ok = false;
        break;
      }
      const int32_t s = static_cast<int32_t>(start + 0.5);
      int len = -1;  // to the end
      if (haveC) {
        double nl = 0;
        if (!wantNumber(c, nl)) {
          ok = false;
          break;
        }
        len = static_cast<int32_t>(nl + 0.5);
      }
      if (s < 1 || len < -1) {
        errorAt(curLine_, "ILLEGAL QUANTITY");
        ok = false;
        break;
      }
      const int total = static_cast<int>(std::strlen(a.str != nullptr ? a.str : ""));
      const int from = s - 1 < total ? s - 1 : total;
      int take = total - from;
      if (len >= 0 && len < take) take = len;
      out.isStr = true;
      out.str = dupBytes((a.str != nullptr ? a.str : "") + from, static_cast<size_t>(take));
      if (out.str == nullptr) {
        errorAt(curLine_, "OUT OF MEMORY");
        ok = false;
      }
      break;
    }
    case Kw::Len:
      if (!wantString(a)) {
        ok = false;
        break;
      }
      out.num = static_cast<double>(std::strlen(a.str != nullptr ? a.str : ""));
      break;
    case Kw::Str: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      char buf[48];
      formatNumber(d, buf, sizeof(buf));
      out.isStr = true;
      out.str = dupBytes(buf, std::strlen(buf));
      if (out.str == nullptr) {
        errorAt(curLine_, "OUT OF MEMORY");
        ok = false;
      }
      break;
    }
    case Kw::Val: {
      if (!wantString(a)) {
        ok = false;
        break;
      }
      const char* s = a.str != nullptr ? a.str : "";
      while (*s == ' ' || *s == '\t') ++s;
      char* stop = nullptr;
      out.num = std::strtod(s, &stop);
      if (stop == s) out.num = 0;  // no leading number at all
      break;
    }
    case Kw::Chr: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      int32_t n = 0;
      if (!toInt32(d, n)) {
        ok = false;
        break;
      }
      if (n < 0 || n > 255) {
        errorAt(curLine_, "ILLEGAL QUANTITY");
        ok = false;
        break;
      }
      char one[2] = {static_cast<char>(n), '\0'};
      out.isStr = true;
      out.str = dupBytes(one, 1);
      if (out.str == nullptr) {
        errorAt(curLine_, "OUT OF MEMORY");
        ok = false;
      }
      break;
    }
    case Kw::Asc: {
      if (!wantString(a)) {
        ok = false;
        break;
      }
      const char* s = a.str != nullptr ? a.str : "";
      if (s[0] == '\0') {
        errorAt(curLine_, "ILLEGAL QUANTITY");
        ok = false;
        break;
      }
      out.num = static_cast<double>(static_cast<unsigned char>(s[0]));
      break;
    }
    case Kw::Int: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      out.num = std::floor(d);
      break;
    }
    case Kw::Abs: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      out.num = std::fabs(d);
      break;
    }
    case Kw::Sgn: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      out.num = d > 0 ? 1.0 : (d < 0 ? -1.0 : 0.0);
      break;
    }
    case Kw::Sqr: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      if (d < 0) {
        errorAt(curLine_, "ILLEGAL QUANTITY");
        ok = false;
        break;
      }
      out.num = std::sqrt(d);
      break;
    }
    case Kw::Sin:
    case Kw::Cos:
    case Kw::Tan:
    case Kw::Atn: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      // MS BASIC's trigonometry is in radians.
      out.num = kw == Kw::Sin ? std::sin(d) : kw == Kw::Cos ? std::cos(d) : kw == Kw::Tan ? std::tan(d) : std::atan(d);
      break;
    }
    case Kw::Log: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      if (d <= 0) {
        errorAt(curLine_, "ILLEGAL QUANTITY");
        ok = false;
        break;
      }
      out.num = std::log(d);
      break;
    }
    case Kw::Exp: {
      double d = 0;
      if (!wantNumber(a, d)) {
        ok = false;
        break;
      }
      out.num = std::exp(d);
      if (!std::isfinite(out.num)) {
        errorAt(curLine_, "OVERFLOW");
        ok = false;
      }
      break;
    }
    default:
      errorAt(curLine_, "SYNTAX ERROR");
      ok = false;
      break;
  }
  clearValue(a);
  clearValue(b);
  clearValue(c);
  if (!ok) clearValue(out);
  return ok;
}

// DEF FN bodies: the parameter is bound by value for the call and restored
// after, so a FN may use the program's own variable of that name freely.
bool Interpreter::callFn(const char* name, Value& arg, Value& out) {
  const FnDef* fn = findFn(name);
  if (fn == nullptr) {
    clearValue(arg);
    errorAt(curLine_, "UNDEFINED FUNCTION");
    return false;
  }
  // save the parameter (taking ownership of its string, if any)
  Value saved;
  bool had = false;
  Var* pv = findVar(fn->param, false);
  if (pv != nullptr && pv->used) {
    saved = pv->val;
    pv->val.str = nullptr;
    had = true;
  }
  if (!ensureVar(fn->param)) {
    clearValue(arg);
    if (had) {
      Var* back = findVar(fn->param, false);
      if (back != nullptr) back->val = saved;
    }
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  Var* bound = findVar(fn->param, true);
  const bool boundOk = bound != nullptr && valueAssign(bound->val, arg);
  clearValue(arg);
  if (!boundOk) {
    if (had) {
      Var* back = findVar(fn->param, false);
      if (back != nullptr) {
        clearValue(back->val);
        back->val = saved;
      }
    }
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }

  int pos = fn->tokStart;
  const bool ok = evalExpression(pos, out);

  Var* back = findVar(fn->param, false);
  if (back != nullptr) {
    clearValue(back->val);
    if (had) back->val = saved;
  }
  return ok;
}

// ---- array element access --------------------------------------------------

bool Interpreter::parseSubscripts(int& pos, int* subs, int& count) {
  ++pos;  // '('
  count = 0;
  for (;;) {
    Value v;
    if (!evalExpression(pos, v)) return false;
    double d;
    const bool ok = toNumber(v, d);
    clearValue(v);
    if (!ok) {
      errorAt(curLine_, "TYPE MISMATCH");
      return false;
    }
    if (count >= kMaxDims) {
      errorAt(curLine_, "SYNTAX ERROR");
      return false;
    }
    subs[count++] = static_cast<int>(d + (d >= 0 ? 0.5 : -0.5));
    if (isPunct(pos, ',')) {
      ++pos;
      continue;
    }
    break;
  }
  if (!isPunct(pos, ')') && !atStatementEnd(pos)) {
    errorAt(curLine_, "SYNTAX ERROR");
    return false;
  }
  if (isPunct(pos, ')')) ++pos;
  return true;
}

// `pos` stands on the '(' after the array name.
bool Interpreter::readArrayElement(const char* name, int& pos, Value& out) {
  int subs[kMaxDims];
  int count = 0;
  if (!parseSubscripts(pos, subs, count)) return false;
  Array* a = findArray(name, true);
  if (a == nullptr) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  if (!implicitShape(*a, count)) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  int idx = 0;
  if (!arrayIndex(*a, subs, count, idx)) return false;
  if (!arrayData(*a)) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  copyValue(out, a->data[idx]);
  return true;
}

bool Interpreter::arrayIndex(Interpreter::Array& a, const int* subs, const int count, int& out) {
  if (count != a.dims) {
    errorAt(curLine_, "SUBSCRIPT OUT OF RANGE");
    return false;
  }
  int idx = 0;
  for (int d = 0; d < count; ++d) {
    if (subs[d] < 0 || subs[d] >= a.size[d]) {
      errorAt(curLine_, "SUBSCRIPT OUT OF RANGE");
      return false;
    }
    idx = idx * a.size[d] + subs[d];
  }
  out = idx;
  return true;
}

bool Interpreter::storeArrayElement(const char* name, const int* subs, const int count, const Value& v) {
  Array* a = findArray(name, true);
  if (a == nullptr) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  if (!implicitShape(*a, count)) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  int idx = 0;
  if (!arrayIndex(*a, subs, count, idx)) return false;
  if (!arrayData(*a)) {
    errorAt(curLine_, "OUT OF MEMORY");
    return false;
  }
  return valueAssign(a->data[idx], v);
}

// ---------------------------------------------------------------------------
// statements
// ---------------------------------------------------------------------------

void Interpreter::nextStatementFrom(int line, int tok, int& outLine, int& outTok) const {
  for (;;) {
    if (toks_.p[tok].type == static_cast<uint8_t>(Tok::End)) {
      ++line;
      if (line >= lineCount_) {
        outLine = lineCount_;
        outTok = 0;
        return;
      }
      tok = lines_.p[line].start;
      outLine = line;
      outTok = tok;
      return;
    }
    ++tok;  // we stood on a ':'
    if (toks_.p[tok].type != static_cast<uint8_t>(Tok::End)) {
      outLine = line;
      outTok = tok;
      return;
    }
  }
}

void Interpreter::execKw(const int lineNo) {
  switch (static_cast<Kw>(toks_.p[pcTok_].kw)) {
    case Kw::Print:
      doPrint(lineNo);
      return;
    case Kw::Input:
      doInput(lineNo);
      return;
    case Kw::Let:
      ++pcTok_;
      execAssign(lineNo);
      return;
    case Kw::Goto:
      doGoto(lineNo);
      return;
    case Kw::Gosub:
      doGosub(lineNo);
      return;
    case Kw::Return:
      doReturn(lineNo);
      return;
    case Kw::If:
      doIf(lineNo);
      return;
    case Kw::For:
      doFor(lineNo);
      return;
    case Kw::Next:
      doNext(lineNo);
      return;
    case Kw::On:
      doOn(lineNo);
      return;
    case Kw::Dim:
      doDim(lineNo);
      return;
    case Kw::Data:
      skipLine();  // the values were gathered at load
      return;
    case Kw::Else:
      // reached from the THEN part: the clause it belongs to is done
      skipLine();
      return;
    case Kw::Read:
      doRead(lineNo);
      return;
    case Kw::Restore:
      doRestore(lineNo);
      return;
    case Kw::Def:
      doDef(lineNo);
      return;
    case Kw::End:
      finishReady(Status::Finished);
      return;
    case Kw::Stop: {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "BREAK IN %d", lineNo);
      printLine(buf);
      finishReady(Status::Break);
      return;
    }
    case Kw::Randomize:
      doRandomize(lineNo);
      return;
    case Kw::Change:
      doChange(lineNo);
      return;
    case Kw::Chain:
      doChain(lineNo);
      return;
    case Kw::Mat:
      doMat(lineNo);
      return;
    case Kw::Rem:
      skipLine();  // unreachable: the tokenizer drops a REM with its line
      return;
    default:
      errorAt(lineNo, "SYNTAX ERROR");
      return;
  }
}

void Interpreter::doGoto(const int lineNo) {
  const Token& t = toks_.p[pcTok_ + 1];
  if (t.type != static_cast<uint8_t>(Tok::Num)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  const int target = findLine(static_cast<int>(t.num));
  if (target < 0) {
    errorAt(lineNo, "UNDEFINED LINE NUMBER");
    return;
  }
  pcLine_ = target;
  pcTok_ = lines_.p[target].start;
}

void Interpreter::doGosub(const int lineNo) {
  const Token& t = toks_.p[pcTok_ + 1];
  if (t.type != static_cast<uint8_t>(Tok::Num)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  const int target = findLine(static_cast<int>(t.num));
  if (target < 0) {
    errorAt(lineNo, "UNDEFINED LINE NUMBER");
    return;
  }
  if (gosubDepth_ >= kMaxGosub) {
    errorAt(lineNo, "OUT OF MEMORY");
    return;
  }
  int retLine = 0;
  int retTok = 0;
  nextStatementFrom(pcLine_, pcTok_ + 1, retLine, retTok);  // stand on the target number
  gosubStack_[gosubDepth_].line = retLine;
  gosubStack_[gosubDepth_].tok = retTok;
  ++gosubDepth_;
  pcLine_ = target;
  pcTok_ = lines_.p[target].start;
}

void Interpreter::doReturn(const int lineNo) {
  if (gosubDepth_ == 0) {
    errorAt(lineNo, "RETURN WITHOUT GOSUB");
    return;
  }
  --gosubDepth_;
  pcLine_ = gosubStack_[gosubDepth_].line;
  pcTok_ = gosubStack_[gosubDepth_].tok;
}

void Interpreter::doIf(const int lineNo) {
  int pos = pcTok_ + 1;
  Value v;
  if (!evalExpression(pos, v)) return;
  double d;
  const bool ok = toNumber(v, d);
  clearValue(v);
  if (!ok) {
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  if (d == 0.0) {
    // a false IF skips to its own ELSE when the line has one, else the whole
    // line; an ELSE behind a nested IF belongs to that IF, not this one
    int p2 = pos;
    int nested = 0;
    while (toks_.p[p2].type != static_cast<uint8_t>(Tok::End)) {
      const uint8_t t2 = toks_.p[p2].type;
      if (t2 == static_cast<uint8_t>(Tok::Kw)) {
        if (toks_.p[p2].kw == static_cast<uint8_t>(Kw::If)) {
          ++nested;
        } else if (toks_.p[p2].kw == static_cast<uint8_t>(Kw::Else)) {
          if (nested == 0) {
            // ELSE takes a line number like THEN does
            if (toks_.p[p2 + 1].type == static_cast<uint8_t>(Tok::Num)) {
              const int target = findLine(static_cast<int>(toks_.p[p2 + 1].num));
              if (target < 0) {
                errorAt(lineNo, "UNDEFINED LINE NUMBER");
                return;
              }
              pcLine_ = target;
              pcTok_ = lines_.p[target].start;
            } else {
              pcTok_ = p2 + 1;
            }
            return;
          }
          --nested;
        }
      }
      ++p2;
    }
    skipLine();
    return;
  }
  // IF X GOTO 100: older BASICs take GOTO where MS writes THEN
  const bool viaGoto = kwIs(pos, Kw::Goto);
  if (!kwIs(pos, Kw::Then) && !viaGoto) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  if (viaGoto && toks_.p[pos].type != static_cast<uint8_t>(Tok::Num)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  if (toks_.p[pos].type == static_cast<uint8_t>(Tok::Num)) {
    const int target = findLine(static_cast<int>(toks_.p[pos].num));
    if (target < 0) {
      errorAt(lineNo, "UNDEFINED LINE NUMBER");
      return;
    }
    pcLine_ = target;
    pcTok_ = lines_.p[target].start;
    return;
  }
  pcTok_ = pos;  // the statements after THEN run on from here
}

void Interpreter::doFor(const int lineNo) {
  char name[kMaxName + 1];
  if (!nameAt(pcTok_ + 1, name) || name[std::strlen(name) - 1] == '$') {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  int pos = pcTok_ + 2;
  if (!isPunct(pos, '=')) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  Value v;
  if (!evalExpression(pos, v)) return;
  double start;
  const bool okStart = toNumber(v, start);
  clearValue(v);
  if (!okStart) {
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  if (!kwIs(pos, Kw::To)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  if (!evalExpression(pos, v)) return;
  double limit;
  const bool okLimit = toNumber(v, limit);
  clearValue(v);
  if (!okLimit) {
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  double stepv = 1.0;
  if (kwIs(pos, Kw::Step)) {
    ++pos;
    if (!evalExpression(pos, v)) return;
    const bool okStep = toNumber(v, stepv);
    clearValue(v);
    if (!okStep) {
      errorAt(lineNo, "TYPE MISMATCH");
      return;
    }
  }

  if (!ensureVar(name)) {
    errorAt(lineNo, "OUT OF MEMORY");
    return;
  }
  Var* var = findVar(name, true);
  if (var == nullptr) {
    errorAt(lineNo, "OUT OF MEMORY");
    return;
  }
  clearValue(var->val);
  var->val.num = start;  // MS assigns before the first-pass check

  const bool runs = (stepv >= 0) ? (start <= limit) : (start >= limit);
  if (runs) {
    // MS reuses the slot of an active loop with the same variable, which is
    // how programs that GOTO out of a FOR keep running
    for (int i = forDepth_ - 1; i >= 0; --i) {
      if (std::strcmp(forStack_[i].name, name) == 0) {
        forDepth_ = i;
        break;
      }
    }
    if (forDepth_ >= kMaxFor) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    ForFrame& f = forStack_[forDepth_];
    std::snprintf(f.name, sizeof(f.name), "%s", name);
    f.limit = limit;
    f.step = stepv;
    int bodyLine = 0;
    int bodyTok = 0;
    nextStatementFrom(pcLine_, pos, bodyLine, bodyTok);
    f.line = bodyLine;
    f.tok = bodyTok;
    ++forDepth_;
    pcLine_ = bodyLine;
    pcTok_ = bodyTok;
    return;
  }

  // A FOR whose first pass does not run skips to just past its NEXT.
  int nextLine = 0;
  const int nextTok = findMatchingNext(pcLine_, pcTok_, name, &nextLine);
  if (nextTok < 0) {
    errorAt(lineNo, "NEXT WITHOUT FOR");
    return;
  }
  pcLine_ = nextLine;
  pcTok_ = nextTok;
  // Step over the whole NEXT statement (NEXT I, J may follow) to the line's
  // end or the next ':' separator.
  while (toks_.p[pcTok_].type != static_cast<uint8_t>(Tok::End) && !isPunct(pcTok_, ':')) ++pcTok_;
  nextStatement();
}

void Interpreter::doNext(const int lineNo) {
  int pos = pcTok_ + 1;
  for (;;) {
    char name[kMaxName + 1];
    const bool hasVar = toks_.p[pos].type == static_cast<uint8_t>(Tok::Ident);
    if (hasVar && !nameAt(pos, name)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    if (hasVar) ++pos;
    const char* var = hasVar ? name : nullptr;

    int fi = -1;
    if (var == nullptr) {
      fi = forDepth_ - 1;
    } else {
      for (int i = forDepth_ - 1; i >= 0; --i) {
        if (std::strcmp(forStack_[i].name, var) == 0) {
          fi = i;
          break;
        }
      }
    }
    if (fi < 0) {
      errorAt(lineNo, "NEXT WITHOUT FOR");
      return;
    }
    forDepth_ = fi + 1;  // loops jumped out of die here, quietly
    ForFrame& f = forStack_[fi];
    if (!ensureVar(f.name)) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    Var* v = findVar(f.name, true);
    if (v == nullptr) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    v->val.num = v->val.num + f.step;
    v->val.isStr = false;
    const bool again = (f.step >= 0) ? (v->val.num <= f.limit) : (v->val.num >= f.limit);
    if (again) {
      pcLine_ = f.line;
      pcTok_ = f.tok;
      return;
    }
    --forDepth_;
    if (isPunct(pos, ',')) {
      ++pos;
      continue;  // the next variable of a NEXT I, J
    }
    pcTok_ = pos;
    nextStatement();
    return;
  }
}

void Interpreter::doOn(const int lineNo) {
  int pos = pcTok_ + 1;
  Value v;
  if (!evalExpression(pos, v)) return;
  double d;
  const bool ok = toNumber(v, d);
  clearValue(v);
  if (!ok) {
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  if (!kwIs(pos, Kw::Goto) && !kwIs(pos, Kw::Gosub)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  const bool isGosub = kwIs(pos, Kw::Gosub);
  ++pos;

  // MS rounds the selector; out-of-range falls through.
  const int idx = static_cast<int>(d + (d >= 0 ? 0.5 : -0.5));
  int target = -1;
  int count = 0;
  int scan = pos;
  while (toks_.p[scan].type == static_cast<uint8_t>(Tok::Num)) {
    ++count;
    if (count == idx) target = static_cast<int>(toks_.p[scan].num);
    ++scan;
    if (isPunct(scan, ',')) {
      ++scan;
      continue;
    }
    break;
  }
  if (target < 0) {
    pcTok_ = scan;
    nextStatement();
    return;
  }
  const int line = findLine(target);
  if (line < 0) {
    errorAt(lineNo, "UNDEFINED LINE NUMBER");
    return;
  }
  if (isGosub) {
    if (gosubDepth_ >= kMaxGosub) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    int retLine = 0;
    int retTok = 0;
    nextStatementFrom(pcLine_, scan - 1, retLine, retTok);  // stand on the last line number
    gosubStack_[gosubDepth_].line = retLine;
    gosubStack_[gosubDepth_].tok = retTok;
    ++gosubDepth_;
  }
  pcLine_ = line;
  pcTok_ = lines_.p[line].start;
}

void Interpreter::doDim(const int lineNo) {
  int pos = pcTok_ + 1;
  for (;;) {
    char name[kMaxName + 1];
    if (!nameAt(pos, name)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    ++pos;
    if (!isPunct(pos, '(')) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    int subs[kMaxDims];
    int count = 0;
    if (!parseSubscripts(pos, subs, count)) return;
    Array* a = findArray(name, false);
    if (a != nullptr) {
      // The same shape again is allowed and empties the array: the 1973
      // listings loop back over their DIM (CHOMP) or name an array twice in one
      // DIM (BANNER), which DEC BASIC ran. A new shape is MS's REDIM'D ARRAY.
      bool same = a->dims == count;
      for (int d = 0; same && d < count; ++d) same = a->size[d] == subs[d] + 1;
      if (!same) {
        errorAt(lineNo, "REDIM'D ARRAY");
        return;
      }
      for (int i = 0; i < a->total; ++i) {
        clearValue(a->data[i]);
        a->data[i] = Value{};
      }
      if (isPunct(pos, ',')) {
        ++pos;
        continue;
      }
      break;
    }
    a = findArray(name, true);
    if (a == nullptr) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    a->dims = static_cast<uint8_t>(count);
    a->total = 1;
    for (int d = 0; d < count; ++d) {
      // DIM A(5) holds indices 0..5, so the count is the subscript plus one.
      if (subs[d] < 0 || subs[d] > 32767) {
        errorAt(lineNo, "ILLEGAL QUANTITY");
        return;
      }
      a->size[d] = subs[d] + 1;
      a->total *= a->size[d];
    }
    if (a->total > gLimits.arrayElements) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    if (!arrayData(*a)) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    if (isPunct(pos, ',')) {
      ++pos;
      continue;
    }
    break;
  }
  pcTok_ = pos;
  nextStatement();
}

void Interpreter::doRead(const int lineNo) {
  int pos = pcTok_ + 1;
  for (;;) {
    char name[kMaxName + 1];
    if (!nameAt(pos, name)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    ++pos;
    int subs[kMaxDims];
    int count = 0;
    const bool isArray = isPunct(pos, '(');
    if (isArray && !parseSubscripts(pos, subs, count)) return;

    if (dataPtr_ >= data_.n) {
      errorAt(lineNo, "OUT OF DATA");
      return;
    }
    const Value& dv = data_.p[dataPtr_];
    if (!typeOk(name, dv)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    if (isArray) {
      if (!storeArrayElement(name, subs, count, dv)) return;
    } else {
      if (!ensureVar(name)) {
        errorAt(lineNo, "OUT OF MEMORY");
        return;
      }
      Var* var = findVar(name, true);
      if (var == nullptr || !valueAssign(var->val, dv)) {
        errorAt(lineNo, "OUT OF MEMORY");
        return;
      }
    }
    ++dataPtr_;
    if (isPunct(pos, ',')) {
      ++pos;
      continue;
    }
    break;
  }
  pcTok_ = pos;
  nextStatement();
}

void Interpreter::doRestore(const int /*lineNo*/) {
  int pos = pcTok_ + 1;
  if (toks_.p[pos].type == static_cast<uint8_t>(Tok::Num)) {
    const int target = static_cast<int>(toks_.p[pos].num);
    ++pos;
    dataPtr_ = data_.n;
    for (int i = 0; i < dataLine_.n; ++i) {
      if (dataLine_.p[i] >= target) {
        dataPtr_ = i;
        break;
      }
    }
  } else {
    dataPtr_ = 0;
  }
  pcTok_ = pos;
  nextStatement();
}

void Interpreter::doDef(const int lineNo) {
  int pos = pcTok_ + 1;
  char name[kMaxName + 1];
  if (!nameAt(pos, name)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  if (!isPunct(pos, '(')) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  char param[kMaxName + 1];
  if (!nameAt(pos, param)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  if (!isPunct(pos, ')') || !isPunct(pos + 1, '=')) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  pos += 2;
  int end = pos;
  while (toks_.p[end].type != static_cast<uint8_t>(Tok::End) && !isPunct(end, ':')) ++end;

  if (fns_.n >= gLimits.fns) {
    errorAt(lineNo, "OUT OF MEMORY");
    return;
  }
  FnDef f;
  std::snprintf(f.name, sizeof(f.name), "%s", name);
  std::snprintf(f.param, sizeof(f.param), "%s", param);
  f.line = lineNo;
  f.tokStart = pos;
  f.tokEnd = end;
  for (int i = 0; i < fns_.n; ++i) {
    if (std::strcmp(fns_.p[i].name, name) == 0) {
      fns_.p[i] = f;  // a redefinition replaces
      pcTok_ = end;
      nextStatement();
      return;
    }
  }
  if (!fns_.push(f)) {
    errorAt(lineNo, "OUT OF MEMORY");
    return;
  }
  pcTok_ = end;
  nextStatement();
}

void Interpreter::doRandomize(const int lineNo) {
  int pos = pcTok_ + 1;
  double d = 1.0;
  if (toks_.p[pos].type != static_cast<uint8_t>(Tok::End) && !isPunct(pos, ':')) {
    Value v;
    if (!evalExpression(pos, v)) return;
    const bool ok = toNumber(v, d);
    clearValue(v);
    if (!ok) {
      errorAt(lineNo, "TYPE MISMATCH");
      return;
    }
  }
  rndState_ = static_cast<uint32_t>(d) ^ 0x9E3779B9u;
  nextRnd(1.0);  // so an immediately following RND(0) is a real value
  pcTok_ = pos;
  nextStatement();
}

void Interpreter::printZone() {
  if (io_ == nullptr) return;
  const int col = io_->col();
  const int target = (col / Terminal::kZoneWidth + 1) * Terminal::kZoneWidth;
  io_->tab(target);  // tab() pads to the 1-based column count
}

// ---- PRINT USING ----------------------------------------------------------
//
// The 1973 games format money and columns with it: "$**##,.##" in BLKJAC,
// "## ##  ##  ##" checker rows in 1CHECK, "\ \" string fields in SPCWAR.
// The spec chars are # . , * $ + - ! \ and everything else is a literal,
// which is what MS BASIC does; DEC's %-before-a-literal is not needed by
// any game here (a bare % would print literally).

// True when the field starting at f is a numeric spec (a # field with its
// ,$*+- prefixes). *outLen gets its length in the format string.
static bool usingNumericField(const char* f, int* outLen) {
  const char* start = f;
  while (*f == '+' || *f == '-' || *f == '$' || *f == '*' || *f == '#' || *f == ',' || *f == '.') ++f;
  bool hasDigit = false;
  for (const char* p = start; p < f; ++p) {
    if (*p == '#' || *p == '*' || *p == '.') hasDigit = true;
  }
  if (!hasDigit) return false;
  *outLen = static_cast<int>(f - start);
  return true;
}

// Render one numeric field against value. The field's width is its #'s plus
// the decimal point and decimals, plus one for a $; unused leading positions
// fill with the field's character (** fills with asterisks). A comma inside
// the digit run groups by threes and prints only between digits. A value
// whose digits outrun the field prints in full.
static void usingRenderNumber(const char* field, int len, double value, char* out, size_t cap) {
  size_t i = 0;
  char signSpec = 0;
  while (i < static_cast<size_t>(len) && (field[i] == '+' || field[i] == '-')) {
    if (signSpec == 0) signSpec = field[i];
    ++i;
  }
  bool fillStar = false;
  bool dollar = false;
  while (i < static_cast<size_t>(len) && (field[i] == '$' || field[i] == '*')) {
    if (field[i] == '$') dollar = true;
    if (field[i] == '*') fillStar = true;
    ++i;
  }
  // "$**" prints the dollar before the fill; "**$" after it
  const bool dollarFirst = len > 0 && field[0] == '$';
  int intDigits = 0;
  int decimals = 0;
  bool grouping = false;
  for (; i < static_cast<size_t>(len); ++i) {
    const char c = field[i];
    if (c == '#') {
      ++intDigits;
    } else if (c == '.') {
      for (size_t j = i + 1; j < static_cast<size_t>(len); ++j) {
        if (field[j] == '#') ++decimals;
      }
      break;
    } else if (c == ',') {
      grouping = true;
    }
  }
  if (!dollar) {
    for (int k = 0; k < len; ++k) {
      if (field[k] == '$') dollar = true;
    }
  }

  char rounded[64];
  std::snprintf(rounded, sizeof(rounded), "%.*f", decimals, value);
  const bool neg = rounded[0] == '-';
  const char* digits = neg ? rounded + 1 : rounded;
  const char* dot = std::strchr(digits, '.');
  const int ipartLen = dot ? static_cast<int>(dot - digits) : static_cast<int>(std::strlen(digits));
  const int numericWidth = intDigits + (decimals > 0 ? 1 + decimals : 0);
  const int width = numericWidth + (dollar ? 1 : 0);
  (void)width;

  size_t o = 0;
  const auto put = [&](char c) {
    if (o + 1 < cap) out[o++] = c;
  };
  if (signSpec == '+') {
    put(neg ? '-' : '+');
  } else if (neg) {
    put('-');
  }
  if (dollar && (!fillStar || dollarFirst)) put('$');
  int pad = numericWidth - ipartLen;
  if (pad < 0) pad = 0;
  for (int k = 0; k < pad; ++k) put(fillStar ? '*' : ' ');
  if (dollar && fillStar && !dollarFirst) put('$');
  for (int k = 0; k < ipartLen; ++k) {
    if (grouping && k > 0 && (ipartLen - k) % 3 == 0) put(',');
    put(digits[k]);
  }
  if (decimals > 0) {
    put('.');
    for (int k = 0; k < decimals; ++k) {
      put(dot != nullptr && dot[1 + k] != '\0' ? dot[1 + k] : '0');
    }
  }
  if (signSpec == '-' && neg) put('-');
  out[o] = '\0';
}

// Render the whole format against the argument list, fields consuming the
// arguments in order; when the fields run out and arguments remain, the
// format repeats on a fresh line, as MS BASIC does. Leftover fields print
// their fill with the digits blanked.
static void usingRender(const char* fmt, const Value* args, int argCount, BasicIo* io) {
  int argAt = 0;
  for (;;) {
    const char* f = fmt;
    while (*f != '\0') {
      if (*f == '\' && f[1] != '\0') {
        // \ \ string field: width 2 plus the spaces between the slashes
        const char* end = f + 1;
        while (*end != '\0' && *end != '\') ++end;
        if (*end == '\0') {
          io->write(f);  // a lone backslash prints itself
          break;
        }
        const int width = static_cast<int>(end - f) + 1;
        char text[96];
        text[0] = '\0';
        if (argAt < argCount) {
          const Value& v = args[argAt++];
          if (v.isStr) {
            std::snprintf(text, sizeof(text), "%s", v.str != nullptr ? v.str : "");
          } else {
            formatNumber(v.num, text, sizeof(text));
          }
        }
        char padded[112];
        const int t = static_cast<int>(std::strlen(text));
        const int w = width < static_cast<int>(sizeof(padded)) - 1 ? width : static_cast<int>(sizeof(padded)) - 1;
        for (int k = 0; k < w; ++k) padded[k] = k < t ? text[k] : ' ';
        padded[w] = '\0';
        io->write(padded);
        f = end + 1;
        continue;
      }
      if (*f == '!') {
        char one[2] = {' ', '\0'};
        if (argAt < argCount) {
          const Value& v = args[argAt++];
          if (v.isStr && v.str != nullptr && v.str[0] != '\0') one[0] = v.str[0];
        }
        io->write(one);
        ++f;
        continue;
      }
      int flen = 0;
      if (usingNumericField(f, &flen)) {
        char num[80];
        double d = 0.0;
        bool have = false;
        if (argAt < argCount) {
          const Value& v = args[argAt++];
          if (v.isStr) {
            d = std::strtod(v.str != nullptr ? v.str : "", nullptr);
          } else {
            d = v.num;
          }
          have = true;
        }
        usingRenderNumber(f, flen, have ? d : 0.0, num, sizeof(num));
        if (!have) {
          // fields outlast the arguments: keep the fill, blank the digits
          for (size_t k = 0; k < std::strlen(num); ++k) {
            if (num[k] >= '1' && num[k] <= '9') num[k] = ' ';
          }
        }
        io->write(num);
        f += flen;
        continue;
      }
      // a literal run up to the next spec character
      const char* lit = f;
      while (*f != '\0' && *f != '\' && *f != '!' && *f != '#' && *f != '$' && *f != '*') ++f;
      if (*f == '$' || *f == '*') {
        // only spec when digits follow; otherwise literal
        const char* q = f;
        while (*q == '$' || *q == '*' || *q == ',' || *q == '.' || *q == '#' || *q == '+' || *q == '-') ++q;
        bool digit = false;
        for (const char* r = f; r < q; ++r) {
          if (*r == '#' || *r == '*' || *r == '.') digit = true;
        }
        if (!digit) f = q;  // the whole run is literal
      }
      if (f > lit) {
        char buf[80];
        size_t n = static_cast<size_t>(f - lit);
        if (n >= sizeof(buf)) n = sizeof(buf) - 1;
        std::memcpy(buf, lit, n);
        buf[n] = '\0';
        io->write(buf);
      }
    }
    if (argAt >= argCount) break;
    io->newline();  // more arguments than fields: repeat the format
  }
}

// PRINT USING fmt[;|,]arg[;|,arg...]; a trailing separator suppresses the
// newline. The format must be a string; numeric and string arguments mix.
// Ends at the statement end (End, ':' or ELSE).
void Interpreter::doPrintUsing(const int lineNo, int pos) {
  Value fmt;
  if (!evalExpression(pos, fmt)) return;
  char fmtBuf[160];
  if (!fmt.isStr || fmt.str == nullptr) {
    clearValue(fmt);
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  std::snprintf(fmtBuf, sizeof(fmtBuf), "%s", fmt.str);
  clearValue(fmt);

  bool suppressNl = false;
  if (isPunct(pos, ';') || isPunct(pos, ',')) {
    ++pos;
  } else {
    // no arguments at all: the format itself is the output
    if (io_ != nullptr) io_->write(fmtBuf);
    if (io_ != nullptr) io_->newline();
    pcTok_ = pos;
    nextStatement();
    return;
  }

  Value args[24];
  int argCount = 0;
  for (;;) {
    const Token& t = toks_.p[pos];
    if (t.type == static_cast<uint8_t>(Tok::End)) break;
    if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(':')) break;
    if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::Else)) break;
    if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(';')) {
      suppressNl = true;
      ++pos;
      continue;
    }
    if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(',')) {
      suppressNl = true;
      ++pos;
      continue;
    }
    suppressNl = false;
    if (argCount < 24) {
      if (!evalExpression(pos, args[argCount])) {
        for (int k = 0; k < argCount; ++k) clearValue(args[k]);
        return;
      }
      ++argCount;
    } else {
      Value extra;
      if (!evalExpression(pos, extra)) {
        for (int k = 0; k < argCount; ++k) clearValue(args[k]);
        return;
      }
      clearValue(extra);
    }
  }
  if (io_ != nullptr) usingRender(fmtBuf, args, argCount, io_);
  for (int k = 0; k < argCount; ++k) clearValue(args[k]);
  if (!suppressNl && io_ != nullptr) io_->newline();
  pcTok_ = pos;
  nextStatement();
}

void Interpreter::doPrint(const int lineNo) {
  int pos = pcTok_ + 1;
  // PRINT USING fmt; args — dispatch to the formatted renderer
  {
    const Token& t = toks_.p[pos];
    if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::Using)) {
      doPrintUsing(lineNo, pos + 1);
      return;
    }
  }
  bool suppressNl = false;
  for (;;) {
    const Token& t = toks_.p[pos];
    if (t.type == static_cast<uint8_t>(Tok::End)) break;
    if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(':')) break;
    // ELSE ends the THEN clause of the IF this PRINT sits in
    if (t.type == static_cast<uint8_t>(Tok::Kw) && t.kw == static_cast<uint8_t>(Kw::Else)) break;
    if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(';')) {
      suppressNl = true;
      ++pos;
      continue;
    }
    if (t.type == static_cast<uint8_t>(Tok::Punct) && t.kw == static_cast<uint8_t>(',')) {
      suppressNl = true;
      ++pos;
      printZone();
      continue;
    }
    suppressNl = false;
    if (t.type == static_cast<uint8_t>(Tok::Kw) &&
        (t.kw == static_cast<uint8_t>(Kw::Tab) || t.kw == static_cast<uint8_t>(Kw::Spc))) {
      const bool isTab = t.kw == static_cast<uint8_t>(Kw::Tab);
      ++pos;
      if (!isPunct(pos, '(')) {
        errorAt(lineNo, "SYNTAX ERROR");
        return;
      }
      ++pos;
      Value v;
      if (!evalExpression(pos, v)) return;
      double d;
      const bool ok = toNumber(v, d);
      clearValue(v);
      if (!ok) {
        errorAt(lineNo, "TYPE MISMATCH");
        return;
      }
      if (!isPunct(pos, ')')) {
        errorAt(lineNo, "SYNTAX ERROR");
        return;
      }
      ++pos;
      int n = static_cast<int>(d + 0.5);
      if (n < 0) n = 0;
      if (io_ != nullptr) {
        if (isTab) {
          io_->tab(n - 1);  // TAB(n) puts the next character in column n
        } else {
          io_->spc(n);
        }
      }
      continue;
    }
    Value v;
    if (!evalExpression(pos, v)) return;
    if (io_ != nullptr) {
      if (v.isStr) {
        io_->write(v.str != nullptr ? v.str : "");
      } else {
        char buf[48];
        formatNumber(v.num, buf, sizeof(buf));
        io_->write(buf);
      }
    }
    clearValue(v);
  }
  if (!suppressNl && io_ != nullptr) io_->newline();
  pcTok_ = pos;
  nextStatement();
}

void Interpreter::doInput(const int lineNo) {
  int pos = pcTok_ + 1;
  char prompt[40];
  prompt[0] = '\0';
  bool needQuestion = true;
  if (toks_.p[pos].type == static_cast<uint8_t>(Tok::Str)) {
    const Token& t = toks_.p[pos];
    const int n = t.len < static_cast<int>(sizeof(prompt)) - 1 ? t.len : static_cast<int>(sizeof(prompt)) - 1;
    std::memcpy(prompt, pool_.p + t.off, static_cast<size_t>(n));
    prompt[n] = '\0';
    ++pos;
    if (isPunct(pos, ';')) {
      ++pos;
    } else if (isPunct(pos, ',')) {
      needQuestion = false;
      ++pos;
    } else {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
  }

  inputCount_ = 0;
  for (;;) {
    if (toks_.p[pos].type != static_cast<uint8_t>(Tok::Ident) || inputCount_ >= kMaxInputVars) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    nameAt(pos, inputVars_[inputCount_]);
    ++inputCount_;
    ++pos;
    if (isPunct(pos, ',')) {
      ++pos;
      continue;
    }
    break;
  }

  pcTok_ = pos;
  nextStatement();  // the answer resumes after the INPUT
  inputLine_ = lineNo;
  std::snprintf(inputPrompt_, sizeof(inputPrompt_), "? ");
  if (io_ != nullptr) {
    if (io_->col() > 0) io_->newline();
    io_->write(prompt);
    if (needQuestion) io_->write("? ");
  }
  status_ = Status::NeedInput;
}

void Interpreter::provideInput(const char* line) {
  if (status_ != Status::NeedInput || line == nullptr) return;
  if (io_ != nullptr) {
    io_->write(line);
    io_->newline();  // the echo, as MS BASIC shows what was typed
  }

  if (inputIsMat_) {
    // MAT INPUT: split on commas, reshape a one-dimensional array to the
    // value count (DEC's rule) and fill it; an error aborts into the handler.
    inputIsMat_ = false;
    Array* a = findArray(inputMatName_, false);
    if (a == nullptr || a->dims < 1 || a->dims > 2) {
      errorAt(inputLine_, "TYPE MISMATCH");
      return;
    }
    // pieces = comma separators + 1, counting only non-blank pieces
    int n = 0;
    {
      const char* q = line;
      bool inPiece = false;
      for (; *q != '\0'; ++q) {
        if (*q != ' ' && *q != ',') inPiece = true;
        if (*q == ',') {
          ++n;
          inPiece = false;
        }
      }
      if (inPiece) ++n;
    }
    if (n <= 0) {
      printLine("?REDO FROM START");
      if (io_ != nullptr) io_->write("? ");
      status_ = Status::NeedInput;
      inputIsMat_ = true;
      return;
    }
    if (a->dims == 1 && n != a->size[0] - 1 && n <= maxArrayElements()) {
      const int subs[1] = {n};
      a = shapeArray(inputMatName_, subs, 1, inputLine_);
      if (a == nullptr) return;
    }
    if (!arrayData(*a)) {
      errorAt(inputLine_, "OUT OF MEMORY");
      return;
    }
    const int total1 = a->size[0] - 1;
    const int total2 = a->dims > 1 ? a->size[1] - 1 : 1;
    if (n > total1 * total2) {
      printLine("?REDO FROM START");
      if (io_ != nullptr) io_->write("? ");
      status_ = Status::NeedInput;
      inputIsMat_ = true;
      return;
    }
    const char* start = line;
    int at = 0;
    for (const char* q = line;; ++q) {
      if (*q == ',' || *q == '\0') {
        int b = 0;
        int e = static_cast<int>(q - start);
        while (b < e && start[b] == ' ') ++b;
        while (e > b && start[e - 1] == ' ') --e;
        char num[48];
        const int len = e - b;
        if (len <= 0 || len >= static_cast<int>(sizeof(num))) {
          printLine("?REDO FROM START");
          if (io_ != nullptr) io_->write("? ");
          status_ = Status::NeedInput;
          inputIsMat_ = true;
          return;
        }
        std::memcpy(num, start + b, static_cast<size_t>(len));
        num[len] = '\0';
        char* stop = nullptr;
        const double d = std::strtod(num, &stop);
        if (stop == nullptr || *stop != '\0') {
          printLine("?REDO FROM START");
          if (io_ != nullptr) io_->write("? ");
          status_ = Status::NeedInput;
          inputIsMat_ = true;
          return;
        }
        // row-major fill of the 1-based elements
        const int r = at / total2 + 1;
        const int c = at % total2 + 1;
        const int idx = a->dims > 1 ? r * a->size[1] + c : r;
        if (idx < a->total) a->data[idx].num = d;
        ++at;
        if (*q == '\0') break;
        start = q + 1;
      }
    }
    status_ = Status::Running;
    return;
  }

  const char* piece[kMaxInputVars];
  int plen[kMaxInputVars];
  int np = 0;
  const char* start = line;
  for (const char* q = line;; ++q) {
    if (*q == ',' || *q == '\0') {
      if (np < kMaxInputVars) {
        piece[np] = start;
        plen[np] = static_cast<int>(q - start);
        ++np;
      }
      if (*q == '\0') break;
      start = q + 1;
    }
  }

  Value vals[kMaxInputVars];
  for (int i = 0; i < kMaxInputVars; ++i) vals[i] = Value{};
  bool bad = np < inputCount_;  // fewer values than variables: redo the lot
  for (int i = 0; !bad && i < inputCount_; ++i) {
    int b = 0;
    int e = plen[i];
    while (b < e && piece[i][b] == ' ') ++b;
    while (e > b && piece[i][e - 1] == ' ') --e;
    if (std::strchr(inputVars_[i], '$') != nullptr) {
      vals[i].isStr = true;
      vals[i].str = dupBytes(piece[i] + b, static_cast<size_t>(e - b));
      if (vals[i].str == nullptr) bad = true;
    } else {
      char num[48];
      const int n = e - b;
      if (n <= 0 || n >= static_cast<int>(sizeof(num))) {
        bad = true;
        break;
      }
      std::memcpy(num, piece[i] + b, static_cast<size_t>(n));
      num[n] = '\0';
      char* stop = nullptr;
      const double d = std::strtod(num, &stop);
      if (stop == nullptr || *stop != '\0') {
        bad = true;
        break;
      }
      vals[i].num = d;
    }
  }
  if (bad) {
    for (int i = 0; i < kMaxInputVars; ++i) clearValue(vals[i]);
    // MS's word for it, then the plain prompt for the retry.
    printLine("?REDO FROM START");
    if (io_ != nullptr) io_->write("? ");
    return;
  }
  for (int i = 0; i < inputCount_; ++i) {
    if (!ensureVar(inputVars_[i])) {
      for (int j = 0; j < kMaxInputVars; ++j) clearValue(vals[j]);
      errorAt(inputLine_, "OUT OF MEMORY");
      return;
    }
    Var* var = findVar(inputVars_[i], true);
    if (var == nullptr || !valueAssign(var->val, vals[i])) {
      for (int j = 0; j < kMaxInputVars; ++j) clearValue(vals[j]);
      errorAt(inputLine_, "OUT OF MEMORY");
      return;
    }
  }
  for (int i = 0; i < kMaxInputVars; ++i) clearValue(vals[i]);
  inputCount_ = 0;
  status_ = Status::Running;
}

// implied LET: an identifier at the head of a statement
void Interpreter::execAssign(const int lineNo) {
  // One target, or DEC's list of them (R,M=0 sets both), which MS rejects.
  constexpr int kMaxTargets = 8;
  struct Target {
    char name[kMaxName + 1];
    int subs[kMaxDims];
    int count;
    bool isArray;
  };
  Target targets[kMaxTargets];
  int n = 0;
  int pos = pcTok_;
  for (;;) {
    Target& t = targets[n];
    if (!nameAt(pos, t.name)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    ++pos;
    t.count = 0;
    t.isArray = isPunct(pos, '(');
    if (t.isArray && !parseSubscripts(pos, t.subs, t.count)) return;
    ++n;
    if (isPunct(pos, ',') && n < kMaxTargets) {
      ++pos;
      continue;
    }
    break;
  }
  if (!isPunct(pos, '=')) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  ++pos;
  Value v;
  if (!evalExpression(pos, v)) return;
  for (int i = 0; i < n; ++i) {
    const Target& t = targets[i];
    if (!typeOk(t.name, v)) {
      clearValue(v);
      errorAt(lineNo, "TYPE MISMATCH");
      return;
    }
    bool stored = false;
    if (t.isArray) {
      stored = storeArrayElement(t.name, t.subs, t.count, v);
    } else {
      if (!ensureVar(t.name)) {
        clearValue(v);
        errorAt(lineNo, "OUT OF MEMORY");
        return;
      }
      Var* var = findVar(t.name, true);
      stored = var != nullptr && valueAssign(var->val, v);
    }
    if (!stored) {
      clearValue(v);
      if (status_ == Status::Running) errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
  }
  clearValue(v);
  pcTok_ = pos;
  nextStatement();
}

// An array in the shape `subs` gives (DIM's numbers), created or reshaped.
// CHANGE and MAT use it: DEC let both name an array's size on the spot.
Interpreter::Array* Interpreter::shapeArray(const char* name, const int* subs, const int count, const int lineNo) {
  Array* a = findArray(name, false);
  if (a != nullptr) {
    bool same = a->dims == count;
    for (int d = 0; same && d < count; ++d) same = a->size[d] == subs[d] + 1;
    if (same && arrayData(*a)) return a;
    for (int i = 0; a->data != nullptr && i < a->total; ++i) clearValue(a->data[i]);
    freeBytes(a->data);
    a->data = nullptr;
  } else {
    a = findArray(name, true);
    if (a == nullptr) {
      errorAt(lineNo, "OUT OF MEMORY");
      return nullptr;
    }
  }
  a->dims = static_cast<uint8_t>(count);
  a->total = 1;
  for (int d = 0; d < count; ++d) {
    if (subs[d] < 0 || subs[d] > 32767) {
      errorAt(lineNo, "ILLEGAL QUANTITY");
      return nullptr;
    }
    a->size[d] = subs[d] + 1;
    a->total *= a->size[d];
  }
  if (a->total > maxArrayElements() || !arrayData(*a)) {
    errorAt(lineNo, "OUT OF MEMORY");
    return nullptr;
  }
  return a;
}

// CHANGE A$ TO A: A(0) gets the length and A(1).. the character codes.
// CHANGE A TO A$: the reverse, A(0) characters long. DEC BASIC-PLUS.
void Interpreter::doChange(const int lineNo) {
  int pos = pcTok_ + 1;
  char from[kMaxName + 1];
  char to[kMaxName + 1];
  if (!nameAt(pos, from) || !kwIs(pos + 1, Kw::To) || !nameAt(pos + 2, to)) {
    errorAt(lineNo, "SYNTAX ERROR");
    return;
  }
  pos += 3;
  const auto isStrName = [](const char* s) { return s[0] != '\0' && s[std::strlen(s) - 1] == '$'; };
  if (isStrName(from) && !isStrName(to)) {
    const Var* var = findVar(from, false);
    const char* s = (var != nullptr && var->val.str != nullptr) ? var->val.str : "";
    const int len = static_cast<int>(std::strlen(s));
    Array* a = findArray(to, false);
    if (a == nullptr || a->dims != 1 || a->size[0] < len + 1) {
      const int size = len > 10 ? len : 10;
      a = shapeArray(to, &size, 1, lineNo);
      if (a == nullptr) return;
    } else if (!arrayData(*a)) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    a->data[0].num = len;
    for (int i = 0; i < len; ++i) a->data[i + 1].num = static_cast<uint8_t>(s[i]);
  } else if (!isStrName(from) && isStrName(to)) {
    Array* a = findArray(from, false);
    int len = 0;
    char buf[256];
    if (a != nullptr && a->dims == 1 && arrayData(*a)) {
      len = static_cast<int>(a->data[0].num);
      if (len > a->size[0] - 1) len = a->size[0] - 1;
      if (len > static_cast<int>(sizeof(buf)) - 1) len = static_cast<int>(sizeof(buf)) - 1;
      if (len < 0) len = 0;
      for (int i = 0; i < len; ++i) buf[i] = static_cast<char>(static_cast<int>(a->data[i + 1].num));
    }
    buf[len] = '\0';
    Value v;
    v.isStr = true;
    v.str = dupBytes(buf, static_cast<size_t>(len));
    if (v.str == nullptr || !ensureVar(to)) {
      clearValue(v);
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
    Var* var = findVar(to, true);
    const bool ok = var != nullptr && valueAssign(var->val, v);
    clearValue(v);
    if (!ok) {
      errorAt(lineNo, "OUT OF MEMORY");
      return;
    }
  } else {
    errorAt(lineNo, "TYPE MISMATCH");
    return;
  }
  pcTok_ = pos;
  nextStatement();
}

// The DEC matrix statements the 1973 games use: MAT READ A, B(3,4) fills each
// array from DATA row by row, and MAT A=ZER or MAT A=CON, with an optional new
// shape, sets every element to 0 or 1. Like DEC, rows and columns start at 1;
// element 0 is left alone. MAT PRINT A;B, MAT INPUT A, MAT A=TRN(B) and
// MAT A=IDN cover the rest of the games' matrix use.
void Interpreter::doMat(const int lineNo) {
  int pos = pcTok_ + 1;
  const bool read = kwIs(pos, Kw::Read);
  if (read) ++pos;

  // MAT PRINT A[;|,B...]: ';' separates elements with a space, ',' with the
  // 14-column print zones; every row ends in a newline.
  if (kwIs(pos, Kw::Print)) {
    ++pos;
    bool semi = true;
    for (;;) {
      char name[kMaxName + 1];
      if (!nameAt(pos, name)) {
        errorAt(lineNo, "SYNTAX ERROR");
        return;
      }
      ++pos;
      if (isPunct(pos, ';')) {
        semi = true;
        ++pos;
      } else if (isPunct(pos, ',')) {
        semi = false;
        ++pos;
      }
      Array* a = findArray(name, false);
      if (a == nullptr || a->dims < 1 || a->dims > 2 || !arrayData(*a)) {
        errorAt(lineNo, "TYPE MISMATCH");
        return;
      }
      const int rows = a->size[0] - 1;
      const int cols = a->dims > 1 ? a->size[1] - 1 : 1;
      for (int r = 1; r <= rows; ++r) {
        for (int c = 1; c <= cols; ++c) {
          const int at = a->dims > 1 ? r * a->size[1] + c : r;
          if (at >= a->total) continue;
          const Value& v = a->data[at];
          if (io_ == nullptr) continue;
          if (v.isStr) {
            io_->write(v.str != nullptr ? v.str : "");
          } else {
            char buf[48];
            formatNumber(v.num, buf, sizeof(buf));
            io_->write(buf);
          }
          if (c < cols) {
            if (semi) {
              io_->write(" ");
            } else {
              printZone();
            }
          }
        }
        io_->newline();
      }
      if (isPunct(pos, ',') || isPunct(pos, ';')) {
        ++pos;
        continue;
      }
      break;
    }
    pcTok_ = pos;
    nextStatement();
    return;
  }

  // MAT INPUT A: the terminal's answer fills the array; DEC reshapes a
  // one-dimensional array to the value count, which provideInput does.
  if (kwIs(pos, Kw::Input)) {
    ++pos;
    char name[kMaxName + 1];
    if (!nameAt(pos, name)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    ++pos;
    std::snprintf(inputMatName_, sizeof(inputMatName_), "%s", name);
    inputIsMat_ = true;
    pcTok_ = pos;
    nextStatement();
    inputLine_ = lineNo;
    if (io_ != nullptr) {
      if (io_->col() > 0) io_->newline();
      io_->write("? ");
    }
    status_ = Status::NeedInput;
    return;
  }

  for (;;) {
    char name[kMaxName + 1];
    if (!nameAt(pos, name)) {
      errorAt(lineNo, "SYNTAX ERROR");
      return;
    }
    ++pos;
    int subs[kMaxDims];
    int count = 0;
    if (isPunct(pos, '(') && !parseSubscripts(pos, subs, count)) return;
    double fill = 0;
    if (!read) {
      char what[kMaxName + 1];
      if (!isPunct(pos, '=') || !nameAt(pos + 1, what)) {
        errorAt(lineNo, "SYNTAX ERROR");
        return;
      }
      if (std::strcmp(what, "IDN") == 0) {
        // MAT A=IDN: the identity, ones down the diagonal
        pos += 2;
        int isubs[kMaxDims];
        int icount = 0;
        if (isPunct(pos, '(') && !parseSubscripts(pos, isubs, icount)) return;
        Array* a = nullptr;
        if (icount > 0) {
          a = shapeArray(name, isubs, icount, lineNo);
        } else {
          a = findArray(name, true);
          if (a != nullptr && !implicitShape(*a, 1)) a = nullptr;
          if (a != nullptr && !arrayData(*a)) a = nullptr;
          if (a == nullptr) errorAt(lineNo, "OUT OF MEMORY");
        }
        if (a == nullptr) return;
        for (int i = 0; i < a->total; ++i) a->data[i].num = 0;
        const int rows = a->size[0] - 1;
        const int cols = a->dims > 1 ? a->size[1] - 1 : rows;
        for (int r = 1; r <= rows && r <= cols; ++r) {
          const int at = a->dims > 1 ? r * a->size[1] + r : r;
          if (at < a->total) a->data[at].num = 1;
        }
        if (isPunct(pos, ',')) {
          ++pos;
          continue;
        }
        break;
      }
      if (std::strcmp(what, "TRN") == 0) {
        // MAT A=TRN(B): the transpose; an unshaped target takes B's shape
        pos += 2;
        if (!isPunct(pos, '(')) {
          errorAt(lineNo, "SYNTAX ERROR");
          return;
        }
        ++pos;
        char src[kMaxName + 1];
        if (!nameAt(pos, src)) {
          errorAt(lineNo, "SYNTAX ERROR");
          return;
        }
        ++pos;
        if (!isPunct(pos, ')')) {
          errorAt(lineNo, "SYNTAX ERROR");
          return;
        }
        ++pos;
        Array* b = findArray(src, false);
        if (b == nullptr || b->dims != 2 || !arrayData(*b)) {
          errorAt(lineNo, "TYPE MISMATCH");
          return;
        }
        const int sr = b->size[0] - 1;
        const int sc = b->size[1] - 1;
        Array* a = findArray(name, false);
        if (a == nullptr || a->dims != 2) {
          const int tsubs[kMaxDims] = {sc, sr, 0, 0};
          a = shapeArray(name, tsubs, 2, lineNo);
          if (a == nullptr) return;
        }
        if (!arrayData(*a)) {
          errorAt(lineNo, "OUT OF MEMORY");
          return;
        }
        Value* srcData = b->data;
        Value* tmp = nullptr;
        if (a == b) {
          tmp = static_cast<Value*>(allocBytes(sizeof(Value) * static_cast<size_t>(b->total)));
          if (tmp == nullptr) {
            errorAt(lineNo, "OUT OF MEMORY");
            return;
          }
          std::memcpy(tmp, b->data, sizeof(Value) * static_cast<size_t>(b->total));
          srcData = tmp;
        }
        for (int r = 1; r <= sc; ++r) {
          for (int c = 1; c <= sr; ++c) {
            const int at = r * a->size[1] + c;
            const int from = c * b->size[1] + r;
            if (at < a->total && from < b->total) a->data[at].num = srcData[from].num;
          }
        }
        if (tmp != nullptr) freeBytes(tmp);
        if (isPunct(pos, ',')) {
          ++pos;
          continue;
        }
        break;
      }
      if (std::strcmp(what, "ZER") != 0 && std::strcmp(what, "CON") != 0) {
        errorAt(lineNo, "SYNTAX ERROR");
        return;
      }
      fill = what[0] == 'C' ? 1 : 0;
      pos += 2;
      if (isPunct(pos, '(') && !parseSubscripts(pos, subs, count)) return;
    }
    Array* a = nullptr;
    if (count > 0) {
      a = shapeArray(name, subs, count, lineNo);
    } else {
      a = findArray(name, true);
      if (a != nullptr && !implicitShape(*a, 1)) a = nullptr;
      if (a != nullptr && !arrayData(*a)) a = nullptr;
      if (a == nullptr) errorAt(lineNo, "OUT OF MEMORY");
    }
    if (a == nullptr) return;
    const int rows = a->size[0];
    const int cols = a->dims > 1 ? a->size[1] : 1;
    for (int r = 1; r < rows; ++r) {
      for (int c = (a->dims > 1 ? 1 : 0); c < cols; ++c) {
        const int at = a->dims > 1 ? r * cols + c : r;
        if (at >= a->total) continue;
        if (read) {
          if (dataPtr_ >= data_.n) {
            errorAt(lineNo, "OUT OF DATA");
            return;
          }
          const Value& dv = data_.p[dataPtr_];
          if (!typeOk(name, dv)) {
            errorAt(lineNo, "SYNTAX ERROR");
            return;
          }
          if (!valueAssign(a->data[at], dv)) {
            errorAt(lineNo, "OUT OF MEMORY");
            return;
          }
          ++dataPtr_;
        } else {
          a->data[at].num = fill;
        }
      }
    }
    if (isPunct(pos, ',')) {
      ++pos;
      continue;
    }
    break;
  }
  pcTok_ = pos;
  nextStatement();
}

}  // namespace basic
