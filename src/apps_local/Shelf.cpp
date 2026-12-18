#include "Shelf.h"

#include <HalStorage.h>
#include <Logging.h>
#include <strings.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../activities/ActivityManager.h"
#include "ShelfFolderActivity.h"
#include "ShelfHidden.h"
#include "ShelfState.h"
#include "ShelfView.h"
// FORK CHANGE (CrossRetro): the X4 Pro comes in four images that differ only
// in two reading companions from CrossNext and the Game Boy: Reading Quest (on
// by default, so every other env keeps it), PET ([env:x4pro_pet], with Quest
// off), neither ([env:x4pro_plain]), and both ([env:x4pro_both], which drops
// the Game Boy to make room). See platformio.ini; FirmwareBoardTag.h gives each
// image its own update file. The X4 edition (CROSSRETRO_EDITION_X4) leaves out
// the Game Boy and Apple II, both of which need PSRAM.
#ifndef CROSSRETRO_APP_GAMEBOY
#define CROSSRETRO_APP_GAMEBOY 1
#endif
#ifndef CROSSRETRO_EDITION_X4
#define CROSSRETRO_EDITION_X4 0
#endif
#ifndef CROSSRETRO_APP_QUEST
#define CROSSRETRO_APP_QUEST 1
#endif
#ifndef CROSSRETRO_APP_PET
#define CROSSRETRO_APP_PET 0
#endif
#if CROSSRETRO_EDITION_X4 && defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <esp_heap_caps.h>
#endif
#if !CROSSRETRO_EDITION_X4
#include "apple2/Apple2Activity.h"
#endif
#include "artillery/ArtilleryActivity.h"
#include "ballerburg/BallerburgActivity.h"
#include "battleship/BattleshipActivity.h"
#include "bible/BibleActivity.h"
#include "calculator/CalculatorActivity.h"
#include "checkers/CheckersActivity.h"
#include "chess/ChessActivity.h"
#include "connectfour/ConnectFourActivity.h"
#include "connections/ConnectionsActivity.h"
#include "dungeon/DungeonActivity.h"
#include "flashcards/FlashcardsActivity.h"
#include "flashcards/FlashcardsIcon.h"
#include "forehead/ForeheadActivity.h"
#include "freecell/FreeCellActivity.h"
#include "game2048/Game2048Activity.h"
#if CROSSRETRO_APP_GAMEBOY && !CROSSRETRO_EDITION_X4
#include "gameboy/GameBoyActivity.h"
#endif
#include "go/GoActivity.h"
#include "hangman/HangmanActivity.h"
#include "hearts/HeartsActivity.h"
#include "hex/HexActivity.h"
#include "insider/InsiderActivity.h"
#include "intercept/InterceptActivity.h"
#include "jaipur/JaipurActivity.h"
#include "knucklebones/KnucklebonesActivity.h"
#include "mahjong/MahjongActivity.h"
#include "mahjong/MahjongSolitaireActivity.h"
#include "mancala/MancalaActivity.h"
#include "minesweeper/MinesweeperActivity.h"
#include "murdle/MurdleActivity.h"
#include "notes/NotesActivity.h"
#include "othello/OthelloActivity.h"
#include "shogi/ShogiActivity.h"

#if CROSSRETRO_APP_PET
#include "pet/PetActivity.h"
#include "pet/PetShelfIcon.h"
#endif
#include "picross/PicrossActivity.h"
#include "player/PlayerActivity.h"
#include "pomodoro/PomodoroActivity.h"
#if CROSSRETRO_APP_QUEST
#include "quest/ReadingQuestActivity.h"
#endif
#include "readingstats/ReadingStatsActivity.h"
#include "rss/RssActivity.h"
#include "seasalt/SeaSaltActivity.h"
#include "sign/SignActivity.h"
#include "solitaire/SolitaireActivity.h"
#include "study/StudyActivity.h"
#include "sudoku/SudokuActivity.h"
#include "tictactoe/TicTacToeActivity.h"
#include "traintracks/TrainTracksActivity.h"
#include "trivia/TriviaActivity.h"
#include "ui/ToyboxIcons.h"
#include "wallfind/WallFindActivity.h"
#include "wavelength/WavelengthActivity.h"
#include "weather/WeatherActivity.h"
#include "wikipedia/WikipediaActivity.h"
#include "wordle/WordleActivity.h"
#include "yahtzee/YahtzeeActivity.h"
#include "zmachine/ZMachineActivity.h"

