#include <gtest/gtest.h>

#include <utility>
#include <vector>

#include "StudyQueue.h"
#include "TestCardFile.h"

using namespace flashcards;

namespace {

constexpr char CARDS[] = "/flashcards/cards.bin";
constexpr char LOG[] = "/flashcards/answers.log";
constexpr uint32_t NOON = TestCardFile::DAY0 + 12 * 3600;
constexpr uint32_t DAY = SECONDS_PER_DAY;

class StudyQueueTest : public testing::Test {
 protected:
  void SetUp() override { fake::reset(); }

  void start() {
    built.save(CARDS);
    ASSERT_EQ(file.open(CARDS), CardFileStatus::Ok);
    ASSERT_TRUE(queue.load(file, log));
  }

  uint32_t show(const uint32_t now, const uint16_t deck = ALL_DECKS) { return queue.next(deck, now).card; }

  bool give(const uint32_t card, const Rating rating, const uint32_t now) {
    return queue.answer(card, rating, static_cast<int64_t>(now) * 1000, 4000);
  }

  void expectCounts(const uint32_t now, const uint32_t fresh, const uint32_t learning, const uint32_t reviews,
                    const uint16_t deck = ALL_DECKS) {
    const DeckCounts counts = queue.counts(deck, now);
    EXPECT_EQ(counts.newCards, fresh);
    EXPECT_EQ(counts.learning, learning);
    EXPECT_EQ(counts.reviews, reviews);
  }

  TestCardFile built;
  CardFile file;
  AnswerLog log{LOG};
  StudyQueue queue;
};

}  // namespace

TEST_F(StudyQueueTest, EmptyQueueHasNothingToShow) {
  EXPECT_EQ(show(NOON), NO_CARD);
  EXPECT_FALSE(give(0, Rating::Good, NOON));
  EXPECT_EQ(queue.undo(), NO_CARD);
  start();
  EXPECT_EQ(show(NOON), NO_CARD);
  expectCounts(NOON, 0, 0, 0);
}

TEST_F(StudyQueueTest, ShowsCardsInFileOrderFromTheirDay) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::Review);
  built.addCard(2, deck, CardKind::Review, 1);
  built.addCard(3, deck, CardKind::New);
  start();
  expectCounts(NOON, 1, 0, 1);
  EXPECT_EQ(show(NOON), 0u);
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  EXPECT_EQ(show(NOON), 2u);
  ASSERT_TRUE(give(2, Rating::Easy, NOON));
  EXPECT_EQ(show(NOON), NO_CARD);
  EXPECT_EQ(show(NOON + DAY), 1u);
}

TEST_F(StudyQueueTest, ANewDayStartsAtAnkisRollover) {
  built.addCard(1, built.addDeck("A"), CardKind::Review, 1);
  start();
  EXPECT_EQ(show(TestCardFile::DAY0 - 100), NO_CARD);
  EXPECT_EQ(show(TestCardFile::DAY0 + DAY - 1), NO_CARD);
  EXPECT_EQ(show(TestCardFile::DAY0 + DAY), 0u);
}

TEST_F(StudyQueueTest, NewCardFollowsTheLearningSteps) {
  built.addCard(1, built.addDeck("A"), CardKind::New);
  start();
  EXPECT_FALSE(queue.isRepeat(0));
  EXPECT_EQ(queue.nextInterval(0, Rating::Easy, NOON), 4);
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  EXPECT_TRUE(queue.isRepeat(0));
  EXPECT_EQ(queue.nextInterval(0, Rating::Again, NOON), -60);
  EXPECT_EQ(queue.nextInterval(0, Rating::Hard, NOON), -330);
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON), -600);
  EXPECT_EQ(queue.nextInterval(0, Rating::Easy, NOON), 0);
  ASSERT_TRUE(give(0, Rating::Good, NOON + 60));
  EXPECT_EQ(queue.nextInterval(0, Rating::Hard, NOON + 60), -600);
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON + 60), 0);
  expectCounts(NOON + 60, 0, 1, 0);
  ASSERT_TRUE(give(0, Rating::Good, NOON + 660));
  expectCounts(NOON + 660, 0, 0, 0);
  EXPECT_EQ(show(NOON + 5 * DAY), NO_CARD);
}

