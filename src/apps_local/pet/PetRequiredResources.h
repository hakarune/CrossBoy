#pragma once

#include "PetStrings.h"
#include "PetDashboard.h"
#include "kit/FitText.h"

namespace petres {
inline void build(toybox::Screen& screen, const char* folder, freeink::ui::ActionId back,
                  freeink::ui::ButtonProps& button) {
  namespace fui = freeink::ui;
  const auto body = screen.body();
  petfit::draw(screen.target(), fui::makeRect(body.x + 16, body.y + 20, body.width - 32, 60),
                PET_TR(PSTR_QUEST_RESOURCES_REQUIRED), petpixel::kBody, 2, fui::TextAlign::Center);
  petfit::draw(screen.target(),
                fui::makeRect(body.x + 20, body.y + 96, body.width - 40, std::min(180, int(body.height) - 230)),
                PET_TR(PSTR_APP_RESOURCES_COPY), petpixel::kSmall, 12, fui::TextAlign::Center);
  petdash::text(screen, fui::makeRect(body.x + 20, body.bottom() - 122, body.width - 40, 40), folder);
  button = {};
  button.label = PET_TR(PSTR_QUEST_BACK);
  button.text.font = petpixel::kBody;
  button.text.align = fui::TextAlign::Center;
  button.styles = petpixel::buttonStyles();
  button.action = back;
  screen.button(button, fui::makeRect(body.x + 20, body.bottom() - 64, body.width - 40, 52));
}
}  // namespace petres
