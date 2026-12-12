#pragma once

// FREECELL on screen. Freestanding builders over a plain model, portrait only:
// eight columns need the panel's height for their fans.

#include "../ui/ToyboxScreen.h"
#include "FreeCellCore.h"

namespace freecellui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionBack = 1,
  ActionMenuRow = 2,
  // The whole table, cells and foundations included, as ONE rect: the
  // activity finds the place with placeAt().
  ActionBoard = 3,
  ActionUndo = 4,
  ActionNewDeal = 5,
  ActionDone = 6,
};

enum class View : uint8_t { Menu, Board, HowTo, Result };
enum class MenuRow : int { Play = 0, NewDeal, HowTo, Count };

struct Model {
  const freecell::Board* board = nullptr;
  View view = View::Menu;
  int selectedPlace = -1;  // the picked cards: a place and how many
  int selectedCount = 0;
  const char* message = nullptr;
  bool saveFailed = false;
};

struct Geometry {
  fui::Rect area;    // the board's one target
  fui::Rect status;  // the line beside UNDO
  fui::Rect undo;
  int16_t left = 0;
  int16_t pitch = 0;
  int16_t cardW = 0;
  int16_t cardH = 0;
  int16_t topY = 0;
  int16_t cascadeY = 0;
  int16_t cascadeBottom = 0;
};

Geometry geometry(const fui::DeviceContext& device);
// How far apart a cascade of `height` cards fans.
int16_t fanStep(const Geometry& g, int height);
// The rect of the card at `index` in `cascade`, or of a cell or foundation
// (index ignored).
fui::Rect cardRect(const Geometry& g, int place, int index, int height);

struct Hit {
  int place = -1;
  int index = -1;  // a cascade's card, -1 for its empty space or another place
};
Hit placeAt(const Geometry& g, const freecell::Board& board, int x, int y);

void build(toybox::Screen& screen, const Model& model);

}  // namespace freecellui
