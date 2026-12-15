#include "FlashImport.h"

#include <Arduino.h>
#include <Logging.h>
#include <ZipFile.h>
#define ZSTD_STATIC_LINKING_ONLY
#include <zstd.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

namespace flash {

namespace {

// A collection larger than this is refused rather than unpacked onto the card.
constexpr uint64_t kMaxCollection = 256ull * 1024 * 1024;
constexpr uint32_t kMaxCards = 30000;

void put32(uint8_t* p, const uint32_t v) {
  for (int k = 0; k < 4; ++k) p[k] = static_cast<uint8_t>(v >> (8 * k));
}

uint32_t get32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// Unzips into a file, refusing to grow past the cap and yielding as it goes.
class CappedSink final : public Print {
 public:
  explicit CappedSink(HalFile& file) : file_(file) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    if (total_ + n > kMaxCollection) return 0;
    const size_t written = file_.write(p, n);
    total_ += written;
    if (total_ - yielded_ >= 32768) {
      delay(1);
      yielded_ = total_;
    }
    return written;
  }

 private:
  HalFile& file_;
  uint64_t total_ = 0;
  uint64_t yielded_ = 0;
};

// zstd's blocks go in PSRAM: a collection's window can be megabytes, and the
// internal heap belongs to the reader.
void* zstdAlloc(void*, size_t n) {
  auto memory = HalMemory::allocatePsram(n);
  if (!memory) LOG_ERR("FLASH", "OOM: zstd %u PSRAM bytes", static_cast<unsigned>(n));
  return memory.release();
}
void zstdFree(void*, void* p) { HalMemory::PsramDeleter{}(static_cast<uint8_t*>(p)); }

}  // namespace

Importer::~Importer() {
  closeAll();
  cleanUp();
}

void Importer::closeAll() {
  input_.close();
  index_.close();
  notes_.close();
  cards_.close();
  output_.close();
}

void Importer::scratchPath(const char* name) { std::snprintf(path_, sizeof(path_), "%s/%s", dir_, name); }

void Importer::cleanUp() {
  if (!owns_) return;
  owns_ = false;
  if (!published_) {
    // Nothing of a failed import survives: the folder was ours from the start.
    if (!Storage.removeDir(dir_)) LOG_ERR("FLASH", "Could not remove failed import %s", dir_);
    return;
  }
  for (const char* name : {".index", ".notes", ".collection", ".sqlite"}) {
    scratchPath(name);
    if (Storage.exists(path_)) Storage.remove(path_);
  }
}

bool Importer::fail(const char* why) {
  error_ = why;
  LOG_ERR("FLASH", "Import failed: %s", why);
  return false;
}

bool Importer::read(const uint64_t offset, void* out, const size_t n) {
  return input_.seek64(offset) && input_.read(out, n) == static_cast<int>(n);
}

bool Importer::unpack(const char* archive) {
  scratchPath(".collection");
  {
    // FORK CHANGE (CrossRetro): ZipFile keeps a reference to its path, so the
    // path must outlive it; a temporary here dangled (cppcheck caught it).
    const std::string archivePath(archive);
    ZipFile zip{archivePath};
    // Newest first: a modern export also carries a legacy collection.anki2
    // whose only note says to update Anki.
    static constexpr const char* kEntries[] = {"collection.anki21b", "collection.anki21", "collection.anki2"};
    const char* entry = nullptr;
    size_t inflated = 0;
    for (const char* candidate : kEntries) {
      if (zip.getInflatedFileSize(candidate, &inflated)) {
        entry = candidate;
        break;
      }
    }
    if (entry == nullptr) return fail("NOT AN ANKI PACKAGE");
    if (inflated > kMaxCollection) return fail("COLLECTION TOO LARGE");
    if (!Storage.openFileForWrite("FLASH", path_, output_)) return fail("CANNOT WRITE TO THE CARD");
    CappedSink sink(output_);
    const bool ok = zip.readFileToStream(entry, sink, 4096);
    output_.flush();
    output_.close();
    if (!ok) return fail("COULD NOT UNZIP THE PACKAGE");
  }
  if (!Storage.openFileForRead("FLASH", path_, input_)) return fail("CANNOT READ THE CARD");
  uint8_t magic[4] = {};
  if (input_.read(magic, 4) != 4) return fail("EMPTY COLLECTION");
  input_.seekSet(0);
  // collection.anki21b is zstd-compressed SQLite.
  if (std::memcmp(magic, "\x28\xb5\x2f\xfd", 4) == 0) return unzstd();
  return true;
}

