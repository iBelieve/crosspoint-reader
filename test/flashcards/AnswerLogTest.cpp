#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>

#include "AnswerLog.h"

using namespace flashcards;

namespace {

constexpr char PATH[] = "/flashcards/answers.log";
constexpr uint32_t SET = 77;

Answer answerAt(const int64_t cardId, const int64_t ms, const Rating rating = Rating::Good, const uint32_t set = SET) {
  return Answer{cardId, ms, set, 4000, static_cast<uint8_t>(rating)};
}

class AnswerLogTest : public testing::Test {
 protected:
  void SetUp() override { fake::reset(); }

  fake::Bytes& bytes() { return *fake::files.at(PATH); }

  std::vector<int64_t> cardIds(const uint32_t set = SET) {
    AnswerList list;
    EXPECT_TRUE(log.read(set, list));
    std::vector<int64_t> ids;
    for (size_t i = 0; i < list.count; i++) ids.push_back(list.items[i].cardId);
    return ids;
  }

  AnswerLog log{PATH};
};

using Ids = std::vector<int64_t>;

}  // namespace

TEST_F(AnswerLogTest, MissingLogIsEmpty) {
  EXPECT_EQ(cardIds(), Ids{});
  EXPECT_TRUE(log.clear(SET));
}

TEST_F(AnswerLogTest, WorksOnANewSdCard) {
  fake::folders.clear();
  EXPECT_EQ(cardIds(), Ids{});
  fake::folders.clear();
  EXPECT_TRUE(log.append(answerAt(1, 1000)));
}

TEST_F(AnswerLogTest, KeepsAnswersInOrder) {
  ASSERT_TRUE(log.append(answerAt(1, 1000, Rating::Again)));
  ASSERT_TRUE(log.append(answerAt(2, 2000, Rating::Easy)));
  AnswerList list;
  ASSERT_TRUE(log.read(SET, list));
  ASSERT_EQ(list.count, 2u);
  EXPECT_EQ(list.items[0].cardId, 1);
  EXPECT_EQ(list.items[0].answeredAtMs, 1000);
  EXPECT_EQ(list.items[0].takenMs, 4000u);
  EXPECT_EQ(list.items[0].kind, 1);
  EXPECT_EQ(list.items[1].kind, 4);
}

TEST_F(AnswerLogTest, ReadsMoreThanOneChunk) {
  Ids expected;
  for (int64_t i = 1; i <= 100; i++) {
    ASSERT_TRUE(log.append(answerAt(i, i)));
    expected.push_back(i);
  }
  EXPECT_EQ(cardIds(), expected);
}

// The service parses the same fixture in its own tests.
TEST_F(AnswerLogTest, WritesTheBytesTheServiceExpects) {
  ASSERT_TRUE(log.append(Answer{1'600'000'000'123, 1'700'000'100'000, 0x12345678, 4321, 3}));
  ASSERT_TRUE(log.append(Answer{1'600'000'000'456, 1'700'000'200'000, 0x12345678, 1234, 1}));
  ASSERT_TRUE(log.undo(Answer{1'600'000'000'456, 1'700'000'200'000, 0x12345678, 1234, 1}));
  ASSERT_TRUE(log.append(Answer{1'600'000'000'456, 1'700'000'300'000, 0x12345678, 0, 9}));
  ASSERT_TRUE(log.markSending());
  std::ifstream in(std::string(FLASHCARDS_FIXTURE_DIR) + "/answers.log", std::ios::binary);
  EXPECT_EQ(bytes(), fake::Bytes(std::istreambuf_iterator<char>(in), {}));
}

TEST_F(AnswerLogTest, UndoTakesBackOnlyThatAnswer) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  ASSERT_TRUE(log.append(answerAt(2, 2000)));
  ASSERT_TRUE(log.append(answerAt(1, 3000)));
  ASSERT_TRUE(log.undo(answerAt(1, 1000)));
  EXPECT_EQ(cardIds(), (Ids{2, 1}));
  ASSERT_TRUE(log.undo(answerAt(9, 9000)));
  EXPECT_EQ(cardIds(), (Ids{2, 1}));
}

TEST_F(AnswerLogTest, SeparatesCardSets) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  ASSERT_TRUE(log.append(answerAt(2, 2000, Rating::Good, SET + 1)));
  EXPECT_EQ(cardIds(SET), Ids{1});
  EXPECT_EQ(cardIds(SET + 1), Ids{2});
}

// Lose power after every possible number of bytes. Earlier answers survive, and
// the log still works afterwards.
TEST_F(AnswerLogTest, SurvivesPowerLossDuringAnyWrite) {
  for (int64_t budget = 0; budget < static_cast<int64_t>(sizeof(AnswerLogHeader) + sizeof(AnswerRecord)); budget++) {
    fake::reset();
    fake::failTruncate = true;  // no cleanup after the power is gone
    fake::writeBudget = budget;
    EXPECT_FALSE(log.append(answerAt(1, 1000))) << budget;
    fake::failTruncate = false;
    fake::writeBudget = -1;
    EXPECT_EQ(cardIds(), Ids{}) << budget;
    ASSERT_TRUE(log.append(answerAt(2, 2000))) << budget;
    EXPECT_EQ(cardIds(), Ids{2}) << budget;
  }
  for (int64_t budget = 0; budget < static_cast<int64_t>(sizeof(AnswerRecord)); budget++) {
    fake::reset();
    ASSERT_TRUE(log.append(answerAt(1, 1000)));
    fake::failTruncate = true;
    fake::writeBudget = budget;
    EXPECT_FALSE(log.append(answerAt(2, 2000))) << budget;
    fake::failTruncate = false;
    fake::writeBudget = -1;
    EXPECT_EQ(cardIds(), Ids{1}) << budget;
    ASSERT_TRUE(log.append(answerAt(3, 3000))) << budget;
    EXPECT_EQ(cardIds(), (Ids{1, 3})) << budget;
  }
}

