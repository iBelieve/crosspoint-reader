#include <DevotionalCalendar.h>
#include <gtest/gtest.h>

#include <cstdio>

using namespace devotional;

namespace {
// One cover page, then every day of `year`.
DayMap fullYear(const int year) {
  DayMap days;
  int spine = 1;
  for (int month = 1; month <= 12; ++month) {
    for (int day = 1; day <= daysInMonth(year, month); ++day) {
      char href[32];
      snprintf(href, sizeof(href), "OEBPS/day-%02d-%02d.xhtml", month, day);
      days.add(spine++, href);
    }
  }
  return days;
}
}  // namespace

TEST(Devotional, KnowsItsPath) {
  EXPECT_TRUE(isDevotionalPath("/Devotionals/2027.epub"));
  EXPECT_FALSE(isDevotionalPath("/Devotionals/notes.epub"));
  EXPECT_FALSE(isDevotionalPath("/Devotionals/2027.epub.bak"));
}

TEST(Devotional, ReadsTheDayFromTheFileName) {
  Day day;
  ASSERT_TRUE(parseDay("OEBPS/text/day-12-31.xhtml", day));
  EXPECT_EQ(day, (Day{12, 31}));
  ASSERT_TRUE(parseDay("day-02-29.html", day));
  EXPECT_EQ(day, (Day{2, 29}));
  for (const char* name : {"", "day-", "day-01-01", "day-1-1.xhtml", "day-00-10.xhtml", "day-13-01.xhtml",
                           "day-04-31.xhtml", "day-02-30.xhtml", "day-01-00.xhtml", "day-01-011.xhtml",
                           "today-01-01.xhtml", "day-aa-01.xhtml", "day-01-01/cover.xhtml", "Day-01-01.xhtml"}) {
    EXPECT_FALSE(parseDay(name, day)) << name;
  }
  EXPECT_EQ(day, (Day{2, 29}));
}

TEST(Devotional, KnowsTheCalendar) {
  EXPECT_EQ(weekday(2027, {1, 1}), 5);
  EXPECT_EQ(weekday(2028, {2, 29}), 2);
  EXPECT_EQ(weekday(2028, {3, 1}), 3);
  EXPECT_EQ(weekday(2000, {12, 31}), 0);
  EXPECT_EQ(daysInMonth(2027, 2), 28);
  EXPECT_EQ(daysInMonth(2028, 2), 29);
  EXPECT_EQ(daysInMonth(2100, 2), 28);
  EXPECT_EQ(daysInMonth(0, 2), 29);
}

TEST(Devotional, StartsTheDayAtFour) {
  const auto at = [](const int year, const int month, const int day, const int hour, const int minute) {
    tm local{};
    local.tm_year = year - 1900;
    local.tm_mon = month - 1;
    local.tm_mday = day;
    local.tm_hour = hour;
    local.tm_min = minute;
    return readingDate(local);
  };
  EXPECT_EQ(at(2027, 1, 2, 3, 59), (Date{2027, {1, 1}}));
  EXPECT_EQ(at(2027, 1, 2, 4, 0), (Date{2027, {1, 2}}));
  EXPECT_EQ(at(2027, 1, 2, 23, 59), (Date{2027, {1, 2}}));
  EXPECT_EQ(at(2027, 1, 1, 0, 0), (Date{2026, {12, 31}}));
  EXPECT_EQ(at(2027, 3, 1, 1, 0), (Date{2027, {2, 28}}));
  EXPECT_EQ(at(2028, 3, 1, 1, 0), (Date{2028, {2, 29}}));
}

TEST(Devotional, FindsTheEntryForADay) {
  const DayMap days = fullYear(2027);
  EXPECT_EQ(days.spineFor({1, 1}), 1);
  EXPECT_EQ(days.spineFor({12, 31}), 365);
  // No entry for February 29: the day before.
  EXPECT_EQ(days.spineOf({2, 29}), -1);
  EXPECT_EQ(days.spineFor({2, 29}), 59);
  EXPECT_EQ(days.spineFor({3, 1}), 60);
  EXPECT_EQ(fullYear(2028).spineFor({2, 29}), 60);
}

