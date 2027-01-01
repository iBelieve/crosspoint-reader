#include <ReadingPlan.h>
#include <gtest/gtest.h>

#include <string>

#include "PlanText.h"

using namespace readingplan;

namespace {
bible::Index sampleBible() {
  bible::Index index;
  EXPECT_EQ(index.parse("crosspoint-bible\t1\nid\tTST\ntitle\tTest Bible\n"
                        "book\tGEN\t50\tGenesis\tGenesis\nbook\tPSA\t150\tPsalms\tPsalm\nbook\tJUD\t1\tJude\tJude\n"),
            bible::IndexStatus::Ok);
  return index;
}

PlanStatus statusOf(const std::string& text) {
  Plan plan;
  const PlanStatus status = parsePlan(plan, text);
  if (status != PlanStatus::Ok) {
    EXPECT_EQ(plan.count(), 0);
  }
  return status;
}

std::string label(const char* text) {
  Passage passage;
  EXPECT_TRUE(parsePassage(text, passage)) << text;
  return passageLabel(passage, sampleBible());
}
}  // namespace

TEST(ReadingPlan, ReadsPassages) {
  Passage passage;
  ASSERT_TRUE(parsePassage("GEN 1", passage));
  EXPECT_EQ(passage, (Passage{"GEN", 1, 0, 1, 0}));
  ASSERT_TRUE(parsePassage("1CO 1-3", passage));
  EXPECT_EQ(passage, (Passage{"1CO", 1, 0, 3, 0}));
  ASSERT_TRUE(parsePassage("PSA 119:89-176", passage));
  EXPECT_EQ(passage, (Passage{"PSA", 119, 89, 119, 176}));
  ASSERT_TRUE(parsePassage("JHN 3:16", passage));
  EXPECT_EQ(passage, (Passage{"JHN", 3, 16, 3, 16}));
  ASSERT_TRUE(parsePassage("GEN 1:5-2:3", passage));
  EXPECT_EQ(passage, (Passage{"GEN", 1, 5, 2, 3}));
}

TEST(ReadingPlan, RejectsBadPassages) {
  Passage passage{"GEN", 9, 0, 9, 0};
  for (const char* text : {"",          "GEN",        "GEN ",      "GEN1",      "gen 1",
                           "GEN  1",    "GEN 0",      "GEN 01",    "GEN 201",   "GEN 99999999999",
                           "GEN 1 ",    "GEN 1:",     "GEN 1:0",   "GEN 1:201", "GEN 1-",
                           "GEN 2-1",   "GEN 1-1",    "GEN 1:5-5", "GEN 1:5-4", "GEN 2:1-1:5",
                           "GEN 1-2:3", "GEN 1:1-2:", "GEN 1:4a",  "GEN 1:1,3", "GEN 1-2-3"}) {
    EXPECT_FALSE(parsePassage(text, passage)) << text;
  }
  EXPECT_EQ(passage.firstChapter, 9) << "a rejected passage must leave the old one alone";
}

TEST(ReadingPlan, LabelsPassages) {
  EXPECT_EQ(label("GEN 8-9"), "Genesis 8–9");
  EXPECT_EQ(label("PSA 23"), "Psalm 23");
  EXPECT_EQ(label("PSA 1-2"), "Psalms 1–2");
  EXPECT_EQ(label("PSA 119:1-88"), "Psalm 119:1–88");
  EXPECT_EQ(label("GEN 3:15"), "Genesis 3:15");
  EXPECT_EQ(label("GEN 1:1-2:3"), "Genesis 1:1–2:3");
  EXPECT_EQ(label("JUD 1"), "Jude");
  EXPECT_EQ(label("TOB 1"), "");
}

TEST(ReadingPlan, ResolvesPassages) {
  const bible::Index index = sampleBible();
  Passage passage;
  Range range;
  ASSERT_TRUE(parsePassage("PSA 1:2-2:3", passage));
  ASSERT_TRUE(resolvePassage(passage, index, range));
  EXPECT_EQ(range.firstSpine, 50);
  EXPECT_EQ(range.firstVerse, 2);
  EXPECT_EQ(range.lastSpine, 51);
  EXPECT_EQ(range.lastVerse, 3);
  ASSERT_TRUE(parsePassage("GEN 50-51", passage));
  EXPECT_FALSE(resolvePassage(passage, index, range));
  ASSERT_TRUE(parsePassage("TOB 1", passage));
  EXPECT_FALSE(resolvePassage(passage, index, range));
}

