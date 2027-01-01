#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <vector>

#include "ReadingPlan.h"

// Which readings of a plan are done. See docs/reading-plan-format.md.
namespace readingplan {

class Progress {
 public:
  bool isDone(Key key) const;
  // Every passage of a finished reading counts as read.
  bool isPassageRead(const Reading& reading, int passage) const;
  // Marks one passage read, and the reading done once all of them are. True when something changed.
  bool finishPassage(const Reading& reading, int passage);
  // Checking a reading off by hand, or undoing that, which also forgets the passages read.
  void setDone(Key key, bool done);

  // The first passage still to read, or the first one when the reading is done.
  int nextPassage(const Reading& reading) const;
  // The first reading in the plan that is not done, or -1.
  int firstUnread(const Plan& plan) const;
  int countDone(const Plan& plan) const;

  // Sunday and festival readings, by date. They never count as overdue.
  bool isLessonDone(int32_t day) const;
  void setLessonDone(int32_t day, bool done);

  // The Sunday that week 1 begins on, or -1 before the plan is first opened.
  int32_t start = -1;

  void write(JsonDocument& doc) const;
  // False for a file this firmware cannot read, which must then not be overwritten.
  bool read(JsonVariantConst doc);

 private:
  struct Entry {
    Key key;
    uint8_t passages = 0;  // bit per passage read, while the reading is not done
    bool done = false;
  };
  const Entry* find(Key key) const;
  Entry& at(Key key);

  // By key. Readings the plan no longer has are kept.
  std::vector<Entry> entries;
  std::vector<int32_t> lessons;  // in order
};

}  // namespace readingplan
