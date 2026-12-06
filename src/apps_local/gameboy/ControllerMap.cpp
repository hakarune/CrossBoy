#include "ControllerMap.h"

namespace gameboy {
namespace {

// Case-insensitive substring, ASCII. A controller's advertised name is ASCII in
// practice, and a locale-aware fold would pull a dependency into a freestanding
// file for no gain.
//
// The `*needle` check is a guard no test can reach, which mutation confirms:
// removing it survives the suite. Every needle is a literal in kTables below
// and none is empty, and this function is file-local so nothing else can pass
// one. It stays because without it an empty needle matches EVERY name -- so an
// empty `match` added to that table would silently give every pad on earth
// that table's mapping, which is the sort of failure that looks like the
// defaults simply being wrong.
bool containsFold(const char* haystack, const char* needle) {
  if (haystack == nullptr || needle == nullptr || *needle == '\0') return false;
  const auto lower = [](const char c) -> char { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
  for (const char* h = haystack; *h != '\0'; ++h) {
    const char* a = h;
    const char* b = needle;
    while (*a != '\0' && *b != '\0' && lower(*a) == lower(*b)) {
      ++a;
      ++b;
    }
    if (*b == '\0') return true;
  }
  return false;
}

// Longest match first would matter if one name contained another; these two do
// not, so the order is only the order they are tried.
const NamedDefaults kTables[] = {
    {"stadia", "Stadia", stadiaMap()},
    {"xbox", "Xbox", xboxMap()},
};

bool bitUsed(const ControllerMap& map, const uint8_t bit) {
  for (size_t i = 0; i < kGbInputs; ++i) {
    if (map.button[i] == bit) return true;
  }
  return false;
}

// The order the learner asks in. A and B first because they are the two a
// player needs, then the menu pair. Directions last, and only when asked for,
// because most pads never reach them.
constexpr GbInput kAskOrder[] = {GbInput::A,  GbInput::B,    GbInput::Start, GbInput::Select,
                                 GbInput::Up, GbInput::Down, GbInput::Left,  GbInput::Right};
constexpr size_t kAskWithoutDirections = 4;

size_t askIndex(const GbInput b) {
  for (size_t i = 0; i < sizeof(kAskOrder) / sizeof(kAskOrder[0]); ++i) {
    if (kAskOrder[i] == b) return i;
  }
  return 0;
}

}  // namespace

ControllerMap defaultMapFor(const char* name, const char** label) {
  for (const auto& table : kTables) {
    if (containsFold(name, table.match)) {
      if (label != nullptr) *label = table.label;
      return table.map;
    }
  }
  if (label != nullptr) *label = "generic";
  return genericMap();
}

void MapLearner::start(const bool withDirections) {
  map_ = ControllerMap{};
  withDirections_ = withDirections;
  asking_ = kAskOrder[0];
  lastButtons_ = 0;
  haveBaseline_ = false;
  running_ = true;
  finished_ = false;
}

void MapLearner::advance() {
  const size_t limit = withDirections_ ? sizeof(kAskOrder) / sizeof(kAskOrder[0]) : kAskWithoutDirections;
  const size_t next = askIndex(asking_) + 1;
  if (next >= limit) {
    running_ = false;
    finished_ = true;
    return;
  }
  asking_ = kAskOrder[next];
  // The baseline is NOT taken again here, and that is deliberate.
  //
  // It looks like it should be: "the next question starts from whatever is held
  // now, so the button just pressed cannot answer it too." But `lastButtons_`
  // already records that button as held, so its rising edge is already spent --
  // the edge rule alone covers the held-button case, and re-baselining adds no
  // safety at all.
  //
  // What it does add is a swallowed press. A player who releases A and presses
  // B between two reports sends ONE report with B down and A up; a fresh
  // baseline eats it, and they have to press B twice for no reason they can
  // see. Found by mutation: removing this line changed behaviour that no test
  // covered, which is the same as saying nothing had decided what should
  // happen. A new rising edge is a new intentional press, whichever report it
  // arrives in.
}

bool MapLearner::offer(const uint16_t buttons) {
  if (!running_) return false;
  // The first report after start() is a baseline: a player who opened the
  // learner by tapping the pad's A is still holding it when it arrives, and
  // that press must not answer the question it opened.
  //
  // This early return is PROVABLY EQUIVALENT to falling through -- `rising`
  // would be `buttons & ~buttons`, which is zero -- so no test can tell the
  // two apart, and mutation confirms it. Kept because it says what the branch
  // is FOR, and because a later change to how `rising` is computed would make
  // the fall-through wrong in a way nothing would catch.
  if (!haveBaseline_) {
    lastButtons_ = buttons;
    haveBaseline_ = true;
    return false;
  }
  const uint16_t rising = static_cast<uint16_t>(buttons & ~lastButtons_);
  lastButtons_ = buttons;
  if (rising == 0) return false;
  for (uint8_t bit = 0; bit < freeink::kMaxGamepadButtons; ++bit) {
    if ((rising & (1u << bit)) == 0) continue;
    if (bitUsed(map_, bit)) continue;
    map_.set(asking_, bit);
    advance();
    return true;
  }
  // Every rising bit is already spoken for: the player pressed a button they
  // have used. Nothing is assigned and the question stands, which is the only
  // answer that does not quietly steal an input they already mapped.
  return false;
}

void MapLearner::skip() {
  if (!running_) return;
  advance();
}

void MapLearner::cancel() {
  running_ = false;
  finished_ = false;
}

GbPad fromGamepad(const ControllerMap& map, const freeink::GamepadState& state, const int16_t deadzone) {
  GbPad out{};
  const freeink::DirectionPad dirs = freeink::directionsFrom(state, deadzone);
  out.up = dirs.up;
  out.down = dirs.down;
  out.left = dirs.left;
  out.right = dirs.right;

  const auto held = [&](const GbInput b) {
    const uint8_t bit = map.at(b);
    return bit != kUnmapped && bit < freeink::kMaxGamepadButtons && (state.buttons & (1u << bit)) != 0;
  };
  // Mapped direction buttons are ORed with the hat and stick rather than
  // replacing them: a pad may report both, and a player holding either means
  // the same thing.
  out.up = out.up || held(GbInput::Up);
  out.down = out.down || held(GbInput::Down);
  out.left = out.left || held(GbInput::Left);
  out.right = out.right || held(GbInput::Right);
  out.a = held(GbInput::A);
  out.b = held(GbInput::B);
  out.start = held(GbInput::Start);
  out.select = held(GbInput::Select);
  return out;
}

GbPad merge(const GbPad& a, const GbPad& b) {
  GbPad out{};
  out.up = a.up || b.up;
  out.down = a.down || b.down;
  out.left = a.left || b.left;
  out.right = a.right || b.right;
  out.a = a.a || b.a;
  out.b = a.b || b.b;
  out.start = a.start || b.start;
  out.select = a.select || b.select;
  return out;
}

}  // namespace gameboy
