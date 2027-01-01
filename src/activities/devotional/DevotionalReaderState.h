#pragma once

#include <DevotionalCalendar.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

// What EpubReaderActivity keeps while it shows the daily devotional.
struct DevotionalReaderState {
  devotional::DayMap days;
  int year = 0;            // of the open file
  devotional::Date today;  // year 0: the clock is not set
  std::vector<devotional::YearFile> files;
  bool shown = false;
  std::string openedDate;  // saved once today's page shows
  // A move to another page or entry, for sync.
  bool moved = false;
  int64_t movedAt = 0;
  // The first move is saved once its page shows, so a crash or an empty battery cannot hide it from sync.
  bool firstMoveSaved = false;
  std::atomic<bool> moveDrawn{false};
  // A menu action waiting for the page to be drawn again.
  int deferredAction = -1;
  std::atomic<bool> drawn{false};
};