bool Importer::unzstd() {
  scratchPath(".sqlite");
  if (!Storage.openFileForWrite("FLASH", path_, output_)) return fail("CANNOT WRITE TO THE CARD");
  ZSTD_DStream* stream = ZSTD_createDStream_advanced({zstdAlloc, zstdFree, nullptr});
  if (stream == nullptr) return fail("OUT OF MEMORY");
  // Cap the window at 4 MiB so a hostile frame cannot ask for more PSRAM.
  bool ok =
      !ZSTD_isError(ZSTD_initDStream(stream)) && !ZSTD_isError(ZSTD_DCtx_setParameter(stream, ZSTD_d_windowLogMax, 22));
  constexpr size_t kHalf = kIoBytes / 2;
  size_t remaining = 1;
  uint64_t total = 0;
  while (ok && input_.available()) {
    const int n = input_.read(io_, kHalf);
    if (n <= 0) {
      ok = false;
      break;
    }
    ZSTD_inBuffer in{io_, static_cast<size_t>(n), 0};
    bool drain = true;
    while (ok && (in.pos < in.size || drain)) {
      ZSTD_outBuffer out{io_ + kHalf, kHalf, 0};
      const size_t before = in.pos;
      remaining = ZSTD_decompressStream(stream, &out, &in);
      total += out.pos;
      if (ZSTD_isError(remaining) || total > kMaxCollection || output_.write(io_ + kHalf, out.pos) != out.pos ||
          (out.pos == 0 && in.pos == before && in.pos < in.size)) {
        ok = false;
      }
      drain = out.pos == out.size && remaining != 0;
    }
    delay(1);
  }
  ZSTD_freeDStream(stream);
  output_.flush();
  output_.close();
  input_.close();
  if (!ok || remaining != 0) return fail("COULD NOT DECOMPRESS THE COLLECTION");
  if (!Storage.openFileForRead("FLASH", path_, input_)) return fail("CANNOT READ THE CARD");
  return true;
}