namespace {

// Icons come from tools_local/toybox/icons.txt via Lucide. Picked for silhouette
// rather than literalness: a crown, a hull, a grid and a card suit share no
// shape, so a row is scannable before the label is read.
constexpr shelf::Item kGames[] = {
// First, by request: the emulators and interpreters are the headline
// games, so they fill the front of page one. The appended-row rule below is
// about not moving rows; these moves were asked for. The open game and
// hidden games are keyed by title, so neither shifts.
#if CROSSRETRO_APP_GAMEBOY && !CROSSRETRO_EDITION_X4
    {"GAME BOY", &icon_gameboy_32, &GameBoyActivity::create},
#endif
#if !CROSSRETRO_EDITION_X4
    // FORK CHANGE (CrossRetro): the Apple II+ emulator; the player supplies the ROMs.
    {"APPLE II", &icon_apple2_32, &Apple2Activity::create},
#endif
    // FORK CHANGE (CrossRetro): the Z-machine, for Infocom-style stories.
    {"TEXT ADVENTURE", &icon_zmachine_32, &ZMachineActivity::create},
    {"CHESS", &icon_chess_32, &ChessActivity::create},
    {"BATTLESHIP", &icon_battleship_32, &BattleshipActivity::create},
    {"CONNECTIONS", &icon_connections_32, &ConnectionsActivity::create},
    {"SOLITAIRE", &icon_solitaire_32, &SolitaireActivity::create},
    {"HEARTS", &icon_hearts_32, &HeartsActivity::create},
    {"D&DIAGRAMS", &icon_dungeon_32, &DungeonActivity::create},
    {"INSIDER", &icon_insider_32, &InsiderActivity::create},
    {"JAIPUR", &icon_jaipur_32, &JaipurActivity::create},
    {"SEA SALT", &icon_seasalt_32, &SeaSaltActivity::create},
    {"MURDLE", &icon_murdle_32, &MurdleActivity::create},
    {"CHECKERS", &icon_checkers_32, &CheckersActivity::create},
    {"CONNECT FOUR", &icon_connectfour_32, &ConnectFourActivity::create},
    {"YAHTZEE", &icon_yahtzee_32, &YahtzeeActivity::create},
    {"KNUCKLEBONES", &icon_knucklebones_32, &KnucklebonesActivity::create},
    {"MINESWEEPER", &icon_minesweeper_32, &MinesweeperActivity::create},
    {"SUDOKU", &icon_sudoku_32, &SudokuActivity::create},
    {"PICROSS", &icon_picross_32, &PicrossActivity::create},
    // TOY BATTLE (2025 board game) is left off the shelf by request, like
    // UNDERHAND below: little known, and the second-largest game in flash.
    // Its code, tests and GameId stay; restoring it is this row plus its
    // #include.
    {"FOREHEAD", &icon_forehead_32, &ForeheadActivity::create},
    {"TRIVIA", &icon_trivia_32, &TriviaActivity::create},
    {"WAVELENGTH", &icon_wavelength_32, &WavelengthActivity::create},
    {"GO", &icon_go_32, &GoActivity::create},
    {"HEX", &icon_hex_32, &HexActivity::create},
    // UNDERHAND (2017 indie card game, from upstream) is left off the shelf
    // by request: niche, and its card data is the biggest single item in
    // flash (~268 KB). Its code and host tests stay, so upstream merges
    // stay clean; restoring it is this row plus its #include.
    {"WORDLE", &icon_wordle_32, &WordleActivity::create},
    // Appended, like RSS and WEATHER in kApps: a row inserted above others
    // moves every one of them under a thumb that knows where they were.
    {"TIC TAC TOE", &icon_tictactoe_32, &TicTacToeActivity::create},
    {"HANGMAN", &icon_hangman_32, &HangmanActivity::create},
    // Ported from CrossNext (MIT); see docs/apps/crossnext-ports.md. Appended.
    {"2048", &icon_g2048_32, &Game2048Activity::create},
    {"OTHELLO", &icon_othello_32, &OthelloActivity::create},
    {"THE INTERCEPT", &icon_intercept_32, &InterceptActivity::create},
    // CrossRetro's own. Appended.
    {"MAHJONG", &icon_mahjong_32, &MahjongActivity::create},
    {"MAHJONG SOLITAIRE", &icon_mahjongsol_32, &MahjongSolitaireActivity::create},
    {"FREECELL", &icon_freecell_32, &FreeCellActivity::create},
    {"TRAIN TRACKS", &icon_traintracks_32, &TrainTracksActivity::create},
    // CrossRetro's own. Appended.
    {"ARTILLERY", &icon_artillery_32, &ArtilleryActivity::create},
    {"SHOGI", &icon_shogi_32, &ShogiActivity::create},
    {"MANCALA", &icon_mancala_32, &MancalaActivity::create},
    // CrossRetro's own. Appended, so no row above it moves.
    {"BALLERBURG", &icon_artillery_32, &BallerburgActivity::create},
};
constexpr shelf::Item kApps[] = {
    {"STUDY", &icon_study_32, &StudyActivity::create},
    {"WIKIPEDIA", &icon_wikipedia_32, &WikipediaActivity::create},
    {"CALCULATOR", &icon_calculator_32, &CalculatorActivity::create},
    // Card #516. The icon is the Lucide list mark borrowed from Murdle while
    // the screens are being chosen; a Notes mark comes with the real app.
    {"NOTES", &icon_murdle_face_clues_32, &NotesActivity::create},
    // Appended: a row inserted above
    // others moves every one of them under a thumb that knows where they were.
    {"RSS", &icon_rss_32, &RssActivity::create},
    // Card #763. Appended, like RSS, so no row above it moves.
    {"WEATHER", &icon_weather_32, &WeatherActivity::create},
    // Card #762. Appended, for the same reason RSS was.
    {"READING STATS", &icon_readingstats_32, &ReadingStatsActivity::create},
    // Ported from CrossNext. Appended, so no row above it moves.
    {"FLASHCARDS", &icon_flashcards_32, &FlashcardsActivity::create},
#if CROSSRETRO_APP_QUEST
    // CrossNext's Reading Quest (MIT). Appended, like the rows above it. Off in
    // [env:x4pro_pet] and [env:x4pro_plain].
    {"READING QUEST", &kReadingQuestIcon, &ReadingQuestActivity::create},
#endif
    // Appended so no row above it moves.
    {"POMODORO", &icon_pomodoro_32, &PomodoroActivity::create},
    {"SIGN", &icon_sign_32, &SignActivity::create},
#if CROSSRETRO_APP_PET
    // CrossNext's PET, which grows with reading time. Appended, like RSS. Only
    // in builds that set CROSSRETRO_APP_PET ([env:x4pro_pet]): it costs about
    // 280 KB of flash, more than the main image can spare.
    {"PET", &icon_pet_40, &PetActivity::create},
#endif
    // FORK CHANGE (CrossRetro): wallpapers for the sleep screen from a few free
    // e-ink wallpaper sites, fetched only when opened. Appended, like RSS.
    {"WALLPAPER FINDER", &icon_wallfind_32, &WallFindActivity::create},
    // FORK CHANGE (CrossRetro): SWORD Bibles from the card. Appended.
    {"BIBLE", &icon_bible_32, &BibleActivity::create},
};

// The two rows Home grows, in reading order. Titles are Title Case because
// these sit in upstream's Home list and have to look like it; the folder screen
// shouts its own header, which is our side of the line. A third folder is one row here and
// nothing else: the Home hook counts this table rather than knowing its length.
constexpr shelf::Folder kFolders[] = {
    {"Games", UIIcon::Games, &icon_games_32, kGames, static_cast<int>(sizeof(kGames) / sizeof(shelf::Item)), true,
     true},
    {"Apps", UIIcon::Apps, &icon_apps_32, kApps, static_cast<int>(sizeof(kApps) / sizeof(shelf::Item)), false},
};

constexpr int kFolderCount = static_cast<int>(sizeof(kFolders) / sizeof(kFolders[0]));

// An item with no icon draws a blank gutter and nothing says so. Caught at
// compile time rather than in a test, because a test can be forgotten and this
// cannot: a new row without an icon does not build.
constexpr bool everyItemHasAnIcon() {
  for (const auto& folder : kFolders) {
    for (int i = 0; i < folder.count; ++i) {
      if (folder.items[i].icon == nullptr) return false;
    }
  }
  return true;
}
static_assert(everyItemHasAnIcon(), "every shelf item needs an icon; see tools_local/toybox/icons.txt");

constexpr bool everyFolderHasAMark() {
  for (const auto& folder : kFolders) {
    if (folder.mark == nullptr) return false;
  }
  return true;
}
static_assert(everyFolderHasAMark(), "every shelf folder needs a mark; see tools_local/toybox/icons.txt");

// Beside the reader's own state and the player's name, so clearing
// `.crosspoint/` clears this too and there is one place to look. Inside the
// guard because the host build has no storage and an unused constant is a
// -Werror failure there.
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kStatePath[] = "/.crosspoint/shelf.cfg";
// Beside it rather than inside it. The position is one short line a navigation
// rewrites constantly; this is a list that changes a handful of times in a
// device's life, and the two have no reason to share a write, a buffer or a
// parser -- shelf.cfg's is a fixed 96 bytes precisely because it is small.
constexpr char kHiddenPath[] = "/.crosspoint/shelf-hidden.cfg";
// Which folders were switched between grid and list. Tiny and rarely
// written: a tap on the chip is the only writer.
constexpr char kViewPath[] = "/.crosspoint/shelf-view.cfg";
#endif

// Where leave() sends an app. Set when an item is opened, read when it leaves.
// -1 means "nothing is open below Home", which is what a folder itself sees.
int openFolderIndex = -1;

// Set when a folder or an app of ours is opened, taken by Home on entry. See
// takeHomeReturn().
bool homeReturn = false;

// The remembered position, mirroring /.crosspoint/shelf.cfg:
//
// - `lastFolder`: which shelf row Home should land on when you come back out.
//   CrossPoint restores Home's selection by matching the departing activity's
//   name against its own HomeMenuItem list, which cannot know about ours, so
//   without this you leave GAMES and the cursor is sitting on Browse Files.
// - `resumeRow`: per folder, the row it reopens on. The row of the item last
//   opened from it, or -- when you paged and then walked out without opening
//   anything -- the first row of the page you were looking at. It is the page
//   you were ON, not the page holding the game you last played; those are the
//   same thing until you browse and leave, and browsing and leaving is the case
//   that was wrong.
// - `openTitle`: the item that was open when the device went to sleep, which is
//   what wake reopens instead of dropping you on Home.
//
// All of it survives the device going to sleep, which none of it did before.
// `main.cpp` deep-sleeps on the idle timeout and says of it that wake is
// effectively a chip reset, so every time Mario put the device down and came
// back the shelf had forgotten which game he was playing.
//
// Written next to the reader's own state rather than into CrossPointState,
// which is upstream's file: a fork-local fact belongs in a fork-local file, and
// player.cfg already established the pattern.
shelf::State state;
bool stateLoaded = false;

// The items no folder shows, by title, mirroring shelf-hidden.cfg. Loaded on
// the first question anyone asks of it and not at boot, because the shelf has
// no init hook -- the same lazy load the position uses, for the same reason.
shelf::HiddenSet hiddenItems;
bool hiddenLoaded = false;

// The Activity that the open item launched, by name. `openFolderIndex` alone
// cannot answer "is that item still what is on screen": the Home gesture leaves
// an app without going through leave(), so a sleep from Home would otherwise
// record the game you left ten minutes ago as still open. A pushed sub-screen
// (the frontlight panel) also fails this check, and falls back to Home the way
// every wake used to.
std::string openActivityName;

// A title that does not fit the state file cannot be resumed, and would fail
// silently at the write. Caught at compile time instead, next to the icon and
// mark checks, so a long-titled new game does not build.
constexpr bool everyTitleFitsTheStateFile() {
  for (const auto& folder : kFolders) {
    for (int i = 0; i < folder.count; ++i) {
      if (shelf::constexprLength(folder.items[i].title) > shelf::MAX_ITEM_TITLE) return false;
    }
  }
  return true;
}
static_assert(everyTitleFitsTheStateFile(), "shelf item titles must fit shelf::MAX_ITEM_TITLE; see ShelfState.h");
static_assert(kFolderCount <= shelf::MAX_FOLDERS, "raise shelf::MAX_FOLDERS in ShelfState.h");

// Row limits as the registry stands now, for parseState's clamp.
const int* itemLimits() {
  static int limits[shelf::MAX_FOLDERS] = {};
  for (int i = 0; i < kFolderCount; ++i) limits[i] = kFolders[i].count - 1;
  return limits;
}

// The folder and row of the item with this title, case-insensitively. The one
// place a title is turned back into a row, shared by wake and by the
// autostart environment variable.
bool findItemByTitle(const char* title, int& folder, int& item) {
  for (int f = 0; f < kFolderCount; ++f) {
    for (int i = 0; i < kFolders[f].count; ++i) {
      if (strcasecmp(kFolders[f].items[i].title, title) == 0) {
        folder = f;
        item = i;
        return true;
      }
    }
  }
  return false;
}

// The parse and the format live in ShelfState.cpp, where a host test can reach
// them without a card: the file has to survive a truncated write, a file
// written before wake could resume, and a game renamed since it was written.
void loadState() {
  stateLoaded = true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kStatePath)) return;
  char buffer[96] = {};
  if (Storage.readFileToBuffer(kStatePath, buffer, sizeof(buffer)) == 0) return;
  // Fails quietly: the worst a corrupt file can cost is starting at the top,
  // and there is nothing for anyone to do about it.
  shelf::parseState(buffer, kFolderCount, itemLimits(), state);
