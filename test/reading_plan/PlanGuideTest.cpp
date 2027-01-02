#include <PlanGuide.h>
#include <gtest/gtest.h>

#include "PlanText.h"

using namespace readingplan;

namespace {
constexpr DayNumber START = 20822;  // Monday, January 4, 2027

Lesson lesson(const char* line) {
  Lesson parsed;
  EXPECT_TRUE(parseLesson(line, parsed));
  return parsed;
}

Guide sampleGuide(const DayNumber today = START) {
  Guide guide;
  EXPECT_EQ(parsePlan(guide.plan, PLAN_HEADER + "reading\t1\t1\t12\tGEN 1\tMAT 1\nreading\t1\t2\t12\tGEN 2\n"
                                                "reading\t2\t1\t12\tGEN 3\nreading\t4\t5\t12\tGEN 4\n"),
            PlanStatus::Ok);
  if (today != NO_DAY) guide.progress.start = START;
  guide.today = today;
  guide.addLesson(lesson("2026-12-27\tToo Early\tLUK 1"));
  guide.addLesson(lesson("2027-01-03\tBefore\tLUK 6"));
  guide.addLesson(lesson("2027-01-10\tDawn\tLUK 1"));
  guide.addLesson(lesson("2027-01-10\tDay\tISA 1\tLUK 2"));
  guide.addLesson(lesson("2027-01-13\tA Wednesday\tLUK 3"));
  guide.addLesson(lesson("2027-01-17\tNext\tLUK 4"));
  guide.addLesson(lesson("2027-02-07\tToo Late\tLUK 5"));
  return guide;
}
}  // namespace

TEST(PlanGuide, StartsOnceWithAClock) {
  Guide guide = sampleGuide(NO_DAY);
  EXPECT_EQ(guide.progress.start, -1);
  EXPECT_TRUE(guide.lessons.empty());
  EXPECT_EQ(guide.currentWeek(), 0);
  EXPECT_EQ(guide.opening(), (Key{1, 1}));
  guide.today = START + 2;
  EXPECT_TRUE(guide.begin());
  EXPECT_EQ(guide.progress.start, START);
  guide.today = START + 30;
  EXPECT_FALSE(guide.begin());
  EXPECT_EQ(guide.progress.start, START);
}

TEST(PlanGuide, KeepsTheSundaysOfThePlan) {
  const Guide guide = sampleGuide();
  ASSERT_EQ(guide.lessons.size(), 2u);
  EXPECT_EQ(guide.dateOf(1), START);
  ASSERT_NE(guide.lesson({1, SUNDAY}), nullptr);
  EXPECT_EQ(guide.lesson({1, SUNDAY})->name, "Day");
  EXPECT_EQ(guide.lesson({3, SUNDAY}), nullptr);
  EXPECT_EQ(guide.lesson({1, 1}), nullptr);
  EXPECT_EQ(guide.passageCount({1, SUNDAY}), 2);
  EXPECT_EQ(guide.passage({1, SUNDAY}, 1), (Passage{"LUK", 2, 0, 2, 0}));
  EXPECT_EQ(guide.passageCount({1, 1}), 2);
  EXPECT_EQ(guide.passageCount({1, 3}), 0);
}

TEST(PlanGuide, OpensToSundayOnlyWhenCaughtUp) {
  Guide guide = sampleGuide(START + 6);
  guide.setDone({1, 1}, true);
  EXPECT_EQ(guide.overdue(), 0);  // the week is not over
  EXPECT_EQ(guide.opening(), (Key{1, 2}));
  guide.setDone({1, 2}, true);
  EXPECT_EQ(guide.opening(), (Key{1, SUNDAY}));
  EXPECT_FALSE(guide.finishPassage({1, SUNDAY}, 0));
  EXPECT_TRUE(guide.finishPassage({1, SUNDAY}, 1));
  EXPECT_TRUE(guide.progress.isLessonDone(START + 6));
  EXPECT_EQ(guide.opening(), (Key{2, 1}));
  guide.today = START + 20;  // a Sunday without readings
  guide.setDone({2, 1}, true);
  EXPECT_EQ(guide.opening(), (Key{4, 5}));
  guide.setDone({4, 5}, true);
  EXPECT_TRUE(guide.allDone());
  EXPECT_EQ(guide.opening(), (Key{4, 5}));
}

TEST(PlanGuide, IsBehindOnceTheSundayIsOver) {
  Guide guide = sampleGuide(START + 6);
  EXPECT_EQ(guide.overdue(), 0);
  guide.today = START + 7;
  EXPECT_EQ(guide.overdue(), 2);
  EXPECT_EQ(guide.opening(), (Key{1, 1}));
}

TEST(PlanGuide, ReadsTheNextSundayOnSaturday) {
  Guide guide = sampleGuide(START + 5);
  guide.setDone({1, 1}, true);
  EXPECT_EQ(guide.opening(), (Key{1, 2}));
  guide.setDone({1, 2}, true);
  EXPECT_EQ(guide.opening(), (Key{1, SUNDAY}));
  guide.setDone({1, SUNDAY}, true);
  EXPECT_EQ(guide.opening(), (Key{2, 1}));
  guide.today = START + 6;
  EXPECT_EQ(guide.opening(), (Key{2, 1}));
  EXPECT_TRUE(guide.isUpToDate());
}

TEST(PlanGuide, LeavesOutTheSundayBeforeWeekOne) {
  Guide guide = sampleGuide(START - 2);  // a Saturday
  EXPECT_EQ(guide.opening(), (Key{1, 1}));
  guide.today = START - 1;
  EXPECT_EQ(guide.opening(), (Key{1, 1}));
  EXPECT_EQ(guide.step({1, 1}, -1), (Key{1, 1}));
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({1, 1}, true);  // week 1 started early
  EXPECT_TRUE(guide.isUpToDate());
  EXPECT_EQ(guide.opening(), (Key{1, 2}));
}

