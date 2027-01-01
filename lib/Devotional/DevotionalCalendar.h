#pragma once

#include <array>
#include <cstdint>
#include <ctime>
#include <string_view>

// The days in a daily devotional EPUB, and movement between them. See docs/devotional-format.md.
namespace devotional {

inline constexpr char PATH[] = "/devotional.epub";
// Names the devotional in the sync records it shares with the Bible reader.
inline constexpr char SYNC_ID[] = "devotional";

// True for /devotional.epub, in any letter case.
bool isDevotionalPath(std::string_view path);

struct Day {
  int month = 1;
  int day = 1;
  bool operator==(const Day&) const = default;
};

// Year 0 means the clock is not set. It counts as a leap year, so every day can be reached.
bool isLeapYear(int year);
int daysInMonth(int year, int month);
// 0 for Sunday. `year` must be known.
int weekday(int year, Day day);

struct Date {
  int year = 0;
  Day day;
  bool operator==(const Date&) const = default;
};
// A new day starts at this local hour, as Anki's does by default.
inline constexpr int DAY_START_HOUR = 4;
// The date whose entry is today's. Before DAY_START_HOUR that is still the date before.
Date readingDate(const tm& local);

// The day named by an entry's file, such as "text/day-01-31.xhtml". False for any other file.
bool parseDay(std::string_view href, Day& day);

// The spine positions of one day's entry: its dated file, and the undated files that continue it.
struct Entry {
  int start = -1;
  int end = -1;  // one past the last
  bool contains(int spine) const { return spine >= start && spine < end; }
};

// The spine position of each day's entry.
class DayMap {
 public:
  DayMap() { spines.fill(-1); }
  // Keeps the first entry for a day. Other files are ignored.
  void add(int spine, std::string_view href);
  bool empty() const { return first() < 0; }
  // -1 when the day has no entry.
  int spineOf(Day day) const;
  // The entry for `day`, or the closest earlier one, or the first one. -1 when empty.
  int spineFor(Day day) const;
  // The whole entry that starts at spineFor(day). Empty when the map is.
  Entry entryFor(Day day) const;
  // The last day that starts at or before `spine`, or the first day. The map must not be empty.
  Day dayAt(int spine) const;

 private:
  int first() const;
  std::array<int16_t, 366> spines{};  // by day of a leap year
};

// Moves `delta` days through the days that have an entry, and stops at the first and last of them.
Day step(const DayMap& days, int year, Day from, int delta);

// The spine position one day on or back from `spine`, or -1 past the first or last day. Going back
// first returns to the start of the entry, unless `atStart` says its file already shows the first
// page. The map must not be empty.
int skipDay(const DayMap& days, int year, int spine, bool atStart, int delta);

// Where the reader opens: the start of `today`, or -1 to keep the saved place. `today` is empty when unknown.
// `fromHome` says the reader was opened from Home, and not by waking or returning from a sync.
int openingSpine(int saved, Entry today, bool openedToday, bool fromHome);

// True when sync should upload today's entry over a place outside it, although nobody turned a page.
bool todayWins(Entry today, int local, int remote);

}  // namespace devotional
