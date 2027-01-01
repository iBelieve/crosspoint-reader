#pragma once

#include <HalStorage.h>

#include <cstring>
#include <string>
#include <vector>

#include "FlashcardFormat.h"

// Builds card files for tests.
struct TestCardFile {
  static constexpr uint32_t DAY0 = 1'700'000'000;

  flashcards::CardFileHeader header{};
  std::vector<flashcards::DeckRecord> decks;
  std::vector<flashcards::CardRecord> cards;
  std::vector<flashcards::RepeatRecord> repeats;  // for each card, or none
  std::string text;

  TestCardFile() {
    std::memcpy(header.magic, flashcards::CARD_FILE_MAGIC, sizeof(header.magic));
    header.version = flashcards::CARD_FILE_VERSION;
    header.setId = 77;
    header.firstDayStart = DAY0;
    header.learnAheadSecs = 1200;
    header.dayCount = 7;
  }

  uint16_t addDeck(const std::string& name, const uint16_t parent = flashcards::NO_DECK, const uint16_t newPerDay = 100,
                   const uint16_t reviewsPerDay = 100) {
    flashcards::DeckRecord deck{};
    deck.nameOffset = static_cast<uint32_t>(text.size());
    deck.nameLen = static_cast<uint16_t>(name.size());
    text += name;
    deck.parent = parent;
    deck.newPerDay = newPerDay;
    deck.reviewsPerDay = reviewsPerDay;
    deck.newFirstDay = newPerDay;
    deck.reviewsFirstDay = reviewsPerDay;
    deck.learnStepCount = 2;
    deck.learnSteps[0] = 60;
    deck.learnSteps[1] = 600;
    deck.relearnStepCount = 1;
    deck.relearnSteps[0] = 600;
    decks.push_back(deck);
    return static_cast<uint16_t>(decks.size() - 1);
  }

  flashcards::CardRecord& addCard(const int64_t id, const uint16_t deck, const flashcards::CardKind kind,
                                  const uint8_t day = 0) {
    flashcards::CardRecord card{};
    card.cardId = id;
    card.deck = deck;
    card.day = day;
    card.kind = static_cast<uint8_t>(kind);
    card.textOffset = static_cast<uint32_t>(text.size());
    card.questionLen = 2;
    card.answerLen = 2;
    card.hintLen = 2;
    text += "q?a!hh";
    const bool review = kind == flashcards::CardKind::Review;
    card.next[0] = review ? -600 : -60;
    card.next[1] = review ? 3 : -330;
    card.next[2] = review ? 10 : -600;
    card.next[3] = review ? 20 : 4;
    cards.push_back(card);
    return cards.back();
  }

  fake::Bytes bytes() {
    header.deckCount = static_cast<uint16_t>(decks.size());
    header.cardCount = static_cast<uint32_t>(cards.size());
    const size_t repeatBytes = repeats.size() * sizeof(flashcards::RepeatRecord);
    header.repeatsOffset = repeats.empty() ? 0 : static_cast<uint32_t>(text.size());
    header.textBytes = static_cast<uint32_t>(text.size() + repeatBytes);
    header.fileSize = flashcards::textStart(header) + header.textBytes;
    header.crc32 = 0;
    fake::Bytes out;
    const auto add = [&out](const void* data, const size_t len) {
      const auto* p = static_cast<const uint8_t*>(data);
      out.insert(out.end(), p, p + len);
    };
    add(&header, sizeof(header));
    add(decks.data(), decks.size() * sizeof(decks[0]));
    add(cards.data(), cards.size() * sizeof(cards[0]));
    add(text.data(), text.size());
    add(repeats.data(), repeatBytes);
    header.crc32 = flashcards::crc32Update(0, out.data(), out.size());
    std::memcpy(out.data(), &header, sizeof(header));
    return out;
  }

  void save(const char* path) { fake::files[path] = std::make_shared<fake::Bytes>(bytes()); }
};