#endif
}

void saveState() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  char line[96];
  const size_t used = shelf::formatState(state, kFolderCount, line, sizeof(line));
  if (used == 0) {
    LOG_ERR("SHELF", "State line did not fit %d bytes", static_cast<int>(sizeof(line)));
    return;
  }
  Storage.writeFile(kStatePath, String(line));
#endif
}

// Every path that reads or writes the remembered position goes through this
// first. Lazily rather than at boot because the shelf has no init hook, and
// unconditionally rather than only on the read paths because openFolder passes
// the current resumeRow back in: without the load, the first navigation of a
// session would write the defaults over the saved file and the persistence
// would silently do nothing.
void ensureLoaded() {
  if (!stateLoaded) loadState();
}

// The hidden list, read once. Read whole rather than into a fixed buffer: the
// worst case is every item in the registry, and that grows every time Mario
// adds a game -- a buffer sized for today is a setting silently lost on the
// day the twenty-first one lands.
void ensureHiddenLoaded() {
  if (hiddenLoaded) return;
  hiddenLoaded = true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kHiddenPath)) return;
  shelf::parseHidden(Storage.readFile(kHiddenPath).c_str(), hiddenItems);
#endif
}

void saveHiddenItems() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  // An empty set writes an empty file rather than removing it: a file that
  // exists and says nothing is hidden is one state, and a missing file that
  // means the same thing is the same state by another route. One write path,
  // and `exists` above is the only place that has to know both.
  if (!Storage.writeFile(kHiddenPath, String(shelf::formatHidden(hiddenItems).c_str()))) {
    LOG_ERR("SHELF", "Could not write %s; the list is only in RAM until the next boot", kHiddenPath);
  }