TEST(Devotional, FallsBackToTheFirstEntry) {
  DayMap days;
  EXPECT_TRUE(days.empty());
  EXPECT_EQ(days.spineFor({5, 5}), -1);
  days.add(0, "cover.xhtml");
  EXPECT_TRUE(days.empty());
  days.add(1, "day-03-01.xhtml");
  days.add(2, "day-03-01.xhtml");
  EXPECT_FALSE(days.empty());
  EXPECT_EQ(days.spineOf({3, 1}), 1);
  EXPECT_EQ(days.spineFor({1, 1}), 1);
}

TEST(Devotional, NamesTheDayOnScreen) {
  const DayMap days = fullYear(2027);
  EXPECT_EQ(days.dayAt(0), (Day{1, 1}));
  EXPECT_EQ(days.dayAt(1), (Day{1, 1}));
  EXPECT_EQ(days.dayAt(60), (Day{3, 1}));
  EXPECT_EQ(days.dayAt(366), (Day{12, 31}));  // the end-of-book screen
}

TEST(Devotional, StepsByDayAndWeek) {
  const DayMap days = fullYear(2027);
  EXPECT_EQ(step(days, 2027, {1, 31}, 1), (Day{2, 1}));
  EXPECT_EQ(step(days, 2027, {2, 28}, 1), (Day{3, 1}));
  EXPECT_EQ(step(days, 2027, {12, 31}, 1), (Day{12, 31}));
  EXPECT_EQ(step(days, 2027, {1, 1}, -1), (Day{1, 1}));
  EXPECT_EQ(step(days, 2027, {2, 25}, 7), (Day{3, 4}));
  EXPECT_EQ(step(days, 2027, {1, 3}, -7), (Day{1, 1}));
  EXPECT_EQ(step(days, 2027, {12, 28}, 7), (Day{12, 31}));
  EXPECT_EQ(step(fullYear(2028), 2028, {2, 25}, 7), (Day{3, 3}));
}

TEST(Devotional, StepsOverDaysWithoutAnEntry) {
  DayMap days;
  days.add(0, "day-01-05.xhtml");
  days.add(1, "day-06-10.xhtml");
  EXPECT_EQ(step(days, 2027, {1, 5}, 1), (Day{6, 10}));
  EXPECT_EQ(step(days, 2027, {6, 10}, 1), (Day{6, 10}));
  EXPECT_EQ(step(days, 2027, {1, 5}, -1), (Day{1, 5}));
  EXPECT_EQ(step(days, 2027, {1, 5}, 7), (Day{6, 10}));
  // An entry for February 29 cannot be chosen in a common year.
  const DayMap leap = fullYear(2028);
  EXPECT_EQ(step(leap, 2027, {2, 28}, 1), (Day{3, 1}));
  EXPECT_EQ(step(leap, 0, {2, 28}, 1), (Day{2, 29}));
}

TEST(Devotional, FindsTheYearInTheFileName) {
  EXPECT_EQ(yearOfPath("/Devotionals/2027.epub"), 2027);
  EXPECT_EQ(yearOfPath("/devotionals/2027.EPUB"), 2027);
  for (const char* path : {"/2027.epub", "2027.epub", "/Devotionals/0027.epub", "/Devotionals/20270.epub",
                           "/Devotionals/2027.txt", "/Devotionals/2027", "/Devotionals/202a.epub",
                           "/Devotionals/old/2027.epub", "/Books/Devotionals/2027.epub", "/devotional.epub", ""}) {
    EXPECT_EQ(yearOfPath(path), 0) << path;
  }
  EXPECT_EQ(syncId(2027), "devotional-2027");
}

