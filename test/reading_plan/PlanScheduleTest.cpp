#include <PlanSchedule.h>
#include <gtest/gtest.h>

#include <string>

#include "PlanText.h"

using namespace readingplan;

namespace {
DayNumber day(const char* text) {
  const DayNumber number = parseDate(text);
  EXPECT_NE(number, NO_DAY) << text;
  return number;
}

Plan samplePlan() {
  Plan plan;
  EXPECT_EQ(parsePlan(plan, PLAN_HEADER + "reading\t1\t1\t12\tGEN 1\nreading\t1\t2\t12\tGEN 2\n"
                                          "reading\t2\t1\t12\tGEN 3\nreading\t3\t1\t12\tGEN 4\n"),
            PlanStatus::Ok);
  return plan;
}
}  // namespace

TEST(PlanSchedule, ReadsDates) {
  EXPECT_EQ(day("2027-01-03"), 20821);
  EXPECT_EQ(dateText(day("2028-02-29")), "2028-02-29");
  for (const char* text : {"", "2027-02-29", "2027-13-01", "2027-00-10", "2027-01-00", "1999-12-31", "2100-01-01",
                           "2027-1-10", "2027/01/10", "2027-01-1x", "2027-01-100"}) {
    EXPECT_EQ(parseDate(text), NO_DAY) << text;
  }
}

TEST(PlanSchedule, WeeksRunFromMondayToSunday) {
  EXPECT_EQ(mondayOf(day("2027-01-04")), day("2027-01-04"));
  EXPECT_EQ(mondayOf(day("2027-01-10")), day("2027-01-04"));
  EXPECT_EQ(sundayOf(day("2027-01-04")), day("2027-01-10"));
  EXPECT_EQ(sundayOf(day("2027-01-10")), day("2027-01-10"));
  const DayNumber start = day("2027-01-04");
  EXPECT_EQ(weekOn(start, day("2027-01-03")), 0);
  EXPECT_EQ(weekOn(start, day("2026-12-27")), -1);
  EXPECT_EQ(weekOn(start, day("2027-01-04")), 1);
  EXPECT_EQ(weekOn(start, day("2027-01-10")), 1);
  EXPECT_EQ(weekOn(start, day("2027-01-11")), 2);
  EXPECT_EQ(mondayOfWeek(start, 2), day("2027-01-11"));
}

TEST(PlanSchedule, ALateStartWaitsForTheNextWeek) {
  EXPECT_EQ(startOfPlan(day("2027-01-02")), day("2027-01-04"));
  EXPECT_EQ(startOfPlan(day("2027-01-03")), day("2027-01-04"));
  EXPECT_EQ(startOfPlan(day("2027-01-04")), day("2027-01-04"));
  EXPECT_EQ(startOfPlan(day("2027-01-06")), day("2027-01-04"));
  EXPECT_EQ(startOfPlan(day("2027-01-07")), day("2027-01-11"));
}

TEST(PlanSchedule, OnlyPastWeeksAreOverdue) {
  const Plan plan = samplePlan();
  Progress progress;
  EXPECT_EQ(countOverdue(plan, progress, 0), 0);
  EXPECT_EQ(countOverdue(plan, progress, 1), 0);
  EXPECT_EQ(countOverdue(plan, progress, 2), 2);
  progress.setDone({1, 1}, true);
  progress.setDone({3, 1}, true);
  EXPECT_EQ(countOverdue(plan, progress, 2), 1);
  EXPECT_EQ(countOverdue(plan, progress, 50), 2);
}

TEST(PlanSchedule, OpensToSundayOnlyWhenCaughtUp) {
  const Plan plan = samplePlan();
  const DayNumber start = day("2027-01-04");
  const DayNumber sunday = day("2027-01-10");
  Progress progress;
  EXPECT_EQ(sundayToOpen(plan, progress, start, start - 1), NO_DAY);  // the Sunday before the plan starts
  EXPECT_EQ(sundayToOpen(plan, progress, start, start - 2), NO_DAY);
  EXPECT_EQ(sundayToOpen(plan, progress, start, start), NO_DAY);
  progress.setDone({1, 1}, true);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday - 1), NO_DAY);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday), NO_DAY);
  progress.setDone({1, 2}, true);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday - 2), NO_DAY);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday - 1), sunday);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday), sunday);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday + 1), NO_DAY);
  progress.setLessonDone(sunday, true);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday - 1), NO_DAY);
  EXPECT_EQ(sundayToOpen(plan, progress, start, sunday), NO_DAY);
}

TEST(PlanSchedule, ReadsLessons) {
  EXPECT_TRUE(isLectionaryHeader("crosspoint-lectionary\t1\r"));
  EXPECT_FALSE(isLectionaryHeader("crosspoint-lectionary\t2"));
  Lesson lesson;
  ASSERT_TRUE(parseLesson("2027-01-06\tThe Epiphany\tISA 60:1-6\tMAT 2:1-12\r", lesson));
  EXPECT_EQ(lesson.day, day("2027-01-06"));
  EXPECT_EQ(lesson.name, "The Epiphany");
  ASSERT_EQ(lesson.passageCount, 2);
  EXPECT_EQ(lesson.passages[1], (Passage{"MAT", 2, 1, 2, 12}));
  const std::string nine = "\tGEN 1\tGEN 2\tGEN 3\tGEN 4\tGEN 5\tGEN 6\tGEN 7\tGEN 8\tGEN 9";
  for (const std::string& line :
       {std::string(), std::string("2027-01-10\tName"), std::string("2027-01-32\tName\tGEN 1"),
        std::string("2027-01-10\t\tGEN 1"), std::string("2027-01-10\tName\tGEN"), "2027-01-10\tName" + nine}) {
    EXPECT_FALSE(parseLesson(line, lesson)) << line;
  }
  EXPECT_EQ(lesson.name, "The Epiphany");
}
