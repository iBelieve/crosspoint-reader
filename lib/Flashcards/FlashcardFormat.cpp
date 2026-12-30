#include "FlashcardFormat.h"

#include <cstring>

namespace flashcards {

uint32_t crc32Update(uint32_t crc, const void* data, const size_t len) {
  // One table entry per nibble: 64 bytes of flash instead of 1 KB.
  static constexpr uint32_t TABLE[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
                                         0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
                                         0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  const auto* bytes = static_cast<const uint8_t*>(data);
  crc = ~crc;
  for (size_t i = 0; i < len; i++) {
    crc ^= bytes[i];
    crc = (crc >> 4) ^ TABLE[crc & 0x0F];
    crc = (crc >> 4) ^ TABLE[crc & 0x0F];
  }
  return ~crc;
}

const char* cardFileStatusName(const CardFileStatus status) {
  switch (status) {
    case CardFileStatus::Ok:
      return "ok";
    case CardFileStatus::Missing:
      return "missing";
    case CardFileStatus::Unreadable:
      return "unreadable";
    case CardFileStatus::NotACardFile:
      return "not a card file";
    case CardFileStatus::UnsupportedVersion:
      return "unsupported version";
    case CardFileStatus::Damaged:
      return "damaged";
    case CardFileStatus::OutOfMemory:
      return "out of memory";
  }
  return "?";
}

namespace {
bool textFits(const CardFileHeader& h, const uint32_t offset, const uint32_t len) {
  return offset <= h.textBytes && len <= h.textBytes - offset;
}
}  // namespace

CardFileStatus validateHeader(const CardFileHeader& h, const uint64_t actualFileSize) {
  if (memcmp(h.magic, CARD_FILE_MAGIC, sizeof(h.magic)) != 0) return CardFileStatus::NotACardFile;
  if (h.version != CARD_FILE_VERSION) return CardFileStatus::UnsupportedVersion;
  if (h.deckCount > MAX_DECKS || h.cardCount > MAX_CARDS || h.setId == 0) return CardFileStatus::Damaged;
  // The counts are capped above, so only textBytes can be large; add in 64 bits.
  const uint64_t expected = static_cast<uint64_t>(textStart(h)) + h.textBytes;
  if (h.fileSize != expected || actualFileSize != expected) return CardFileStatus::Damaged;
  if (h.repeatsOffset != 0 && !textFits(h, h.repeatsOffset, h.cardCount * sizeof(RepeatRecord))) {
    return CardFileStatus::Damaged;
  }
  return CardFileStatus::Ok;
}

bool validateDeck(const CardFileHeader& h, const uint16_t index, const DeckRecord& deck) {
  return (deck.parent == NO_DECK || deck.parent < index) && deck.learnStepCount <= MAX_STEPS &&
         deck.relearnStepCount <= MAX_STEPS && deck.nameLen <= MAX_TEXT_BYTES &&
         textFits(h, deck.nameOffset, deck.nameLen);
}

bool validateCard(const CardFileHeader& h, const CardRecord& card) {
  if (card.deck >= h.deckCount || card.kind > static_cast<uint8_t>(CardKind::Relearning)) return false;
  if (card.questionLen > MAX_TEXT_BYTES || card.answerLen > MAX_TEXT_BYTES || card.hintLen > MAX_TEXT_BYTES)
    return false;
  if (card.hintShown > card.hintLen) return false;
  const uint32_t textLen = static_cast<uint32_t>(card.questionLen) + card.answerLen + card.hintLen;
  return textFits(h, card.textOffset, textLen);
}

}  // namespace flashcards
