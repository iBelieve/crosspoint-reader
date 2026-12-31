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
  std::vector<bible::Version> versions;
  bool versionsScanned = false;
  bible::CarriedVerse carried;
  bool moved = false;
  int64_t movedAt = 0;
  // A menu action waiting for the page to be drawn again.
  int deferredAction = -1;
  std::atomic<bool> drawn{false};
};
