#pragma once

// Imports one Anki or CSV export into a Study-format deck folder, a step at a
// time so the activity can repaint progress and the watchdog is fed.
//
// Adapted from CrossNext's FlashImport (MIT, see THIRD-PARTY-NOTICES.md). The
// differences: no images or audio (CrossRetro's Study draws text cards), deck
// format version 3 rather than CrossNext's 4, and the text and record work is
// in FlashCore, where host-tests/flashcards can reach it.
//
// Device only: ZipFile, zstd and HalStorage.

#include <HalMemory.h>
#include <HalStorage.h>

#include "AnkiSqlite.h"
#include "FlashCore.h"

namespace flash {

enum class ImportStep : uint8_t { Busy, Complete, Failed };
enum class ImportPhase : uint8_t { Unpacking, Cards, Saving };

class Importer final : private ankisql::Source {
 public:
  Importer() = default;
  ~Importer() override;
  Importer(const Importer&) = delete;
  Importer& operator=(const Importer&) = delete;

  // `deckDir` must not exist yet as a complete deck. False when the source
  // cannot be opened or unpacked; error() says why.
  bool begin(const char* source, const char* deckDir, const char* title);
  ImportStep step();

  ImportPhase phase() const { return phase_; }
  uint32_t imported() const { return imported_; }
  uint32_t skipped() const { return skipped_; }
  uint32_t shortened() const { return shortened_; }
  const char* error() const { return error_; }

 private:
  bool read(uint64_t offset, void* out, size_t n) override;
  uint64_t size() const override { return sourceBytes_; }

  bool fail(const char* why);
  bool unpack(const char* archive);
  bool unzstd();
  bool nextAnki(int64_t& id, bool& ready);
  bool nextText(bool& ready, bool& done);
  bool writeCard(int64_t id);
  bool finish();
  void scratchPath(const char* name);
  void closeAll();
  void cleanUp();

  HalFile input_, index_, notes_, cards_, output_;
  ankisql::Database db_{*this};
  ankisql::Cursor cursor_;
  uint32_t notesRoot_ = 0;
  uint64_t sourceBytes_ = 0;
  bool anki_ = false;
  bool joining_ = false;
  bool published_ = false;
  bool owns_ = false;
  ImportPhase phase_ = ImportPhase::Unpacking;
  uint32_t imported_ = 0, skipped_ = 0, shortened_ = 0;
  const char* error_ = "";
  char dir_[96] = {};
  char title_[64] = {};
  char path_[128] = {};
  char target_[128] = {};

  // One PSRAM block for the whole import, freed with the importer: a note's
  // raw HTML, two faces, cloze scratch, one encoded record and a file buffer.
  static constexpr size_t kFieldsBytes = 64 * 1024;
  static constexpr size_t kFaceBytes = 16 * 1024;
  static constexpr size_t kScratchBytes = 64 * 1024;
  static constexpr size_t kRecordBytes = study::kMaxNoteBytes;
  static constexpr size_t kIoBytes = 8 * 1024;
  static constexpr size_t kWorkspaceBytes = kFieldsBytes + 2 * kFaceBytes + kScratchBytes + kRecordBytes + kIoBytes;
  HalMemory::PsramBuffer workspace_;
  char* fields_ = nullptr;
  char* front_ = nullptr;
  char* back_ = nullptr;
  char* scratch_ = nullptr;
  uint8_t* record_ = nullptr;
  uint8_t* io_ = nullptr;
  CsvReader csv_{nullptr, 0};
};

}  // namespace flash
