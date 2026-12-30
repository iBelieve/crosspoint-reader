#include "CardFile.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

namespace flashcards {

CardFileStatus CardFile::open(const char* path) {
  close();
  if (!Storage.exists(path)) {
    // Power was lost while a sync was replacing the file: replaceFile() had moved the old one aside.
    const std::string old = std::string(path) + ".bak";
    if (!Storage.exists(old.c_str()) || !Storage.rename(old.c_str(), path)) return CardFileStatus::Missing;
    LOG_INF("CARDS", "Took back %s", old.c_str());
  }
  if (!Storage.openFileForRead("CARDS", path, file)) return CardFileStatus::Unreadable;
  const CardFileStatus status = readHeaderAndDecks();
  if (status != CardFileStatus::Ok) {
    LOG_ERR("CARDS", "%s: %s", path, cardFileStatusName(status));
    close();
  }
  return status;
}

CardFileStatus CardFile::readHeaderAndDecks() {
  const uint64_t size = file.fileSize64();
  if (size < sizeof(head)) return CardFileStatus::NotACardFile;
  if (!readAt(0, &head, sizeof(head))) return CardFileStatus::Unreadable;
  const CardFileStatus status = validateHeader(head, size);
  if (status != CardFileStatus::Ok) return status;

  const size_t deckBytes = head.deckCount * sizeof(DeckRecord);
  decks = makeUniqueNoThrow<DeckRecord[]>(head.deckCount);
  if (!decks) {
    LOG_ERR("CARDS", "OOM: %u-byte deck table", static_cast<unsigned>(deckBytes));
    return CardFileStatus::OutOfMemory;
  }
  if (!readAt(deckOffset(0), decks.get(), deckBytes)) return CardFileStatus::Unreadable;
  for (uint16_t i = 0; i < head.deckCount; i++) {
    if (!validateDeck(head, i, decks[i])) return CardFileStatus::Damaged;
  }
  return CardFileStatus::Ok;
}

void CardFile::close() {
  if (file.isOpen()) file.close();
  decks.reset();
  head = {};
}

CardFileStatus CardFile::verifyChecksum() {
  if (!file.isOpen()) return CardFileStatus::Missing;
  constexpr size_t CHUNK_BYTES = 4096;
  const auto chunk = makeUniqueNoThrow<uint8_t[]>(CHUNK_BYTES);
  if (!chunk) {
    LOG_ERR("CARDS", "OOM: %u-byte checksum buffer", static_cast<unsigned>(CHUNK_BYTES));
    return CardFileStatus::OutOfMemory;
  }
  CardFileHeader blank = head;
  blank.crc32 = 0;
  uint32_t crc = crc32Update(0, &blank, sizeof(blank));
  for (uint32_t offset = sizeof(head); offset < head.fileSize;) {
    const size_t len = std::min<size_t>(CHUNK_BYTES, head.fileSize - offset);
    if (!readAt(offset, chunk.get(), len)) return CardFileStatus::Unreadable;
    crc = crc32Update(crc, chunk.get(), len);
    offset += len;
  }
  if (crc == head.crc32) return CardFileStatus::Ok;
  LOG_ERR("CARDS", "checksum mismatch");
  return CardFileStatus::Damaged;
}

bool CardFile::readAt(const uint32_t offset, void* out, const size_t len) {
  if (len == 0) return true;
  if (file.isOpen() && file.seekSet(offset) && file.read(out, len) == static_cast<int>(len)) return true;
  LOG_ERR("CARDS", "read failed at %u", static_cast<unsigned>(offset));
  return false;
}

bool CardFile::readCards(const uint32_t first, const uint32_t count, CardRecord* out) {
  if (first > head.cardCount || count > head.cardCount - first) return false;
  if (!readAt(cardOffset(head, first), out, count * sizeof(CardRecord))) return false;
  for (uint32_t i = 0; i < count; i++) {
    if (!validateCard(head, out[i])) {
      LOG_ERR("CARDS", "invalid card record %u", static_cast<unsigned>(first + i));
      return false;
    }
  }
  return true;
}

bool CardFile::readRepeats(const uint32_t first, const uint32_t count, RepeatRecord* out) {
  if (first > head.cardCount || count > head.cardCount - first) return false;
  if (head.repeatsOffset == 0) {
    std::fill_n(out, count, RepeatRecord{});
    return true;
  }
  return readAt(textStart(head) + head.repeatsOffset + first * sizeof(RepeatRecord), out, count * sizeof(RepeatRecord));
}

bool CardFile::readText(const uint32_t offset, const uint16_t len, CardText& out) {
  out = {};
  auto bytes = makeUniqueNoThrow<char[]>(static_cast<size_t>(len) + 1);
  if (!bytes) {
    LOG_ERR("CARDS", "OOM: %u-byte text", static_cast<unsigned>(len));
    return false;
  }
  if (!readAt(textStart(head) + offset, bytes.get(), len)) return false;
  out.bytes = std::move(bytes);
  out.length = len;
  return true;
}

uint16_t CardFile::deckDepth(const uint16_t index) const {
  uint16_t depth = 0;
  // Parents always come first, so this ends.
  for (uint16_t parent = decks[index].parent; parent != NO_DECK; parent = decks[parent].parent) depth++;
  return depth;
}

bool CardFile::readDeckName(const uint16_t index, CardText& out) {
  return index < head.deckCount && readText(decks[index].nameOffset, decks[index].nameLen, out);
}

bool CardFile::readQuestion(const CardRecord& card, CardText& out) {
  return readText(card.textOffset, card.questionLen, out);
}

bool CardFile::readAnswer(const CardRecord& card, CardText& out) {
  return readText(card.textOffset + card.questionLen, card.answerLen, out);
}

bool CardFile::readHint(const CardRecord& card, CardText& out) {
  return readText(card.textOffset + card.questionLen + card.answerLen, card.hintLen, out);
}

}  // namespace flashcards
