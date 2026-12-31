#include <BibleIndex.h>
#include <gtest/gtest.h>

#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

#include "TestIndex.h"

using namespace bible;

namespace {
std::string fixture(const std::string& name) {
  std::ifstream in(std::string(BIBLE_FIXTURE_DIR) + "/" + name, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

Index sample() {
  return makeIndex("group\tLaw\n" + bookLine("GEN", 50, "Genesis") + bookLine("EXO", 40, "Exodus") +
                   "group\tPoetry\nbook\tPSA\t150\tPsalms\tPsalm\n" + "group\tLetters\n" + bookLine("JUD", 1, "Jude"));
}
}  // namespace

TEST(BiblePath, MatchesOnlyInsideTheTopLevelFolder) {
  EXPECT_TRUE(isBiblePath("/Bibles/bsb.epub"));
  EXPECT_TRUE(isBiblePath("/bibles/bsb.epub"));
  EXPECT_TRUE(isBiblePath("/BIBLES/more/bsb.epub"));
  EXPECT_TRUE(isBiblePath("Bibles/bsb.epub"));
  EXPECT_TRUE(isBiblePath("/Bible/bsb.epub"));
  EXPECT_TRUE(isBiblePath("/bible/bsb.epub"));
  EXPECT_TRUE(isBiblePath("/BIBLE/more/bsb.epub"));
  EXPECT_TRUE(isBiblePath("Bible/bsb.epub"));
  EXPECT_FALSE(isBiblePath("/Bibles"));
  EXPECT_FALSE(isBiblePath("/Bible"));
  EXPECT_FALSE(isBiblePath("/books/Bibles/bsb.epub"));
  EXPECT_FALSE(isBiblePath("/books/Bible/bsb.epub"));
  EXPECT_FALSE(isBiblePath("/Bibles-study/a.epub"));
  EXPECT_FALSE(isBiblePath("/Bible-study/a.epub"));
  EXPECT_FALSE(isBiblePath("/Bibles.epub"));
  EXPECT_FALSE(isBiblePath("/Bible.epub"));
  EXPECT_FALSE(isBiblePath(""));
  EXPECT_FALSE(isBiblePath("/"));
  EXPECT_TRUE(isBibleFolder("/Bibles"));
  EXPECT_TRUE(isBibleFolder("/bibles/more"));
  EXPECT_TRUE(isBibleFolder("/Bible"));
  EXPECT_TRUE(isBibleFolder("/bible/more"));
  EXPECT_FALSE(isBibleFolder("/"));
  EXPECT_FALSE(isBibleFolder("/books/Bibles"));
  EXPECT_FALSE(isBibleFolder("/books/Bible"));
}

TEST(BibleIndex, ReadsConverterFixtures) {
  Index index;
  ASSERT_EQ(index.parse(fixture("bsb-crosspoint-bible.txt")), IndexStatus::Ok);
  EXPECT_STREQ(index.id(), "BSB");
  EXPECT_STREQ(index.title(), "Berean Standard Bible");
  ASSERT_EQ(index.bookCount(), 2);
  EXPECT_EQ(index.chapterCount(), 3);
  EXPECT_STREQ(index.groupName(1), "Gospels & Acts");
  EXPECT_STREQ(index.name(0), "Psalms");
  EXPECT_EQ(index.reference({0, 2}), "Psalm 2");
  ASSERT_EQ(index.parse(fixture("kjv-crosspoint-bible.txt")), IndexStatus::Ok);
  EXPECT_STREQ(index.id(), "KJV");
  EXPECT_EQ(index.findBook("ACT"), 0);
}

TEST(BibleIndex, MapsBetweenSpineAndChapter) {
  const Index index = sample();
  EXPECT_EQ(index.chapterCount(), 241);
  EXPECT_EQ(index.spineIndex({0, 1}), 0);
  EXPECT_EQ(index.spineIndex({2, 23}), 112);
  for (int spine = 0; spine < index.chapterCount(); ++spine) EXPECT_EQ(index.spineIndex(index.chapterAt(spine)), spine);
  EXPECT_EQ(index.chapterAt(-5), (Chapter{0, 1}));
  EXPECT_EQ(index.chapterAt(241), (Chapter{3, 1}));
  EXPECT_EQ(index.findBook("REV"), -1);
  EXPECT_EQ(index.groupCount(), 3);
  EXPECT_EQ(index.groupOf(2), 1);
  EXPECT_EQ(index.firstBookOf(2), 3);
}

TEST(BibleIndex, AcceptsUngroupedBooksAndCrlf) {
  Index index;
  ASSERT_EQ(index.parse("crosspoint-bible\t1\r\nid\tA\r\ntitle\tB\r\n\r\nbook\t1SA\t2\tX\tX"), IndexStatus::Ok);
  EXPECT_STREQ(index.groupName(0), "");
  EXPECT_EQ(index.chapterCount(), 2);
}

TEST(BibleIndex, RejectsBadIndexes) {
  Index index = sample();
  EXPECT_EQ(index.parse(""), IndexStatus::NotAnIndex);
  EXPECT_EQ(index.bookCount(), 0);
  EXPECT_STREQ(index.id(), "");
  EXPECT_EQ(index.parse("something\t1\n"), IndexStatus::NotAnIndex);
  EXPECT_EQ(index.parse("crosspoint-bible\t2\n"), IndexStatus::UnknownVersion);
  EXPECT_EQ(index.parse(HEADER + std::string(MAX_INDEX_BYTES, 'x')), IndexStatus::TooLarge);
  const std::string good = bookLine("GEN", 5);
  for (const std::string& body : std::initializer_list<std::string>{
           "", bookLine("GEN", 0), bookLine("GEN", 201), bookLine("GE", 1), bookLine("gen", 1), bookLine("GEN", 1, ""),
           good + good, good + "id\tTWO\n", good + "title\tTwo\n", good + "extra\t1\n", good + "group\t\n",
           good + "book\tEXO\t1\tA\n", good + "book\tEXO\t1\tA\tB\tC\n", good + "book\tEXO\t1x\tA\tB\n",
           good + "book\tEXO\t1\tA\x01\tB\n", good + std::string("notice\ta\0b\n", 11)}) {
    EXPECT_EQ(index.parse(HEADER + body), IndexStatus::Malformed) << body;
    EXPECT_EQ(index.chapterCount(), 0);
  }
  EXPECT_EQ(index.parse("crosspoint-bible\n"), IndexStatus::NotAnIndex);
  EXPECT_EQ(index.parse("crosspoint-bible\t1\nid\t1234567890123\ntitle\tT\n" + good), IndexStatus::Malformed);
  EXPECT_EQ(index.parse("crosspoint-bible\t1\nid\tA\ntitle\t" + std::string(65, 't') + "\n" + good),
            IndexStatus::Malformed);
  EXPECT_EQ(index.parse("crosspoint-bible\t1\ntitle\tT\n" + good), IndexStatus::Malformed);
}

TEST(BibleIndex, LimitsBooks) {
  std::string body;
  for (int i = 0; i < 100; ++i) body += bookLine(std::string(1, 'A' + i / 26) + "A" + char('A' + i % 26), 200);
  Index index = makeIndex(body);
  EXPECT_EQ(index.chapterCount(), 20000);
  EXPECT_EQ(index.parse(HEADER + body + bookLine("ZZZ", 1)), IndexStatus::Malformed);
}

TEST(BibleIndex, SurvivesTruncatedAndDamagedInput) {
  const std::string text = fixture("bsb-crosspoint-bible.txt");
  Index index;
  for (size_t n = 0; n <= text.size(); ++n) {
    const std::string part(text.data(), n);
    if (index.parse(part) == IndexStatus::Ok) {
      EXPECT_GT(index.chapterCount(), 0);
    }
  }
  for (size_t i = 0; i < text.size(); ++i) {
    for (const char c : {'\t', '\n', '\0', '9'}) {
      std::string damaged = text;
      damaged[i] = c;
      if (index.parse(damaged) == IndexStatus::Ok) {
        const Chapter last = index.chapterAt(index.chapterCount());
        EXPECT_FALSE(index.reference(last).empty());
      }
    }
  }
}

TEST(BiblePicker, StepsBooksAndGroupsWithWrap) {
  const Index index = sample();
  EXPECT_EQ(stepBook(index, 0, 1), 1);
  EXPECT_EQ(stepBook(index, 0, -1), 3);
  EXPECT_EQ(stepBook(index, 3, 1), 0);
  EXPECT_EQ(stepGroup(index, 1, 1), 2);
  EXPECT_EQ(stepGroup(index, 3, 1), 0);
  EXPECT_EQ(stepGroup(index, 1, -1), 3);
  EXPECT_EQ(stepGroup(index, 2, -1), 0);
}

TEST(BiblePicker, StepsChapters) {
  EXPECT_EQ(stepChapter(5, 1, 20), 6);
  EXPECT_EQ(stepChapter(1, -1, 20), 20);
  EXPECT_EQ(stepChapter(20, 1, 20), 1);
  EXPECT_EQ(stepChapter(3, -5, 20), 1);
  EXPECT_EQ(stepChapter(18, 5, 20), 20);
  EXPECT_EQ(stepChapter(1, -5, 20), 20);
  EXPECT_EQ(initialChapter({2, 23}, 2), 23);
  EXPECT_EQ(initialChapter({2, 23}, 1), 1);
  EXPECT_EQ(gridColumns(false), 5);
  EXPECT_GT(gridColumns(true), 5);
}

TEST(BiblePicker, KeepsTheChosenChapterInView) {
  EXPECT_EQ(gridTopRow(0, 1, 5, 10, 150), 0);
  EXPECT_EQ(gridTopRow(0, 119, 5, 10, 150), 14);
  EXPECT_EQ(gridTopRow(14, 100, 5, 10, 150), 14);
  EXPECT_EQ(gridTopRow(14, 1, 5, 10, 150), 0);
  EXPECT_EQ(gridTopRow(0, 150, 5, 10, 150), 20);
  EXPECT_EQ(gridTopRow(3, 5, 5, 10, 21), 0);
}

TEST(BibleTarget, MatchesByCodeAcrossOrders) {
  const Index from = sample();
  const Index to = makeIndex(bookLine("PSA", 150) + bookLine("GEN", 50));
  const Target target = resolveTarget(from, {0, 12}, to);
  EXPECT_EQ(target.match, Match::Same);
  EXPECT_EQ(target.at, (Chapter{1, 12}));
}

TEST(BibleTarget, OffersTheLastChapterPastTheEnd) {
  const Target target = resolveTarget(sample(), {2, 140}, makeIndex(bookLine("PSA", 100)));
  EXPECT_EQ(target.match, Match::LastChapter);
  EXPECT_EQ(target.at, (Chapter{0, 100}));
}

TEST(BibleTarget, OffersANearbyBook) {
  const Index from = sample();
  Target target = resolveTarget(from, {1, 3}, makeIndex(bookLine("GEN", 50) + bookLine("JUD", 1) + bookLine("PSA", 9)));
  EXPECT_EQ(target.match, Match::OtherBook);
  EXPECT_EQ(target.at, (Chapter{2, 1}));
  target = resolveTarget(from, {3, 1}, makeIndex(bookLine("EXO", 40) + bookLine("GEN", 50)));
  EXPECT_EQ(target.at, (Chapter{0, 1}));
  target = resolveTarget(from, {3, 1}, makeIndex(bookLine("REV", 22)));
  EXPECT_EQ(target.match, Match::OtherBook);
  EXPECT_EQ(target.at, (Chapter{0, 1}));
}
