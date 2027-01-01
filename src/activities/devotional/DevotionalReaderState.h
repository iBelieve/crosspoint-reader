#pragma once

#include <DevotionalCalendar.h>

// What EpubReaderActivity keeps while it shows the daily devotional.
struct DevotionalReaderState {
  devotional::DayMap days;
  int year = 0;  // 0: the clock is not set
  devotional::Day today;
  int todaySpine = -1;
  // The place last opened or synced. Leaving another one counts as a move for sync.
  bool placeKnown = false;
  int spine = 0;
  int page = 0;
};