TEST(Devotional, ChoosesAYear) {
  const std::vector<YearFile> files = {{2029, "c"}, {2026, "a"}, {2027, "b"}};
  EXPECT_EQ(bestYear(files, 2027)->path, "b");
  EXPECT_EQ(bestYear(files, 2028)->path, "b");
  EXPECT_EQ(bestYear(files, 2020)->path, "a");
  EXPECT_EQ(bestYear({}, 2027), nullptr);
  EXPECT_EQ(nextYear(files, 2027, 1)->path, "c");
  EXPECT_EQ(nextYear(files, 2027, -1)->path, "a");
  EXPECT_EQ(nextYear(files, 2026, -1), nullptr);
  EXPECT_EQ(nextYear(files, 2029, 1), nullptr);
  EXPECT_EQ(findYear(files, 2028), nullptr);
}

TEST(Devotional, ListsEveryDayOfAClosedFile) {
  const DayMap common = DayMap::everyDay(2027);
  EXPECT_GE(common.spineOf({1, 1}), 0);
  EXPECT_LT(common.spineOf({2, 29}), 0);
  EXPECT_EQ(common.spineOf({12, 31}), 364);
  EXPECT_EQ(DayMap::everyDay(2028).spineOf({2, 29}), 59);
}

TEST(Devotional, AWeekStepStopsAtTheLastEntry) {
  DayMap days;
  for (const char* href : {"day-01-03.xhtml", "day-12-28.xhtml", "day-12-30.xhtml"}) {
    days.add(days.empty() ? 0 : days.entryFor({12, 31}).start + 1, href);
  }
  EXPECT_EQ(step(days, 2027, {12, 28}, 7), (Day{12, 30}));
  EXPECT_EQ(step(days, 2027, {12, 30}, 7), (Day{12, 30}));
  EXPECT_EQ(step(days, 2027, {1, 3}, -7), (Day{1, 3}));
}

TEST(Devotional, CountsTheYearInPercent) {
  EXPECT_EQ(yearPercent(2027, {1, 1}), 0);
  EXPECT_EQ(yearPercent(2027, {7, 2}), 50);
  EXPECT_EQ(yearPercent(2027, {12, 30}), 99);
  EXPECT_EQ(yearPercent(2027, {12, 31}), 100);
  EXPECT_EQ(yearPercent(2028, {12, 30}), 99);
  EXPECT_EQ(yearPercent(2028, {12, 31}), 100);
}

TEST(Devotional, StepsByMonth) {
  const DayMap days = fullYear(2027);
  EXPECT_EQ(stepMonth(days, 2027, {1, 15}, 1), (Day{2, 15}));
  EXPECT_EQ(stepMonth(days, 2027, {1, 31}, 1), (Day{2, 28}));
  EXPECT_EQ(stepMonth(days, 2027, {3, 31}, -1), (Day{2, 28}));
  EXPECT_EQ(stepMonth(days, 2027, {12, 5}, 1), (Day{12, 5}));
  EXPECT_EQ(stepMonth(days, 2027, {1, 5}, -1), (Day{1, 5}));
  DayMap sparse;
  sparse.add(0, "day-01-05.xhtml");
  sparse.add(1, "day-06-10.xhtml");
  EXPECT_EQ(stepMonth(sparse, 2027, {1, 5}, 1), (Day{6, 10}));
  EXPECT_EQ(stepMonth(sparse, 2027, {6, 10}, -1), (Day{1, 5}));
  EXPECT_EQ(stepMonth(sparse, 2027, {6, 10}, 1), (Day{6, 10}));
  // The file ends, or starts, within the next month.
  DayMap autumn;
  autumn.add(0, "day-10-12.xhtml");
  autumn.add(1, "day-10-25.xhtml");
  autumn.add(2, "day-11-05.xhtml");
  autumn.add(3, "day-11-20.xhtml");
  EXPECT_EQ(stepMonth(autumn, 2027, {10, 25}, 1), (Day{11, 20}));
  EXPECT_EQ(stepMonth(autumn, 2027, {11, 5}, -1), (Day{10, 12}));
}

