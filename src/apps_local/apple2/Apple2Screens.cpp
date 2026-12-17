#include "Apple2Screens.h"

#include <cstdio>

#include "../ui/ToyboxFormat.h"
#include "../ui/ToyboxIcons.h"
#include "../ui/ToyboxPageBar.h"

namespace a2ui {

namespace {

namespace lib = apple2::library;

constexpr int kRowsPerPage = 8;

// The header band with a back chevron, as the Game Boy app wears it. A local
// copy rather than a shared helper: a copy is cheaper than a header dependency
// between apps (LinkScreens gives the same reason).
void chrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  fui::StyleSet back;
  back.explicitlySet = true;
  back.normal.background = fui::Paint::solid(fui::Color::Black);
  back.normal.foreground = fui::Paint::solid(fui::Color::White);
  back.normal.border = fui::Paint::solid(fui::Color::White);
  back.normal.borderWidth = toybox::kHairline;
  back.selected = back.normal;
  back.focused = back.normal;
  back.active = back.normal;
  header.leadingIcon = fui::bitmapFromIcon(icon_wiki_back_32);
  header.leadingAction = ActionBack;
  header.leadingStyles = back;
  header.leadingRadius = toybox::kPillRadius / 2;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

void message(toybox::Screen& screen, const char* text) {
  fui::TextStyle body;
  body.font = toybox::kBodyFont;
  body.align = fui::TextAlign::Center;
  body.maxLines = 8;
  const fui::Rect area = screen.body();
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(area.y + 40), area.width, 260), text, body);
}

// "OREGON.dsk" reads as "OREGON" in a row; the extension says nothing useful.
void stemOf(const char* filename, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  out[0] = '\0';
  if (filename == nullptr) return;
  size_t n = 0;
  size_t end = 0;
  for (; filename[n] != '\0'; ++n) {
    if (filename[n] == '.') end = n;
  }
  if (end == 0) end = n;
  const size_t room = outSize - 1 < end ? outSize - 1 : end;
  for (size_t i = 0; i < room; ++i) out[i] = filename[i];
  out[room] = '\0';
}

}  // namespace

int libraryRowsPerPage() { return kRowsPerPage; }

int libraryRowCount(const LibraryModel& model) {
  const int disks = model.library != nullptr ? model.library->count : 0;
  return model.swapping ? disks : disks + 1;
}

int diskForRow(const LibraryModel& model, const int row) {
  if (row < 0 || row >= libraryRowCount(model)) return -1;
  return model.swapping ? row : row - 1;
}

