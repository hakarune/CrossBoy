// The apps' back chevron (toybox::addHeaderBack). It routes nothing itself:
// headerBand() records its box in HeaderBackTapTarget, and MappedInputManager
// reads a tap inside that box as Button::Back. So what has to hold is the
// recording -- the box is the chevron's, and a band without a chevron clears
// it, or the last screen's box would turn taps on the next one into Back.
// Included by test_ui.cpp after crossnexttest, for buildOn.

#include "../../src/apps_local/ui/ToyboxBackChrome.h"

namespace headerbacktest {

struct Band {
  bool back;
};

void buildBand(toybox::Screen& screen, const Band& band) {
  fui::HeaderProps header;
  header.title = "APP";
  // Every band carries the chevron unless it says otherwise (since
  // 2026-12-15), so "without" is a band that opts out.
  if (band.back) toybox::addHeaderBack(header);
  toybox::headerBand(screen, header, band.back);
}

void theChevronsBoxIsTheBackTarget() {
  HeaderBackTapTarget::clear();
  Rendered with;
  crossnexttest::buildOn<Band, buildBand>(with, device(), Band{true});
  CHECK(HeaderBackTapTarget::w > 0);
  // The recorded box is the chevron's visible button, inside the hit rect the
  // component registers for it (which reaches up to the band's top edge for
  // slop). MappedInputManager pads the recorded box by 12px on its own.
  bool inside = false;
  for (size_t i = 0; i < with.interactions.count(); ++i) {
    const auto& hit = with.interactions.data()[i];
    if (hit.action != toybox::kHeaderBack) continue;
    inside = HeaderBackTapTarget::x >= hit.rect.x && HeaderBackTapTarget::y >= hit.rect.y &&
             HeaderBackTapTarget::x + HeaderBackTapTarget::w <= hit.rect.x + hit.rect.width &&
             HeaderBackTapTarget::y + HeaderBackTapTarget::h <= hit.rect.y + hit.rect.height;
  }
  CHECK(inside);
  // And it is at the leading edge of the band, not somewhere in the body.
  CHECK(HeaderBackTapTarget::x < device().screen().width / 4);
  CHECK(HeaderBackTapTarget::y + HeaderBackTapTarget::h <= toybox::kChromeHeight);
}

void aBandWithoutOneClearsIt() {
  Rendered with;
  crossnexttest::buildOn<Band, buildBand>(with, device(), Band{true});
  CHECK(HeaderBackTapTarget::w > 0);
  Rendered without;
  crossnexttest::buildOn<Band, buildBand>(without, device(), Band{false});
  CHECK(HeaderBackTapTarget::w == 0);
}

void run() {
  theChevronsBoxIsTheBackTarget();
  aBandWithoutOneClearsIt();
  HeaderBackTapTarget::clear();
}

}  // namespace headerbacktest
