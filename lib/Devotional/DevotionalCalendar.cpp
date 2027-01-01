#include "DevotionalCalendar.h"

#include <FsHelpers.h>

#include <algorithm>
#include <limits>

namespace devotional {

namespace {
constexpr int MONTH_DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

int yearLength(const int year) { return isLeapYear(year) ? 366 : 365; }

// 0 for January 1.
int dayOfYear(const int year, const Day day) {
  int index = day.day - 1;
  for (int month = 1; month < day.month; ++month) index += daysInMonth(year, month);
  return index;
}

Day fromDayOfYear(const int year, int index) {
  Day day;
  while (day.month < 12 && index >= daysInMonth(year, day.month)) index -= daysInMonth(year, day.month++);
  day.day = index + 1;
  return day;
}

int twoDigits(const std::string_view text) {
  if (text[0] < '0' || text[0] > '9' || text[1] < '0' || text[1] > '9') return -1;
  return (text[0] - '0') * 10 + text[1] - '0';
}
}  // namespace

int yearOfFile(const std::string_view name) {
  constexpr size_t DIGITS = 4;
  if (name.size() <= DIGITS || !FsHelpers::equalsIgnoreAsciiCase(name.substr(DIGITS), ".epub")) return 0;
  const int century = twoDigits(name.substr(0, 2));
  const int year = twoDigits(name.substr(2, 2));
  return century < 10 || year < 0 ? 0 : century * 100 + year;
}

int yearOfPath(const std::string_view path) {
  const size_t slash = path.rfind('/');
  if (slash == std::string_view::npos || !FsHelpers::equalsIgnoreAsciiCase(path.substr(0, slash), FOLDER)) return 0;
  return yearOfFile(path.substr(slash + 1));
}

bool isDevotionalPath(const std::string_view path) { return yearOfPath(path) != 0; }

std::string syncId(const int year) { return "devotional-" + std::to_string(year); }

const YearFile* findYear(const std::vector<YearFile>& files, const int year) {
  const auto found = std::find_if(files.begin(), files.end(), [year](const YearFile& f) { return f.year == year; });
  return found == files.end() ? nullptr : &*found;
}

const YearFile* nextYear(const std::vector<YearFile>& files, const int year, const int delta) {
  const YearFile* best = nullptr;
  for (const YearFile& file : files) {
    if (delta < 0 ? file.year >= year : file.year <= year) continue;
    if (!best || (delta < 0 ? file.year > best->year : file.year < best->year)) best = &file;
  }
  return best;
}

const YearFile* bestYear(const std::vector<YearFile>& files, const int year) {
  if (const YearFile* same = findYear(files, year)) return same;
  const YearFile* earlier = nextYear(files, year, -1);
  return earlier ? earlier : nextYear(files, year, 1);
}

bool isLeapYear(const int year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

int daysInMonth(const int year, const int month) {
  return MONTH_DAYS[month - 1] + (month == 2 && isLeapYear(year) ? 1 : 0);
}

int yearPercent(const int year, const Day day) {
  return (dayOfYear(year, day) + 1) * 100 / (isLeapYear(year) ? 366 : 365);
}

int weekday(const int year, const Day day) {
  const int past = year - 1;
  // January 1 of year 1 was a Monday.
  return (1 + past * 365 + past / 4 - past / 100 + past / 400 + dayOfYear(year, day)) % 7;
}

Date readingDate(const tm& local) {
  Date date{local.tm_year + 1900, {local.tm_mon + 1, local.tm_mday}};
  if (local.tm_hour >= DAY_START_HOUR) return date;
  const int index = dayOfYear(date.year, date.day);
  if (index > 0) return {date.year, fromDayOfYear(date.year, index - 1)};
  return {date.year - 1, {12, 31}};
}

bool parseDay(const std::string_view href, Day& day) {
  constexpr std::string_view PREFIX = "day-";
  constexpr size_t STEM = 9;  // day-MM-DD
  const size_t slash = href.rfind('/');
  const std::string_view name = slash == std::string_view::npos ? href : href.substr(slash + 1);
  if (name.size() <= STEM || !name.starts_with(PREFIX) || name[6] != '-' || name[STEM] != '.') return false;
  const Day parsed{twoDigits(name.substr(4, 2)), twoDigits(name.substr(7, 2))};
  if (parsed.month < 1 || parsed.month > 12) return false;
  if (parsed.day < 1 || parsed.day > daysInMonth(0, parsed.month)) return false;
  day = parsed;
  return true;
}

DayMap DayMap::everyDay(const int year) {
  DayMap days;
  for (int i = 0; i < yearLength(year); ++i)
    days.spines[dayOfYear(0, fromDayOfYear(year, i))] = static_cast<int16_t>(i);
  return days;
}

void DayMap::add(const int spine, const std::string_view href) {
  Day day;
  if (!parseDay(href, day)) return;
  int16_t& slot = spines[dayOfYear(0, day)];
  if (slot < 0) slot = static_cast<int16_t>(spine);
}

int DayMap::first() const {
  const auto found = std::find_if(spines.begin(), spines.end(), [](const int16_t spine) { return spine >= 0; });
  return found == spines.end() ? -1 : static_cast<int>(found - spines.begin());
}

int DayMap::spineOf(const Day day) const { return spines[dayOfYear(0, day)]; }

int DayMap::spineFor(const Day day) const {
  for (int i = dayOfYear(0, day); i >= 0; --i) {
    if (spines[i] >= 0) return spines[i];
  }
  const int start = first();
  return start < 0 ? -1 : spines[start];
}

Entry DayMap::entryFor(const Day day) const {
  Entry entry;
  entry.start = spineFor(day);
  if (entry.start < 0) return entry;
  entry.end = std::numeric_limits<int>::max();
  for (const int16_t spine : spines) {
    if (spine > entry.start) entry.end = std::min<int>(entry.end, spine);
  }
  return entry;
}

Day DayMap::dayAt(const int spine) const {
  int best = first();
  for (int i = 0; i < static_cast<int>(spines.size()); ++i) {
    if (spines[i] >= 0 && spines[i] <= spine && (spines[best] > spine || spines[i] > spines[best])) best = i;
  }
  return fromDayOfYear(0, std::max(best, 0));
}

Day step(const DayMap& days, const int year, const Day from, const int delta) {
  const int length = yearLength(year);
  const int direction = delta < 0 ? -1 : 1;
  // February 29 in a common year has the index of March 1, which is then the next day.
  const int leapDay = direction > 0 && from.day > daysInMonth(year, from.month) ? 1 : 0;
  const int start = dayOfYear(year, from) - leapDay;
  const int target = std::clamp(start + delta, 0, length - 1);
  const auto hasEntry = [&](const int index) { return days.spineOf(fromDayOfYear(year, index)) >= 0; };
  for (int index = target; index >= 0 && index < length; index += direction) {
    if (index != start && hasEntry(index)) return fromDayOfYear(year, index);
  }
  for (int index = target; index != start; index -= direction) {
    if (hasEntry(index)) return fromDayOfYear(year, index);
  }
  return from;
}

Day stepMonth(const DayMap& days, const int year, const Day from, const int delta) {
  Day target{from.month + (delta < 0 ? -1 : 1), from.day};
  if (target.month < 1 || target.month > 12) return from;
  target.day = std::min(target.day, daysInMonth(year, target.month));
  if (days.spineOf(target) >= 0) return target;
  target = step(days, year, target, delta < 0 ? -1 : 1);
  return days.spineOf(target) >= 0 ? target : from;
}

int skipDay(const DayMap& days, const int year, const int spine, const bool atStart, const int delta) {
  const Day day = days.dayAt(spine);
  const int start = days.spineOf(day);
  const bool toStart = delta < 0 ? spine > start || (spine == start && !atStart) : spine < start;
  if (toStart) return start;
  const Day next = step(days, year, day, delta < 0 ? -1 : 1);
  return next == day ? -1 : days.spineOf(next);
}

int openingSpine(const int saved, const Entry today, const bool openedToday, const bool fromHome) {
  return !openedToday || (fromHome && !today.contains(saved)) ? today.start : -1;
}

bool todayWins(const Entry today, const int local, const int remote) {
  return today.contains(local) && !today.contains(remote);
}

}  // namespace devotional