TEST(PlanGuide, IsUpToDateOnceTodaysReadingIsDone) {
  Guide guide = sampleGuide(START);
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({1, 1}, true);
  EXPECT_TRUE(guide.isUpToDate());
  guide.today = START + 1;  // the next day asks for the next reading
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({1, 2}, true);
  guide.today = START + 5;  // the whole week is done
  EXPECT_TRUE(guide.isUpToDate());
  guide.today = START + 6;  // the Sunday has readings of its own
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({1, SUNDAY}, true);
  EXPECT_TRUE(guide.isUpToDate());
  guide.today = START + 7;
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({2, 1}, true);
  guide.today = START + 20;  // a Sunday without readings
  EXPECT_TRUE(guide.isUpToDate());
}

TEST(PlanGuide, IsNotUpToDateWhileBehind) {
  Guide guide = sampleGuide(START + 8);
  guide.setDone({2, 1}, true);
  guide.setDone({1, 1}, true);
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({1, 2}, true);
  EXPECT_TRUE(guide.isUpToDate());
  guide.setDone({1, 2}, false);
  EXPECT_FALSE(guide.isUpToDate());
}

TEST(PlanGuide, IsUpToDateBeforeTheStartOrWithoutAClockOnlyAfterReading) {
  Guide guide = sampleGuide(START - 2);
  EXPECT_FALSE(guide.isUpToDate());
  guide.setDone({1, 1}, true);
  EXPECT_TRUE(guide.isUpToDate());
  guide = sampleGuide(NO_DAY);
  guide.setDone({1, 1}, true);
  EXPECT_FALSE(guide.isUpToDate());
  for (const Key key : {Key{1, 2}, Key{2, 1}, Key{4, 5}}) guide.setDone(key, true);
  EXPECT_TRUE(guide.isUpToDate());
}

TEST(PlanGuide, KnowsWhichBibleHasAReading) {
  const Guide guide = sampleGuide();
  bible::Index index;
  ASSERT_EQ(index.parse("crosspoint-bible\t1\nid\tNT\ntitle\tSome\nbook\tGEN\t50\tGenesis\tGenesis\n"),
            bible::IndexStatus::Ok);
  EXPECT_FALSE(guide.isIn({1, 1}, index));  // Matthew is missing
  EXPECT_TRUE(guide.isIn({1, 2}, index));
}

TEST(PlanGuide, StaysPutWhenThereIsNoEarlierWeek) {
  Guide guide;
  ASSERT_EQ(parsePlan(guide.plan, PLAN_HEADER + "reading\t2\t1\t12\tGEN 1\n"), PlanStatus::Ok);
  EXPECT_EQ(guide.stepWeek({2, 1}, -1), (Key{2, 1}));
}

TEST(PlanGuide, ASundayIsDoneWithItsLastPassage) {
  Guide guide = sampleGuide();
  const Key sunday{1, SUNDAY};
  EXPECT_FALSE(guide.finishPassage(sunday, 0));
  EXPECT_FALSE(guide.isPassageRead(sunday, 0));
  EXPECT_TRUE(guide.finishPassage(sunday, 1));
  EXPECT_TRUE(guide.isDone(sunday));
  EXPECT_FALSE(guide.finishPassage(sunday, 1));
  EXPECT_TRUE(guide.finishPassage({1, 1}, 0));
  EXPECT_EQ(guide.nextPassage({1, 1}), 1);
  EXPECT_FALSE(guide.isDone({1, 1}));
}

TEST(PlanGuide, StepsThroughTheCellsThatExist) {
  const Guide guide = sampleGuide();
  EXPECT_EQ(guide.step({1, 1}, -1), (Key{1, 1}));
  EXPECT_EQ(guide.step({1, 2}, 1), (Key{1, SUNDAY}));
  EXPECT_EQ(guide.step({1, SUNDAY}, 1), (Key{2, 1}));
  EXPECT_EQ(guide.step({2, SUNDAY}, 1), (Key{4, 5}));
  EXPECT_EQ(guide.step({4, 5}, 1), (Key{4, 5}));
  EXPECT_EQ(guide.step({4, 5}, -1), (Key{2, SUNDAY}));
}

TEST(PlanGuide, StepsByWeek) {
  const Guide guide = sampleGuide();
  EXPECT_EQ(guide.stepWeek({1, 1}, 1), (Key{2, 1}));
  EXPECT_EQ(guide.stepWeek({1, 2}, 1), (Key{2, 1}));
  EXPECT_EQ(guide.stepWeek({2, 1}, 1), (Key{4, 5}));
  EXPECT_EQ(guide.stepWeek({4, 5}, -1), (Key{2, SUNDAY}));
  EXPECT_EQ(guide.stepWeek({1, 2}, -5), (Key{1, 2}));
  EXPECT_EQ(guide.stepWeek({1, 2}, 50), (Key{4, 5}));
}

TEST(PlanGuide, ScrollsToTheWeek) {
  EXPECT_EQ(firstVisibleWeek(1, 5, 52), 1);
  EXPECT_EQ(firstVisibleWeek(2, 5, 52), 1);
  EXPECT_EQ(firstVisibleWeek(10, 5, 52), 9);
  EXPECT_EQ(firstVisibleWeek(52, 5, 52), 48);
  EXPECT_EQ(firstVisibleWeek(7, 1, 52), 7);
  EXPECT_EQ(firstVisibleWeek(2, 5, 3), 1);
}
