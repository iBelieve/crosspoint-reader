#pragma once

#include <BibleIndex.h>
#include <BibleRules.h>

#include <atomic>
#include <cstdint>
#include <vector>

// What EpubReaderActivity keeps while it shows a Bible.
struct BibleReaderState {
  bible::Index index;
  bool hideVerses = false;
  bool inPlan = false;  // open for a reading of the plan, which keeps its own place
  std::vector<bible::Version> versions;
  bool versionsScanned = false;
  bible::CarriedVerse carried;
  bool placeCarried = false;  // the place came from another version and is not saved for this one yet
  bool moved = false;
  int64_t movedAt = 0;
  // The first move is saved once its page shows, so a crash or an empty battery cannot hide it from sync.
  bool firstMoveSaved = false;
  std::atomic<bool> moveDrawn{false};
  // A menu action waiting for the page to be drawn again.
  int deferredAction = -1;
  std::atomic<bool> drawn{false};
};
