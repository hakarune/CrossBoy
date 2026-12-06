#pragma once

// Turbo mode's rules. Freestanding: no display, no storage, no renderer.
//
// Turbo drives the panel outside its normal limits for roughly 2-3x faster
// updates, and PLAN.md item 6 is explicit that it may shorten the screen's
// life. So the question this module answers is not "is turbo on" but **"may
// turbo be driving the panel right now"**, and the answer has to be NO
// everywhere except one screen of one app.
//
// It is a state machine rather than a bool because there are six ways out of
// the emulator screen -- quit, menu, sleep, low battery, a crash, an OTA
// starting -- and a bool needs every one of them to remember to clear it. Here
// the only thing that can make `driving()` true is being told the emulator
// screen is live, and every other transition drops it.
//
// Four facts it keeps apart, which a single flag conflates:
//
//   * SUPPORTED: this panel is one turbo was validated on. A hardware fact,
//     set once at boot, never changed.
//   * ENABLED: the player's saved preference.
//   * ACKNOWLEDGED: the player has seen the warning once. PLAN.md asks for a
//     confirm dialog the first time it is turned on, which means the
//     preference and the acknowledgement are two different things.
//   * DRIVING: the panel is being driven in turbo AT THIS MOMENT. Only ever
//     true on the emulator screen, and the only one of the four the display
//     driver is told about.

#include <cstdint>

namespace gameboy {

// The panel turbo was validated on: UC8279, variant 0x68. Ink-boy's
// `fastRefreshValidated()`. Any other controller or variant keeps stock
// timings, and the settings row says which panel it found so the refusal is
// legible rather than mysterious.
constexpr uint8_t kValidatedVariant = 0x68;

// Why turbo is not available, so one enum answers the settings row's whole
// question instead of the row re-deriving it.
enum class TurboAvailability : uint8_t {
  Available,
  // The panel is not the validated one. The row is drawn greyed with the
  // controller and variant in it.
  UnsupportedPanel,
};

class Turbo {
 public:
  // Boot. PLAN.md: turbo is reset at boot NO MATTER WHAT, so a crash mid-game
  // can never leave the reader in turbo. That is this constructor plus the fact
  // that `driving_` starts false and nothing persists it.
  Turbo() = default;

  // The panel, learned once at boot. `supported` is the caller's reading of the
  // controller and variant; the label is carried only so the settings row can
  // say what it found.
  void setPanel(const bool supported, const char* label) {
    supported_ = supported;
    label_ = label;
  }

  bool panelSupported() const { return supported_; }
  const char* panelLabel() const { return label_; }

  TurboAvailability availability() const {
    return supported_ ? TurboAvailability::Available : TurboAvailability::UnsupportedPanel;
  }

  // The player's saved preference, restored from settings. Restoring it does
  // NOT start driving: that needs the emulator screen.
  //
  // An enabled preference on an unsupported panel is dropped rather than kept,
  // so a card moved between two readers cannot silently arm turbo on the one
  // that was never validated.
  void restore(const bool enabled, const bool acknowledged) {
    acknowledged_ = acknowledged;
    enabled_ = enabled && supported_;
  }

  bool enabled() const { return enabled_; }
  bool acknowledged() const { return acknowledged_; }

  // Whether asking to turn turbo on should raise the confirm dialog first.
  // True only when it would actually be turned ON, on a panel that supports
  // it, and the warning has not been seen. Turning it OFF never asks.
  bool needsConfirmation() const { return supported_ && !enabled_ && !acknowledged_; }

  // The player asked to change the setting. Returns what the caller should do.
  enum class Request : uint8_t {
    // Nothing happened: the panel does not support it.
    Refused,
    // Raise the confirm dialog; call confirm() or cancel() with the answer.
    NeedsConfirmation,
    Enabled,
    Disabled,
  };

  Request toggle() {
    if (!supported_) return Request::Refused;
    if (enabled_) {
      enabled_ = false;
      // Turning it off stops driving immediately, wherever we are. There is no
      // path where the player turns turbo off and the panel keeps running in
      // it.
      driving_ = false;
      return Request::Disabled;
    }
    if (!acknowledged_) return Request::NeedsConfirmation;
    enabled_ = true;
    return Request::Enabled;
  }

  // [Enable] on the confirm dialog. Acknowledging is permanent -- the warning
  // is shown once, not every time -- and it is only recorded when the panel
  // supports turbo, so a dialog raised in error cannot silence a later one.
  void confirm() {
    if (!supported_) return;
    acknowledged_ = true;
    enabled_ = true;
  }

  // [Cancel]. The warning counts as SEEN but the setting stays off: PLAN.md
  // asks for the dialog the first time it is turned on, and a player who read
  // it and said no has read it.
  void cancel() {
    if (!supported_) return;
    acknowledged_ = true;
    enabled_ = false;
  }

  // --- the only thing the display driver is told --------------------------

  // Whether the panel may be driven in turbo right now.
  bool driving() const { return driving_; }

  // The emulator screen is live. The ONLY transition that can start driving,
  // and it still needs the panel and the preference to agree.
  void enterGameScreen() { driving_ = supported_ && enabled_; }

  // Every way out of the emulator screen, named so a reader can check the list
  // against PLAN.md's: quit, the in-game menu, sleep, low battery, a crash, and
  // an OTA starting. They all do the same thing, and that is the point -- there
  // is one exit, called from six places, rather than six places each
  // remembering to clear a flag.
  void leaveGameScreen() { driving_ = false; }

  // Deliberate aliases, so a call site reads as the reason it fires. They are
  // all leaveGameScreen(); host-tests/gameboy asserts that each one really does
  // stop the driving, so a future change that makes one of them different
  // fails rather than silently leaving turbo on.
  void onQuit() { leaveGameScreen(); }
  void onMenuOpened() { leaveGameScreen(); }
  void onSleep() { leaveGameScreen(); }
  void onLowBattery() { leaveGameScreen(); }
  void onCrash() { leaveGameScreen(); }
  void onOtaStart() { leaveGameScreen(); }

 private:
  bool supported_ = false;
  const char* label_ = "";
  bool enabled_ = false;
  bool acknowledged_ = false;
  // NOT persisted anywhere, which is what makes the boot reset structural: a
  // fresh Turbo is never driving, so a crash mid-game cannot carry it over.
  bool driving_ = false;
};

// The warning, PLAN.md's wording. A constant so the dialog and its test cannot
// disagree about what the player was told.
constexpr const char* kTurboWarning =
    "Turbo drives the screen outside its normal limits for about 2-3x faster "
    "updates. It may shorten the screen's life. Use it for games only.";

}  // namespace gameboy
