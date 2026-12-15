// Reading Quest's CrossRetro-side checks: the two card formats the firmware reads
// (QuestCardFormat.cpp) and the adapter that turns CrossRetro's reading sessions
// into the totals the Quest scores against (QuestReadingCore.cpp).
//
// The packs here are built byte by byte in the layout tools_local/quest/
// pack_sd.py writes; test_pack.py holds the tool to that same layout, so the
// two halves cannot drift apart without one of them failing.

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "QuestCardFormat.h"
#include "QuestReadingCore.h"

namespace {

void put16(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(uint8_t(v));
  b.push_back(uint8_t(v >> 8));
}
void put32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}

// A complete crossretro-art.bin: kCoverCount covers, then the keepsakes and
// actions, every picture filled with its own index so a mix-up shows.
std::vector<uint8_t> artPack() {
  struct E {
    uint16_t w, h;
    uint8_t bpp;
  };
  std::vector<E> entries;
  for (unsigned i = 0; i < questcard::kCoverCount; ++i) entries.push_back({176, 112, 2});
  for (unsigned i = 0; i < questcard::kKeepsakeCount; ++i) entries.push_back({96, 96, 1});
  for (unsigned i = 0; i < questcard::kActionCount; ++i) entries.push_back({64, 64, 1});
  std::vector<uint8_t> out(reinterpret_cast<const uint8_t*>("CBQART01"),
                           reinterpret_cast<const uint8_t*>("CBQART01") + 8);
  put32(out, uint32_t(entries.size()));
  uint32_t offset = uint32_t(12 + 16 * entries.size());
  std::vector<uint8_t> blob;
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& e = entries[i];
    const uint32_t bytes = e.bpp == 1 ? uint32_t((e.w + 7) / 8 * e.h) : uint32_t(e.w * e.h / 4);
    put16(out, e.w);
    put16(out, e.h);
    put16(out, uint16_t(int16_t(-3)));
    out.push_back(e.bpp);
    out.push_back(0);
    put32(out, offset + uint32_t(blob.size()));
    put32(out, bytes);
    blob.insert(blob.end(), bytes, uint8_t(i));
  }
  out.insert(out.end(), blob.begin(), blob.end());
  return out;
}

void testArt() {
  auto pack = artPack();
  static questcard::Entry entries[questcard::kEntries];
  assert(questcard::parseArt(pack.data(), pack.size(), entries));
  assert(entries[0].w == 176 && entries[0].h == 112 && entries[0].bpp == 2 && entries[0].bits[0] == 0);
  const auto& keep = entries[questcard::kKeepsakes + 5];
  assert(keep.w == 96 && keep.bpp == 1 && keep.opticalY == -3 && keep.bits[0] == questcard::kKeepsakes + 5);
  const auto& last = entries[questcard::kEntries - 1];
  assert(last.bits + (last.w + 7) / 8 * last.h == pack.data() + pack.size());
  // Every keepsake a request can reward exists.
  for (const uint8_t k : questcard::kRequestKeepsake) assert(k < questcard::kKeepsakeCount);

  questcard::Entry untouched[questcard::kEntries];
  // Truncated by one byte: the last picture would run past the end.
  assert(!questcard::parseArt(pack.data(), pack.size() - 1, untouched));
  assert(untouched[0].bits == nullptr);
  // Wrong magic.
  auto bad = pack;
  bad[7] = '2';
  assert(!questcard::parseArt(bad.data(), bad.size(), untouched));
  // A pack built for a different set of pictures.
  bad = pack;
  bad[8] ^= 1;
  assert(!questcard::parseArt(bad.data(), bad.size(), untouched));
  // A depth the drawing code does not know.
  bad = pack;
  bad[12 + 6] = 4;
  assert(!questcard::parseArt(bad.data(), bad.size(), untouched));
  // A byte count that disagrees with the size it claims.
  bad = pack;
  bad[12 + 12] ^= 1;
  assert(!questcard::parseArt(bad.data(), bad.size(), untouched));
  assert(!questcard::parseArt(nullptr, 0, untouched));

  // The streaming loader reads only the fixed table and validates offsets
  // against the card file size.
  std::vector<uint8_t> table(pack.begin(), pack.begin() + questcard::kArtTableBytes);
  static questcard::Entry indexed[questcard::kEntries];
  assert(questcard::parseArtIndex(table.data(), table.size(), pack.size(), indexed));
  assert(indexed[0].w == 176 && indexed[0].h == 112 && indexed[0].bpp == 2 && indexed[0].bits == nullptr);
  assert(indexed[0].bytes == 176 * 112 / 4 && indexed[0].offset > 12);
  assert(indexed[questcard::kEntries - 1].offset + indexed[questcard::kEntries - 1].bytes == pack.size());
  assert(!questcard::parseArtIndex(table.data(), table.size() - 1, pack.size(), indexed));
  assert(!questcard::parseArtIndex(table.data(), table.size(), pack.size() - 1, indexed));
  bad = table;
  bad[7] = '2';
  assert(!questcard::parseArtIndex(bad.data(), bad.size(), pack.size(), indexed));
  bad = table;
  bad[12 + 12] ^= 1;
  assert(!questcard::parseArtIndex(bad.data(), bad.size(), pack.size(), indexed));
  std::puts("Card art: layout, keepsake table, truncation, magic, count, depth, size and streaming-index checks passed");
}

