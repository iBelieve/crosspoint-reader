#pragma once

#include <cstdint>
#include <memory>

#include "AnswerLog.h"
#include "CardFile.h"
#include "FlashcardFormat.h"

namespace flashcards {

// Pass as a deck to study every deck.
inline constexpr uint16_t ALL_DECKS = NO_DECK;
inline constexpr uint32_t NO_CARD = UINT32_MAX;

struct DeckCounts {
  uint32_t newCards = 0;
  uint32_t learning = 0;
  uint32_t reviews = 0;
};

struct NextCard {
  uint32_t card = NO_CARD;
  // With no card to show: when the next learning card may be shown, or 0 if none is left.
  uint32_t waitUntil = 0;
};

// Picks the next card from the card file and the answers given on it. Its state
// is a pure function of those two, so load() restores a session after sleep.
//
// This is not a scheduler: the card file says what each answer does. The queue
// only repeats cards inside the deck's learning steps, and brings a card back
// if its next day arrives before the next sync. The service replays every
// answer in Anki, so an approximation here never reaches the collection.
//
// Times are Unix seconds.
class StudyQueue {
 public:
  // `cards` and `answers` must stay valid while the queue is used. False leaves
  // the queue empty.
  bool load(CardFile& cards, AnswerLog& answers);

  NextCard next(uint16_t deck, uint32_t now);
  DeckCounts counts(uint16_t deck, uint32_t now);

  // Saves the answer, then updates the queue. False means it was not saved.
  bool answer(uint32_t card, Rating rating, int64_t nowMs, uint32_t takenMs);

  // Saved and undone like an answer.
  bool act(uint32_t card, CardAction action, int64_t nowMs);

  bool isFlagged(const uint32_t card) const { return card < cardCount && states[card].flagged; }
  bool isMarked(const uint32_t card) const { return card < cardCount && states[card].marked; }

  bool canUndo() const { return hasLast; }
  // Takes back the last answer, unless it was already sent. Returns its card, or
  // NO_CARD if nothing changed.
  uint32_t undo();

  // What `rating` would do now: days if positive, seconds if negative, or 0
  // when only the service can tell.
  int32_t nextInterval(uint32_t card, Rating rating, uint32_t now) const;
  // True once the card was answered here: its stored interval labels and hint
  // settings are out of date, and the whole hint should be shown.
  bool isRepeat(const uint32_t card) const { return card < cardCount && states[card].answered; }

 private:
  enum class Phase : uint8_t { Waiting, Learning, Done };

  struct CardState {
    int64_t cardId;
    int32_t next[RATING_COUNT];
    RepeatRecord repeats;
    uint32_t dueAt;   // Learning
    uint32_t dueDay;  // Waiting
    uint16_t deck;
    uint16_t note;
    CardKind kind;
    Phase phase;
    uint8_t step;
    uint8_t misses;  // times Again here, up to the last the card file knows
    bool inSteps;    // on `step` of the learning or relearning steps
    bool relearning;
    bool answered;
    bool flagged;
    bool marked;
    bool suspendedByAgain;
    uint8_t buries;  // DeckFlags of the kinds it hid on answeredDay
    uint32_t answeredDay;
  };

  struct DailyTally {
    uint16_t newCards;
    uint16_t reviews;
  };

  struct Outcome {
    int32_t interval;  // as CardRecord::next; 0 if unknown
    uint8_t step;
    bool relearning;
  };

  struct Survey {
    DeckCounts counts;
    uint32_t waiting = NO_CARD;        // first card in file order that may be shown today
    uint32_t learning = NO_CARD;       // earliest due
    uint32_t otherThanLast = NO_CARD;  // earliest due, leaving out the card just answered
  };

  // With `takenBack`, leaves out that answer; it must be the last one, and unsent.
  bool build(CardFile& cards, AnswerLog& answers, const Answer* takenBack);
  Survey survey(uint16_t deck, uint32_t now);
  bool readStates();
  Outcome outcomeOf(const CardState& state, Rating rating, uint32_t today) const;
  void apply(uint32_t card, const Answer& answer);
  void applyAction(uint32_t card, CardAction action, uint32_t now);
  void applyRating(CardState& state, Rating rating, uint32_t now);
  bool save(uint32_t card, const Answer& given);
  uint32_t findCard(int64_t cardId) const;
  uint32_t dayOf(uint32_t now) const;
  bool isIn(uint16_t deck, uint16_t root) const;
  bool withinLimits(const CardState& state, uint16_t root, const DailyTally* tally, uint32_t today) const;
  void addToTally(const CardState& state, DailyTally* tally) const;

  // The card's kind as a DeckFlags bit, and which kinds of its note answering it hides.
  static uint8_t buryKind(const CardState& state);
  uint8_t buriedBy(const CardState& state) const;

  static bool isNew(const CardState& state) { return state.kind == CardKind::New && !state.answered; }

  CardFile* file = nullptr;
  AnswerLog* log = nullptr;
  std::unique_ptr<CardState[]> states;
  std::unique_ptr<DailyTally[]> done;     // answered on tallyDay, per deck
  std::unique_ptr<DailyTally[]> scratch;  // for survey()
  std::unique_ptr<uint8_t[]> buried;      // for survey(): DeckFlags of the hidden kinds, per note
  uint32_t cardCount = 0;
  uint32_t noteCount = 0;
  uint32_t tallyDay = 0;
  uint32_t lastCard = NO_CARD;  // index of the card answered last
  Answer last;
  bool hasLast = false;
};

}  // namespace flashcards