#endif
}

// Only when something actually changed. Opening a folder happens on every Back,
// and SPIFFS sectors have a finite erase count, so an unconditional write here
// would be a write per navigation for no gain.
void saveIfChanged(const int folder, const int row) {
  ensureLoaded();
  if (state.lastFolder == folder && (folder < 0 || state.resumeRow[folder] == row)) return;
  state.lastFolder = folder;
  if (folder >= 0) state.resumeRow[folder] = row;
  saveState();
}

// The item wake should reopen, or none. Kept separate from saveIfChanged
// because the two facts change on different events: the position changes as you
// navigate, this changes when an item opens, closes, or is left behind.
void setOpenTitle(const char* title) {
  ensureLoaded();
  const char* wanted = title == nullptr ? "" : title;
  if (strcmp(state.openTitle, wanted) == 0) return;
  snprintf(state.openTitle, sizeof(state.openTitle), "%s", wanted);
  saveState();
}

// Replaces the running activity, or logs and stays put. Every launch in this
// file funnels through here so an OOM cannot leave the shelf thinking it opened
// something it did not.
bool replaceWith(std::unique_ptr<Activity> activity, const char* what) {
  if (!activity) {
    LOG_ERR("SHELF", "OOM opening %s", what);
    return false;
  }
  activityManager.replaceActivity(std::move(activity));
  // Read back from the activity itself rather than written down beside the
  // registry: a table mapping titles to activity names would be a second copy
  // of a fact the activity already carries, and would rot the first time one is
  // renamed. Asked after the request, because Activity::name is not ours to
  // read directly.
  openActivityName = activityManager.currentActivityName();
  return true;
}

}  // namespace

