#pragma once

#include <PlanGuide.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// What EpubReaderActivity keeps while a Bible is open for a reading of the plan.
struct PlanReaderState {
  std::unique_ptr<readingplan::Guide> guide;
  readingplan::Key key;
  int passage = 0;
  std::vector<readingplan::Range> ranges;  // one per passage, in the open Bible
  // Text offsets of a passage that starts or ends inside a chapter. `end` is where the next verse starts.
  std::optional<uint32_t> start;
  std::optional<uint32_t> end;
  // The last passage was finished, so the loop shows the closing screen.
  std::atomic<bool> finished{false};
  bool saveFailed = false;

  const readingplan::Range& range() const { return ranges[passage]; }
};
