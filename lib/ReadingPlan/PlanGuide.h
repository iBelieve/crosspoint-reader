#pragma once

#include <vector>

#include "PlanProgress.h"
#include "PlanSchedule.h"
#include "ReadingPlan.h"

// A plan, its progress, and the Sundays beside it: what the plan screen shows and moves through.
namespace readingplan {

// The Sunday column. A Key with this day names the Sunday that its week ends on.
inline constexpr uint8_t SUNDAY = DAYS_PER_WEEK + 1;

struct Guide {
  Plan plan;
  Progress progress;
  std::vector<Lesson> lessons;  // Sundays only, by date
  DayNumber today = NO_DAY;     // NO_DAY without a clock

  // Fixes the start of the plan the first time it opens with a clock. True when it changed.
  bool begin();
  // Keeps a Sunday the plan reaches. A later line for the same date replaces the one before.
  void addLesson(const Lesson& lesson);

  int lastWeek() const;
  // The week that today is in, or 0 when unknown or before the plan starts.
  int currentWeek() const;
  // The Monday of a week. NO_DAY before the plan has a start.
  DayNumber dateOf(int week) const;
  // nullptr unless `key` is a Sunday with readings.
  const Lesson* lesson(Key key) const;
  bool has(Key key) const { return key.day == SUNDAY ? lesson(key) != nullptr : plan.find(key) >= 0; }

  int passageCount(Key key) const;
  const Passage& passage(Key key, int index) const;
  // True when the Bible has every passage of a reading.
  bool isIn(Key key, const bible::Index& index) const;
  bool isDone(Key key) const;
  void setDone(Key key, bool done);
  bool isPassageRead(Key key, int index) const;
  // The passage to read next, or the first one when everything is read.
  int nextPassage(Key key) const;
  // Call at the end of a passage. True when something changed.
  bool finishPassage(Key key, int index);

  int overdue() const { return countOverdue(plan, progress, currentWeek()); }
  // The Sunday readings from sundayToOpen(), or the first unread reading, or the last one.
  Key opening() const;
  // True when nothing is overdue and today's reading is done: any reading finished today, or the whole
  // week, which on a Sunday includes the Sunday readings. Without a clock, only when the whole plan is done.
  bool isUpToDate() const;
  bool allDone() const { return progress.firstUnread(plan) < 0; }

  // One cell on or back, or `from` at either end.
  Key step(Key from, int delta) const;
  // The same day `weeks` away, or the closest to it. Stops at the first and last week.
  Key stepWeek(Key from, int weeks) const;
};

// The first week to show so that `week` is visible with the week before it, when there is room.
int firstVisibleWeek(int week, int rows, int lastWeek);

}  // namespace readingplan
