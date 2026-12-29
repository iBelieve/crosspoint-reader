#include "FlashcardSession.h"

#include <HalClock.h>
#include <Logging.h>

#include <ctime>

namespace {
constexpr char CARD_FILE_PATH[] = "/flashcards/cards.bin";
constexpr time_t EARLIEST_VALID_TIME = 1767225600;  // 2026-01-01; an unset clock starts long before
}  // namespace

flashcards::CardFileStatus FlashcardSession::open() {
  auto status = cards.open(CARD_FILE_PATH);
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
  if (!halClock.utcNow(utc)) utc = time(nullptr);
  return utc < EARLIEST_VALID_TIME ? 0 : static_cast<uint32_t>(utc);
}