TEST_F(StudyQueueTest, TellsWhenARepeatComesBack) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::Review);
  built.addCard(2, deck, CardKind::New);
  built.repeats = {{{{0, 0}, {5, 8}, {2, 4}, {1, 3}}}, {{{6, 9}, {0, 0}, {0, 0}, {0, 0}}}};
  start();
  uint32_t now = NOON;
  const auto days = [&](const Rating rating) { return queue.nextInterval(0, rating, now); };
  for (const auto& expected : {std::pair{5, 8}, {2, 4}, {1, 3}, {1, 3}}) {
    ASSERT_TRUE(give(0, Rating::Again, now += 600));
    EXPECT_EQ(days(Rating::Again), -600);
    EXPECT_EQ(days(Rating::Good), expected.first);
    EXPECT_EQ(days(Rating::Easy), expected.second);
  }
  ASSERT_TRUE(give(0, Rating::Easy, now += 600));
  EXPECT_NE(show(now), 0u);
  EXPECT_NE(show(now + 2 * DAY), 0u);
  EXPECT_EQ(show(now + 3 * DAY), 0u);
  EXPECT_EQ(days(Rating::Good), 0);

  // A new card after Good is on its last step.
  ASSERT_TRUE(give(1, Rating::Good, now));
  EXPECT_EQ(queue.nextInterval(1, Rating::Good, now), 6);
  EXPECT_EQ(queue.nextInterval(1, Rating::Easy, now), 9);
}

TEST_F(StudyQueueTest, DaysAfterAMissEndWithTheDay) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  built.repeats = {{{{0, 0}, {5, 8}, {2, 4}, {1, 3}}}};
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON + 600), 5);
  const uint32_t tomorrow = NOON + DAY;
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, tomorrow), 0);
  EXPECT_EQ(queue.nextInterval(0, Rating::Easy, tomorrow), 0);
  ASSERT_TRUE(give(0, Rating::Again, tomorrow));
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, tomorrow + 600), 0);
  ASSERT_TRUE(give(0, Rating::Good, tomorrow + 600));
  EXPECT_EQ(show(tomorrow + 9 * DAY), NO_CARD);
}

TEST_F(StudyQueueTest, CardsOfANoteDoNotMeetWithoutASync) {
  const uint16_t deck = built.addDeck("A");
  built.decks[deck].flags = DECK_BURIES_REVIEWS;
  built.addCard(1, deck, CardKind::Review);
  built.addCard(2, deck, CardKind::Review, 1);
  start();
  expectCounts(NOON + DAY, 0, 0, 1);
  EXPECT_EQ(show(NOON + DAY), 0u);
  ASSERT_TRUE(give(0, Rating::Good, NOON + DAY));
  expectCounts(NOON + DAY, 0, 0, 0);
  EXPECT_EQ(show(NOON + 2 * DAY), 1u);
}

TEST_F(StudyQueueTest, AMissLeftOverFromYesterdayHidesTheOtherSide) {
  const uint16_t deck = built.addDeck("A");
  built.decks[deck].flags = DECK_BURIES_REVIEWS;
  built.addCard(1, deck, CardKind::Review);
  built.addCard(2, deck, CardKind::Review, 1);
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  expectCounts(NOON + DAY, 0, 1, 0);
  ASSERT_TRUE(give(0, Rating::Good, NOON + DAY));
  EXPECT_EQ(show(NOON + DAY), NO_CARD);
  EXPECT_EQ(show(NOON + 2 * DAY), 1u);
}

TEST_F(StudyQueueTest, AMissLeftOverInAnotherDeckHidesNothing) {
  const uint16_t top = built.addDeck("Top");
  const uint16_t left = built.addDeck("A", top);
  const uint16_t right = built.addDeck("B", top);
  built.decks[left].flags = built.decks[right].flags = DECK_BURIES_REVIEWS;
  built.addCard(1, left, CardKind::Review);
  built.addCard(2, right, CardKind::Review, 1);
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  EXPECT_EQ(queue.counts(right, NOON + DAY).reviews, 1);
  EXPECT_EQ(queue.counts(top, NOON + DAY).reviews, 0);
}

