#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "CardFile.h"
#include "TestCardFile.h"

using namespace flashcards;

namespace {

constexpr char PATH[] = "/flashcards/cards.bin";

class CardFileTest : public testing::Test {
 protected:
  void SetUp() override { fake::reset(); }

  CardFileStatus openBytes(fake::Bytes bytes) {
    fake::files[PATH] = std::make_shared<fake::Bytes>(std::move(bytes));
    return file.open(PATH);
  }

  CardFile file;
};

fake::Bytes readFixture(const std::string& name) {
  std::ifstream in(std::string(FLASHCARDS_FIXTURE_DIR) + "/" + name, std::ios::binary);
  return fake::Bytes(std::istreambuf_iterator<char>(in), {});
}

}  // namespace

TEST(FlashcardCrc, MatchesZlib) {
  EXPECT_EQ(crc32Update(0, "123456789", 9), 0xCBF43926u);
  EXPECT_EQ(crc32Update(crc32Update(0, "1234", 4), "56789", 5), 0xCBF43926u);
}

// The fixture comes from the homelab service's own writer.
TEST_F(CardFileTest, ReadsAFileWrittenByTheService) {
  ASSERT_EQ(openBytes(readFixture("cards.bin")), CardFileStatus::Ok);
  EXPECT_EQ(file.verifyChecksum(), CardFileStatus::Ok);
  EXPECT_EQ(file.header().setId, 0x12345678u);
  EXPECT_EQ(file.header().firstDayStart, 1'700'000'000u);
  EXPECT_EQ(file.header().learnAheadSecs, 1200u);
  EXPECT_EQ(file.header().dayCount, 7);
  ASSERT_EQ(file.deckCount(), 2);
  ASSERT_EQ(file.cardCount(), 2u);

  CardText text;
  ASSERT_TRUE(file.readDeckName(1, text));
  EXPECT_EQ(text.view(), "Verses");
  EXPECT_EQ(file.deck(1).parent, 0);
  EXPECT_EQ(file.deck(1).newPerDay, 2);
  EXPECT_EQ(file.deck(1).reviewsPerDay, 100);
  EXPECT_EQ(file.deck(1).newFirstDay, 5);
  EXPECT_EQ(file.deck(1).reviewsFirstDay, 150);
  EXPECT_EQ(file.deck(1).learnSteps[1], 600u);
  EXPECT_EQ(file.deck(0).flags, 0);
  EXPECT_EQ(file.deck(1).flags, DECK_BURIES_REVIEWS);

  RepeatRecord repeats[2];
  ASSERT_TRUE(file.readRepeats(0, 2, repeats));
  EXPECT_EQ(repeats[0].days[0].good, 17);
  EXPECT_EQ(repeats[0].days[1].easy, 4);
  EXPECT_EQ(repeats[0].days[3].good, 1);
  EXPECT_EQ(repeats[1].days[0].good, 0);
  EXPECT_EQ(file.deck(1).relearnStepCount, 1);

  CardRecord cards[2]{};
  ASSERT_TRUE(file.readCards(0, 2, cards));
  EXPECT_EQ(cards[0].cardId, 1'600'000'000'123);
  EXPECT_EQ(cards[0].deck, 1);
  EXPECT_EQ(cards[0].day, 3);
  EXPECT_EQ(cards[0].kind, static_cast<uint8_t>(CardKind::Review));
  EXPECT_EQ(cards[0].flags, CARD_HINT_ON_REQUEST | CARD_SUSPENDED_BY_AGAIN);
  EXPECT_EQ(cards[0].next[0], -600);
  EXPECT_EQ(cards[0].next[3], 31);
  EXPECT_STREQ(cards[0].labels[3], "1mo");
  EXPECT_EQ(cards[1].dueAt, 1'700'000'500u);
  EXPECT_EQ(cards[1].stepsLeft, 1);
  ASSERT_TRUE(file.readQuestion(cards[0], text));
  EXPECT_EQ(text.view(), "Example 1:1");
  ASSERT_TRUE(file.readAnswer(cards[0], text));
  EXPECT_EQ(text.view(), "The <b>quick</b> brown fox,<br/>it\u2019s said, jumps.");
  ASSERT_TRUE(file.readHint(cards[0], text));
  EXPECT_EQ(text.view(), "Tqbf,\nisj.");
  EXPECT_EQ(cards[0].hintShown, 3);
}

TEST_F(CardFileTest, OpensAnEmptyFile) {
  ASSERT_EQ(openBytes(TestCardFile().bytes()), CardFileStatus::Ok);
  EXPECT_EQ(file.verifyChecksum(), CardFileStatus::Ok);
  CardText text;
  EXPECT_FALSE(file.readDeckName(0, text));
}

TEST_F(CardFileTest, CountsTheDecksAboveADeck) {
  TestCardFile source;
  const auto bible = source.addDeck("Bible");
  const auto catechism = source.addDeck("Catechism", bible);
  const auto creed = source.addDeck("Creed", catechism);
  const auto verses = source.addDeck("Verses", bible);

  ASSERT_EQ(openBytes(source.bytes()), CardFileStatus::Ok);
  EXPECT_EQ(file.deckDepth(bible), 0);
  EXPECT_EQ(file.deckDepth(catechism), 1);
  EXPECT_EQ(file.deckDepth(creed), 2);
  EXPECT_EQ(file.deckDepth(verses), 1);
}

TEST_F(CardFileTest, RejectsMissingForeignAndNewerFiles) {
  EXPECT_EQ(file.open(PATH), CardFileStatus::Missing);
  EXPECT_EQ(file.verifyChecksum(), CardFileStatus::Missing);
  EXPECT_EQ(openBytes({}), CardFileStatus::NotACardFile);
  EXPECT_EQ(openBytes(fake::Bytes(200, 'x')), CardFileStatus::NotACardFile);

  TestCardFile newer;
  newer.header.version = CARD_FILE_VERSION + 1;
  EXPECT_EQ(openBytes(newer.bytes()), CardFileStatus::UnsupportedVersion);
}

TEST_F(CardFileTest, RejectsEveryTruncation) {
  TestCardFile built;
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  const fake::Bytes whole = built.bytes();
  for (size_t len = 0; len < whole.size(); len++) {
    EXPECT_NE(openBytes(fake::Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(len))),
              CardFileStatus::Ok)
        << len;
  }
}

// Whatever a flipped bit does, it is caught by the checksum or an earlier check.
TEST_F(CardFileTest, DetectsEveryFlippedBit) {
  TestCardFile built;
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  const fake::Bytes whole = built.bytes();
  for (size_t bit = 0; bit < whole.size() * 8; bit++) {
    fake::Bytes flipped = whole;
    flipped[bit / 8] ^= static_cast<uint8_t>(1u << (bit % 8));
    if (openBytes(std::move(flipped)) != CardFileStatus::Ok) continue;
    CardRecord card{};
    CardText text;
    if (file.readCards(0, 1, &card)) {
      file.readQuestion(card, text);
      file.readAnswer(card, text);
      file.readHint(card, text);
    }
    EXPECT_EQ(file.verifyChecksum(), CardFileStatus::Damaged) << bit;
  }
}

TEST_F(CardFileTest, RejectsCountsThatWouldOverflow) {
  TestCardFile built;
  fake::Bytes bytes = built.bytes();
  const uint32_t huge = 0xFFFFFFFF;
  std::memcpy(bytes.data() + offsetof(CardFileHeader, cardCount), &huge, sizeof(huge));
  EXPECT_EQ(openBytes(bytes), CardFileStatus::Damaged);

  bytes = built.bytes();
  // textStart + textBytes wraps to the real size in 32 bits.
  std::memcpy(bytes.data() + offsetof(CardFileHeader, textBytes), &huge, sizeof(huge));
  EXPECT_EQ(openBytes(bytes), CardFileStatus::Damaged);
}

TEST_F(CardFileTest, RejectsRepeatRecordsPastTheEnd) {
  TestCardFile source;
  source.addCard(1, source.addDeck("A"), CardKind::New);
  source.repeats.resize(1);
  auto bytes = source.bytes();
  ASSERT_EQ(openBytes(bytes), CardFileStatus::Ok);
  source.header.repeatsOffset++;
  std::memcpy(bytes.data(), &source.header, sizeof(source.header));
  EXPECT_EQ(openBytes(bytes), CardFileStatus::Damaged);
}

TEST_F(CardFileTest, RejectsInvalidDecks) {
  TestCardFile loop;
  loop.addDeck("A", 0);  // its own parent
  EXPECT_EQ(openBytes(loop.bytes()), CardFileStatus::Damaged);

  TestCardFile steps;
  steps.addDeck("A");
  steps.decks[0].learnStepCount = MAX_STEPS + 1;
  EXPECT_EQ(openBytes(steps.bytes()), CardFileStatus::Damaged);

  TestCardFile name;
  name.addDeck("A");
  name.decks[0].nameOffset = 0xFFFFFFFF;
  EXPECT_EQ(openBytes(name.bytes()), CardFileStatus::Damaged);
}

TEST_F(CardFileTest, RejectsInvalidCards) {
  const auto readable = [this](void (*change)(CardRecord&)) {
    TestCardFile built;
    change(built.addCard(1, built.addDeck("A"), CardKind::Review));
    EXPECT_EQ(openBytes(built.bytes()), CardFileStatus::Ok);
    CardRecord card{};
    return file.readCards(0, 1, &card);
  };
  EXPECT_TRUE(readable([](CardRecord&) {}));
  EXPECT_FALSE(readable([](CardRecord& c) { c.deck = 1; }));
  EXPECT_FALSE(readable([](CardRecord& c) { c.kind = 4; }));
  EXPECT_FALSE(readable([](CardRecord& c) { c.hintShown = 3; }));
  EXPECT_FALSE(readable([](CardRecord& c) { c.questionLen = MAX_TEXT_BYTES + 1; }));
  EXPECT_FALSE(readable([](CardRecord& c) { c.textOffset = 0xFFFFFFFF; }));
  EXPECT_FALSE(readable([](CardRecord& c) { c.textOffset++; }));
}

TEST_F(CardFileTest, RefusesRecordsPastTheEnd) {
  TestCardFile built;
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  ASSERT_EQ(openBytes(built.bytes()), CardFileStatus::Ok);
  CardRecord cards[2]{};
  EXPECT_FALSE(file.readCards(0, 2, cards));
  EXPECT_FALSE(file.readCards(2, 0, cards));
  EXPECT_FALSE(file.readCards(1, UINT32_MAX, cards));
}

TEST_F(CardFileTest, ReportsReadErrors) {
  TestCardFile built;
  built.addCard(1, built.addDeck("A"), CardKind::Review);
  fake::failReadAfter = 0;
  EXPECT_EQ(openBytes(built.bytes()), CardFileStatus::Unreadable);
  fake::failReadAfter = 1;
  EXPECT_EQ(openBytes(built.bytes()), CardFileStatus::Unreadable);
  fake::failReadAfter = 2;
  ASSERT_EQ(openBytes(built.bytes()), CardFileStatus::Ok);
  CardRecord card{};
  EXPECT_FALSE(file.readCards(0, 1, &card));
  EXPECT_EQ(file.verifyChecksum(), CardFileStatus::Unreadable);
}

TEST_F(CardFileTest, TakesBackTheOldFileAfterAnInterruptedReplacement) {
  TestCardFile built;
  built.addDeck("A");
  fake::files[std::string(PATH) + ".bak"] = std::make_shared<fake::Bytes>(built.bytes());
  EXPECT_EQ(file.open(PATH), CardFileStatus::Ok);
  EXPECT_TRUE(fake::files.contains(PATH));
  file.close();
  fake::reset();
  EXPECT_EQ(file.open(PATH), CardFileStatus::Missing);
}
