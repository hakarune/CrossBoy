#pragma once

// An Apple II+ with 48KB, a 16KB language card in slot 0 and a Disk II in
// slot 6. Written for CrossRetro (GPL-3.0-or-later).
//
// Freestanding like the CPU: the activity owns the files, the screen and the
// task; this owns the memory map and the soft switches. The ROMs are NOT part
// of it and never will be: Apple's Applesoft/Monitor ROM and the Disk II boot
// PROM are copyrighted, so the player supplies their own dumps on the card and
// loadRom()/loadDiskRom() take the bytes.
//
// The memory map:
//   $0000-$BFFF  RAM
//   $C000-$C0FF  I/O: keyboard, video switches, paddles, language card, disk
//   $C600-$C6FF  the Disk II boot PROM, when one was supplied
//   $D000-$FFFF  ROM, or the language card's RAM when it is switched in

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "Cpu6502.h"
#include "DiskII.h"

namespace apple2 {

class Machine {
 public:
  static constexpr size_t kRamBytes = 0xC000;
  static constexpr size_t kCardBytes = 0x4000;
  static constexpr size_t kRomBytes = 0x3000;  // $D000-$FFFF
  static constexpr size_t kDiskRomBytes = 0x100;
  static constexpr uint32_t kClockHz = 1020484;  // NTSC: 14.318 MHz / 14

  // Key codes the touch keyboard sends that are not plain ASCII.
  static constexpr uint8_t kKeyLeft = 0x08;
  static constexpr uint8_t kKeyRight = 0x15;
  static constexpr uint8_t kKeyUp = 0x0B;
  static constexpr uint8_t kKeyDown = 0x0A;
  static constexpr uint8_t kKeyReturn = 0x0D;
  static constexpr uint8_t kKeyEscape = 0x1B;

  Machine();

  // A 12KB dump of $D000-$FFFF, or 16KB of $C000-$FFFF (its first 4KB, the
  // I/O page and slot space, is ignored). False for any other size.
  bool loadRom(const uint8_t* data, size_t size);
  // The Disk II boot PROM: the 16-sector one, or with `thirteen` the
  // 13-sector one of DOS 3.2. Both can be loaded; selectDiskRom() picks the
  // one at $C600, which is how a 13-sector disk boots.
  bool loadDiskRom(const uint8_t* data, size_t size, bool thirteen = false);
  void selectDiskRom(bool thirteen) { diskRomSel = thirteen ? 1 : 0; }
  bool hasRom() const { return romLoaded; }
  bool hasDiskRom(bool thirteen = false) const { return diskRomLoaded[thirteen ? 1 : 0]; }

  // Cold start: RAM cleared, switches to their power-on state, CPU reset.
  void powerOn();
  // The RESET key (Ctrl-Reset): the CPU only, memory and the card untouched.
  void reset();

  // Runs at least `cycles` cycles; returns the cycles run.
  int run(int cycles);

  // Queues a key. The machine hands keys to the program one at a time, each
  // when the program has cleared the previous one's strobe, so fast typing on
  // the touch keyboard is not lost the way it would be on the bare latch.
  void pressKey(uint8_t ascii);
  bool keyQueued() const { return keyHead.load() != keyTail.load(); }

  // Paddles 0-3 (0..255, 128 centred) and the three push buttons.
  void setPaddle(int n, uint8_t value);
  void setButton(int n, bool down);

  // The video switches, read by the renderer.
  bool textMode() const { return text; }
  bool mixedMode() const { return mixed; }
  bool page2() const { return pageTwo; }
  bool hiresMode() const { return hires; }
  const uint8_t* ram() const { return mem; }
  // One read as the CPU would make it, soft-switch side effects and all.
  uint8_t peek(uint16_t addr) { return busRead(this, addr); }
  // Video memory writes since the last call: the activity's cue that the
  // screen may have changed. Cheap, and errs toward "changed".
  bool takeVideoDirty();

  DiskII& disk() { return drive; }
  const DiskII& disk() const { return drive; }
  Cpu6502& cpu() { return core; }
  const Cpu6502& cpu() const { return core; }

  // Save states. A flat blob, versioned; the disk's nibbles and the ROMs are
  // not in it (they come from the card again on resume).
  static constexpr uint32_t kStateMagic = 0x54533241;  // "A2ST"
  static constexpr uint32_t kStateVersion = 1;
  static size_t stateSize();
  // Writes stateSize() bytes. Returns the bytes written.
  size_t saveState(uint8_t* out, size_t size) const;
  bool loadState(const uint8_t* in, size_t size);

 private:
  static uint8_t busRead(void* ctx, uint16_t addr);
  static void busWrite(void* ctx, uint16_t addr, uint8_t value);
  uint8_t io(uint16_t addr, bool isWrite, uint8_t value);
  void languageCard(uint16_t addr, bool isWrite);
  void feedKey();
  size_t cardOffset(uint16_t addr) const;

  Bus bus;
  Cpu6502 core;
  DiskII drive;

  uint8_t mem[kRamBytes];
  uint8_t card[kCardBytes];
  uint8_t rom[kRomBytes];
  uint8_t diskRom[2][kDiskRomBytes];
  bool romLoaded = false;
  bool diskRomLoaded[2] = {false, false};
  uint8_t diskRomSel = 0;

  // Language card: read RAM or ROM at $D000, write-enable, which 4KB bank.
  bool cardRead = false;
  bool cardWrite = true;
  bool cardPrewrite = false;
  bool cardBank2 = true;

  bool text = true;
  bool mixed = false;
  bool pageTwo = false;
  bool hires = false;
  std::atomic<bool> videoDirty{true};

  uint8_t keyLatch = 0;
  bool keyStrobe = false;
  static constexpr int kKeyQueue = 32;
  uint8_t keys[kKeyQueue] = {};
  // One writer (the UI task) and one reader (the emulator task).
  std::atomic<int> keyHead{0};
  std::atomic<int> keyTail{0};

  uint8_t paddles[4] = {128, 128, 128, 128};
  bool buttons[3] = {false, false, false};
  uint64_t paddleTrigger = 0;
};

}  // namespace apple2