TEST_F(StudyQueueTest, OnlyTheKindsThatTheDeckBuriesAreHidden) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::New);
  built.addCard(2, deck, CardKind::Review);
  start();
  expectCounts(NOON, 1, 0, 1);
  for (const uint16_t flags : {DECK_BURIES_REVIEWS, DECK_BURIES_NEW}) {
    fake::reset();
    built.decks[deck].flags = flags;
    start();
    // The review comes first, so the new card never hides it.
    expectCounts(NOON, flags == DECK_BURIES_NEW ? 0 : 1, 0, 1);
    ASSERT_TRUE(give(0, Rating::Easy, NOON));
    expectCounts(NOON, 0, 0, 1);
  }
}

TEST_F(StudyQueueTest, ACardInItsStepsHidesTheOthers) {
  const uint16_t deck = built.addDeck("A");
  built.decks[deck].flags = DECK_BURIES_REVIEWS;
  built.addCard(1, deck, CardKind::Review);
  auto& learning = built.addCard(2, deck, CardKind::Learning);
  learning.dueAt = NOON + 600;
  learning.stepsLeft = 1;
  start();
  expectCounts(NOON, 0, 1, 0);
}

TEST_F(StudyQueueTest, ALeechThatAnkiSuspendsDoesNotComeBack) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::Review).flags = CARD_SUSPENDED_BY_AGAIN;
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  expectCounts(NOON, 0, 0, 0);
  EXPECT_EQ(show(NOON + 5 * DAY), NO_CARD);
  EXPECT_EQ(queue.undo(), 0u);
  ASSERT_TRUE(give(0, Rating::Hard, NOON));
  EXPECT_EQ(show(NOON + 3 * DAY), 0u);
  ASSERT_TRUE(give(0, Rating::Again, NOON + 3 * DAY));
  EXPECT_EQ(show(NOON + 5 * DAY), NO_CARD);
}

TEST_F(StudyQueueTest, LapsedReviewFollowsTheRelearningSteps) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  EXPECT_EQ(queue.nextInterval(0, Rating::Again, NOON), -600);
  EXPECT_EQ(queue.nextInterval(0, Rating::Hard, NOON), -900);  // one step: half as long again
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON), 0);
}

TEST_F(StudyQueueTest, ContinuesALearningCardAtItsStep) {
  CardRecord& card = built.addCard(1, built.addDeck("A"), CardKind::Learning);
  card.dueAt = NOON;
  card.stepsLeft = 1;
  card.next[1] = -600;
  start();
  expectCounts(NOON, 0, 1, 0);
  EXPECT_EQ(show(NOON), 0u);
  ASSERT_TRUE(give(0, Rating::Hard, NOON));
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON), 0);  // it was on the last step
}

TEST_F(StudyQueueTest, AStepOfADayCountsAsLearningWithinTheReviewLimit) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 0, 2);
  built.addCard(1, deck, CardKind::Learning).stepsLeft = 1;
  built.addCard(2, deck, CardKind::Review);
  built.addCard(3, deck, CardKind::Review);
  start();
  expectCounts(NOON, 0, 1, 1);
  EXPECT_EQ(show(NOON), 0u);
}

// Anki stores no steps left when FSRS goes on after the last one.
TEST_F(StudyQueueTest, HardAfterTheLastStepRepeatsIt) {
  CardRecord& card = built.addCard(1, built.addDeck("A"), CardKind::Learning);
  card.dueAt = NOON;
  card.stepsLeft = 0;
  card.next[1] = -600;
  start();
  ASSERT_TRUE(give(0, Rating::Hard, NOON));
  EXPECT_EQ(queue.nextInterval(0, Rating::Hard, NOON), -600);
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON), 0);
}

TEST_F(StudyQueueTest, LimitsForTodayEndWithTheFirstDay) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 1, 100);
  built.decks[0].newFirstDay = 3;
  for (int64_t id = 1; id <= 5; id++) built.addCard(id, deck, CardKind::New);
  start();
  expectCounts(NOON, 3, 0, 0);
  expectCounts(NOON + DAY, 1, 0, 0);
}

