#include <gtest/gtest.h>

#include "util/EarlyPowerClick.h"

using Click = PowerButtonClickInput::Click;

namespace {

// Feeds both classes as the input manager and a screen do. The screen is ready at `readyAt`.
struct Screen {
  uint32_t readyAt = 0;
  PowerButtonClickInput clicks{};
  EarlyPowerClick guard{};
  Click seen = Click::None;

  // Holds the button from `from` until `to`, then returns at `until`.
  void press(const uint32_t from, const uint32_t to, const uint32_t until) {
    for (uint32_t now = from; now <= until; now += 10) {
      const bool pressed = now < to;
      const bool released = now == to;
      const Click click = clicks.update(now, pressed, released, now <= to ? now - from : 0);
      const bool early = guard.update(now, now >= readyAt, pressed || released);
      if (click != Click::None && !early && now >= readyAt) seen = click;
    }
  }
};

}  // namespace

TEST(EarlyPowerClick, DropsASingleClickReportedAfterTheScreenIsReady) {
  Screen screen{300};
  screen.press(0, 100, 2000);
  EXPECT_EQ(screen.seen, Click::None);
}

TEST(EarlyPowerClick, DropsAPressThatEndsAfterTheScreenIsReady) {
  Screen screen{50};
  screen.press(0, 200, 2000);
  EXPECT_EQ(screen.seen, Click::None);
}

TEST(EarlyPowerClick, DropsADoubleClickThatStartedEarly) {
  Screen screen{150};
  screen.press(0, 100, 290);
  screen.press(300, 400, 2000);
  EXPECT_EQ(screen.seen, Click::None);
}

TEST(EarlyPowerClick, KeepsClicksMadeOnceTheScreenIsReady) {
  Screen screen{0};
  screen.press(0, 100, 2000);
  EXPECT_EQ(screen.seen, Click::Single);

  Screen later{150};
  later.press(0, 100, 990);
  later.press(1000, 1100, 1290);
  later.press(1300, 1400, 3000);
  EXPECT_EQ(later.seen, Click::Double);
}
