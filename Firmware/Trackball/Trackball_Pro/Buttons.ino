#include "Config.h"

constexpr uint32_t BTN_DEBOUNCE_MS = 15;
constexpr uint32_t BTN_HOLD_MS     = 300;

struct DebouncedBtn {
  uint8_t pin;
  bool stable;
  bool lastRaw;
  uint32_t lastChangeMs;
  uint32_t pressStartMs;
  bool holdFired;
};

DebouncedBtn btnLL = {PIN_BTN_LL, false, false, 0, 0, false};
DebouncedBtn btnLR = {PIN_BTN_LR, false, false, 0, 0, false};
DebouncedBtn btnUL = {PIN_BTN_UL, false, false, 0, 0, false};
DebouncedBtn btnUR = {PIN_BTN_UR, false, false, 0, 0, false};

uint8_t macroPulseMask = 0;

void initButtons() {
  pinMode(PIN_BTN_LL, INPUT_PULLUP);
  pinMode(PIN_BTN_LR, INPUT_PULLUP);
  pinMode(PIN_BTN_UL, INPUT_PULLUP);
  pinMode(PIN_BTN_UR, INPUT_PULLUP);
}

bool pollSingleButton(DebouncedBtn &b, uint32_t now) {
  bool raw = (digitalRead(b.pin) == LOW);
  if (raw != b.lastRaw) b.lastChangeMs = now;
  if ((now - b.lastChangeMs) > BTN_DEBOUNCE_MS) b.stable = raw;
  b.lastRaw = raw;
  return b.stable;
}

uint8_t updateButtonsAndChords(uint32_t now) {
  static bool prevToggleChord = false;

  pollSingleButton(btnLL, now);
  pollSingleButton(btnLR, now);
  pollSingleButton(btnUL, now);

  uint8_t baseMask = 0;
  if (btnLL.stable) baseMask |= BTN_MASK_LEFT;
  if (btnLR.stable) baseMask |= BTN_MASK_RIGHT;
  if (btnUL.stable) baseMask |= BTN_MASK_MIDDLE;

  // Upper Right: Tap (<300 ms) = Forward, Hold (>=300 ms) = Back
  bool prevUR = btnUR.stable;
  bool currUR = pollSingleButton(btnUR, now);
  if (currUR && !prevUR) {
    btnUR.pressStartMs = now;
    btnUR.holdFired = false;
  } else if (currUR && !btnUR.holdFired && (now - btnUR.pressStartMs >= BTN_HOLD_MS)) {
    macroPulseMask |= BTN_MASK_BACK;
    btnUR.holdFired = true;
  } else if (!currUR && prevUR && !btnUR.holdFired) {
    macroPulseMask |= BTN_MASK_FORWARD;
  }

  // Evaluate raw physical mask (including UR held) for Chord / Layer triggers
  uint8_t physMask = baseMask | (currUR ? BTN_MASK_FORWARD : 0);

  bool toggleChord = (cfg.modeToggleMask != 0) && ((physMask & cfg.modeToggleMask) == cfg.modeToggleMask);
  if (toggleChord && !prevToggleChord) {
    is3DofActive = !is3DofActive;
    macroPulseMask = 0; // Cancel UR tap macro if UR was part of a toggle chord
    btnUR.holdFired = true;
  }
  prevToggleChord = toggleChord;

  bool panChord = (cfg.panModMask != 0) && ((physMask & cfg.panModMask) == cfg.panModMask);
  isPanModActive = panChord;
  if (panChord && currUR) {
    btnUR.holdFired = true; // Suppress UR tap/hold while holding Pan chord
  }

  // Suppress normal mouse clicks if a multi-button chord is actively matching
  bool suppressClicks = (toggleChord && (cfg.modeToggleMask & (cfg.modeToggleMask - 1)))
                     || (panChord && (cfg.panModMask & (cfg.panModMask - 1)));
  if (suppressClicks) return 0;

  uint8_t outMask = baseMask | macroPulseMask;
  macroPulseMask = 0;
  return outMask;
}