void buildLibrary(toybox::Screen& screen, const LibraryModel& model) {
  const int rows = libraryRowCount(model);
  char counter[toybox::kOfCounterChars] = {};
  if (rows > kRowsPerPage) {
    std::snprintf(counter, sizeof(counter), "%d/%d", model.topRow / kRowsPerPage + 1,
                  (rows + kRowsPerPage - 1) / kRowsPerPage);
  }
  chrome(screen, model.swapping ? "INSERT DISK" : "APPLE II", counter[0] != '\0' ? counter : nullptr);

  if (!model.hasRom) {
    // The ROM is Apple's and copyrighted, so the app cannot ship one: say
    // exactly where the player's own dump goes.
    message(screen,
            "THE APPLE II NEEDS ITS ROM. PUT YOUR OWN APPLE II+ ROM DUMP (A 12KB .ROM FILE) IN /GAMES/APPLE2/ ON "
            "THE CARD. FOR DISKS, ALSO PUT THE DISK II BOOT ROM THERE (A 256-BYTE .ROM FILE; THE 13-SECTOR ONE TOO "
            "FOR DOS 3.2 DISKS). THEN ADD .DSK, .DO, .PO, .D13 OR .NIB DISK IMAGES.");
    return;
  }
  if (model.error != nullptr && model.error[0] != '\0') {
    fui::ButtonProps ok;
    ok.label = "OK";
    ok.action = ActionDismiss;
    screen.button(ok, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
    message(screen, model.error);
    return;
  }
  if (model.swapping && rows == 0) {
    message(screen, "NO DISK IMAGES IN /GAMES/APPLE2/ YET.");
    return;
  }

  // The page buttons first: they take the bottom of the body, so the list
  // built below stops above them.
  toybox::pageBar(screen, model.topRow / kRowsPerPage, (rows + kRowsPerPage - 1) / kRowsPerPage, ActionLibraryPage);

  fui::ListItem items[kRowsPerPage] = {};
  char labels[kRowsPerPage][lib::kMaxName + 1] = {};
  int count = 0;
  for (int i = 0; i < kRowsPerPage && model.topRow + i < rows; ++i) {
    const int row = model.topRow + i;
    const int disk = diskForRow(model, row);
    if (disk < 0) {
      items[count].label = "APPLESOFT BASIC";
      items[count].subtitle = "NO DISK: THE ] PROMPT";
      items[count].value = model.basicHasState ? "RESUME" : nullptr;
    } else {
      const lib::Disk& d = model.library->disks[disk];
      stemOf(d.name, labels[count], sizeof(labels[count]));
      items[count].label = labels[count];
      // A disk in a folder says which: "Disk 1" alone does not tell one
      // game's first disk from another's.
      if (d.folder >= 0 && d.folder < model.library->folderCount) {
        items[count].subtitle = model.library->folders[d.folder];
      }
      if (!model.hasDiskRom) {
        // Shown greyed rather than hidden, so the list says what it is
        // waiting for instead of looking empty.
        items[count].enabled = false;
        items[count].value = "NEEDS DISK ROM";
      } else if (!model.swapping && d.hasState) {
        items[count].value = "RESUME";
      }
    }
    items[count].actionValue = static_cast<int16_t>(row);
    ++count;
  }

  fui::ListProps list;
  list.items = items;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = -1;
  list.action = ActionLibraryRow;
  screen.list(list, 0, fui::LayoutAnchor::Top);
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  chrome(screen, model.title != nullptr && model.title[0] != '\0' ? model.title : "APPLE II");

  constexpr int n = static_cast<int>(MenuRow::Count);
  fui::ListItem rows[n] = {};
  const auto row = [&](const MenuRow which) -> fui::ListItem& {
    fui::ListItem& item = rows[static_cast<int>(which)];
    item.actionValue = static_cast<int16_t>(which);
    return item;
  };
  row(MenuRow::Resume).label = "RESUME";
  row(MenuRow::SwapDisk).label = "SWAP DISK";
  row(MenuRow::SwapDisk).subtitle = "FOR THE NEXT DISK OF A GAME";
  // Disabled rather than removed, so the menu keeps its shape.
  row(MenuRow::SwapDisk).enabled = model.hasDisk;
  row(MenuRow::Reset).label = "RESET";
  row(MenuRow::Reset).subtitle = "CTRL-RESET: STOPS THE PROGRAM, KEEPS MEMORY";
  row(MenuRow::Restart).label = "RESTART";
  row(MenuRow::Restart).subtitle = "POWER OFF AND ON: BOOTS THE DISK AGAIN";
  row(MenuRow::Quit).label = "QUIT";
  row(MenuRow::Quit).subtitle = "SAVES WHERE YOU ARE, THEN BACK TO THE DISKS";
  row(MenuRow::EndGame).label = "END GAME";
  row(MenuRow::EndGame).subtitle = "BACK TO THE DISKS; NEXT TIME IT STARTS OVER";

  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(n);
  list.selectedIndex = 0;
  list.action = ActionMenuRow;
  const int16_t height = static_cast<int16_t>(n * toybox::kRowHeight + (n - 1) * toybox::kGutter / 2 + toybox::kGutter);
  screen.list(list, height, fui::LayoutAnchor::Bottom);
}

}  // namespace a2ui
