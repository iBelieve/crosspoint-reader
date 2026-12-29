#include <gtest/gtest.h>

#include <functional>
#include <string>

#include "AnswerLog.h"
#include "CardFile.h"
#include "CardSync.h"
#include "TestCardFile.h"

using namespace flashcards;

namespace {

constexpr SyncPaths PATHS{
    .cards = "/flashcards/cards.bin", .newCards = "/flashcards/cards.new", .answers = "/flashcards/answers.log"};
constexpr uint32_t OLD_SET = 77;
constexpr uint32_t NEW_SET = 78;

fake::Bytes cardFile(const uint32_t setId) {
  TestCardFile file;
  file.header.setId = setId;
  file.addCard(1, file.addDeck("Deck"), CardKind::Review);
  return file.bytes();
}

class FakeService final : public CardService {
 public:
  int answersStatus = 200;
  int cardsStatus = 200;
  bool saves = true;
  fake::Bytes reply = cardFile(NEW_SET);
  std::vector<fake::Bytes> received;
  int fetches = 0;
  std::function<void()> whileSending = [] {};

  bool reachable = true;

  bool connect() override { return reachable; }
  int sendAnswers(const uint8_t* log, const size_t bytes) override {
    received.emplace_back(log, log + bytes);
    whileSending();
    return answersStatus;
  }
  int fetchCards(const char* path, bool& saved) override {
    fetches++;
    fake::files[path] = std::make_shared<fake::Bytes>(reply);
    saved = saves;
    return cardsStatus;
  }
};

class CardSyncTest : public testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    fake::files[PATHS.cards] = std::make_shared<fake::Bytes>(cardFile(OLD_SET));
  }

  void answer(const int64_t cardId) { ASSERT_TRUE(log.append(Answer{cardId, 1000 + cardId, OLD_SET, 4000, 3})); }

  AnswerList oldAnswers() {
    AnswerList list;
    EXPECT_TRUE(log.read(OLD_SET, list));
    return list;
  }

  uint32_t installedSet() {
    CardFile cards;
    EXPECT_EQ(cards.open(PATHS.cards), CardFileStatus::Ok);
    const uint32_t set = cards.header().setId;
    cards.close();
    return set;
  }

  // After a failure the reader must go on as before, with every answer.
  void expectNothingLost(const size_t answers) {
    EXPECT_EQ(installedSet(), OLD_SET);
    EXPECT_EQ(oldAnswers().count, answers);
    EXPECT_FALSE(fake::files.contains(PATHS.newCards));
  }

  AnswerLog log{PATHS.answers};
  FakeService service;
};

}  // namespace

TEST_F(CardSyncTest, SendsAnswersThenInstallsNewCards) {
  answer(1);
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::Ok);
  ASSERT_EQ(service.received.size(), 1u);
  // The header, the answer and the mark that it may have been sent.
  EXPECT_EQ(service.received[0].size(), sizeof(AnswerLogHeader) + 2 * sizeof(AnswerRecord));
  EXPECT_EQ(installedSet(), NEW_SET);
  EXPECT_EQ(oldAnswers().count, 0u);
  EXPECT_FALSE(fake::files.contains(PATHS.newCards));
}

TEST_F(CardSyncTest, SendsNothingWithoutAnswers) {
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::Ok);
  EXPECT_TRUE(service.received.empty());
  EXPECT_EQ(installedSet(), NEW_SET);
}

TEST_F(CardSyncTest, FirstSyncWorksWithoutCards) {
  fake::reset();
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::Ok);
  EXPECT_EQ(installedSet(), NEW_SET);
}

TEST_F(CardSyncTest, AnswersAreMarkedBeforeTheyAreSent) {
  answer(1);
  size_t sent = 0;
  service.whileSending = [&] { sent = oldAnswers().sent; };
  service.answersStatus = 0;  // the reply is lost
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::NoReply);
  EXPECT_EQ(sent, 1u);
  EXPECT_EQ(service.fetches, 0);
  expectNothingLost(1);
}

TEST_F(CardSyncTest, AnswersCanBeUndoneWhileTheServiceCannotBeReached) {
  answer(1);
  service.reachable = false;
  const fake::Bytes before = *fake::files.at(PATHS.answers);
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::NoReply);
  EXPECT_EQ(*fake::files.at(PATHS.answers), before);
  EXPECT_TRUE(service.received.empty());
}

TEST_F(CardSyncTest, NeedsNoSyncWhileTheCardsAreFromToday) {
  EXPECT_EQ(syncNeed(PATHS, TestCardFile::DAY0 + SECONDS_PER_DAY - 1), SyncNeed::None);
  EXPECT_EQ(syncNeed(PATHS, TestCardFile::DAY0 + SECONDS_PER_DAY), SyncNeed::NewDay);
  EXPECT_EQ(syncNeed(PATHS, 0), SyncNeed::None);
  EXPECT_FALSE(fake::files.contains(PATHS.answers));
}

