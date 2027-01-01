#pragma once

#include <Epub/ChapterExcerpt.h>
#include <PlanGuide.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

// What EpubReaderActivity keeps while a Bible is open for a reading of the plan.
struct PlanReaderState {
  std::unique_ptr<readingplan::Guide> guide;
  readingplan::Key key;
  int passage = 0;
  std::vector<readingplan::Range> ranges;  // one per passage, in the open Bible
  // The part of chapter `excerptSpine` that belongs to the passage, with the chapter's date.
  ChapterExcerpt excerpt;
  int excerptSpine = -1;
  // The last passage was finished, so the loop shows the closing screen.
  std::atomic<bool> finished{false};
  bool saveFailed = false;

  const readingplan::Range& range() const { return ranges[passage]; }
};