TEST_F(StudyQueueTest, LearningCardsComeBackOnTimeOrEarlyWhenNothingElseIsLeft) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::New);
  built.addCard(2, deck, CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  EXPECT_EQ(show(NOON + 59), 1u);
  EXPECT_EQ(show(NOON + 60), 0u);
  ASSERT_TRUE(give(1, Rating::Good, NOON + 5));
  EXPECT_EQ(show(NOON + 6), 0u);
}

TEST_F(StudyQueueTest, SaysWhenToComeBack) {
  built.header.learnAheadSecs = 0;
  built.addCard(1, built.addDeck("A"), CardKind::New);
  start();
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  const NextCard next = queue.next(ALL_DECKS, NOON + 1);
  EXPECT_EQ(next.card, NO_CARD);
  EXPECT_EQ(next.waitUntil, NOON + 600);
}

TEST_F(StudyQueueTest, TheWaitEndsWhenTheCardMayBeShownEarly) {
  built.header.learnAheadSecs = 200;
  built.addCard(1, built.addDeck("A"), CardKind::New);
  start();
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  const uint32_t wait = queue.next(ALL_DECKS, NOON + 1).waitUntil;
  EXPECT_EQ(wait, NOON + 400);
  EXPECT_EQ(show(wait - 1), NO_CARD);
  EXPECT_EQ(show(wait), 0u);
}

TEST_F(StudyQueueTest, CardReturnsOnItsNextDayWithoutASync) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Hard, NOON));
  EXPECT_EQ(show(NOON + 2 * DAY), NO_CARD);
  EXPECT_EQ(show(NOON + 3 * DAY), 0u);
  EXPECT_EQ(queue.nextInterval(0, Rating::Good, NOON + 3 * DAY), 0);
  EXPECT_EQ(queue.nextInterval(0, Rating::Again, NOON + 3 * DAY), -600);
  ASSERT_TRUE(give(0, Rating::Again, NOON + 3 * DAY));
  EXPECT_EQ(show(NOON + 3 * DAY + 600), 0u);
  ASSERT_TRUE(give(0, Rating::Good, NOON + 3 * DAY + 600));
  EXPECT_EQ(show(NOON + 30 * DAY), NO_CARD);
}

TEST_F(StudyQueueTest, DailyLimitsHoldAfterSkippedDays) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 1, 2);
  for (int64_t id = 1; id <= 4; id++) built.addCard(id, deck, CardKind::Review, id <= 2 ? 0 : 1);
  built.addCard(5, deck, CardKind::New, 0);
  built.addCard(6, deck, CardKind::New, 1);
  start();
  const uint32_t tomorrow = NOON + DAY;
  expectCounts(tomorrow, 0, 0, 2);
  ASSERT_TRUE(give(show(tomorrow), Rating::Good, tomorrow));
  ASSERT_TRUE(give(show(tomorrow), Rating::Good, tomorrow));
  EXPECT_EQ(show(tomorrow), NO_CARD);  // new cards count towards the review limit
  expectCounts(tomorrow, 0, 0, 0);
  expectCounts(tomorrow + DAY, 0, 0, 2);

  built.header.flags = FILE_NEW_IGNORES_REVIEW_LIMIT;
  start();
  expectCounts(tomorrow, 1, 0, 0);
  EXPECT_EQ(show(tomorrow), 4u);
  ASSERT_TRUE(give(4, Rating::Easy, tomorrow));
  EXPECT_EQ(show(tomorrow), NO_CARD);
  expectCounts(tomorrow + DAY, 1, 0, 2);
}

TEST_F(StudyQueueTest, NewCardsUseUpTheReviewLimit) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 5, 2);
  for (int64_t id = 1; id <= 3; id++) built.addCard(id, deck, CardKind::New);
  built.addCard(4, deck, CardKind::Review);
  start();
  expectCounts(NOON, 1, 0, 1);  // due reviews go first, as in Anki
  EXPECT_EQ(show(NOON), 0u);
  ASSERT_TRUE(give(0, Rating::Easy, NOON));
  expectCounts(NOON, 0, 0, 1);
  EXPECT_EQ(show(NOON), 3u);
}