TEST_F(AnswerLogTest, RemovesAPartialRecordAfterAFailedWrite) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  const size_t before = bytes().size();
  fake::writeBudget = 10;
  EXPECT_FALSE(log.append(answerAt(2, 2000)));
  EXPECT_EQ(bytes().size(), before);
}

TEST_F(AnswerLogTest, SkipsDamagedRecords) {
  for (int64_t i = 1; i <= 3; i++) ASSERT_TRUE(log.append(answerAt(i, i)));
  bytes()[sizeof(AnswerLogHeader) + sizeof(AnswerRecord) + offsetof(AnswerRecord, kind)] ^= 1;
  AnswerList list;
  ASSERT_TRUE(log.read(SET, list));
  EXPECT_EQ(list.count, 2u);
  EXPECT_EQ(list.damaged, 1u);
  EXPECT_EQ(cardIds(), (Ids{1, 3}));
}

TEST_F(AnswerLogTest, NeverTouchesALogItDoesNotKnow) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  bytes()[offsetof(AnswerLogHeader, version)]++;
  const fake::Bytes before = bytes();
  AnswerList list;
  EXPECT_FALSE(log.read(SET, list));
  EXPECT_FALSE(log.append(answerAt(2, 2000)));
  EXPECT_EQ(bytes(), before);
}

TEST_F(AnswerLogTest, ReportsReadErrors) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  AnswerList list;
  fake::failReadAfter = 1;
  EXPECT_FALSE(log.read(SET, list));
  EXPECT_EQ(list.count, 0u);
}

// Answering again must not leave two answers for one review.
TEST_F(AnswerLogTest, AnAnswerReportedAsNotSavedIsNotInTheLog) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  fake::failClose = true;
  EXPECT_FALSE(log.append(answerAt(2, 2000)));
  fake::failClose = false;
  EXPECT_EQ(cardIds(), Ids{1});
}

TEST_F(AnswerLogTest, KeepsTryingToRemoveAnUnsavedAnswer) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  fake::failClose = true;
  fake::failTruncate = true;
  EXPECT_FALSE(log.append(answerAt(2, 2000)));
  fake::failClose = false;
  AnswerList list;
  EXPECT_FALSE(log.read(SET, list));  // cannot tell which answers count
  EXPECT_FALSE(log.append(answerAt(2, 2500)));
  LogBytes upload;
  EXPECT_FALSE(AnswerLog(PATH).readForUpload(upload));  // as a sync does
  fake::failTruncate = false;
  ASSERT_TRUE(log.append(answerAt(2, 3000)));
  EXPECT_EQ(cardIds(), (Ids{1, 2}));
}

TEST_F(AnswerLogTest, AnUnreadableCardIsNotAnEmptyLog) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  fake::failLookup = true;
  AnswerList list;
  EXPECT_FALSE(log.read(SET, list));
  EXPECT_FALSE(log.clear(SET + 1));
  fake::failLookup = false;
  EXPECT_EQ(cardIds(), Ids{1});
}

TEST_F(AnswerLogTest, RepairsADamagedHeader) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  ASSERT_TRUE(log.append(answerAt(2, 2000)));
  const fake::Bytes intact = bytes();
  std::fill_n(bytes().begin(), sizeof(AnswerLogHeader), uint8_t{0});
  EXPECT_EQ(cardIds(), (Ids{1, 2}));
  ASSERT_TRUE(log.append(answerAt(3, 3000)));
  EXPECT_TRUE(std::equal(intact.begin(), intact.end(), bytes().begin()));
  EXPECT_EQ(cardIds(), (Ids{1, 2, 3}));
}

TEST_F(AnswerLogTest, AnswersThatMayHaveBeenSentCannotBeUndone) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  ASSERT_TRUE(log.markSending());
  ASSERT_TRUE(log.append(answerAt(2, 2000)));
  AnswerList list;
  ASSERT_TRUE(log.read(SET, list));
  EXPECT_EQ(list.count, 2u);
  EXPECT_EQ(list.sent, 1u);
  ASSERT_TRUE(log.undo(answerAt(1, 1000)));
  ASSERT_TRUE(log.undo(answerAt(2, 2000)));
  EXPECT_EQ(cardIds(), Ids{1});
}

TEST_F(AnswerLogTest, ClearDeletesTheLog) {
  ASSERT_TRUE(log.append(answerAt(1, 1000)));
  EXPECT_FALSE(log.clear(SET));  // the cards on the reader are still these
  EXPECT_EQ(cardIds(), Ids{1});
  ASSERT_TRUE(log.clear(SET + 1));
  EXPECT_FALSE(fake::files.contains(PATH));
  EXPECT_EQ(cardIds(), Ids{});
}