std::vector<uint8_t> textPack(uint32_t count, uint32_t hash, const std::vector<std::string>& strings) {
  std::vector<uint8_t> out(reinterpret_cast<const uint8_t*>("CBQTXT01"),
                           reinterpret_cast<const uint8_t*>("CBQTXT01") + 8);
  put32(out, count);
  put32(out, hash);
  std::vector<uint8_t> blob;
  for (uint32_t i = 0; i < count; ++i) {
    put32(out, uint32_t(blob.size()));
    const auto& s = strings[i % strings.size()];
    blob.insert(blob.end(), s.begin(), s.end());
    blob.push_back(0);
  }
  out.insert(out.end(), blob.begin(), blob.end());
  return out;
}

void testText() {
  const std::vector<std::string> words = {"Back", "Reading Quest", "", "Ni\xc3\xb1o"};
  auto pack = textPack(questtext::kCount, questtext::kIdsHash, words);
  // Copied into a fresh buffer the way the loader's malloc hands it over.
  std::vector<uint32_t> aligned((pack.size() + 3) / 4);
  std::memcpy(aligned.data(), pack.data(), pack.size());
  const auto* data = reinterpret_cast<const uint8_t*>(aligned.data());
  const uint32_t* offsets = nullptr;
  const char* blob = nullptr;
  assert(questtext::parseText(data, pack.size(), offsets, blob));
  assert(std::strcmp(blob + offsets[0], "Back") == 0);
  assert(std::strcmp(blob + offsets[1], "Reading Quest") == 0);
  assert(std::strcmp(blob + offsets[2], "") == 0);
  assert(std::strcmp(blob + offsets[questtext::kCount - 1], words[(questtext::kCount - 1) % 4].c_str()) == 0);

  auto refuse = [&](std::vector<uint8_t> bad) {
    std::vector<uint32_t> copy((bad.size() + 3) / 4 + 1);
    std::memcpy(copy.data(), bad.data(), bad.size());
    const uint32_t* o = nullptr;
    const char* b = nullptr;
    return !questtext::parseText(reinterpret_cast<const uint8_t*>(copy.data()), bad.size(), o, b) && !o && !b;
  };
  // Built for other strings: the ids hash is how a stale pack is caught.
  assert(refuse(textPack(questtext::kCount, questtext::kIdsHash ^ 1, words)));
  assert(refuse(textPack(questtext::kCount - 1, questtext::kIdsHash, words)));
  auto bad = pack;
  bad.back() = 'x';  // the last string is not terminated
  assert(refuse(bad));
  bad = pack;
  bad[16] = 0xff;  // the first offset points past the blob
  bad[17] = 0xff;
  bad[18] = 0xff;
  assert(refuse(bad));
  bad = pack;
  bad[0] = 'X';
  assert(refuse(bad));

  questtext::TextHeader header;
  assert(questtext::parseTextHeader(pack.data(), 16, pack.size(), header));
  assert(header.count == questtext::kCount && header.idsHash == questtext::kIdsHash);
  assert(header.blobOffset == 16 + questtext::kCount * 4 &&
         header.blobSize == pack.size() - header.blobOffset);
  assert(!questtext::parseTextHeader(pack.data(), 15, pack.size(), header));
  assert(!questtext::parseTextHeader(pack.data(), 16, header.blobOffset, header));
  bad = pack;
  bad[7] = '2';
  assert(!questtext::parseTextHeader(bad.data(), 16, pack.size(), header));
  bad = pack;
  bad[12] ^= 1;
  assert(!questtext::parseTextHeader(bad.data(), 16, pack.size(), header));
  std::vector<uint32_t> streamOffsets(questtext::kCount);
  assert(questtext::parseTextTable(pack.data() + 16, questtext::kCount * 4, questtext::kCount, header.blobSize,
                                   streamOffsets.data()));
  assert(streamOffsets[0] == 0 && streamOffsets[1] == 5);
  assert(!questtext::parseTextTable(pack.data() + 16, questtext::kCount * 4 - 1, questtext::kCount,
                                    header.blobSize, streamOffsets.data()));
  bad = pack;
  bad[16] = 0xff;
  bad[17] = 0xff;
  bad[18] = 0xff;
  assert(!questtext::parseTextTable(bad.data() + 16, questtext::kCount * 4, questtext::kCount, header.blobSize,
                                    streamOffsets.data()));
  std::puts("Card text: lookup, stale ids, wrong count, unterminated blob, wild offset, magic and streaming-index checks passed");
}

