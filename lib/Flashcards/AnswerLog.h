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
  // Takes back an answer by adding a record; nothing is erased.
  bool undo(const Answer& answer);

  // Answers given on card file `setId`, oldest first, without those taken
  // back. A missing log is empty; false means it could not be read.
  bool read(uint32_t setId, AnswerList& out) const;

  // Deletes the log. Call only after the service has confirmed every answer.
  bool clear();

 private:
  bool appendRecord(const Answer& answer, uint8_t rating);

  const char* path;
};

}  // namespace flashcards
