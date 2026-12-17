#include "Apple2Keyboard.h"

#include "Apple2Machine.h"

namespace apple2 {
namespace layout {

namespace {
constexpr int kCellWidths[7] = {1, 2, 2, 2, 2, 2, 1};
constexpr int kCellOffsets[7] = {0, 1, 3, 5, 7, 9, 11};
}  // namespace

int dotX(const int dot) {
  if (dot <= 0) return 0;
  if (dot >= 280) return kPanelWidth;
  return (dot / 7) * 12 + kCellOffsets[dot % 7];
}

int dotWidth(const int dot) { return (dot < 0 || dot >= 280) ? 0 : kCellWidths[dot % 7]; }

}  // namespace layout

namespace kbd {

namespace {

struct Spec {
  const char* label;
  uint8_t code;
  int16_t weight;  // relative width within the row
};

constexpr int kRowKeys = 10;

// Four rows of ten, then the bottom row.
constexpr Spec kLetters[4][kRowKeys] = {
    {{"1", '1', 1},
     {"2", '2', 1},
     {"3", '3', 1},
     {"4", '4', 1},
     {"5", '5', 1},
     {"6", '6', 1},
     {"7", '7', 1},
     {"8", '8', 1},
     {"9", '9', 1},
     {"0", '0', 1}},
    {{"Q", 'Q', 1},
     {"W", 'W', 1},
     {"E", 'E', 1},
     {"R", 'R', 1},
     {"T", 'T', 1},
     {"Y", 'Y', 1},
     {"U", 'U', 1},
     {"I", 'I', 1},
     {"O", 'O', 1},
     {"P", 'P', 1}},
    {{"A", 'A', 1},
     {"S", 'S', 1},
     {"D", 'D', 1},
     {"F", 'F', 1},
     {"G", 'G', 1},
     {"H", 'H', 1},
     {"J", 'J', 1},
     {"K", 'K', 1},
     {"L", 'L', 1},
     {":", ':', 1}},
    {{"Z", 'Z', 1},
     {"X", 'X', 1},
     {"C", 'C', 1},
     {"V", 'V', 1},
     {"B", 'B', 1},
     {"N", 'N', 1},
     {"M", 'M', 1},
     {",", ',', 1},
     {".", '.', 1},
     {"/", '/', 1}},
};

constexpr Spec kSymbols[4][kRowKeys] = {
    {{"!", '!', 1},
     {"\"", '"', 1},
     {"#", '#', 1},
     {"$", '$', 1},
     {"%", '%', 1},
     {"&", '&', 1},
     {"'", '\'', 1},
     {"(", '(', 1},
     {")", ')', 1},
     {"*", '*', 1}},
    {{"+", '+', 1},
     {"-", '-', 1},
     {"=", '=', 1},
     {"<", '<', 1},
     {">", '>', 1},
     {"?", '?', 1},
     {"@", '@', 1},
     {";", ';', 1},
     {"^", '^', 1},
     {"_", '_', 1}},
    {{"[", '[', 1},
     {"]", ']', 1},
     {"\\", '\\', 1},
     {"UP", Machine::kKeyUp, 1},
     {"DOWN", Machine::kKeyDown, 1},
     {"", kNone, 1},
     {"", kNone, 1},
     {"", kNone, 1},
     {"", kNone, 1},
     {"", kNone, 1}},
    {{"1", '1', 1},
     {"2", '2', 1},
     {"3", '3', 1},
     {"4", '4', 1},
     {"5", '5', 1},
     {"6", '6', 1},
     {"7", '7', 1},
     {"8", '8', 1},
     {"9", '9', 1},
     {"0", '0', 1}},
};

constexpr int kBottomKeys = 8;
// ESC CTRL SYM SPACE DEL <- -> RETURN, in pixels; they sum to the panel width.
// DEL sends what <- sends: the Apple II+ has no backspace key, its left arrow
// is the one, but nobody looks for it there, so it gets a key of its own.
constexpr int16_t kBottomWidths[kBottomKeys] = {54, 54, 54, 96, 60, 44, 44, 74};

}  // namespace

int build(const bool symbols, Key* out, const int max) {
  using namespace layout;
  const int rowPitch = (kPanelHeight - kKeyboardTop) / kKeyRows;
  const int keyH = rowPitch - kKeyGap;
  int n = 0;
  const auto add = [&](const int x, const int y, const int w, const char* label, const uint8_t code) {
    if (n >= max) return;
    out[n].x = static_cast<int16_t>(x + kKeyGap / 2);
    out[n].y = static_cast<int16_t>(y);
    out[n].w = static_cast<int16_t>(w - kKeyGap);
    out[n].h = static_cast<int16_t>(keyH);
    out[n].label = label;
    out[n].code = code;
    ++n;
  };
  const Spec(*rows)[kRowKeys] = symbols ? kSymbols : kLetters;
  for (int r = 0; r < 4; ++r) {
    const int y = kKeyboardTop + r * rowPitch;
    const int w = kPanelWidth / kRowKeys;
    for (int k = 0; k < kRowKeys; ++k) add(k * w, y, w, rows[r][k].label, rows[r][k].code);
  }
  const int y = kKeyboardTop + 4 * rowPitch;
  static const char* const kBottomLabels[kBottomKeys] = {"ESC", "CTRL", "SYM", "SPACE", "DEL", "<-", "->", "RETURN"};
  const uint8_t bottomCodes[kBottomKeys] = {
      Machine::kKeyEscape, kCtrl, kSym, ' ', Machine::kKeyLeft, Machine::kKeyLeft, Machine::kKeyRight,
      Machine::kKeyReturn};
  int x = 0;
  for (int k = 0; k < kBottomKeys; ++k) {
    // SYM reads ABC while the symbols are up: it is the way back.
    const char* label = (k == 2 && symbols) ? "ABC" : kBottomLabels[k];
    add(x, y, kBottomWidths[k], label, bottomCodes[k]);
    x += kBottomWidths[k];
  }
  return n;
}

const Key* hit(const Key* keys, const int count, const int x, const int y) {
  for (int i = 0; i < count; ++i) {
    const Key& k = keys[i];
    if (k.code == kNone) continue;
    // The gap between keys belongs to the nearer key, so a tap is never lost
    // on a seam: each key is hit-tested with half the gap added round it.
    const int pad = layout::kKeyGap / 2;
    if (x >= k.x - pad && x < k.x + k.w + pad && y >= k.y - pad && y < k.y + k.h + pad) return &k;
  }
  return nullptr;
}

uint8_t press(const uint8_t code, bool& ctrl) {
  if (code == kCtrl) {
    ctrl = !ctrl;
    return 0;
  }
  if (code == kSym || code == kNone) return 0;
  if (ctrl) {
    ctrl = false;
    // @, A-Z and [ \ ] ^ _ have control codes; anything else goes out plain.
    if (code >= '@' && code <= '_') return static_cast<uint8_t>(code & 0x1F);
  }
  return code;
}

}  // namespace kbd
}  // namespace apple2
