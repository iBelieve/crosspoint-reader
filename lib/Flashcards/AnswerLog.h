#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#include <memory>

#include "FlashcardFormat.h"

namespace flashcards {

struct Answer {
  int64_t cardId = 0;
  int64_t answeredAtMs = 0;
  uint32_t setId = 0;
  uint32_t takenMs = 0;
  Rating rating = Rating::Again;
};

struct AnswerList {
  std::unique_ptr<Answer[]> items;
  size_t count = 0;
  size_t sent = 0;     // how many of them may have reached the service
  size_t damaged = 0;  // records skipped because their checksum was wrong
};

// The only copy of answers not yet sent, so it is only ever added to until a
// sync confirms it. Each call opens and closes the file: nothing is left
// unwritten when the reader sleeps or loses power.
class AnswerLog {
 public:
  // `logPath` must outlive the log.
  explicit AnswerLog(const char* logPath) : path(logPath) {}

  // True only once the answer is on the card.
  bool append(const Answer& answer);
  // Takes back an answer by adding a record; nothing is erased. Only for an
  // answer that has not been sent.
  bool undo(const Answer& answer);

  // Call before each upload. An upload can arrive although its reply is lost, so
  // from here on the answers in the log cannot be undone.
  bool markSending();

  // Answers given on card file `setId`, oldest first, without those taken
  // back. A missing log is created; false means it could not be read.
  bool read(uint32_t setId, AnswerList& out);

  // Deletes the log. Call only after the service has confirmed every answer and
  // a new card file is in place; `currentSetId` is that file's. Until then the
  // log is what marks cards as answered, so this refuses while it holds answers
  // for the current file.
  bool clear(uint32_t currentSetId);

 private:
  bool appendRecord(const Answer& answer, uint8_t kind);
  HalFile open();

  const char* path;
  // A record reported as not saved that may still be on the card, or 0. It has
  // to go before the log is used again, or answering again would count twice.
  uint64_t unconfirmedAt = 0;
};

}  // namespace flashcards
