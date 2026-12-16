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
#include "ControllerMap.h"
#include "ControllerStore.h"
#include "GameBoyLibrary.h"
#include "GameBoySaveSlots.h"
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
  // The Controllers screen's rows.
  ActionControllerRow = 7,
  ActionControllersDone = 8,
  // "Continue from": the value is a gameboy::SaveSlot.
  ActionSaveSlotRow = 9,
  // The chevron at the left of every header band. It does exactly what the
  // Back key and the left-edge swipe do on that screen, so a tap is never a
  // different route out than the key.
  ActionBack = 10,
  // FORK CHANGE (CrossRetro): the library's PREV / NEXT buttons. The value is
  // toybox::kPagePrev or toybox::kPageNext.
  ActionLibraryPage = 11,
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

enum class SettingRow : int { Layout = 0, TouchControls, ShowTitle, SideKeys, Controllers, Turbo, Count };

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

// The Controllers screen, PLAN.md item 5 task 5. Three views inside one screen
// enum, the way the activity's own screens work.
enum class ControllerView : uint8_t { Menu = 0, Scan, Map };

// What each row of the mapping display says, in learner order. Directions are
// only asked for a pad with neither hat nor axes (see MapLearner::start).
struct ControllerMapRow {
  const char* input = nullptr;  // "A", "B", "START", "SELECT", ...
  const char* value = nullptr;  // "BUTTON 3" or "NOT SET"
};

struct ControllersModel {
  ControllerView view = ControllerView::Menu;

  // --- all views -----------------------------------------------------------
  // The radio's state, as one line for the header's right label: OFF,
  // SCANNING, the connected pad's name, or ON. Null means nothing to say.
  const char* status = nullptr;
  int selected = -1;

  // --- Menu ----------------------------------------------------------------
  // The GAMEPAD row's toggle: the app's own bluetoothEnabled preference.
  bool gamepadOn = false;
  // Rows for every pad the store remembers, each with a FORGET value. The
  // labels point into the activity's storage, not into this model.
  const gameboy::ControllerStore* store = nullptr;
  // True when the connected device parsed as a gamepad, so MAP BUTTONS can be
  // offered; false greys the row out with a reason.
  bool connectedGamepad = false;
  const char* mapRowHint = nullptr;  // why MAP BUTTONS is greyed, when it is

  // --- Scan ----------------------------------------------------------------
  bool scanning = false;
  // The devices the radio found this scan. Names (or addresses for the
  // unnamed) point into the activity's storage.
  const char* const* found = nullptr;
  uint8_t foundCount = 0;

  // --- Map -----------------------------------------------------------------
  bool learning = false;               // the learner is mid-sequence
  const char* asking = nullptr;        // the input being asked for, while learning
  const char* learnedLabel = nullptr;  // the pad the mapping belongs to
  ControllerMapRow rows[gameboy::kGbInputs] = {};
  bool withDirections = false;  // the learner will also ask Up/Down/Left/Right
};

void buildControllers(toybox::Screen& screen, const ControllersModel& model);

// The picker shown when a game has both a SAVE and an AUTO-SAVE and they hold
// different games. Each row says when it was written, when the reader's clock
// can be believed, and the newer one is marked and selected.
struct SaveChoiceModel {
  const char* title = nullptr;
  const char* saveWhen = nullptr;  // "DEC 11, 14:05", or null/empty if unknown
  const char* autoWhen = nullptr;
  bool autoIsNewer = false;
};
void buildSaveChoice(toybox::Screen& screen, const SaveChoiceModel& model);

void buildLibrary(toybox::Screen& screen, const LibraryModel& model);
void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildSettings(toybox::Screen& screen, const SettingsModel& model);
void buildTurboConfirm(toybox::Screen& screen, const TurboConfirmModel& model);

// How many library rows fit one page, from the band the list is given. Shared
// with the Activity so paging and drawing cannot disagree about the count.
int libraryRowsPerPage();

}  // namespace gbui
