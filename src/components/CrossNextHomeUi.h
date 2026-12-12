#pragma once

#include <array>
#include <string>
#include <vector>

#include "../apps_local/homestyles/HomeStylesScreen.h"
#include "CoverHomeUi.h"
#include "HomeCoverCache.h"

// fork-local: the device half of Home's CrossNext appearances. Layout and
// drawing are the freestanding builder in apps_local/homestyles (host-tested);
// this paints covers from the PSRAM cover cache Cover Grid already uses and
// icons from the theme's bitmaps.
class CrossNextHomeUi final : public CoverHomeUi {
 public:
  static_assert(homestyles::kMaxBooks <= HomeCoverCache::MAX_COVERS);
  CrossNextHomeUi(GfxRenderer& renderer, homestyles::Style style);
  void begin(const std::vector<RecentBook>& books, SlotTab slotTab, bool hasContinueReading) override;
  void refreshCoverPaths() override;
  void setSelection(int selection) override;
  int selectedAction(const MappedInputManager& input) override;
  int thumbHeightFor() const override { return thumbHeight > 0 ? thumbHeight : 400; }
  bool takeThumbHeightChanged() override;
  int maxBooks() const override;
  bool fillsFromLibrary() const override { return style == homestyles::Style::Bookshelf; }
  int focusedBook() const override { return focus; }

 private:
  static void screenFn(UiScreen& screen, void* user);
  static void onAction(const freeink::ui::ActionEvent& event, void* user);
  void draw(UiScreen& screen);
  void paintIcon(freeink::ui::Rect rect, homestyles::DockIcon icon, bool inverted) const;

  HomeCoverCache coverCache;
  GfxRenderer& renderer;
  const homestyles::Style style;
  const std::vector<RecentBook>* books = nullptr;
  std::array<std::string, homestyles::kMaxBooks> coverPaths;
  std::array<homestyles::Book, homestyles::kMaxBooks> rows{};
  std::array<homestyles::DockItem, homestyles::kMaxDock> dock{};
  int bookCount = 0;
  int dockCount = 0;
  int thumbHeight = 0;
  bool thumbHeightChanged = false;
  int selected = 0;
  int focus = 0;
  int pending = -1;
};
