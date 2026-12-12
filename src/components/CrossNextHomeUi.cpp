#include "CrossNextHomeUi.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <utility>

#include "../apps_local/Shelf.h"  // fork-local seam
#include "UITheme.h"
#include "icons/blocks.h"
#include "icons/book.h"
#include "icons/folder.h"
#include "icons/library.h"
#include "icons/settings2.h"
#include "icons/shelfIcons.h"
#include "icons/transfer.h"
#include "util/BookProgress.h"

namespace fui = freeink::ui;
namespace hs = homestyles;

CrossNextHomeUi::CrossNextHomeUi(GfxRenderer& renderer, const hs::Style style)
    : CoverHomeUi(renderer), coverCache(renderer), renderer(renderer), style(style) {}

int CrossNextHomeUi::maxBooks() const { return style == hs::Style::Bookshelf ? hs::kShelfBooks : hs::kMaxBooks; }

void CrossNextHomeUi::begin(const std::vector<RecentBook>& recent, const SlotTab slot, bool) {
  books = &recent;
  bookCount = std::min<int>(recent.size(), maxBooks());
  for (int n = 0; n < bookCount; ++n) {
    rows[n].title = recent[n].title.c_str();
    rows[n].author = recent[n].author.c_str();
    rows[n].progress = loadBookProgress(recent[n].path);
  }
  // Menu order, so a dock item's value is the index HomeActivity dispatches.
  dockCount = 0;
  const auto add = [this](const char* label, const char* brief, const hs::DockIcon icon) {
    if (dockCount < hs::kMaxDock) dock[dockCount++] = hs::DockItem{label, brief, icon};
  };
  add(tr(STR_BROWSE_FILES), tr(STR_HOME_FILES), hs::DockIcon::Files);
  add(tr(STR_LIBRARY), tr(STR_LIBRARY), hs::DockIcon::Library);
  if (slot == SlotTab::PLUGINS) add(tr(STR_PLUGINS), tr(STR_PLUGINS), hs::DockIcon::Plugins);
  if (slot == SlotTab::OPDS) add(tr(STR_OPDS_BROWSER), "OPDS", hs::DockIcon::Opds);
  add(tr(STR_FILE_TRANSFER), tr(STR_HOME_TRANSFER), hs::DockIcon::Transfer);
  add(tr(STR_SETTINGS_TITLE), tr(STR_SETTINGS_TITLE), hs::DockIcon::Settings);
  // fork-local seam: the shelf's folders (GAMES, APPS) follow, exactly as
  // the classic home appends them; HomeActivity sends these to openFolder().
  for (int i = 0; i < shelf::folderCount(); ++i) {
    const auto& folder = shelf::folders()[i];
    add(folder.title, folder.title, folder.icon == UIIcon::Games ? hs::DockIcon::Games : hs::DockIcon::Apps);
  }
  if (!recent.empty()) coverCache.begin();
  resetUi();
  app.on(hs::kSelect, &CrossNextHomeUi::onAction, this);
  app.setScreen(&CrossNextHomeUi::screenFn, this);
  refreshCoverPaths();
}

void CrossNextHomeUi::refreshCoverPaths() {
  coverCache.invalidate();
  for (int n = 0; n < bookCount; ++n) {
    coverPaths[n] =
        thumbHeight > 0 ? UITheme::getCoverThumbPath((*books)[n].coverBmpPath, thumbHeight) : std::string();
  }
}

void CrossNextHomeUi::setSelection(const int selection) {
  selected = selection;
  focus = hs::focusFor(selection, bookCount, focus);
}

bool CrossNextHomeUi::takeThumbHeightChanged() { return std::exchange(thumbHeightChanged, false); }

void CrossNextHomeUi::onAction(const fui::ActionEvent& event, void* user) {
  auto& self = *static_cast<CrossNextHomeUi*>(user);
  self.pending = event.value;
  self.app.clearTapFlash();
}