TEST_F(StudyQueueTest, AnEarlierNewCardDoesNotDisplaceADueReview) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 1, 2);
  built.addCard(1, deck, CardKind::New, 0);
  built.addCard(2, deck, CardKind::Review, 0);
  built.addCard(3, deck, CardKind::Review, 1);
  start();
  expectCounts(NOON + DAY, 0, 0, 2);
  EXPECT_EQ(show(NOON + DAY), 1u);
}

// The same ratings give this order in Anki.
TEST_F(StudyQueueTest, CardsShownEarlyTakeTurns) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::New);
  built.addCard(2, deck, CardKind::New);
  start();
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  std::vector<uint32_t> shown;
  for (uint32_t now = NOON + 5; now < NOON + 30; now += 5) {
    shown.push_back(show(now));
    StudyQueue again;
    ASSERT_TRUE(again.load(file, log));
    EXPECT_EQ(again.next(ALL_DECKS, now).card, shown.back());
    ASSERT_TRUE(give(shown.back(), Rating::Again, now));
  }
  EXPECT_EQ(shown, (std::vector<uint32_t>{1, 0, 1, 0, 1}));
}

TEST_F(StudyQueueTest, AStepIntoTheNextDayIsDueFromItsStart) {
  const uint16_t deck = built.addDeck("A");
  built.decks[0].learnSteps[1] = DAY;
  built.addCard(1, deck, CardKind::New).next[2] = -static_cast<int32_t>(DAY);
  start();
  const uint32_t evening = NOON + 8 * 3600;
  ASSERT_TRUE(give(0, Rating::Again, evening));
  ASSERT_TRUE(give(0, Rating::Good, evening + 60));
  EXPECT_EQ(show(evening + 61), NO_CARD);
  expectCounts(evening + 61, 0, 0, 0);
  const uint32_t morning = TestCardFile::DAY0 + DAY;
  EXPECT_EQ(show(morning), 0u);
  EXPECT_EQ(queue.nextInterval(0, Rating::Again, morning), -60);  // still in its learning steps
  EXPECT_EQ(queue.nextInterval(0, Rating::Hard, morning), -static_cast<int32_t>(DAY));
  ASSERT_TRUE(give(0, Rating::Good, morning));
  EXPECT_EQ(show(morning + 9 * DAY), NO_CARD);
}

TEST_F(StudyQueueTest, ParentLimitsApplyOnlyWhenStudyingTheParent) {
  const uint16_t parent = built.addDeck("P", NO_DECK, 10, 1);
  const uint16_t a = built.addDeck("A", parent);
  const uint16_t b = built.addDeck("B", parent);
  built.addCard(1, a, CardKind::Review);
  built.addCard(2, b, CardKind::Review);
  start();
  expectCounts(NOON, 0, 0, 1, parent);
  expectCounts(NOON, 0, 0, 1, a);
  expectCounts(NOON, 0, 0, 1, b);
  EXPECT_EQ(show(NOON, b), 1u);
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  EXPECT_EQ(show(NOON, parent), NO_CARD);
  EXPECT_EQ(show(NOON, b), 1u);
  EXPECT_EQ(show(NOON, a), NO_CARD);
}

TEST_F(StudyQueueTest, LoadRestoresTheSession) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 100, 30);
  for (int64_t id = 1; id <= 40; id++) built.addCard(id, deck, id % 2 ? CardKind::New : CardKind::Review);
  start();
  uint32_t now = NOON;
  for (int i = 0; i < 25; i++, now += 20) {
    ASSERT_TRUE(give(show(now), static_cast<Rating>(1 + i % 4), now));
  }
  StudyQueue again;
  ASSERT_TRUE(again.load(file, log));
  for (uint32_t t = now; t < now + 3 * DAY; t += 977) {
    EXPECT_EQ(again.next(ALL_DECKS, t).card, queue.next(ALL_DECKS, t).card) << t;
    EXPECT_EQ(again.next(ALL_DECKS, t).waitUntil, queue.next(ALL_DECKS, t).waitUntil) << t;
  }
}

