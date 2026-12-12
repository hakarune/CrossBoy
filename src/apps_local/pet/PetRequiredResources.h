#pragma once

#include "PetStrings.h"
#include "PetDashboard.h"
#include "kit/FitText.h"

// CrossBoy: shown instead of PET whenever a required pack under /apps/pet-v2/
// is missing, unreadable or the wrong version. Nothing is loaded or saved
// while it is up, so a card without the art never touches the pet's state.
namespace petres {
inline void build(toybox::Screen& screen, const char* folder, freeink::ui::ActionId back,
                  freeink::ui::ButtonProps& button) {
  namespace fui = freeink::ui;
  const auto body = screen.body();
  petfit::draw(screen.target(), fui::makeRect(body.x + 16, body.y + 20, body.width - 32, 60),
                "ART PACK MISSING", petpixel::kBody, 2, fui::TextAlign::Center);
  petfit::draw(screen.target(),
                fui::makeRect(body.x + 20, body.y + 96, body.width - 40, std::min(180, int(body.height) - 230)),
                "PET draws its companion from an art pack on the microSD card, and it is not "
                "there. Copy the apps/pet-v2 folder from CrossNext-Resources.zip to /apps/pet-v2/ "
                "on the card, then open PET again. Your pet and its saves are kept.", petpixel::kSmall, 12, fui::TextAlign::Center);
  petdash::text(screen, fui::makeRect(body.x + 20, body.bottom() - 122, body.width - 40, 40), folder);
  button = {};
  button.label = "BACK";
  button.text.font = petpixel::kBody;
  button.text.align = fui::TextAlign::Center;
  button.styles = petpixel::buttonStyles();
  button.action = back;
  screen.button(button, fui::makeRect(body.x + 20, body.bottom() - 64, body.width - 40, 52));
}
}  // namespace petres
