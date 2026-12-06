#include "GameBoyScreens.h"

#include <cstdio>

#include "../ui/ToyboxFormat.h"

namespace gbui {

namespace {

namespace gb = gameboy;

// The header band with the offset rule under it, as the other toybox apps wear
// it. A local copy rather than a shared helper, for the reason LinkScreens
// gives: a copy is cheaper than a header dependency between apps.
void toyboxChrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  // rightLabel is drawn with subtitleText, and the theme's default is black on
  // the black band. Jaipur paid for this discovery; see its toyboxChrome.
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

// The library page holds this many rows. Bounded so the ListItem array is a
// fixed stack cost rather than one per ROM on the card: kMaxRoms is 64, and 64
// ListItems is several kilobytes of a 16KB render-task stack.
constexpr int kRowsPerPage = 8;

// The stem of a filename, for a row's label: "ZELDA.gb" reads as "ZELDA". The
// extension is in the row's value instead, where it says GB or GBC.
void stemOf(const char* filename, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  out[0] = '\0';
  if (filename == nullptr) return;
  size_t n = 0;
  while (filename[n] != '\0') ++n;
  size_t end = n;
  for (size_t i = 0; i < n; ++i) {
    if (filename[i] == '.') end = i;
  }
  if (end == 0) end = n;  // a dotfile keeps its name
  const size_t room = outSize - 1 < end ? outSize - 1 : end;
  for (size_t i = 0; i < room; ++i) out[i] = filename[i];
  out[room] = '\0';
}

}  // namespace

int libraryRowsPerPage() { return kRowsPerPage; }

void buildLibrary(toybox::Screen& screen, const LibraryModel& model) {
  const int rows = model.library != nullptr ? gb::rowCount(*model.library) : 0;

  char counter[toybox::kOfCounterChars] = {};
  if (rows > kRowsPerPage) {
    const int page = model.topRow / kRowsPerPage + 1;
    const int pages = (rows + kRowsPerPage - 1) / kRowsPerPage;
    std::snprintf(counter, sizeof(counter), "%d/%d", page, pages);
  }
  toyboxChrome(screen, "GAME BOY", counter[0] != '\0' ? counter : nullptr);

  if (model.library == nullptr || rows == 0) {
    // Where to put a ROM, rather than an empty list. The folder is created on
    // entry, so this is a true instruction and not a guess.
    fui::TextStyle body;
    body.font = toybox::kBodyFont;
    body.align = fui::TextAlign::Center;
    body.maxLines = 3;
    const fui::Rect area = screen.body();
    screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 120),
                         "NO GAMES YET. PUT .GB OR .GBC FILES IN /GAMES/GB/ ON THE CARD, OR UPLOAD THEM FROM THE WEB "
                         "PORTAL.",
                         body);
    return;
  }

  // One page of rows. The screen is handed a SLICE, not the library plus an
  // offset: the list component clamps topIndex so its last screen is always
  // full, which is right for scrolling and wrong for paging -- page two of
  // twelve would repeat half of page one. docs/shelf.md records that exact bug.
  fui::ListItem items[kRowsPerPage] = {};
  char labels[kRowsPerPage][gb::kMaxRomName + 1] = {};
  int count = 0;
  for (int i = 0; i < kRowsPerPage && model.topRow + i < rows; ++i) {
    const int row = model.topRow + i;
    const int rom = gb::romForRow(*model.library, row);
    if (rom < 0) continue;
    const bool isContinue = gb::hasContinueRow(*model.library) && row == 0;
    if (isContinue) {
      items[count].label = "CONTINUE";
      stemOf(model.library->roms[rom].name, labels[count], sizeof(labels[count]));
      items[count].subtitle = labels[count];
    } else {
      stemOf(model.library->roms[rom].name, labels[count], sizeof(labels[count]));
      items[count].label = labels[count];
      // A game with a save beside it says so, which is how the list shows what
      // is in progress without opening anything.
      items[count].value = model.library->roms[rom].hasSave ? "SAVE" : (model.library->roms[rom].colour ? "GBC" : "GB");
    }
    // The ABSOLUTE row, so a tap reports which row it is rather than which
    // position on the page. docs/shelf.md's rule for its own paged list.
    items[count].actionValue = static_cast<int16_t>(row);
    ++count;
  }

  fui::ListProps list;
  list.items = items;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = static_cast<int16_t>(model.selected >= 0 ? model.selected - model.topRow : -1);
  list.action = ActionLibraryRow;
  screen.list(list, 0, fui::LayoutAnchor::Top);
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  toyboxChrome(screen, model.title != nullptr && model.title[0] != '\0' ? model.title : "GAME BOY",
               model.saved ? "SAVED" : nullptr);

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[static_cast<int>(MenuRow::Resume)].label = "RESUME";
  rows[static_cast<int>(MenuRow::Resume)].actionValue = static_cast<int16_t>(MenuRow::Resume);
  rows[static_cast<int>(MenuRow::Save)].label = "SAVE";
  rows[static_cast<int>(MenuRow::Save)].actionValue = static_cast<int16_t>(MenuRow::Save);
  // Shown DISABLED rather than removed when the cartridge has no battery, so
  // the menu does not change shape between games and the row's absence is never
  // mistaken for a missing feature. docs/design-language.md's rule: a control
  // that disappears takes its space with it.
  rows[static_cast<int>(MenuRow::Save)].enabled = model.canSave;
  rows[static_cast<int>(MenuRow::Save)].value = model.canSave ? nullptr : "NO BATTERY";
  rows[static_cast<int>(MenuRow::Settings)].label = "SETTINGS";
  rows[static_cast<int>(MenuRow::Settings)].actionValue = static_cast<int16_t>(MenuRow::Settings);
  rows[static_cast<int>(MenuRow::Quit)].label = "QUIT";
  rows[static_cast<int>(MenuRow::Quit)].subtitle = "SAVES FIRST";
  rows[static_cast<int>(MenuRow::Quit)].actionValue = static_cast<int16_t>(MenuRow::Quit);

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int n = static_cast<int>(MenuRow::Count);
  const int16_t height = static_cast<int16_t>(n * toybox::kRowHeight + (n - 1) * toybox::kGutter / 2 + toybox::kGutter);
  screen.list(list, height, fui::LayoutAnchor::Bottom);
}

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  toyboxChrome(screen, "SETTINGS");

  fui::ListItem rows[static_cast<int>(SettingRow::Count)] = {};
  rows[static_cast<int>(SettingRow::Layout)].label = "LAYOUT";
  rows[static_cast<int>(SettingRow::Layout)].value = model.settings.layout == 0 ? "PORTRAIT" : "LANDSCAPE";
  rows[static_cast<int>(SettingRow::Layout)].actionValue = static_cast<int16_t>(SettingRow::Layout);
  rows[static_cast<int>(SettingRow::TouchControls)].label = "TOUCH CONTROLS";
  rows[static_cast<int>(SettingRow::TouchControls)].toggle = true;
  rows[static_cast<int>(SettingRow::TouchControls)].toggleChecked = model.settings.touchControls != 0;
  rows[static_cast<int>(SettingRow::TouchControls)].actionValue = static_cast<int16_t>(SettingRow::TouchControls);
  rows[static_cast<int>(SettingRow::ShowTitle)].label = "SHOW GAME TITLE";
  rows[static_cast<int>(SettingRow::ShowTitle)].toggle = true;
  rows[static_cast<int>(SettingRow::ShowTitle)].toggleChecked = model.settings.showGameTitle != 0;
  rows[static_cast<int>(SettingRow::ShowTitle)].actionValue = static_cast<int16_t>(SettingRow::ShowTitle);
  rows[static_cast<int>(SettingRow::SideKeys)].label = "SIDE KEYS";
  rows[static_cast<int>(SettingRow::SideKeys)].value = model.sideKeysSwapped ? "B / A" : "A / B";
  rows[static_cast<int>(SettingRow::SideKeys)].actionValue = static_cast<int16_t>(SettingRow::SideKeys);

  // TURBO. On an unvalidated panel the row is GREYED and says which panel it
  // found, rather than being hidden: PLAN.md asks for exactly that, and a row
  // that vanishes leaves the player unable to tell an unsupported screen from
  // a missing feature.
  char turboValue[72];
  rows[static_cast<int>(SettingRow::Turbo)].label = "TURBO";
  rows[static_cast<int>(SettingRow::Turbo)].actionValue = static_cast<int16_t>(SettingRow::Turbo);
  if (model.turboSupported) {
    rows[static_cast<int>(SettingRow::Turbo)].toggle = true;
    rows[static_cast<int>(SettingRow::Turbo)].toggleChecked = model.turboEnabled;
    rows[static_cast<int>(SettingRow::Turbo)].subtitle = "FASTER UPDATES, FOR GAMES ONLY";
  } else {
    std::snprintf(turboValue, sizeof(turboValue), "NOT SUPPORTED ON THIS SCREEN (%s)",
                  model.panelLabel != nullptr ? model.panelLabel : "?");
    rows[static_cast<int>(SettingRow::Turbo)].enabled = false;
    rows[static_cast<int>(SettingRow::Turbo)].subtitle = turboValue;
  }

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(SettingRow::Count);
  list.selectedIndex = static_cast<int16_t>(model.selected < 0 ? 0 : model.selected);
  list.action = ActionSettingRow;
  screen.list(list, 0, fui::LayoutAnchor::Top);

  fui::ButtonProps back;
  back.label = "DONE";
  back.action = ActionBackToMenu;
  screen.button(back, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  // The app's About text, which PLAN.md asks to carry the Ink-boy credit. It
  // lives here rather than on a screen of its own: an About screen reached by
  // one more tap is a screen nobody opens, and the credit has to be somewhere a
  // person can actually find it. The licences themselves are in
  // THIRD-PARTY-NOTICES.md and in each core's own header.
  fui::TextStyle credit;
  credit.font = toybox::kTileFont;
  credit.align = fui::TextAlign::Center;
  credit.maxLines = 2;
  const fui::Rect line = screen.takeBottom(34, toybox::kGutter);
  screen.target().text(line, "PORTED FROM INK-BOY BY THEBITSWORLD. CORES: PEANUT-GB, WALNUT-CGB.", credit);
}