TEST_F(CardSyncTest, NeedsCardsWhenThereAreNone) {
  fake::files.erase(PATHS.cards);
  EXPECT_EQ(syncNeed(PATHS, TestCardFile::DAY0), SyncNeed::NewDay);
}

TEST_F(CardSyncTest, NeedsToSendAnswersUntilTheyArrived) {
  answer(1);
  EXPECT_EQ(syncNeed(PATHS, TestCardFile::DAY0), SyncNeed::Answers);
  service.answersStatus = 0;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::NoReply);
  EXPECT_EQ(syncNeed(PATHS, TestCardFile::DAY0), SyncNeed::Answers);
  service.answersStatus = 200;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::Ok);
  EXPECT_EQ(syncNeed(PATHS, TestCardFile::DAY0), SyncNeed::None);
}

TEST_F(CardSyncTest, ReportsWhyTheServiceRefused) {
  answer(1);
  for (const auto& [http, expected] : {std::pair{401, SyncStatus::WrongToken},
                                       {403, SyncStatus::WrongToken},
                                       {302, SyncStatus::ServiceError},
                                       {502, SyncStatus::ServiceError}}) {
    service.answersStatus = http;
    EXPECT_EQ(syncCards(service, PATHS), expected) << http;
    expectNothingLost(1);
  }
}

TEST_F(CardSyncTest, KeepsEverythingWhenTheCardsDoNotArrive) {
  answer(1);
  for (const auto& [http, expected] : {std::pair{0, SyncStatus::NoReply}, {502, SyncStatus::ServiceError}}) {
    service.cardsStatus = http;
    EXPECT_EQ(syncCards(service, PATHS), expected) << http;
    expectNothingLost(1);
  }
}

TEST_F(CardSyncTest, RefusesDamagedCards) {
  answer(1);
  service.reply.back() ^= 1;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::BadCards);
  expectNothingLost(1);
  service.reply = {'<', 'h', 't', 'm', 'l', '>'};
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::BadCards);
  expectNothingLost(1);
}

TEST_F(CardSyncTest, ReportsAnSdCardFailure) {
  answer(1);
  service.saves = false;
  service.cardsStatus = 0;  // stopping the download early leaves no complete reply
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::StorageError);
  expectNothingLost(1);
  service.saves = true;
  service.cardsStatus = 200;
  fake::failReplace = true;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::StorageError);
  fake::failReplace = false;
  expectNothingLost(1);
}

TEST_F(CardSyncTest, SendsNothingItCannotMarkFirst) {
  answer(1);
  fake::writeBudget = 0;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::StorageError);
  fake::writeBudget = -1;
  EXPECT_TRUE(service.received.empty());
  expectNothingLost(1);
}

TEST_F(CardSyncTest, SendsTheSameAnswersAgainAfterAFailure) {
  answer(1);
  service.cardsStatus = 0;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::NoReply);
  answer(2);
  service.cardsStatus = 200;
  EXPECT_EQ(syncCards(service, PATHS), SyncStatus::Ok);
  ASSERT_EQ(service.received.size(), 2u);
  EXPECT_GT(service.received[1].size(), service.received[0].size());
  EXPECT_EQ(oldAnswers().count, 0u);
}

TEST(NormalizeServiceUrl, AcceptsWhatPeopleType) {
  EXPECT_EQ(normalizeServiceUrl("cards.example.com", false), "https://cards.example.com");
  EXPECT_EQ(normalizeServiceUrl("  https://cards.example.com/ \n", false), "https://cards.example.com");
  EXPECT_EQ(normalizeServiceUrl("https://example.com:8443/cards//", false), "https://example.com:8443/cards");
}

TEST(NormalizeServiceUrl, NeverSendsTheTokenUnencrypted) {
  EXPECT_EQ(normalizeServiceUrl("http://cards.example.com", false), "");
  EXPECT_EQ(normalizeServiceUrl("http://127.0.0.1:5000", true), "http://127.0.0.1:5000");
}

TEST(NormalizeServiceUrl, RefusesWhatIsNotAnAddress) {
  for (const char* typed : {"", "  ", "https://", "https:///", "/cards", "ftp://example.com", "a b", "x.com?a=b",
                            "x.com#a", "user@x.com", "x.com\r\nHost: y"}) {
    EXPECT_EQ(normalizeServiceUrl(typed, true), "") << typed;
  }
}

TEST(NormalizeToken, RemovesOnlySurroundingSpaces) {
  EXPECT_EQ(normalizeToken(" abc123\n"), "abc123");
  EXPECT_EQ(normalizeToken(""), "");
  EXPECT_EQ(normalizeToken("abc\r\nX-Evil: 1"), "");
}