bool Importer::begin(const char* source, const char* deckDir, const char* title) {
  error_ = "";
  if (source == nullptr || deckDir == nullptr || std::strlen(deckDir) >= sizeof(dir_)) return fail("BAD PATH");
  const SourceKind kind = sourceKind(std::strrchr(source, '/') != nullptr ? std::strrchr(source, '/') + 1 : source);
  if (kind == SourceKind::None) return fail("NOT A DECK FILE");
  workspace_ = HalMemory::allocatePsram(kWorkspaceBytes);
  if (!workspace_) return fail("OUT OF MEMORY");
  fields_ = reinterpret_cast<char*>(workspace_.get());
  front_ = fields_ + kFieldsBytes;
  back_ = front_ + kFaceBytes;
  scratch_ = back_ + kFaceBytes;
  record_ = reinterpret_cast<uint8_t*>(scratch_ + kScratchBytes);
  io_ = record_ + kRecordBytes;
  csv_ = CsvReader(fields_, kFieldsBytes);

  std::snprintf(dir_, sizeof(dir_), "%s", deckDir);
  std::snprintf(title_, sizeof(title_), "%s", title != nullptr ? title : "");
  scratchPath("meta.dat");
  if (Storage.exists(path_)) return fail("ALREADY IMPORTED");
  if (!Storage.ensureDirectoryExists(dir_)) return fail("CANNOT WRITE TO THE CARD");
  owns_ = true;

  anki_ = kind != SourceKind::Text;
  if (kind == SourceKind::AnkiPackage) {
    if (!unpack(source)) return false;
  } else if (!Storage.openFileForRead("FLASH", source, input_)) {
    return fail("CANNOT READ THE FILE");
  }
  sourceBytes_ = input_.fileSize64();
  if (sourceBytes_ > kMaxCollection) return fail("FILE TOO LARGE");
  if (anki_) {
    uint32_t cardsRoot = 0;
    if (!db_.open() || !db_.table("notes", notesRoot_) || !db_.table("cards", cardsRoot) ||
        !cursor_.begin(db_, cardsRoot)) {
      return fail("NOT AN ANKI COLLECTION");
    }
  } else {
    const char* ext = std::strrchr(source, '.');
    if (ext != nullptr && (std::strcmp(ext, ".tsv") == 0 || std::strcmp(ext, ".TSV") == 0)) csv_.setSeparator('\t');
    uint8_t bom[3] = {};
    if (input_.read(bom, 3) != 3 || std::memcmp(bom, "\xEF\xBB\xBF", 3) != 0) input_.seekSet(0);
  }
  phase_ = ImportPhase::Cards;
  scratchPath(".index");
  if (!Storage.openFileForWrite("FLASH", path_, index_)) return fail("CANNOT WRITE TO THE CARD");
  scratchPath(".notes");
  if (!Storage.openFileForWrite("FLASH", path_, notes_)) return fail("CANNOT WRITE TO THE CARD");
  scratchPath("cards.dat");
  if (!Storage.openFileForWrite("FLASH", path_, cards_)) return fail("CANNOT WRITE TO THE CARD");
  return true;
}

bool Importer::nextAnki(int64_t& id, bool& ready) {
  ready = false;
  ankisql::Row card;
  ankisql::Row note;
  const auto status = cursor_.next(card);
  if (status == ankisql::Result::End) {
    joining_ = true;
    return true;
  }
  if (status == ankisql::Result::Error) return fail("DAMAGED COLLECTION");
  int64_t noteId = 0;
  int64_t ordinal = 0;
  if (!card.integer(1, noteId) || !card.integer(3, ordinal) || noteId < 0 || ordinal < 0) {
    return fail("DAMAGED COLLECTION");
  }
  id = static_cast<int64_t>(card.id);
  if (!db_.find(notesRoot_, static_cast<uint64_t>(noteId), note) || !note.text(6, fields_, kFieldsBytes) ||
      !ankiFaces(fields_, ordinal, front_, back_, kFaceBytes, scratch_, kScratchBytes)) {
    ++skipped_;
    return true;
  }
  ready = true;
  return true;
}

bool Importer::nextText(bool& ready, bool& done) {
  ready = false;
  done = false;
  // A block at a time, stopping at the first finished row.
  for (int budget = 0; budget < 4096; ++budget) {
    const int value = input_.read();
    bool ended = false;
    if (value < 0) {
      ended = csv_.finish();
      done = true;
      if (!ended) return true;
    } else {
      ended = csv_.feed(static_cast<char>(value));
    }
    if (!ended) continue;
    const char* front = nullptr;
    const char* back = nullptr;
    if (csv_.row(front, back)) {
      if (plainText(front, front_, kFaceBytes) && plainText(back, back_, kFaceBytes) && front_[0] != '\0' &&
          back_[0] != '\0') {
        ready = true;
      } else {
        ++skipped_;
      }
    }
    return true;
  }
  return true;
}

bool Importer::writeCard(const int64_t id) {
  if (imported_ >= kMaxCards) return fail("TOO MANY CARDS");
  bool cut = false;
  const size_t length = encodeNote(front_, back_, record_, kRecordBytes, &cut);
  if (length == 0) {
    ++skipped_;
    return true;
  }
  if (cut) ++shortened_;
  uint8_t offset[4];
  put32(offset, static_cast<uint32_t>(notes_.position()));
  uint8_t card[study::kCardRecordSize];
  encodeNewCard(id, card);
  if (index_.write(offset, 4) != 4 || notes_.write(record_, length) != length ||
      cards_.write(card, sizeof(card)) != sizeof(card)) {
    return fail("CARD FULL OR REMOVED");
  }
  ++imported_;
  return true;
}

