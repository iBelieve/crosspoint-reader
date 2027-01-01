#pragma once

#include <DevotionalCalendar.h>

#include <atomic>
#include <cstdint>

// What EpubReaderActivity keeps while it shows the daily devotional.
struct DevotionalReaderState {
  devotional::DayMap days;
  int year = 0;  // 0: the clock is not set
  devotional::Day today;
  bool shown = false;
  // A move to another page or entry, for sync.
  bool moved = false;
  int64_t movedAt = 0;
  // The first move is saved once its page shows, so a crash or an empty battery cannot hide it from sync.
  bool firstMoveSaved = false;
  std::atomic<bool> moveDrawn{false};
};
