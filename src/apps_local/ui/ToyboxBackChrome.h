#pragma once

// The header band with a back chevron in it, as GAME BOY's toyboxChrome wears
// it (src/apps_local/gameboy/GameBoyScreens.cpp). Shared by the CrossNext ports
// (2048, Othello, The Intercept) rather than copied into each, because all
// three want exactly this and nothing else from it.
//
// The chevron routes `backAction`; the app maps that to the same door as the
// Back key, which ends in shelf::leave() at the top level. Swipe and the Back
// key still work. The chevron is for when a tap is easier, and in the emulator
// it is the only way out.

#include "ToyboxIcons.h"
#include "ToyboxScreen.h"

namespace toybox {

// The chevron alone, for an app that builds its own header props. It routes
// nothing itself: headerBand() records its box and the tap arrives as
// Button::Back, which every app already handles. That is what the shelf's apps
// use, so the chevron and the swipe can never lead to different places.
inline void addHeaderBack(freeink::ui::HeaderProps& header) {
  namespace fui = freeink::ui;
  fui::StyleSet back;
  back.explicitlySet = true;
  back.normal.background = fui::Paint::solid(fui::Color::Black);
  back.normal.foreground = fui::Paint::solid(fui::Color::White);
  back.normal.border = fui::Paint::solid(fui::Color::White);
  back.normal.borderWidth = kHairline;
  back.selected = back.normal;
  back.focused = back.normal;
  back.active = back.normal;
  header.leadingIcon = fui::bitmapFromIcon(icon_wiki_back_32);
  header.leadingAction = kHeaderBack;
  header.leadingStyles = back;
  header.leadingRadius = kPillRadius / 2;
}

inline void backChrome(Screen& screen, const char* title, const freeink::ui::ActionId backAction,
                       const char* rightLabel = nullptr) {
  namespace fui = freeink::ui;
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  // rightLabel is drawn with subtitleText, and the theme's default is black on
  // the black band. See GameBoyScreens' toyboxChrome.
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  fui::StyleSet back;
  back.explicitlySet = true;
  back.normal.background = fui::Paint::solid(fui::Color::Black);
  back.normal.foreground = fui::Paint::solid(fui::Color::White);
  back.normal.border = fui::Paint::solid(fui::Color::White);
  back.normal.borderWidth = kHairline;
  back.selected = back.normal;
  back.focused = back.normal;
  back.active = back.normal;
  header.leadingIcon = fui::bitmapFromIcon(icon_wiki_back_32);
  header.leadingAction = backAction;
  header.leadingStyles = back;
  header.leadingRadius = kPillRadius / 2;
  absoluteChrome(screen);
  headerBand(screen, header);
  screen.insetContent(fui::Insets{kGutter * 3, kMargin, kMargin, kMargin});
}

}  // namespace toybox
