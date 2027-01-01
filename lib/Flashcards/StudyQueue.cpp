#include "StudyQueue.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <utility>

namespace flashcards {

bool StudyQueue::load(CardFile& cards, AnswerLog& answers) {
  *this = {};
  if (build(cards, answers, nullptr)) return true;
  *this = {};
  return false;
}

bool StudyQueue::build(CardFile& cards, AnswerLog& answers, const Answer* takenBack) {
  file = &cards;
  log = &answers;
  AnswerList given;
  if (!readStates() || !answers.read(cards.header().setId, given)) return false;
  size_t count = given.count;
  if (takenBack) {
    if (count <= given.sent) return false;
    const Answer& newest = given.items[--count];
    if (newest.cardId != takenBack->cardId || newest.answeredAtMs != takenBack->answeredAtMs) return false;
  }
  for (size_t i = 0; i < count; i++) {
    const Answer& answer = given.items[i];
    const uint32_t card = findCard(answer.cardId);
    if (card == NO_CARD) continue;
    apply(card, answer);
  }
  if (count > given.sent) {
    last = given.items[count - 1];
    hasLast = true;
  }
  return true;
}

bool StudyQueue::readStates() {
  constexpr uint32_t CHUNK_CARDS = 32;
  const uint32_t total = file->cardCount();
  const uint16_t decks = file->deckCount();
  const auto chunk = makeUniqueNoThrow<CardRecord[]>(CHUNK_CARDS);
  const auto repeats = makeUniqueNoThrow<RepeatRecord[]>(CHUNK_CARDS);
  states = makeUniqueNoThrow<CardState[]>(total);
  done = makeUniqueNoThrow<DailyTally[]>(decks);
  scratch = makeUniqueNoThrow<DailyTally[]>(decks);
  if (!chunk || !repeats || !states || !done || !scratch) {
    LOG_ERR("STUDY", "OOM: %u bytes",
            static_cast<unsigned>(CHUNK_CARDS * (sizeof(CardRecord) + sizeof(RepeatRecord)) +
                                  total * sizeof(CardState) + 2 * decks * sizeof(DailyTally)));
    return false;
  }

  for (uint32_t first = 0; first < total; first += CHUNK_CARDS) {
    const uint32_t batch = std::min(CHUNK_CARDS, total - first);
    if (!file->readCards(first, batch, chunk.get()) || !file->readRepeats(first, batch, repeats.get())) return false;
    for (uint32_t i = 0; i < batch; i++) {
      const CardRecord& record = chunk[i];
      CardState& state = states[first + i];
      state.cardId = record.cardId;
      std::copy_n(record.next, RATING_COUNT, state.next);
      state.repeats = repeats[i];
      state.deck = record.deck;
      state.note = record.note;
      state.flagged = record.flags & CARD_FLAGGED;
      state.marked = record.flags & CARD_MARKED;
      state.suspendedByAgain = record.flags & CARD_SUSPENDED_BY_AGAIN;
      noteCount = std::max(noteCount, record.note + uint32_t{1});
      state.kind = static_cast<CardKind>(record.kind);
      state.dueDay = record.day;
      state.dueAt = record.dueAt;
      state.phase = record.dueAt != 0 ? Phase::Learning : Phase::Waiting;
      state.relearning = state.kind == CardKind::Review || state.kind == CardKind::Relearning;
      const DeckRecord& deck = file->deck(record.deck);
      const uint8_t steps = state.relearning ? deck.relearnStepCount : deck.learnStepCount;
      state.inSteps = state.kind == CardKind::Learning || state.kind == CardKind::Relearning;
      state.step = state.inSteps && record.stepsLeft < steps ? steps - record.stepsLeft : 0;
    }
  }
  buried = makeUniqueNoThrow<uint8_t[]>(noteCount);
  if (!buried) {
    LOG_ERR("STUDY", "OOM: %u bytes", static_cast<unsigned>(noteCount));
    return false;
  }
  cardCount = total;
  return true;
}

uint32_t StudyQueue::findCard(const int64_t cardId) const {
  for (uint32_t i = 0; i < cardCount; i++) {
    if (states[i].cardId == cardId) return i;
  }
  return NO_CARD;
}

uint32_t StudyQueue::dayOf(const uint32_t now) const {
  // A clock change moves this by an hour for the rest of the file's life, which
  // only shifts when the new day starts.
  const uint32_t start = file->header().firstDayStart;
  return now < start ? 0 : (now - start) / SECONDS_PER_DAY;
}

bool StudyQueue::isIn(uint16_t deck, const uint16_t root) const {
  if (root == ALL_DECKS) return true;
  // Parents always come first, so this ends.
  while (deck != NO_DECK && deck != root) deck = file->deck(deck).parent;
  return deck == root;
}

// As in Anki, a deck's limits apply when studying it or a deck above it.
bool StudyQueue::withinLimits(const CardState& state, const uint16_t root, const DailyTally* tally,
                              const uint32_t today) const {
  const bool newIgnoresReviews = (file->header().flags & FILE_NEW_IGNORES_REVIEW_LIMIT) != 0;
  for (uint16_t deck = state.deck; deck != NO_DECK; deck = file->deck(deck).parent) {
    const DeckRecord& record = file->deck(deck);
    const DailyTally& used = tally[deck];
    const uint16_t newLimit = today == 0 ? record.newFirstDay : record.newPerDay;
    const uint16_t reviewLimit = today == 0 ? record.reviewsFirstDay : record.reviewsPerDay;
    if (isNew(state) && used.newCards >= newLimit) return false;
    if (newIgnoresReviews) {
      if (!isNew(state) && used.reviews >= reviewLimit) return false;
    } else if (static_cast<uint32_t>(used.newCards) + used.reviews >= reviewLimit) {
      return false;
    }
    if (deck == root) break;
  }
  return true;
}

void StudyQueue::addToTally(const CardState& state, DailyTally* tally) const {
  for (uint16_t deck = state.deck; deck != NO_DECK; deck = file->deck(deck).parent) {
    uint16_t& count = isNew(state) ? tally[deck].newCards : tally[deck].reviews;
    if (count < UINT16_MAX) count++;
  }
}

uint8_t StudyQueue::buryKind(const CardState& state) {
  if (isNew(state)) return DECK_BURIES_NEW;
  return state.inSteps ? DECK_BURIES_INTERDAY_LEARNING : DECK_BURIES_REVIEWS;
}

uint8_t StudyQueue::buriedBy(const CardState& state) const {
  // As in Anki, never a kind that comes before its own: steps, then reviews, then new cards.
  uint8_t kinds = DECK_BURIES_NEW;
  if (!isNew(state)) kinds |= DECK_BURIES_REVIEWS;
  if (state.inSteps) kinds |= DECK_BURIES_INTERDAY_LEARNING;
  return kinds & file->deck(state.deck).flags;
}

StudyQueue::Survey StudyQueue::survey(const uint16_t deck, const uint32_t now) {
  Survey result;
  if (!file) return result;
  const uint32_t today = dayOf(now);
  for (uint16_t i = 0; i < file->deckCount(); i++) scratch[i] = tallyDay == today ? done[i] : DailyTally{};
  std::fill_n(buried.get(), noteCount, uint8_t{0});
  for (uint32_t i = 0; i < cardCount; i++) {
    const CardState& state = states[i];
    if (state.answered && state.answeredDay == today) buried[state.note] |= state.buries;
    // Anki brings one left in its steps first, in the decks being studied.
    if (state.phase == Phase::Learning && dayOf(state.dueAt) <= today && isIn(state.deck, deck)) {
      buried[state.note] |= buriedBy(state);
    }
  }
  // As in Anki, due reviews use the limits first and new cards get what is left.
  for (const uint8_t kind : {DECK_BURIES_INTERDAY_LEARNING, DECK_BURIES_REVIEWS, DECK_BURIES_NEW}) {
    for (uint32_t i = 0; i < cardCount; i++) {
      const CardState& state = states[i];
      if (state.phase == Phase::Done || buryKind(state) != kind || !isIn(state.deck, deck)) continue;
      if (state.phase == Phase::Learning) {
        if (dayOf(state.dueAt) <= today) result.counts.learning++;
        if (result.learning == NO_CARD || state.dueAt < states[result.learning].dueAt) result.learning = i;
        if (i != lastCard && (result.otherThanLast == NO_CARD || state.dueAt < states[result.otherThanLast].dueAt)) {
          result.otherThanLast = i;
        }
      } else if (state.dueDay <= today && !(buried[state.note] & kind) &&
                 withinLimits(state, deck, scratch.get(), today)) {
        buried[state.note] |= buriedBy(state);
        addToTally(state, scratch.get());
        // As in Anki, a card on a step of a day or more uses the review limit but counts as learning.
        (isNew(state) ? result.counts.newCards : state.inSteps ? result.counts.learning : result.counts.reviews)++;
        result.waiting = std::min(result.waiting, i);
      }
    }
  }
  return result;
}

NextCard StudyQueue::next(const uint16_t deck, const uint32_t now) {
  NextCard result;
  const Survey found = survey(deck, now);
  const auto dueWithin = [&](const uint32_t card, const uint32_t secs) {
    return card != NO_CARD && (states[card].dueAt <= now || states[card].dueAt - now <= secs);
  };
  if (dueWithin(found.learning, 0)) {
    result.card = found.learning;
  } else if (found.waiting != NO_CARD) {
    result.card = found.waiting;
  } else if (found.learning != NO_CARD) {
    // Early, but as in Anki not the card just seen while there is another one.
    const uint32_t ahead = file->header().learnAheadSecs;
    if (dueWithin(found.otherThanLast, ahead)) {
      result.card = found.otherThanLast;
    } else if (dueWithin(found.learning, ahead)) {
      result.card = found.learning;
    } else {
      const uint32_t due = states[found.learning].dueAt;
      result.waitUntil = due - std::min(due, ahead);
    }
  }
  return result;
}

DeckCounts StudyQueue::counts(const uint16_t deck, const uint32_t now) { return survey(deck, now).counts; }

StudyQueue::Outcome StudyQueue::outcomeOf(const CardState& state, const Rating rating, const uint32_t today) const {
  if (!state.answered) {
    uint8_t step = state.step;
    if (rating == Rating::Again) step = 0;
    if (rating == Rating::Good || rating == Rating::Easy) step++;
    return Outcome{state.next[static_cast<size_t>(rating) - 1], step, state.relearning};
  }

  // Outside the steps, a card back after some days is a review: only Again repeats it.
  constexpr Outcome UNKNOWN{0, 0, false};
  if (!state.inSteps && rating != Rating::Again) return UNKNOWN;
  // The service worked the days out for answers on one day; Anki gives others once a night has passed.
  const RepeatRecord repeats = state.answeredDay == today ? state.repeats : RepeatRecord{};
  const DeckRecord& deck = file->deck(state.deck);
  const bool relearning = state.relearning || !state.inSteps;
  const uint32_t* steps = relearning ? deck.relearnSteps : deck.learnSteps;
  const uint8_t count = relearning ? deck.relearnStepCount : deck.learnStepCount;

  uint8_t step = state.step;
  uint64_t delay = 0;
  switch (rating) {
    case Rating::Again:
      step = 0;
      if (count > 0) delay = steps[0];
      break;
    case Rating::Hard:
      // Anki can go on after the last step; Hard then repeats that one.
      if (step > 0 && step >= count) step = count > 0 ? count - 1 : 0;
      // Anki's rule: the first step's Hard delay lies between the first two steps.
      if (step == 0 && count > 1) {
        delay = (static_cast<uint64_t>(steps[0]) + steps[1]) / 2;
      } else if (step == 0 && count == 1) {
        delay = static_cast<uint64_t>(steps[0]) * 3 / 2;
      } else if (step < count) {
        delay = steps[step];
      }
      break;
    case Rating::Good:
      step++;
      if (step >= count) return Outcome{repeats.days[state.misses].good, 0, false};
      delay = steps[step];
      break;
    case Rating::Easy:
      return Outcome{repeats.days[state.misses].easy, 0, false};
  }
  if (delay == 0 || delay > INT32_MAX) return UNKNOWN;
  return Outcome{-static_cast<int32_t>(delay), step, relearning};
}

void StudyQueue::apply(const uint32_t card, const Answer& answer) {
  const auto now = static_cast<uint32_t>(answer.answeredAtMs / 1000);
  if (!answer.isRating()) {
    applyAction(card, static_cast<CardAction>(answer.kind), now);
    return;
  }
  applyRating(states[card], static_cast<Rating>(answer.kind), now);
  lastCard = card;
}

void StudyQueue::applyAction(const uint32_t card, const CardAction action, const uint32_t now) {
  const uint32_t tomorrow = dayOf(now) + 1;
  const auto bury = [tomorrow](CardState& state) {
    if (state.phase == Phase::Done) return;
    // Also for a card in its learning steps: it comes back when the day starts.
    state.dueDay = state.phase == Phase::Waiting ? std::max(state.dueDay, tomorrow) : tomorrow;
    state.phase = Phase::Waiting;
  };
  const auto wholeNote = [this, card](const auto& change) {
    for (uint32_t i = 0; i < cardCount; i++) {
      if (states[i].note == states[card].note) change(states[i]);
    }
  };
  switch (action) {
    case CardAction::BuryCard:
      bury(states[card]);
      break;
    case CardAction::BuryNote:
      wholeNote(bury);
      break;
    case CardAction::SuspendCard:
      states[card].phase = Phase::Done;
      break;
    case CardAction::SuspendNote:
      wholeNote([](CardState& state) { state.phase = Phase::Done; });
      break;
    case CardAction::FlagCard:
    case CardAction::UnflagCard:
      states[card].flagged = action == CardAction::FlagCard;
      break;
    case CardAction::MarkNote:
    case CardAction::UnmarkNote:
      wholeNote([action](CardState& state) { state.marked = action == CardAction::MarkNote; });
      break;
  }
}

void StudyQueue::applyRating(CardState& state, const Rating rating, const uint32_t now) {
  const uint32_t today = dayOf(now);
  if (tallyDay != today) {
    std::fill_n(done.get(), file->deckCount(), DailyTally{});
    tallyDay = today;
  }
  // Repeats on the same day do not count towards the daily limits.
  if (state.phase == Phase::Waiting) addToTally(state, done.get());

  const bool suspended = rating == Rating::Again && state.suspendedByAgain;
  const Outcome outcome = suspended ? Outcome{0, 0, false} : outcomeOf(state, rating, today);
  if (state.answered && state.answeredDay != today) state.repeats = {};
  if (state.answeredDay != today) state.buries = 0;
  state.buries |= buriedBy(state);
  state.answeredDay = today;
  if (rating == Rating::Again && state.misses + 1U < REPEAT_MISSES) state.misses++;
  state.inSteps = outcome.interval < 0;
  state.step = outcome.step;
  state.relearning = outcome.relearning;
  state.answered = true;
  if (outcome.interval == 0) {
    state.phase = Phase::Done;
  } else if (outcome.interval > 0) {
    state.repeats = {};  // they are for repeats before this
    state.phase = Phase::Waiting;
    state.dueDay = today + static_cast<uint32_t>(outcome.interval);
  } else {
    state.dueAt = now + static_cast<uint32_t>(-static_cast<int64_t>(outcome.interval));
    // As in Anki, a step that ends on a later day is due from that day's start.
    state.dueDay = dayOf(state.dueAt);
    state.phase = state.dueDay > today ? Phase::Waiting : Phase::Learning;
  }
}

int32_t StudyQueue::nextInterval(const uint32_t card, const Rating rating, const uint32_t now) const {
  return card < cardCount ? outcomeOf(states[card], rating, dayOf(now)).interval : 0;
}

bool StudyQueue::answer(const uint32_t card, const Rating rating, const int64_t nowMs, const uint32_t takenMs) {
  if (card >= cardCount) return false;
  return save(card, {states[card].cardId, nowMs, file->header().setId, takenMs, static_cast<uint8_t>(rating)});
}

bool StudyQueue::act(const uint32_t card, const CardAction action, const int64_t nowMs) {
  if (card >= cardCount) return false;
  return save(card, {states[card].cardId, nowMs, file->header().setId, 0, static_cast<uint8_t>(action)});
}

bool StudyQueue::save(const uint32_t card, const Answer& given) {
  if (!log->append(given)) return false;
  apply(card, given);
  last = given;
  hasLast = true;
  return true;
}

uint32_t StudyQueue::undo() {
  if (!hasLast) return NO_CARD;
  // Rebuild first, so that a failure anywhere leaves this queue as it was.
  StudyQueue before;
  if (!before.build(*file, *log, &last) || !log->undo(last)) return NO_CARD;
  const uint32_t card = findCard(last.cardId);
  *this = std::move(before);
  return card;
}

}  // namespace flashcards