namespace shelf {

const Folder* folders() { return kFolders; }

int folderCount() { return kFolderCount; }

void openFolder(const int index, GfxRenderer& renderer, MappedInputManager& mappedInput) {
  if (index < 0 || index >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", index);
    return;
  }
  // Opening a folder means nothing below it is open any more. Clearing here
  // rather than in leave() keeps the fact true even when a folder is reached by
  // some route that did not go through leave().
  openFolderIndex = -1;
  homeReturn = true;
  ensureLoaded();
  saveIfChanged(index, state.resumeRow[index]);
  setOpenTitle(nullptr);
  replaceWith(ShelfFolderActivity::create(renderer, mappedInput, index), kFolders[index].title);
}

bool openItem(const int folder, const int item, GfxRenderer& renderer, MappedInputManager& mappedInput) {
  if (folder < 0 || folder >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", folder);
    return false;
  }
  const Folder& parent = kFolders[folder];
  if (item < 0 || item >= parent.count) {
    LOG_ERR("SHELF", "Bad item index %d in %s", item, parent.title);
    return false;
  }

  // Recorded before the launch, not after: replaceActivity destroys the caller,
  // so there is no "after" to run in.
  openFolderIndex = folder;
  homeReturn = true;
  saveIfChanged(folder, item);
  setOpenTitle(parent.items[item].title);
#if CROSSRETRO_EDITION_X4 && defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  LOG_INF("MEM", "%s start: heap %u free, largest %u", parent.items[item].title,
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
#endif
  if (!replaceWith(parent.items[item].create(renderer, mappedInput), parent.items[item].title)) {
    openFolderIndex = -1;
    setOpenTitle(nullptr);
    return false;
  }
  return true;
}

// A folder's titles, by row, for the conversions in ShelfHidden.h.
auto titlesOf(const int folder) {
  return [folder](const int i) { return kFolders[folder].items[i].title; };
}

namespace {
// -1 until read: then 0 or 1 per folder.
int viewChoice[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
bool viewLoaded = false;

void ensureViewLoaded() {
  if (viewLoaded) return;
  viewLoaded = true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kViewPath)) return;
  const String text = Storage.readFile(kViewPath);
  for (int f = 0; f < kFolderCount && f < 8; ++f) viewChoice[f] = parseView(text.c_str(), kFolders[f].title);
#endif
}
}  // namespace