TEST(ReadingPlan, ReadsAPlan) {
  Plan plan;
  ASSERT_EQ(parsePlan(plan,
                      "crosspoint-plan\t1\r\nid\tchrono-1\r\ntitle\tIn Order\r\n\r\n"
                      "reading\t1\t1\t12\tGEN 1-2\r\n"
                      "part\tThe Flood\r\n"
                      "reading\t1\t3\t14\tGEN 6-7\tPSA 29\tLUK 1:1-38\r\n"
                      "reading\t2\t1\t13\tGEN 8-9\tLUK 3"),
            PlanStatus::Ok);
  EXPECT_EQ(plan.id(), "chrono-1");
  EXPECT_EQ(plan.title(), "In Order");
  ASSERT_EQ(plan.count(), 3);
  EXPECT_EQ(plan.partName(plan.reading(0)), "");
  EXPECT_EQ(plan.partName(plan.reading(2)), "The Flood");
  const Reading& second = plan.reading(1);
  EXPECT_EQ(second.minutes, 14);
  ASSERT_EQ(second.passageCount, 3);
  EXPECT_EQ(plan.passage(second, 2), (Passage{"LUK", 1, 1, 1, 38}));
  EXPECT_EQ(plan.find({2, 1}), 2);
  EXPECT_EQ(plan.find({1, 2}), -1);
  EXPECT_EQ(plan.find({9, 1}), -1);
}

TEST(ReadingPlan, RejectsBadPlans) {
  const std::string reading = "reading\t1\t1\t12\tGEN 1\n";
  EXPECT_EQ(statusOf(PLAN_HEADER + reading), PlanStatus::Ok);
  EXPECT_EQ(statusOf(""), PlanStatus::NotAPlan);
  EXPECT_EQ(statusOf("crosspoint-bible\t1\n"), PlanStatus::NotAPlan);
  EXPECT_EQ(statusOf("crosspoint-plan\t2\n"), PlanStatus::UnknownVersion);
  EXPECT_EQ(statusOf(PLAN_HEADER), PlanStatus::Malformed);
  EXPECT_EQ(statusOf("crosspoint-plan\t1\ntitle\tNo Id\n" + reading), PlanStatus::Malformed);
  EXPECT_EQ(statusOf("crosspoint-plan\t1\nid\ta/b\ntitle\tT\n" + reading), PlanStatus::Malformed);
  EXPECT_EQ(statusOf("crosspoint-plan\t1\nid\tthirteen-long\ntitle\tT\n" + reading), PlanStatus::Malformed);
  for (const char* line : {"id\tagain", "title\tagain", "part\t", "note\thello", "reading", "reading\t1\t1\t12",
                           "reading\t0\t1\t12\tGEN 1", "reading\t105\t1\t12\tGEN 1", "reading\t1\t6\t12\tGEN 1",
                           "reading\t1\t1\t0\tGEN 1", "reading\t1\t1\t12\tGEN", "reading\t1\t1\t12\tGEN 1\t",
                           "reading\t1\t1\t12\tGEN 1\tGEN 2\tGEN 3\tGEN 4\tGEN 5", "part\tBad\x01"}) {
    EXPECT_EQ(statusOf(PLAN_HEADER + line + "\nreading\t2\t1\t12\tGEN 1\n"), PlanStatus::Malformed) << line;
  }
  EXPECT_EQ(statusOf(PLAN_HEADER + reading + reading), PlanStatus::Malformed) << "repeated key";
  EXPECT_EQ(statusOf(PLAN_HEADER + "reading\t2\t1\t12\tGEN 1\n" + reading), PlanStatus::Malformed) << "out of order";
  EXPECT_EQ(statusOf(PLAN_HEADER + "part\t" + std::string(MAX_LINE_BYTES, 'x') + "\n" + reading),
            PlanStatus::Malformed);
}

TEST(ReadingPlan, ReadsDates) {
  Plan plan;
  ASSERT_EQ(parsePlan(plan, PLAN_HEADER + "reading\t1\t1\t12\tGEN 1-3\n"
                                          "date\tGEN 2-3\tc. 970–931 BC\ndate\tGEN 1\tc. 980 BC\ndate\tLUK 2\tAD 29\n"),
            PlanStatus::Ok);
  EXPECT_STREQ(plan.date("GEN", 1), "c. 980 BC");
  EXPECT_STREQ(plan.date("GEN", 2), "c. 970–931 BC");
  EXPECT_STREQ(plan.date("GEN", 3), "c. 970–931 BC");
  EXPECT_STREQ(plan.date("GEN", 4), "");
  EXPECT_STREQ(plan.date("LUK", 2), "AD 29");
  EXPECT_STREQ(plan.date("EXO", 2), "");
}

TEST(ReadingPlan, RejectsMalformedDates) {
  const std::string reading = "reading\t1\t1\t12\tGEN 1\n";
  const std::string first = "date\tGEN 2-4\tc. 970 BC\n";
  EXPECT_EQ(statusOf(PLAN_HEADER + reading + first), PlanStatus::Ok);
  for (const std::string& line :
       {std::string("date"), std::string("date\tGEN 1"), std::string("date\tGEN 1\t"), std::string("date\tGEN\tAD 29"),
        std::string("date\tGEN 1:1-3\tAD 29"), std::string("date\tGEN 1\tAD 29\tAD 30"),
        std::string("date\tGEN 4-5\tAD 29"), std::string("date\tGEN 3\tAD 29"), std::string("date\tGEN 1-9\tAD 29"),
        "date\tGEN 1\t" + std::string(MAX_DATE_BYTES + 1, 'x')}) {
    EXPECT_EQ(statusOf(PLAN_HEADER + reading + first + line + "\n"), PlanStatus::Malformed) << line;
  }
}
