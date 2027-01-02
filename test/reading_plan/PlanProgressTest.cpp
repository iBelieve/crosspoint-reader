#include <PlanProgress.h>
#include <gtest/gtest.h>

#include <string>

#include "PlanText.h"

using namespace readingplan;

namespace {
Plan samplePlan() {
  Plan plan;
  EXPECT_EQ(parsePlan(plan, PLAN_HEADER + "reading\t1\t1\t12\tGEN 1\tLUK 1\nreading\t1\t2\t12\tGEN 2\n"
                                          "reading\t2\t1\t12\tGEN 3\tPSA 1\tLUK 2\n"),
            PlanStatus::Ok);
  return plan;
}

bool load(Progress& progress, const char* text) {
  JsonDocument doc;
  EXPECT_FALSE(deserializeJson(doc, text));
  return progress.read(doc.as<JsonVariantConst>());
}

std::string save(const Progress& progress) {
  JsonDocument doc;
  progress.write(doc);
  std::string text;
  serializeJson(doc, text);
  return text;
}
}  // namespace

TEST(PlanProgress, AReadingIsDoneWithItsLastPassage) {
  const Plan plan = samplePlan();
  Progress progress;
  const Reading& reading = plan.reading(2);
  EXPECT_TRUE(progress.finishPassage(reading, 2));
  EXPECT_FALSE(progress.finishPassage(reading, 2));
  EXPECT_TRUE(progress.finishPassage(reading, 0));
  EXPECT_FALSE(progress.isDone(reading.key));
  EXPECT_EQ(progress.nextPassage(reading), 1);
  EXPECT_TRUE(progress.finishPassage(reading, 1));
  EXPECT_TRUE(progress.isDone(reading.key));
  EXPECT_EQ(progress.nextPassage(reading), 0);
  EXPECT_FALSE(progress.finishPassage(reading, 0));
  EXPECT_FALSE(progress.finishPassage(reading, 3));
  EXPECT_FALSE(progress.finishPassage(reading, -1));
}

TEST(PlanProgress, AReadingThatLostItsUnreadPassageCanBeFinished) {
  const Plan plan = samplePlan();
  Progress progress;
  ASSERT_TRUE(load(progress, R"({"version":1,"started":[[1,2,1]]})"));
  const Reading& reading = plan.reading(1);
  ASSERT_EQ(reading.passageCount, 1);
  EXPECT_TRUE(progress.finishPassage(reading, 0));
  EXPECT_TRUE(progress.isDone(reading.key));
}

TEST(PlanProgress, AMissedReadingComesFirst) {
  const Plan plan = samplePlan();
  Progress progress;
  EXPECT_EQ(progress.firstUnread(plan), 0);
  progress.setDone({1, 1}, true);
  progress.setDone({2, 1}, true);
  EXPECT_EQ(progress.firstUnread(plan), 1);
  EXPECT_EQ(progress.countDone(plan), 2);
  progress.setDone({1, 2}, true);
  EXPECT_EQ(progress.firstUnread(plan), -1);
}

TEST(PlanProgress, UncheckingForgetsThePassages) {
  const Plan plan = samplePlan();
  Progress progress;
  const Reading& reading = plan.reading(0);
  progress.finishPassage(reading, 0);
  progress.setDone(reading.key, true);
  EXPECT_TRUE(progress.isPassageRead(reading, 1));
  progress.setDone(reading.key, false);
  EXPECT_FALSE(progress.isPassageRead(reading, 0));
  EXPECT_EQ(save(progress), R"({"version":1,"done":[],"started":[],"lessons":[]})");
}

TEST(PlanProgress, RoundTrips) {
  const Plan plan = samplePlan();
  Progress progress;
  progress.setDone({1, 2}, true);
  progress.setDone({1, 1}, true);
  progress.finishPassage(plan.reading(2), 1);
  progress.start = 20822;
  progress.setLessonDone(20828, true);
  progress.setLessonDone(20828, true);
  progress.setLessonDone(20835, true);
  progress.setLessonDone(20835, false);
  const std::string text = save(progress);
  EXPECT_EQ(text,
            R"({"version":1,"start":"2027-01-04","done":[[1,1],[1,2]],"started":[[2,1,2]],"lessons":["2027-01-10"]})");
  Progress loaded;
  ASSERT_TRUE(load(loaded, text.c_str()));
  EXPECT_EQ(save(loaded), text);
  EXPECT_TRUE(loaded.isPassageRead(plan.reading(2), 1));
}

TEST(PlanProgress, KnowsWhatWasFinishedOnADay) {
  const Plan plan = samplePlan();
  Progress progress;
  progress.setDone({1, 2}, true);
  EXPECT_FALSE(progress.isDoneOn(-1));
  progress.finishPassage(plan.reading(2), 0, 20828);
  EXPECT_FALSE(progress.isDoneOn(20828));
  progress.setDone({1, 1}, true, 20828);
  const std::string text = save(progress);
  EXPECT_EQ(text, R"({"version":1,"done":[[1,1,"2027-01-10"],[1,2]],"started":[[2,1,1]],"lessons":[]})");
  Progress loaded;
  ASSERT_TRUE(load(loaded, text.c_str()));
  EXPECT_TRUE(loaded.isDoneOn(20828));
  EXPECT_FALSE(loaded.isDoneOn(20829));
  loaded.setDone({1, 1}, false, 20828);
  EXPECT_FALSE(loaded.isDoneOn(20828));
}

TEST(PlanProgress, KeepsReadingsThePlanLacks) {
  const Plan plan = samplePlan();
  Progress progress;
  ASSERT_TRUE(load(progress, R"({"version":1,"done":[[40,5]]})"));
  EXPECT_EQ(progress.countDone(plan), 0);
  EXPECT_EQ(save(progress), R"({"version":1,"done":[[40,5]],"started":[],"lessons":[]})");
}

TEST(PlanProgress, SkipsBadEntriesAndRefusesOtherVersions) {
  Progress progress;
  ASSERT_TRUE(load(progress, R"({"version":1,"done":[[0,1],[1,6],[105,1],["1",1],7,null,[300,1],[1,1]],
                                 "started":[[1,2,0],[1,2,16],[1,2],[1,1,1]]})"));
  EXPECT_EQ(save(progress), R"({"version":1,"done":[[1,1]],"started":[],"lessons":[]})");
  EXPECT_FALSE(load(progress, R"({"version":2,"done":[[1,1]]})"));
  EXPECT_FALSE(load(progress, R"([])"));
}

TEST(PlanProgress, MovesAPlanThatStartedOnASundayToTheNextDay) {
  Progress progress;
  ASSERT_TRUE(load(progress, R"({"version":1,"start":"2027-01-03","done":[[1,1]]})"));
  EXPECT_EQ(progress.start, 20822);
  EXPECT_TRUE(progress.isDone({1, 1}));
  ASSERT_TRUE(load(progress, R"({"version":1,"start":"2027-01-04"})"));
  EXPECT_EQ(progress.start, 20822);
}