TEST_F(StudyQueueTest, UndoRestoresEachEarlierState) {
  const uint16_t deck = built.addDeck("A", NO_DECK, 1, 2);
  built.addCard(1, deck, CardKind::New);
  built.addCard(2, deck, CardKind::Review);
  start();
  EXPECT_FALSE(queue.canUndo());
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  ASSERT_TRUE(give(1, Rating::Good, NOON + 10));
  expectCounts(NOON + 10, 0, 1, 0);
  EXPECT_EQ(queue.undo(), 1u);
  expectCounts(NOON + 10, 0, 1, 1);
  EXPECT_EQ(queue.undo(), 0u);
  expectCounts(NOON + 10, 1, 0, 1);
  EXPECT_FALSE(queue.isRepeat(0));
  EXPECT_FALSE(queue.canUndo());
  EXPECT_EQ(queue.undo(), NO_CARD);
}

TEST_F(StudyQueueTest, IgnoresAnswersFromAnotherCardFile) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  built.header.setId++;
  start();
  EXPECT_EQ(show(NOON), 0u);
  EXPECT_FALSE(queue.canUndo());
}

TEST_F(StudyQueueTest, AFailedSaveChangesNothing) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  start();
  fake::writeBudget = 5;
  EXPECT_FALSE(give(0, Rating::Good, NOON));
  EXPECT_EQ(show(NOON), 0u);
  EXPECT_FALSE(queue.canUndo());
  fake::writeBudget = -1;
  EXPECT_TRUE(give(0, Rating::Good, NOON));

  fake::writeBudget = 5;
  EXPECT_EQ(queue.undo(), NO_CARD);
  EXPECT_EQ(show(NOON), NO_CARD);
  EXPECT_TRUE(queue.canUndo());
}

TEST_F(StudyQueueTest, AFailedUndoChangesNothing) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  for (int reads = 0; reads < 4; reads++) {
    fake::failReadAfter = reads;
    EXPECT_EQ(queue.undo(), NO_CARD) << reads;
    fake::failReadAfter = -1;
    EXPECT_TRUE(queue.canUndo());
    expectCounts(NOON, 0, 1, 0);
  }
  EXPECT_EQ(queue.undo(), 0u);
}