int CrossNextHomeUi::selectedAction(const MappedInputManager& input) {
  pending = -1;
  const auto touch = routeTouch(input);
  return touch.snap.touchReleased ? pending : -1;
}

void CrossNextHomeUi::screenFn(UiScreen& screen, void* user) { static_cast<CrossNextHomeUi*>(user)->draw(screen); }

void CrossNextHomeUi::paintIcon(const fui::Rect rect, const hs::DockIcon icon, const bool inverted) const {
  static constexpr const uint8_t* BITMAPS[] = {FolderIcon,    LibraryIcon,    BlocksIcon,     BookIcon,
                                               TransferIcon,  Settings2Icon,  ShelfGamesIcon, ShelfAppsIcon};
  const uint8_t* bits = BITMAPS[static_cast<int>(icon)];
  // GfxRenderer::drawIcon's layout (32px, bit 0 = ink), in either ink, so a
  // selected dock item can draw white on its black chip.
  constexpr int SIZE = 32;
  const int x = rect.x + (rect.width - SIZE) / 2;
  const int y = rect.y + (rect.height - SIZE) / 2;
  for (int row = 0; row < SIZE; ++row) {
    for (int col = 0; col < SIZE; ++col) {
      if (((bits[row * (SIZE / 8) + (col >> 3)] >> (7 - (col & 7))) & 1) == 0) {
        renderer.drawPixel(x + (SIZE - 1 - row), y + col, !inverted);
      }
    }
  }
}

void CrossNextHomeUi::draw(UiScreen& screen) {
  coverCache.prepare();
  const auto& theme = screen.theme();
  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true);
  const int side = std::max<int>(safe.x, BoardConfig::ACTIVE.cornerRadius) + 8;
  const int right = std::min(safe.x + safe.width, renderer.getScreenWidth() - static_cast<int>(BoardConfig::ACTIVE.cornerRadius)) - 8;
  const int top = metrics.topPadding + metrics.batteryBarHeight + theme.spaceSm;
  const fui::Rect body = fui::makeRect(side, top, right - side, safe.y + safe.height - 8 - top);

  hs::Model model;
  model.style = style;
  model.books = rows.data();
  model.bookCount = bookCount;
  model.dock = dock.data();
  model.dockCount = dockCount;
  model.selected = selected;
  model.focus = focus;
  model.continueLabel = tr(STR_CONTINUE_READING);
  model.emptyTitle = tr(STR_NO_OPEN_BOOK);
  model.emptyHelp = tr(STR_START_READING);
  model.shelfTitle = tr(STR_THEME_BOOKSHELF);
  model.titleFont = theme.titleText.font;
  model.bodyFont = theme.bodyText.font;
  model.smallFont = theme.smallText.font;
  model.user = this;
  model.cover = [](fui::DrawTarget&, const fui::Rect rect, const int book, void* user) {
    auto& self = *static_cast<CrossNextHomeUi*>(user);
    if (book >= 0 && book < self.bookCount) self.coverCache.paint(rect, book, self.coverPaths[book]);
  };
  model.icon = [](fui::DrawTarget&, const fui::Rect rect, const hs::DockIcon icon, const bool inverted, void* user) {
    static_cast<CrossNextHomeUi*>(user)->paintIcon(rect, icon, inverted);
  };

  const hs::Layout layout = hs::layout(screen.target(), body, model);
  // One generation height for every book: the largest cover drawn, plus a
  // little bleed (as Cover Grid) so the art's nudge never exposes an edge.
  // Smaller covers show the middle of the same thumb.
  const int height = std::max(1, layout.coverHeight + 8);
  if (layout.coverHeight > 0 && thumbHeight != height) {
    thumbHeight = height;
    thumbHeightChanged = true;
    refreshCoverPaths();
  }
  hs::build(screen.frame(), model, layout);
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.batteryBarHeight}, nullptr);
}
