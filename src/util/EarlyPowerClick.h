#pragma once

#include <cstdint>

#include "PowerButtonClickInput.h"

// Tells whether a power click may come from a press made before the screen was ready. A click can be
// reported well after its press: on release, or once the wait for a second click is over.
class EarlyPowerClick {
 public:
  // Call once for every input update. `held` is also true in the update that reports the release.
  bool update(const uint32_t now, const bool ready, const bool held) {
    early = held && (early || !ready);
    if (early) {
      earlyAt = now;
      waiting = true;
    } else if (now - earlyAt > WAIT_MS) {
      waiting = false;
    }
    return waiting;
  }

 private:
  // Longer than the wait for a second click, which ends at the first update after it.
  static constexpr uint32_t WAIT_MS = PowerButtonClickInput::DOUBLE_CLICK_MS + 100;
  bool early = false;
  bool waiting = false;
  uint32_t earlyAt = 0;
};
