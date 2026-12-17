#pragma once

// The Apple II app's chrome: the disk list and the in-game menu. Freestanding
// builders over plain models, like every other app here. The picture and the
// keyboard are not here: the activity draws those straight onto the panel.

#include "../ui/ToyboxScreen.h"
#include "Apple2Library.h"

namespace a2ui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionLibraryRow = 1,
  ActionMenuRow = 2,
  ActionBack = 3,
  // OK under a message: clears it and shows the list.
  ActionDismiss = 4,
  // FORK CHANGE (CrossRetro): the list's PREV / NEXT buttons. The value is
  // toybox::kPagePrev or toybox::kPageNext.
  ActionLibraryPage = 5,
};

// Row 0 of the disk list is always the machine with no disk: Applesoft BASIC.
constexpr int kBasicRow = 0;

struct LibraryModel {
  const apple2::library::Library* library = nullptr;
  int topRow = 0;
  bool hasRom = false;
  bool hasDiskRom = false;
  // Picking a disk to swap into the running machine, rather than starting one.
  bool swapping = false;
  bool basicHasState = false;
  // Something went wrong opening a disk: shown in place of the list, with OK.
  const char* error = nullptr;
};

// Rows in the list: BASIC plus every disk (just the disks when swapping).
int libraryRowCount(const LibraryModel& model);
// The disk a row opens, or -1 for the BASIC row.
int diskForRow(const LibraryModel& model, int row);
int libraryRowsPerPage();

void buildLibrary(toybox::Screen& screen, const LibraryModel& model);

// QUIT keeps the machine to resume; END GAME forgets it, so the disk boots
// afresh next time. Either way what the program wrote to the disk is kept.
enum class MenuRow : int { Resume = 0, SwapDisk, Reset, Restart, Quit, EndGame, Count };

struct MenuModel {
  const char* title = nullptr;
  bool hasDisk = false;
};

void buildMenu(toybox::Screen& screen, const MenuModel& model);

}  // namespace a2ui