void buildTurboConfirm(toybox::Screen& screen, const TurboConfirmModel& model) {
  toyboxChrome(screen, "TURBO");

  // Cancel on the BOTTOM, Enable above it: the same order every other
  // two-door screen in this fork uses, so the destructive-sounding one is not
  // where the finger expects the safe one.
  fui::ButtonProps cancel;
  cancel.label = "CANCEL";
  cancel.action = ActionTurboCancel;
  screen.button(cancel, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  fui::ButtonProps enable;
  enable.label = "ENABLE";
  enable.action = ActionTurboEnable;
  screen.button(enable, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Left;
  body.maxLines = 8;
  // The warning verbatim from gameboy::kTurboWarning, so the dialog and the
  // state machine's test cannot disagree about what the player was told.
  screen.target().text(fui::makeRect(area.x, area.y, area.width, 220), gameboy::kTurboWarning, body);

  if (model.panelLabel != nullptr && model.panelLabel[0] != '\0') {
    char panel[48];
    std::snprintf(panel, sizeof(panel), "THIS SCREEN: %s", model.panelLabel);
    fui::TextStyle small;
    small.font = toybox::kTileFont;
    small.align = fui::TextAlign::Left;
    screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 232), area.width, 26), panel, small);
  }
}

}  // namespace gbui
