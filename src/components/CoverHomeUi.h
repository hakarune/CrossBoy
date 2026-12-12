#pragma once

#include <cstdint>
#include <vector>

#include "RecentBooksStore.h"
#include "UiAppHost.h"

class MappedInputManager;

// fork-local: what HomeActivity needs from a cover-driven home (Cover Grid and
// the CrossNext appearances). Selection is Home's flat selector: books first,
// then the menu items, then the shelf's folders.
class CoverHomeUi : public UiAppHost {
 public:
  // What the library slot opens; NONE hides it.
  enum class SlotTab : uint8_t { NONE, PLUGINS, OPDS };
  // selectedAction() results that step the book on the card instead of
  // opening anything (the carousel arrows and side covers).
  static constexpr int kPreviousBook = -2;
  static constexpr int kNextBook = -3;

  using UiAppHost::UiAppHost;
  virtual ~CoverHomeUi() = default;

  virtual void begin(const std::vector<RecentBook>& books, SlotTab slotTab, bool hasContinueReading) = 0;
  virtual void refreshCoverPaths() = 0;
  virtual void setSelection(int selection) = 0;
  // A released tap's selector index, kPreviousBook/kNextBook, or -1.
  virtual int selectedAction(const MappedInputManager& input) = 0;
  // Exact generation height, shared by every slot and recorded during draw.
  virtual int thumbHeightFor() const = 0;
  virtual bool takeThumbHeightChanged() = 0;
  virtual int maxBooks() const = 0;
  // Whether empty slots are topped up from the library index.
  virtual bool fillsFromLibrary() const = 0;
  // The book on the card, for the carousel arrows.
  virtual int focusedBook() const { return 0; }
};
