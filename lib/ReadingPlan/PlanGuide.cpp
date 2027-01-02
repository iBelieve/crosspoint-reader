#include "PlanGuide.h"

#include <algorithm>

namespace readingplan {

namespace {
DayNumber sundayIn(const Guide& guide, const int week) { return sundayOf(guide.dateOf(week)); }
}  // namespace

bool Guide::begin() {
  if (progress.start >= 0 || today == NO_DAY) return false;
  progress.start = startOfPlan(today);
  return true;
}

void Guide::addLesson(const Lesson& lesson) {
  if (progress.start < 0 || sundayOf(lesson.day) != lesson.day) return;
  const int week = weekOn(progress.start, lesson.day);
  if (week < 1 || week > lastWeek()) return;
  const auto place = std::lower_bound(lessons.begin(), lessons.end(), lesson.day,
                                      [](const Lesson& other, const DayNumber day) { return other.day < day; });
  if (place != lessons.end() && place->day == lesson.day) {
    *place = lesson;
  } else {
    lessons.insert(place, lesson);
  }
}

int Guide::lastWeek() const { return plan.count() == 0 ? 0 : plan.reading(plan.count() - 1).key.week; }

int Guide::currentWeek() const {
  if (progress.start < 0 || today == NO_DAY) return 0;
  return std::max(0, weekOn(progress.start, today));
}

DayNumber Guide::dateOf(const int week) const {
  return progress.start < 0 ? NO_DAY : mondayOfWeek(progress.start, week);
}

const Lesson* Guide::lesson(const Key key) const {
  if (key.day != SUNDAY || progress.start < 0) return nullptr;
  const DayNumber day = sundayIn(*this, key.week);
  const auto at = std::lower_bound(lessons.begin(), lessons.end(), day,
                                   [](const Lesson& other, const DayNumber wanted) { return other.day < wanted; });
  return at != lessons.end() && at->day == day ? &*at : nullptr;
}

int Guide::passageCount(const Key key) const {
  if (const Lesson* sunday = lesson(key)) return sunday->passageCount;
  const int index = plan.find(key);
  return index < 0 ? 0 : plan.reading(index).passageCount;
}

const Passage& Guide::passage(const Key key, const int index) const {
  if (const Lesson* sunday = lesson(key)) return sunday->passages[index];
  return plan.passage(plan.reading(plan.find(key)), index);
}

bool Guide::isIn(const Key key, const bible::Index& index) const {
  Range range;
  for (int i = 0; i < passageCount(key); ++i) {
    if (!resolvePassage(passage(key, i), index, range)) return false;
  }
  return true;
}

bool Guide::isDone(const Key key) const {
  return key.day == SUNDAY ? progress.isLessonDone(sundayIn(*this, key.week)) : progress.isDone(key);
}

void Guide::setDone(const Key key, const bool done) {
  if (key.day == SUNDAY) {
    progress.setLessonDone(sundayIn(*this, key.week), done);
  } else {
    progress.setDone(key, done, today);
  }
}

bool Guide::isPassageRead(const Key key, const int index) const {
  return key.day == SUNDAY ? isDone(key) : progress.isPassageRead(plan.reading(plan.find(key)), index);
}

int Guide::nextPassage(const Key key) const {
  return key.day == SUNDAY ? 0 : progress.nextPassage(plan.reading(plan.find(key)));
}

bool Guide::finishPassage(const Key key, const int index) {
  if (key.day != SUNDAY) return progress.finishPassage(plan.reading(plan.find(key)), index, today);
  // The passages of a Sunday are not tracked one by one, so the last one completes it.
  if (isDone(key) || index + 1 < passageCount(key)) return false;
  setDone(key, true);
  return true;
}

bool Guide::isUpToDate() const {
  if (allDone()) return true;
  if (today == NO_DAY || overdue() > 0) return false;
  if (progress.isDoneOn(today)) return true;
  const int week = currentWeek();
  if (week == 0 || countOverdue(plan, progress, week + 1) > 0) return false;
  const Key sunday{static_cast<uint8_t>(week), SUNDAY};
  return today != sundayOf(today) || !lesson(sunday) || isDone(sunday);
}

Key Guide::opening() const {
  if (progress.start >= 0 && today != NO_DAY) {
    const DayNumber sunday = sundayToOpen(plan, progress, progress.start, today);
    const int week = sunday == NO_DAY ? 0 : weekOn(progress.start, sunday);
    const Key key{static_cast<uint8_t>(week), SUNDAY};
    if (week > 0 && week <= lastWeek() && lesson(key)) return key;
  }
  const int unread = progress.firstUnread(plan);
  return plan.reading(unread < 0 ? plan.count() - 1 : unread).key;
}

Key Guide::step(const Key from, const int delta) const {
  const int direction = delta < 0 ? -1 : 1;
  constexpr int COLUMNS = SUNDAY;
  for (int at = from.week * COLUMNS + from.day - 1 + direction; at >= COLUMNS && at < (lastWeek() + 1) * COLUMNS;
       at += direction) {
    const Key key{static_cast<uint8_t>(at / COLUMNS), static_cast<uint8_t>(at % COLUMNS + 1)};
    if (has(key)) return key;
  }
  return from;
}

Key Guide::stepWeek(const Key from, const int weeks) const {
  const int week = std::clamp(from.week + weeks, 1, lastWeek());
  const Key target{static_cast<uint8_t>(week), from.day};
  if (week == from.week) return from;
  if (has(target)) return target;
  for (int distance = 1; distance < SUNDAY; ++distance) {
    for (const int day : {from.day - distance, from.day + distance}) {
      const Key near{static_cast<uint8_t>(week), static_cast<uint8_t>(day)};
      if (day >= 1 && day <= SUNDAY && has(near)) return near;
    }
  }
  // An empty week: go on to the closest reading.
  const Key near = step(target, weeks);
  return has(near) ? near : from;
}

int firstVisibleWeek(const int week, const int rows, const int lastWeek) {
  return std::clamp(week - (rows > 1 ? 1 : 0), 1, std::max(1, lastWeek - rows + 1));
}

}  // namespace readingplan