TEST_F(StudyQueueTest, CannotUndoAnswersThatMayHaveBeenSent) {
  const uint16_t deck = built.addDeck("A");
  built.addCard(1, deck, CardKind::Review);
  built.addCard(2, deck, CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  ASSERT_TRUE(log.markSending());
  ASSERT_TRUE(queue.load(file, log));
  EXPECT_FALSE(queue.canUndo());
  ASSERT_TRUE(give(1, Rating::Good, NOON));
  EXPECT_EQ(queue.undo(), 1u);
  EXPECT_FALSE(queue.canUndo());
  EXPECT_EQ(show(NOON), 1u);
}

TEST_F(StudyQueueTest, CannotUndoOnceSendingHasStarted) {
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  start();
  ASSERT_TRUE(give(0, Rating::Good, NOON));
  ASSERT_TRUE(log.markSending());
  const fake::Bytes before = *fake::files.at(LOG);
  EXPECT_EQ(queue.undo(), NO_CARD);
  EXPECT_EQ(*fake::files.at(LOG), before);
  EXPECT_EQ(show(NOON), NO_CARD);
}

TEST_F(StudyQueueTest, LoadFailsOnUnreadableFiles) {
  built.addCard(1, built.addDeck("A"), CardKind::Review).kind = 9;
  built.save(CARDS);
  ASSERT_EQ(file.open(CARDS), CardFileStatus::Ok);
  EXPECT_FALSE(queue.load(file, log));
  EXPECT_EQ(show(NOON), NO_CARD);
}

TEST_F(StudyQueueTest, DeckWithoutStepsFinishesARepeat) {
  const uint16_t deck = built.addDeck("A");
  built.decks[0].learnStepCount = 0;
  built.decks[0].relearnStepCount = 0;
  built.addCard(1, deck, CardKind::Review).next[0] = 1;
  start();
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  EXPECT_EQ(show(NOON), NO_CARD);
  ASSERT_EQ(show(NOON + DAY), 0u);
  EXPECT_EQ(queue.nextInterval(0, Rating::Again, NOON + DAY), 0);
  ASSERT_TRUE(give(0, Rating::Again, NOON + DAY));
  EXPECT_EQ(show(NOON + 9 * DAY), NO_CARD);
}

class CardActionTest : public StudyQueueTest {
 protected:
  // Cards 0 and 1 belong to one note.
  void SetUp() override {
    StudyQueueTest::SetUp();
    const uint16_t deck = built.addDeck("A");
    for (int64_t id = 1; id <= 3; id++) built.addCard(id, deck, CardKind::Review).note = id == 3 ? 1 : 0;
    start();
  }

  bool act(const uint32_t card, const CardAction how, const uint32_t now = NOON) {
    return queue.act(card, how, static_cast<int64_t>(now) * 1000);
  }
};

TEST_F(CardActionTest, BuriedCardsComeBackTheNextDay) {
  ASSERT_TRUE(act(0, CardAction::BuryCard));
  EXPECT_EQ(show(NOON), 1u);
  expectCounts(NOON, 0, 0, 2);
  expectCounts(NOON + DAY, 0, 0, 3);
}

TEST_F(CardActionTest, BuryingANoteHidesAllItsCards) {
  ASSERT_TRUE(act(1, CardAction::BuryNote));
  EXPECT_EQ(show(NOON), 2u);
  expectCounts(NOON, 0, 0, 1);
  expectCounts(NOON + DAY, 0, 0, 3);
}

TEST_F(CardActionTest, SuspendedCardsStayAway) {
  ASSERT_TRUE(act(0, CardAction::SuspendCard));
  expectCounts(NOON + DAY, 0, 0, 2);
  ASSERT_TRUE(act(1, CardAction::SuspendNote));
  expectCounts(NOON + DAY, 0, 0, 1);
}

TEST_F(CardActionTest, ALearningCardCanBeBuried) {
  ASSERT_TRUE(give(0, Rating::Again, NOON));
  expectCounts(NOON, 0, 1, 2);
  ASSERT_TRUE(act(0, CardAction::BuryCard, NOON + 60));
  expectCounts(NOON + 60, 0, 0, 2);
  expectCounts(NOON + DAY, 0, 1, 2);
}

TEST_F(CardActionTest, SurvivesAReload) {
  ASSERT_TRUE(act(0, CardAction::BuryNote));
  ASSERT_TRUE(queue.load(file, log));
  EXPECT_EQ(show(NOON), 2u);
}

TEST_F(CardActionTest, UndoBringsTheWholeNoteBack) {
  ASSERT_TRUE(act(1, CardAction::SuspendNote));
  EXPECT_EQ(queue.undo(), 1u);
  expectCounts(NOON, 0, 0, 3);
  EXPECT_FALSE(queue.canUndo());
}

TEST_F(CardActionTest, NothingChangesWhenItCannotBeSaved) {
  fake::writeBudget = 0;
  EXPECT_FALSE(act(0, CardAction::SuspendCard));
  fake::writeBudget = -1;
  expectCounts(NOON, 0, 0, 3);
  EXPECT_FALSE(act(99, CardAction::BuryCard));
}

TEST_F(CardActionTest, FlagsOneCardAndMarksTheWholeNote) {
  ASSERT_TRUE(act(0, CardAction::FlagCard));
  ASSERT_TRUE(act(0, CardAction::MarkNote));
  ASSERT_TRUE(queue.load(file, log));
  EXPECT_TRUE(queue.isFlagged(0));
  EXPECT_FALSE(queue.isFlagged(1));
  EXPECT_TRUE(queue.isMarked(1));
  EXPECT_FALSE(queue.isMarked(2));
  EXPECT_EQ(show(NOON), 0u);  // the card stays
  expectCounts(NOON, 0, 0, 3);
  EXPECT_EQ(queue.undo(), 0u);
  EXPECT_FALSE(queue.isMarked(0));
  ASSERT_TRUE(act(0, CardAction::UnflagCard));
  EXPECT_FALSE(queue.isFlagged(0));
}

TEST_F(CardActionTest, ReadsFlagsFromTheCardFile) {
  built.cards[0].flags = CARD_FLAGGED;
  built.cards[2].flags = CARD_MARKED;
  file.close();
  start();
  EXPECT_TRUE(queue.isFlagged(0));
  EXPECT_FALSE(queue.isMarked(0));
  EXPECT_TRUE(queue.isMarked(2));
}
