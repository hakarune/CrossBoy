#pragma once
// FORK CHANGE (CrossRetro): downloads Reading Quest's or PET's art onto the
// card from CrossRetro's own GitHub release, so a player does not have to build
// or copy it on a computer. Opened from either app's "art missing" screen and
// only ever by a tap there: nothing here runs on its own.
//
// Flow: Wi-Fi picker, then the release's art.txt (ArtManifest.h), then a
// screen with the pack's size that waits for a tap, then each file, checked
// against the list's size and CRC-32. A zip (one per pack since art-2) is
// downloaded to /.crosspoint/, unpacked into the pack's folder with every
// entry checked against the zip's own CRC-32, and deleted. A file or zip
// already on the card that matches is kept, so a second try after a failed
// unpack does not download again. Leaving restarts the device, as the font
// downloader does, to give the Wi-Fi memory back.
#include <memory>

#include "../../activities/Activity.h"
#include "ArtManifest.h"

#ifndef CROSSRETRO_ART_URL
// The release that carries art.txt and the packs. tools_local/art/make_release.py
// builds its assets; bump the tag when the packs change.
#define CROSSRETRO_ART_URL "https://github.com/hakarune/CrossRetro/releases/download/art-2/"
#endif

class ArtDownloadActivity final : public Activity {
 public:
  // `pack` is "quest" or "pet"; `title` is the app's name as the player sees it.
  ArtDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const char* pack, const char* title);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Loading || state == State::Downloading; }
  bool skipLoopDelay() override { return state == State::Downloading; }

 private:
  enum class State { Wifi, Loading, Ready, Downloading, Done, Failed };

  void onWifi(bool connected);
  bool loadList();
  void downloadAll();
  bool fileMatches(const char* path, const artpack::File& file);
  bool unpack(const char* zipPath, const char* folder);
  void failWith(const char* message);

  const char* pack;
  const char* title;
  State state = State::Wifi;
  std::unique_ptr<artpack::Manifest> manifest;
  int fileIndex = 0;  // which of this pack's files is downloading, from 1
  int fileTotal = 0;
  uint64_t packBytes = 0;
  size_t fileDone = 0, fileSize = 0;
  bool unpacking = false;
  int unpackIndex = 0, unpackTotal = 0;
  bool cancel = false;
  unsigned long lastPaintMs = 0;
  char message[96]{};
};