bool showsGrid(const int folder) {
  if (folder < 0 || folder >= kFolderCount || !kFolders[folder].grid) return false;
  ensureViewLoaded();
  return folder < 8 && viewChoice[folder] >= 0 ? viewChoice[folder] == 1 : true;
}

void setShowsGrid(const int folder, const bool grid) {
  if (folder < 0 || folder >= kFolderCount || folder >= 8 || !kFolders[folder].grid) return;
  ensureViewLoaded();
  if (showsGrid(folder) == grid) return;
  viewChoice[folder] = grid ? 1 : 0;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  String text;
  for (int f = 0; f < kFolderCount && f < 8; ++f) {
    if (viewChoice[f] < 0) continue;
    text += kFolders[f].title;
    text += viewChoice[f] == 1 ? " grid\n" : " list\n";
  }
  if (!Storage.writeFile(kViewPath, text)) LOG_ERR("SHELF", "Could not write %s", kViewPath);
#endif
}

bool isHidden(const int folder, const int item) {
  if (folder < 0 || folder >= kFolderCount) return false;
  if (item < 0 || item >= kFolders[folder].count) return false;
  ensureHiddenLoaded();
  return hiddenItems.contains(kFolders[folder].items[item].title);
}

void setHidden(const int folder, const int item, const bool hide) {
  if (folder < 0 || folder >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", folder);
    return;
  }
  if (item < 0 || item >= kFolders[folder].count) {
    LOG_ERR("SHELF", "Bad item index %d in %s", item, kFolders[folder].title);
    return;
  }
  ensureHiddenLoaded();
  if (!hiddenItems.set(kFolders[folder].items[item].title, hide)) return;
  LOG_INF("SHELF", "%s is now %s", kFolders[folder].items[item].title, hide ? "hidden" : "shown");
  saveHiddenItems();
}

