#pragma once

#include "../../ui/ToyboxScreen.h"
#include "../QuestCard.h"
#include "../QuestText.h"
#include "FitText.h"
#include "PixelMenu.h"

// The install notice, ported from CrossNext's RequiredResources (MIT). It must
// read even when the card holds no text pack -- that is one of the things it
// reports -- so each line falls back to fixed English.
namespace questresources {
inline const char* line(const char* translated, const char* english) {
  return questtext::loaded() && translated && *translated ? translated : english;
}
inline void build(toybox::Screen& screen, const char* folder, freeink::ui::ActionId back,
                  freeink::ui::ButtonProps& button) {
  namespace fui = freeink::ui;
  const auto body = screen.body();
  questfit::draw(screen.target(), fui::makeRect(body.x + 16, body.y + 20, body.width - 32, 60),
                 line(tr(STR_QUEST_RESOURCES_REQUIRED), "Reading Quest needs its files on the card."),
                 questpixel::kBody, 2, fui::TextAlign::Center);
  questfit::draw(screen.target(),
                 fui::makeRect(body.x + 20, body.y + 96, body.width - 40, std::min(180, int(body.height) - 230)),
                 line(nullptr,
                      "Build them with tools_local/quest/pack_sd.py from a CrossNext checkout and copy "
                      "the folder below to the card. See docs/apps/reading-quest.md."),
                 questpixel::kSmall, 12, fui::TextAlign::Center);
  questfit::draw(screen.target(), fui::makeRect(body.x + 20, body.bottom() - 122, body.width - 40, 40), folder,
                 questpixel::kBody, 2, fui::TextAlign::Center);
  button = {};
  button.label = line(tr(STR_QUEST_BACK), "Back");
  button.text.font = questpixel::kBody;
  button.text.align = fui::TextAlign::Center;
  button.styles = questpixel::buttonStyles();
  button.action = back;
  screen.button(button, fui::makeRect(body.x + 20, body.bottom() - 64, body.width - 40, 52));
}
}  // namespace questresources
