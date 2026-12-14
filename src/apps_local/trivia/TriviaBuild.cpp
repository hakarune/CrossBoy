#include "TriviaBuild.h"

#include "TriviaCore.h"

namespace trivia {
namespace {

void putU16(std::string& out, const uint32_t v) {
  out.push_back(static_cast<char>(v & 0xFF));
  out.push_back(static_cast<char>((v >> 8) & 0xFF));
}

void putU32(std::string& out, const uint32_t v) {
  putU16(out, v & 0xFFFF);
  putU16(out, (v >> 16) & 0xFFFF);
}

int hexValue(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// One record, or "" when it cannot be read back whole.
std::string record(const NewQuestion& q) {
  if (q.wrong.size() > static_cast<size_t>(kMaxDistractors)) return {};
  std::vector<const std::string*> fields;
  fields.push_back(&q.clue);
  fields.push_back(&q.answer);
  for (const std::string& w : q.wrong) fields.push_back(&w);
  std::string out;
  uint8_t level = q.level < 1 ? 1 : (q.level > kDifficulties ? kDifficulties : q.level);
  out.push_back(static_cast<char>(level));
  putU16(out, 0);  // no air year
  out.push_back(static_cast<char>(0));
  out.push_back(static_cast<char>(q.wrong.size()));
  uint32_t decoded = 0;
  for (const std::string* f : fields) {
    if (f->size() > 0xFFFF) return {};
    putU16(out, static_cast<uint32_t>(f->size()));
    out += *f;
    decoded += static_cast<uint32_t>(f->size()) + 1u;  // the reader adds a NUL to each
  }
  if (out.size() > kMaxRecordBytes || decoded > kMaxRecordBytes) return {};
  return out;
}

}  // namespace

std::string percentDecode(const std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      const int hi = hexValue(text[i + 1]);
      const int lo = hexValue(text[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>(hi * 16 + lo));
        i += 2;
        continue;
      }
    }
    out.push_back(text[i]);
  }
  return out;
}

uint8_t openTdbLevel(const std::string_view difficulty) {
  if (difficulty == "easy") return 2;
  if (difficulty == "hard") return 4;
  return 3;
}

std::string buildPackBytes(const std::vector<NewQuestion>& questions, int* skipped) {
  std::vector<std::string> records;
  records.reserve(questions.size());
  int dropped = 0;
  for (const NewQuestion& q : questions) {
    std::string r = record(q);
    if (r.empty()) {
      ++dropped;
      continue;
    }
    records.push_back(std::move(r));
  }
  if (skipped != nullptr) *skipped = dropped;
  if (records.empty()) return {};

  std::string out;
  for (const uint8_t b : kMagic) out.push_back(static_cast<char>(b));
  putU16(out, kFormatVersion);
  out.push_back(0);  // flags
  out.push_back(0);  // reserved
  putU32(out, static_cast<uint32_t>(records.size()));
  uint32_t offset = 0;
  for (const std::string& r : records) {
    putU32(out, offset);
    offset += static_cast<uint32_t>(r.size());
  }
  putU32(out, offset);  // the sentinel: the blob's whole length
  for (const std::string& r : records) out += r;
  return out;
}

}  // namespace trivia