TEST(Devotional, SkipsWholeDays) {
  DayMap days;  // a title page, then January 1 in two files
  days.add(1, "day-01-01.xhtml");
  days.add(3, "day-01-02.xhtml");
  days.add(4, "day-12-31.xhtml");
  EXPECT_EQ(skipDay(days, 2027, 0, true, 1), 1);
  EXPECT_EQ(skipDay(days, 2027, 1, true, 1), 3);
  EXPECT_EQ(skipDay(days, 2027, 2, false, 1), 3);
  EXPECT_EQ(skipDay(days, 2027, 3, false, -1), 3);
  EXPECT_EQ(skipDay(days, 2027, 3, true, -1), 1);
  EXPECT_EQ(skipDay(days, 2027, 2, true, -1), 1);
  // The year does not wrap around.
  EXPECT_EQ(skipDay(days, 2027, 4, false, 1), -1);
  EXPECT_EQ(skipDay(days, 2027, 1, true, -1), -1);
  EXPECT_EQ(skipDay(days, 2027, 1, false, -1), 1);
  EXPECT_EQ(skipDay(days, 2027, 0, false, -1), -1);
}

TEST(Devotional, SkipsFebruary29InACommonYear) {
  const DayMap days = fullYear(2028);
  const int leapDay = days.spineOf({2, 29});
  EXPECT_EQ(skipDay(days, 2027, leapDay - 1, true, 1), leapDay + 1);
  EXPECT_EQ(skipDay(days, 2027, leapDay + 1, true, -1), leapDay - 1);
  // Page turns can still reach it.
  EXPECT_EQ(skipDay(days, 2027, leapDay, true, 1), leapDay + 1);
  EXPECT_EQ(skipDay(days, 2027, leapDay, true, -1), leapDay - 1);
  EXPECT_EQ(skipDay(days, 2028, leapDay - 1, true, 1), leapDay);
}

TEST(Devotional, AnEntryIncludesTheFilesThatContinueIt) {
  DayMap days;
  EXPECT_EQ(days.entryFor({1, 1}).start, -1);
  EXPECT_FALSE(days.entryFor({1, 1}).contains(-1));
  days.add(1, "day-01-01.xhtml");
  days.add(4, "day-01-02.xhtml");
  const Entry first = days.entryFor({1, 1});
  EXPECT_FALSE(first.contains(0));  // the title page
  EXPECT_TRUE(first.contains(1));
  EXPECT_TRUE(first.contains(3));
  EXPECT_FALSE(first.contains(4));
  EXPECT_TRUE(days.entryFor({1, 2}).contains(6));
  EXPECT_EQ(days.entryFor({1, 5}).start, 4);  // no entry of its own
}

TEST(Devotional, OpensOnToday) {
  const Entry today{5, 7};
  // The first opening of a day starts today's entry, also when yesterday's fell back to the same one.
  EXPECT_EQ(openingSpine(4, today, false, false), 5);
  EXPECT_EQ(openingSpine(5, today, false, true), 5);
  // Later that day, Home goes to today but keeps the page in it. Waking and syncing keep the place.
  EXPECT_EQ(openingSpine(3, today, true, true), 5);
  EXPECT_EQ(openingSpine(7, today, true, true), 5);
  EXPECT_EQ(openingSpine(5, today, true, true), -1);
  EXPECT_EQ(openingSpine(6, today, true, true), -1);
  EXPECT_EQ(openingSpine(3, today, true, false), -1);
  // No clock.
  EXPECT_EQ(openingSpine(3, {}, false, true), -1);
  EXPECT_EQ(openingSpine(3, {}, true, true), -1);
}

TEST(Devotional, SyncKeepsTodayOverAnotherDay) {
  const Entry today{5, 7};
  EXPECT_TRUE(todayWins(today, 5, 4));
  EXPECT_TRUE(todayWins(today, 6, 7));
  EXPECT_TRUE(todayWins({1, 2}, 1, 365));
  EXPECT_FALSE(todayWins(today, 5, 5));
  EXPECT_FALSE(todayWins(today, 5, 6));
  EXPECT_FALSE(todayWins(today, 4, 3));
  EXPECT_FALSE(todayWins(today, 5, -1));
  EXPECT_FALSE(todayWins({}, -1, 3));
}
