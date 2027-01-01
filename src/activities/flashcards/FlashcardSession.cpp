#if CROSSPOINT_FLASHCARDS

#include "FlashcardSession.h"

#include <HalClock.h>
#include <Logging.h>

#include <ctime>

namespace {
constexpr time_t EARLIEST_VALID_TIME = 1767225600;  // 2026-01-01; an unset clock starts long before
}  // namespace

flashcards::CardFileStatus FlashcardSession::open() {
  auto status = cards.open(PATHS.cards);
  if (status == flashcards::CardFileStatus::Ok) status = cards.verifyChecksum();
  if (status == flashcards::CardFileStatus::Ok && !queue.load(cards, answers)) {
    status = flashcards::CardFileStatus::Unreadable;
  }
  if (status != flashcards::CardFileStatus::Ok) {
    LOG_ERR("CARDS", "Cannot study: %s", flashcards::cardFileStatusName(status));
  }
  return status;
}

uint32_t FlashcardSession::now() {
  time_t utc = 0;
  // A clock chip that lost its power leaves the system clock at an old time, which
  // would hide due cards and date the answers wrongly.
  if (!halClock.utcNow(utc) && !halClock.isAvailable()) utc = time(nullptr);
  return utc < EARLIEST_VALID_TIME ? 0 : static_cast<uint32_t>(utc);
}

#endif  // CROSSPOINT_FLASHCARDS