// The three of them are the same conversion asked three ways, and it lives in
// ShelfHidden.h where a host test can reach it: this file cannot be built off a
// device. All each one does here is bind the folder's titles to it.
int shownCount(const int folder) {
  if (folder < 0 || folder >= kFolderCount) return 0;
  ensureHiddenLoaded();
  return shownCountIn(hiddenItems, kFolders[folder].count, titlesOf(folder));
}

int shownItem(const int folder, const int row) {
  if (folder < 0 || folder >= kFolderCount) return -1;
  ensureHiddenLoaded();
  return shownItemIn(hiddenItems, kFolders[folder].count, row, titlesOf(folder));
}

int shownRowFor(const int folder, const int item) {
  if (folder < 0 || folder >= kFolderCount) return 0;
  ensureHiddenLoaded();
  return shownRowForIn(hiddenItems, kFolders[folder].count, item, titlesOf(folder));
}

void autostartFromEnv(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  // Once per process: leaving the app afterwards must land on the shelf like
  // any other exit, not bounce straight back in.
  static bool consumed = false;
  if (consumed) {
    return;
  }
  const char* wanted = std::getenv("CROSSPLAY_AUTOSTART");
  if (wanted == nullptr || *wanted == '\0') {
    return;
  }
  consumed = true;
  int folder = -1;
  int item = -1;
  if (!findItemByTitle(wanted, folder, item)) {
    LOG_ERR("SHELF", "Autostart: no item titled '%s'", wanted);
    return;
  }
  LOG_INF("SHELF", "Autostart into %s", kFolders[folder].items[item].title);
  openItem(folder, item, renderer, mappedInput);
}

