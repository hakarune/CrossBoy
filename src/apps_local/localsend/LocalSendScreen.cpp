#include "LocalSendScreen.h"

#include <GfxRenderer.h>

#include <cstdio>
#include <string>

#include "LocalSendReceiver.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace localsend {

namespace {

constexpr int kListedFiles = 6;

void line(GfxRenderer& r, int font, int& y, const char* text, bool bold = false) {
  const auto& m = UITheme::getInstance().getMetrics();
  const int width = r.getScreenWidth() - m.contentSidePadding * 2;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const std::string fitted = r.truncatedText(font, text, width, style);
  r.drawText(font, m.contentSidePadding, y, fitted.c_str(), true, style);
  y += r.getLineHeight(font) + m.verticalSpacing;
}

}  // namespace

bool wantsScreen(const Receiver& receiver) {
  const auto p = receiver.phase();
  return p == Receiver::Phase::Asking || p == Receiver::Phase::Receiving || p == Receiver::Phase::Finished ||
         p == Receiver::Phase::Failed;
}

void drawScreen(GfxRenderer& renderer, const MappedInputManager& input, const Receiver& receiver, int y) {
  const auto& m = UITheme::getInstance().getMetrics();
  const Offer& offer = receiver.offer();
  char text[160];
  char size[24];
  y += m.verticalSpacing * 2;
  const char* back = "";
  const char* confirm = "";

  switch (receiver.phase()) {
    case Receiver::Phase::Asking: {
      line(renderer, UI_12_FONT_ID, y, "LocalSend", true);
      snprintf(text, sizeof(text), "%s wants to send:", offer.senderAlias[0] ? offer.senderAlias : "A device");
      line(renderer, UI_10_FONT_ID, y, text);
      formatBytes(offer.totalBytes, size, sizeof(size));
      snprintf(text, sizeof(text), "%d file%s, %s", offer.count, offer.count == 1 ? "" : "s", size);
      line(renderer, UI_10_FONT_ID, y, text, true);
      y += m.verticalSpacing;
      for (int i = 0; i < offer.count && i < kListedFiles; i++) {
        snprintf(text, sizeof(text), "%s  ->  %s/", offer.files[i].name,
                 *folderFor(offer.files[i].name) ? folderFor(offer.files[i].name) : "");
        line(renderer, SMALL_FONT_ID, y, text);
      }
      if (offer.count > kListedFiles) {
        snprintf(text, sizeof(text), "and %d more", offer.count - kListedFiles);
        line(renderer, SMALL_FONT_ID, y, text);
      }
      if (offer.skipped > 0) {
        snprintf(text, sizeof(text), "%d more over the %d-file limit will be skipped", offer.skipped, kMaxFiles);
        line(renderer, SMALL_FONT_ID, y, text);
      }
      back = "Decline";
      confirm = "Accept";
      break;
    }
    case Receiver::Phase::Receiving: {
      line(renderer, UI_12_FONT_ID, y, "Receiving", true);
      snprintf(text, sizeof(text), "From %s", offer.senderAlias);
      line(renderer, UI_10_FONT_ID, y, text);
      snprintf(text, sizeof(text), "File %d of %d", receiver.filesDone() + 1 > offer.count ? offer.count
                                                                                         : receiver.filesDone() + 1,
               offer.count);
      line(renderer, UI_10_FONT_ID, y, text);
      line(renderer, SMALL_FONT_ID, y, receiver.currentName());
      const int width = renderer.getScreenWidth() - m.contentSidePadding * 2;
      // Bytes, not files, so one big book still moves the bar. Scaled to KB so
      // the size_t arguments hold past 4 GB.
      GUI.drawProgressBar(renderer, Rect{m.contentSidePadding, y, width, m.progressBarHeight},
                          static_cast<size_t>(receiver.receivedBytes() / 1024),
                          static_cast<size_t>(offer.totalBytes / 1024 > 0 ? offer.totalBytes / 1024 : 1));
      y += m.progressBarHeight + m.verticalSpacing * 2;
      char done[24];
      formatBytes(receiver.receivedBytes(), done, sizeof(done));
      formatBytes(offer.totalBytes, size, sizeof(size));
      snprintf(text, sizeof(text), "%s of %s", done, size);
      line(renderer, SMALL_FONT_ID, y, text);
      back = "Stop";
      break;
    }
    case Receiver::Phase::Finished:
      line(renderer, UI_12_FONT_ID, y, "Transfer complete", true);
      snprintf(text, sizeof(text), "Received %d file%s from %s", receiver.filesDone(),
               receiver.filesDone() == 1 ? "" : "s", offer.senderAlias);
      line(renderer, UI_10_FONT_ID, y, text);
      if (*receiver.message()) line(renderer, SMALL_FONT_ID, y, receiver.message());
      confirm = "OK";
      break;
    case Receiver::Phase::Failed:
      line(renderer, UI_12_FONT_ID, y, "Transfer failed", true);
      line(renderer, UI_10_FONT_ID, y, receiver.message());
      if (receiver.filesDone() > 0) {
        snprintf(text, sizeof(text), "%d file%s arrived before it stopped.", receiver.filesDone(),
                 receiver.filesDone() == 1 ? "" : "s");
        line(renderer, SMALL_FONT_ID, y, text);
      }
      confirm = "OK";
      break;
    default:
      return;
  }
  const auto labels = input.mapLabels(back, confirm, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void drawIdleLine(GfxRenderer& renderer, const Receiver& receiver) {
  if (receiver.phase() != Receiver::Phase::Listening) return;
  const auto& m = UITheme::getInstance().getMetrics();
  const int y = renderer.getScreenHeight() - m.buttonHintsHeight - renderer.getLineHeight(SMALL_FONT_ID) -
                m.verticalSpacing * 2;
  char text[96];
  snprintf(text, sizeof(text), "LocalSend: %s", receiver.alias());
  renderer.drawCenteredText(SMALL_FONT_ID, y, text, true);
}

bool handleInput(MappedInputManager& input, Receiver& receiver) {
  using B = MappedInputManager::Button;
  switch (receiver.phase()) {
    case Receiver::Phase::Asking:
      if (input.wasReleased(B::Confirm)) {
        receiver.accept();
        return true;
      }
      if (input.wasReleased(B::Back)) {
        receiver.decline();
        return true;
      }
      return input.wasPressed(B::Back);
    case Receiver::Phase::Finished:
    case Receiver::Phase::Failed:
      if (input.wasReleased(B::Confirm) || input.wasReleased(B::Back)) {
        receiver.dismiss();
        return true;
      }
      return false;
    default:
      return false;
  }
}

}  // namespace localsend