bool Importer::finish() {
  phase_ = ImportPhase::Saving;
  if (imported_ == 0) return fail("NO CARDS FOUND");
  uint8_t bytes[kDeckHeaderBytes];
  put32(bytes, static_cast<uint32_t>(notes_.position()));
  if (index_.write(bytes, 4) != 4) return fail("CARD FULL OR REMOVED");
  input_.close();
  index_.close();
  notes_.close();
  cards_.flush();
  cards_.close();

  // deck.dat is header, index, notes. The index was written relative to the
  // notes file, so each offset is rebased as it is copied.
  scratchPath("deck.dat");
  if (!Storage.openFileForWrite("FLASH", path_, output_)) return fail("CANNOT WRITE TO THE CARD");
  encodeDeckHeader(imported_, bytes);
  if (output_.write(bytes, kDeckHeaderBytes) != kDeckHeaderBytes) return fail("CARD FULL OR REMOVED");
  scratchPath(".index");
  if (!Storage.openFileForRead("FLASH", path_, input_)) return fail("CANNOT READ THE CARD");
  const uint64_t base = kDeckHeaderBytes + (uint64_t(imported_) + 1) * 4;
  for (uint32_t n = 0; n <= imported_; ++n) {
    if (input_.read(bytes, 4) != 4) return fail("CANNOT READ THE CARD");
    const uint64_t offset = base + get32(bytes);
    if (offset > UINT32_MAX) return fail("DECK TOO LARGE");
    put32(bytes, static_cast<uint32_t>(offset));
    if (output_.write(bytes, 4) != 4) return fail("CARD FULL OR REMOVED");
    if (n % 1024 == 0) delay(1);
  }
  input_.close();
  scratchPath(".notes");
  if (!Storage.openFileForRead("FLASH", path_, input_)) return fail("CANNOT READ THE CARD");
  while (input_.available()) {
    const int n = input_.read(io_, kIoBytes);
    if (n <= 0 || output_.write(io_, static_cast<size_t>(n)) != static_cast<size_t>(n)) {
      return fail("CARD FULL OR REMOVED");
    }
    delay(1);
  }
  input_.close();
  output_.flush();
  output_.close();

  // meta.dat last: the library lists a folder only once it has one, so a deck
  // interrupted before this point is never shown half-written.
  const time_t now = time(nullptr);
  const size_t metaLength = encodeMeta(title_, static_cast<int64_t>(now), record_, kRecordBytes);
  scratchPath("meta.dat.part");
  std::snprintf(target_, sizeof(target_), "%s/meta.dat", dir_);
  if (metaLength == 0 || !Storage.openFileForWrite("FLASH", path_, output_) ||
      output_.write(record_, metaLength) != metaLength) {
    return fail("CARD FULL OR REMOVED");
  }
  output_.flush();
  output_.close();
  if (!Storage.replaceFile(path_, target_)) return fail("CARD FULL OR REMOVED");
  published_ = true;
  cleanUp();
  workspace_.reset();
  return true;
}

ImportStep Importer::step() {
  if (joining_) return finish() ? ImportStep::Complete : ImportStep::Failed;
  for (int n = 0; n < 16 && !joining_; ++n) {
    bool ready = false;
    int64_t id = static_cast<int64_t>(imported_ + skipped_ + 1);
    if (anki_) {
      if (!nextAnki(id, ready)) return ImportStep::Failed;
    } else {
      bool done = false;
      if (!nextText(ready, done)) return ImportStep::Failed;
      if (done && !ready) joining_ = true;
    }
    if (ready && !writeCard(id)) return ImportStep::Failed;
  }
  delay(1);
  return ImportStep::Busy;
}

}  // namespace flash