void testReading() {
  using namespace questreading;
  const int day = dayIndex({2026, 12, 10});
  assert(day == 20797 && dateFromDay(day).month == 12 && dateFromDay(day).day == 10);
  assert(weekday(0) == 3);                   // 1970-01-01 was a Thursday (Monday is 0)
  assert(weekStart(day, false) == day - 3);  // Monday 2026-12-07

  // A session started 23:30 local (UTC+1) running 45 minutes: 30 on the 10th,
  // 15 on the 11th. The start is UTC 22:30 on the 10th.
  const int64_t startUtc = int64_t(day) * 86400 + 22 * 3600 + 30 * 60;
  const Record late = fromSession(day, uint32_t(startUtc), 45 * 60, 0xabcdu, false, 3600);
  assert(late.secondOfDay == 23 * 3600 + 30 * 60);
  assert(std::strcmp(late.book.document, "0000abcd") == 0);

  static Summary s;
  s = Summary{};
  s.anchorDay = day + 1;
  s.add(fromSession(day - 2, uint32_t(int64_t(day - 2) * 86400 + 9 * 3600), 20 * 60, 1, false, 0));
  s.add(late);
  assert(s.onDay(day) == 30 * 60 && s.onDay(day + 1) == 15 * 60 && s.onDay(day - 2) == 20 * 60);
  assert(s.seconds == 65 * 60 && s.sessions == 2 && s.pages == 0);
  // The 8th, then the 10th into the 11th: a gap on the 9th, so the run is 2.
  assert(s.totalDays == 3 && s.run == 2 && s.longest == 2);
  assert(s.currentStreak(day + 1) == 2 && s.currentStreak(day + 2) == 2 && s.currentStreak(day + 3) == 0);
  // A session that reached the end of the book counts one finished book.
  s.add(fromSession(day + 1, uint32_t(int64_t(day + 1) * 86400 + 8 * 3600), 600, 2, true, 0));
  assert(s.completed == 1 && s.onDay(day + 1) == 25 * 60);
  // Older than the window: totals and days count, the daily table does not.
  Summary old{};
  old.anchorDay = day;
  old.add(fromSession(day - kHistoryDays - 5, 0, 600, 3, false, 0));
  assert(old.seconds == 600 && old.totalDays == 1 && old.onDay(day - kHistoryDays - 5) == 0);
  assert(checksum(reinterpret_cast<const uint8_t*>("a"), 1) == 0xe40c292cu);
  std::puts("Reading adapter: civil days, midnight split, streaks, finished books, window edge and checksum passed");
}

}  // namespace

int main() {
  testArt();
  testText();
  testReading();
  return 0;
}
