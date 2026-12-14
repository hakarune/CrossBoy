#pragma once

// The Disk II controller and one 5.25" drive, in slot 6. Written for CrossRetro
// (GPL-3.0-or-later).
//
// A 140KB sector image (.dsk/.do in DOS 3.3 order, .po in ProDOS order) is
// turned into the bytes a real drive would read off the surface: 35 tracks of
// 6656 "nibbles", each sector an address field and a 6-and-2 data field, the
// format DOS 3.3 and ProDOS both write. A .d13 image (116KB) is the older
// 13-sector format of DOS 3.2, written out the same way with its 5-and-3 data
// fields. A .nib image already is nibbles and is used as it stands. Software then reads the disk through the
// controller's sixteen soft switches exactly as it would on the machine, which is what lets unmodified DOS, ProDOS and
// their games boot.
//
// The simplification every emulator of this class makes: a read of the data
// latch returns the next nibble at once, with its high bit set, rather than
// after the 32 cycles the real head takes. Nothing that reads a de-protected
// image can tell the difference, and it is what lets the disk run at full
// speed. Copy-protected originals that time the bits are out of scope; .dsk
// images are de-protected by construction.
//
// Writes land in the nibble buffer and mark the track dirty. decodeTrack()
// turns a dirty track back into sectors so the activity can write them into
// the image file, which is how a game's save survives.

#include <cstddef>
#include <cstdint>

namespace apple2 {

enum class DiskFormat : uint8_t { None, DosOrder, ProdosOrder, Nib, Thirteen };

class DiskII {
 public:
  static constexpr int kTracks = 35;
  static constexpr size_t kTrackBytes = 6656;
  static constexpr size_t kNibBytes = kTracks * kTrackBytes;  // 232,960
  static constexpr size_t kSectorBytes = 256;
  static constexpr int kSectors = 16;
  static constexpr size_t kImageBytes = static_cast<size_t>(kTracks) * kSectors * kSectorBytes;  // 143,360
  static constexpr uint8_t kVolume = 254;
  // DOS 3.2's 13-sector disks: 116,480 bytes, sectors in address-field order.
  static constexpr int kSectors13 = 13;
  static constexpr size_t kImage13Bytes = static_cast<size_t>(kTracks) * kSectors13 * kSectorBytes;

  // The six-bit value to disk byte table of the 6-and-2 encoding.
  static const uint8_t kWrite62[64];
  // The five-bit value to disk byte table of the 5-and-3 encoding.
  static const uint8_t kWrite53[32];
  // Which image sector each physical sector holds, per ordering.
  static const uint8_t kDosOrder[16];
  static const uint8_t kProdosOrder[16];

  // `nib` is caller-owned storage of kNibBytes (PSRAM on the device). It is
  // kept for the life of the drive; insert() fills it.
  void attachBuffer(uint8_t* nib) { this->nib = nib; }

  // Inserts a disk. `image` is kImageBytes of sectors for the two sector
  // formats, kImage13Bytes for Thirteen, or kNibBytes for Nib. False when the size is wrong or there is no
  // buffer.
  bool insert(const uint8_t* image, size_t size, DiskFormat format, bool writeProtected);
  void eject();
  bool hasDisk() const { return format != DiskFormat::None; }
  DiskFormat diskFormat() const { return format; }
  // A DOS 3.2 disk: a .d13, or a .nib whose track 0 has 13-sector address
  // marks (D5 AA B5). It boots only from the 13-sector boot PROM.
  bool thirteenSector() const { return hasDisk() && thirteen; }
  // Sectors per track of the image file: 13 or 16. Nib has none.
  int sectorsPerTrack() const { return format == DiskFormat::Thirteen ? kSectors13 : kSectors; }

  // Every access to $C0E0-$C0EF lands here; `reg` is the low four bits.
  uint8_t access(uint8_t reg, bool isWrite, uint8_t value);

  bool motorOn() const { return motor; }
  int track() const { return halfTrack / 2; }
  // A bit per track written since the last clearDirty().
  uint64_t dirtyTracks() const { return dirty; }
  void clearDirty() { dirty = 0; }

  // Decodes one track of the nibble buffer back into sector data, laid out in
  // the IMAGE's order (so the bytes go to the file at
  // track * sectorsPerTrack() * 256 unchanged).
  // `found` gets a bit per image sector that decoded with a good checksum; only
  // those should be written back. False when the format has no sectors (Nib).
  bool decodeTrack(int track, uint8_t* out4096, uint16_t& found) const;
  // The raw nibbles of a track, for writing a .nib back.
  const uint8_t* trackData(int track) const { return nib + static_cast<size_t>(track) * kTrackBytes; }

  // The mechanical state, for save states. The nibble buffer is rebuilt from
  // the image file on resume, so it is not part of it.
  struct State {
    int16_t halfTrack;
    uint8_t phases;
    uint8_t motor;
    uint8_t q6;
    uint8_t q7;
    uint8_t latch;
    uint8_t pad;
    uint32_t position;
  };
  State state() const;
  void restore(const State& s);

  // Exposed for the host tests: one sector's 343 disk bytes from 256 data
  // bytes, and back. decode returns false on a bad nibble or checksum.
  static void encode62(const uint8_t* data256, uint8_t* out343);
  static bool decode62(const uint8_t* in343, uint8_t* data256);
  // The same for DOS 3.2's 5-and-3 data field: 411 disk bytes.
  static void encode53(const uint8_t* data256, uint8_t* out411);
  static bool decode53(const uint8_t* in411, uint8_t* data256);

 private:
  void nibblizeTrack(const uint8_t* image, int track);
  void nibblizeTrack13(const uint8_t* image, int track);
  void stepHead(int phase, bool on);

  uint8_t* nib = nullptr;
  DiskFormat format = DiskFormat::None;
  bool writeProtected = false;
  bool thirteen = false;
  int halfTrack = 0;
  uint8_t phases = 0;
  bool motor = false;
  bool q6 = false;
  bool q7 = false;
  uint8_t latch = 0;
  size_t position = 0;
  uint64_t dirty = 0;
};

}  // namespace apple2