void rememberForWake(const char* currentActivityName) {
  ensureLoaded();
  if (state.openTitle[0] == '\0') return;
  // An item is only still open if the activity it launched is the one on
  // screen. Leaving a game by the Home gesture never passes through leave(),
  // so without this a sleep taken on Home would resume into the game you left.
  const char* onScreen = currentActivityName == nullptr ? "" : currentActivityName;
  if (openActivityName.empty() || openActivityName != onScreen) {
    LOG_DBG("SHELF", "Sleeping on %s, not %s: nothing to resume", onScreen, state.openTitle);
    setOpenTitle(nullptr);
  }
}

bool resumeFromWake(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  ensureLoaded();
  if (state.openTitle[0] == '\0') return false;

  int folder = -1;
  int item = -1;
  if (!findItemByTitle(state.openTitle, folder, item)) {
    // The card outlives firmware updates, so the item may have been renamed or
    // removed since it was written. Home, and forget it.
    LOG_INF("SHELF", "Wake: nothing titled '%s' any more", state.openTitle);
    setOpenTitle(nullptr);
    return false;
  }

  LOG_INF("SHELF", "Wake: resuming %s", kFolders[folder].items[item].title);
  return openItem(folder, item, renderer, mappedInput);
}

void openPlayer(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  // Only the folder footer offers it, and only a folder that shows the name, so
  // lastFolder is the folder we are standing in. Recorded before the launch for
  // the same reason openItem does it: replaceActivity destroys the caller.
  ensureLoaded();
  openFolderIndex = state.lastFolder;
  homeReturn = true;
  setOpenTitle(nullptr);
  if (!replaceWith(PlayerActivity::create(renderer, mappedInput), "Player")) {
    openFolderIndex = -1;
  }
}

void leave(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  if (openFolderIndex >= 0) {
    openFolder(openFolderIndex, renderer, mappedInput);
    return;
  }
  activityManager.goHome();
}

int lastFolderOnHome() {
  ensureLoaded();
  return state.lastFolder;
}

bool takeHomeReturn() {
  const bool was = homeReturn;
  homeReturn = false;
  return was;
}

int resumeRowIn(const int index) {
  ensureLoaded();
  if (index < 0 || index >= kFolderCount) return 0;
  // Stored as the ITEM, answered as the ROW. The conversion is here, beside the
  // file, and not in the folder that asks: those are the only two units in this
  // feature and the whole hazard is a caller holding one while believing the
  // other -- they are both small ints in the same range, so nothing would say
  // so. The folder does hold items, at the two points where it must (opening
  // one, hiding one) and through ONE named function that produces them
  // (ShelfFolderActivity::itemAtRow); what it never does is store one in a
  // variable that means a row.
  return shownRowFor(index, state.resumeRow[index]);
}

void rememberRowIn(const int index, const int row) {
  if (index < 0 || index >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", index);
    return;
  }
  // `row` is a SHOWN row, so this is also the range check: a row past the end
  // of what the folder is showing has no item and is refused, which is the same
  // guard the registry count used to give when the two were the same number.
  const int item = shownItem(index, row);
  if (item < 0) {
    LOG_ERR("SHELF", "Bad row %d in %s", row, kFolders[index].title);
    return;
  }
  saveIfChanged(index, item);
}

}  // namespace shelf
