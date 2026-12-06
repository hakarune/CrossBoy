#pragma once

// The Game Boy app's chrome: the library, the in-game menu and the settings.
// Freestanding builders over plain models, like every other app here.
//
// What is NOT here is the emulator picture. PLAN.md's display task is 160x144
// at integer 3x scale with the four shades dithered, and that is drawn straight
// into the panel framebuffer by the Activity -- it is the app's own surface in
// the sense docs/building-apps.md means, and it has to be, because the dither
// writes bytes the FreeInkUI draw target cannot express.

#include "../ui/ToyboxScreen.h"
#include "GameBoyLibrary.h"
#include "GameBoySettings.h"
#include "GameBoyTurbo.h"

namespace gbui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionLibraryRow = 1,
  // The in-game menu gets its OWN action rather than sharing the library's.
  // Both are the same list component, so sharing one id would leave the
  // activity disambiguating by which screen it believes it is on -- and the
  // row values overlap, so getting that wrong opens a game instead of saving.
  ActionMenuRow = 2,
  ActionSettingRow = 3,
  ActionBackToMenu = 4,
  // The turbo warning's two buttons.
  ActionTurboEnable = 5,
  ActionTurboCancel = 6,
};

struct LibraryModel {
  const gameboy::Library* library = nullptr;
  int selected = -1;
  // The row the list is scrolled to, so a long card pages rather than clamping.
  int topRow = 0;
  // Set when `/Games/GB/` held no ROM, so the screen can say where to put one
  // rather than showing an empty list.
  bool empty = false;
};

enum class MenuRow : int { Resume = 0, Save, Settings, Quit, Count };

struct MenuModel {
  // The game's own title from its header, for the band.
  const char* title = nullptr;
  // False when the cartridge has no battery-backed RAM, which makes SAVE
  // meaningless: the row is shown disabled rather than removed, so the menu
  // does not change shape between games.
  bool canSave = true;
  bool saved = false;
};

enum class SettingRow : int { Layout = 0, TouchControls, ShowTitle, SideKeys, Turbo, Count };

struct SettingsModel {
  gameboy::Settings settings;
  int selected = -1;
  // Which of A/B the side keys press. PLAN.md: "the side keys map to A/B by
  // default and can be changed in settings".
  bool sideKeysSwapped = false;
  // Turbo's four facts, read rather than re-derived: the row has to say
  // whether it is on, and when it cannot be used it has to say which panel it
  // found.
  bool turboEnabled = false;
  bool turboSupported = false;
  const char* panelLabel = "";
};

// The confirm dialog PLAN.md asks for the first time turbo is turned on. A
// screen of its own rather than a row state, because it carries a warning that
// has to be read.
struct TurboConfirmModel {
  const char* panelLabel = "";
};

void buildLibrary(toybox::Screen& screen, const LibraryModel& model);
void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildSettings(toybox::Screen& screen, const SettingsModel& model);
void buildTurboConfirm(toybox::Screen& screen, const TurboConfirmModel& model);

// How many library rows fit one page, from the band the list is given. Shared
// with the Activity so paging and drawing cannot disagree about the count.
int libraryRowsPerPage();

}  // namespace gbui
