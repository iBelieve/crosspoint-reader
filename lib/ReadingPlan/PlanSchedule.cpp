#include "PlanSchedule.h"

#include <chrono>
#include <cstdio>
#include <utility>

#include "PlanFields.h"

namespace readingplan {

namespace {
constexpr int WEEK = 7;

// 0 for Monday. January 1, 1970 was a Thursday.
int weekday(const DayNumber day) { return (day + 3) % WEEK; }

// -1 unless every character is a digit.
int digits(const std::string_view text) {
  int value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return -1;
    value = value * 10 + (c - '0');
  }
  return value;
}

std::string_view withoutReturn(std::string_view line) {
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  return line;
}
}  // namespace

DayNumber parseDate(const std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return NO_DAY;
  const int year = digits(text.substr(0, 4));
  const int month = digits(text.substr(5, 2));
  const int day = digits(text.substr(8, 2));
  if (year < 2000 || year > 2099 || month < 1 || day < 1) return NO_DAY;
  const std::chrono::year_month_day date{std::chrono::year(year), std::chrono::month(static_cast<unsigned>(month)),
                                         std::chrono::day(static_cast<unsigned>(day))};
  if (!date.ok()) return NO_DAY;
  return static_cast<DayNumber>(std::chrono::sys_days(date).time_since_epoch().count());
}

std::string dateText(const DayNumber day) {
  const std::chrono::year_month_day date{std::chrono::sys_days(std::chrono::days(day))};
  char text[32];
  snprintf(text, sizeof(text), "%04d-%02u-%02u", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
           static_cast<unsigned>(date.day()));
  return text;
}

DayNumber mondayOf(const DayNumber day) { return day - weekday(day); }

DayNumber sundayOf(const DayNumber day) { return mondayOf(day) + WEEK - 1; }

DayNumber startOfPlan(const DayNumber today) {
  constexpr int LAST_START_WEEKDAY = 2;  // Wednesday leaves five days
  return mondayOf(today) + (weekday(today) > LAST_START_WEEKDAY ? WEEK : 0);
}

int weekOn(const DayNumber start, const DayNumber today) { return (mondayOf(today) - start) / WEEK + 1; }

DayNumber mondayOfWeek(const DayNumber start, const int week) { return start + (week - 1) * WEEK; }

int countOverdue(const Plan& plan, const Progress& progress, const int week) {
  int count = 0;
  for (int i = 0; i < plan.count(); ++i) {
    const Key key = plan.reading(i).key;
    if (key.week >= week) break;
    if (!progress.isDone(key)) ++count;
  }
  return count;
}

DayNumber sundayToOpen(const Plan& plan, const Progress& progress, const DayNumber start, const DayNumber today) {
  const DayNumber sunday = sundayOf(today);
  const int week = weekOn(start, sunday);
  const bool opens =
      week > 0 && sunday - today <= 1 && !progress.isLessonDone(sunday) && countOverdue(plan, progress, week + 1) == 0;
  return opens ? sunday : NO_DAY;
}

bool isLectionaryHeader(const std::string_view line) { return withoutReturn(line) == "crosspoint-lectionary\t1"; }

bool parseLesson(std::string_view line, Lesson& lesson) {
  constexpr size_t FIRST_PASSAGE = 2;
  std::string_view fields[FIRST_PASSAGE + MAX_LECTIONARY_PASSAGES];
  line = withoutReturn(line);
  if (line.size() > MAX_LINE_BYTES || hasControlByte(line)) return false;
  const size_t count = splitFields(line, fields);
  if (count <= FIRST_PASSAGE || count > std::size(fields) || !isName(fields[1])) return false;
  Lesson parsed;
  parsed.day = parseDate(fields[0]);
  if (parsed.day == NO_DAY) return false;
  parsed.passageCount = static_cast<uint8_t>(count - FIRST_PASSAGE);
  for (size_t i = 0; i < parsed.passageCount; ++i) {
    if (!parsePassage(fields[FIRST_PASSAGE + i], parsed.passages[i])) return false;
  }
  parsed.name = fields[1];
  lesson = std::move(parsed);
  return true;
}

}  // namespace readingplan
