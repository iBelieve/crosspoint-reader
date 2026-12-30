#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "FlashcardFormat.h"

namespace flashcards {

// A std::string would restart the reader when memory runs out. The bytes end
// with an extra zero.
struct CardText {
  std::unique_ptr<char[]> bytes;
  size_t length = 0;

  std::string_view view() const { return {bytes.get(), length}; }
};

// Read side of the card file. Keeps the file open and the deck table (at most
// 4 KB) in memory; card records and texts are read on demand.
class CardFile {
 public:
  // Checks the header, the deck table and the file size, not the checksum.
  CardFileStatus open(const char* path);
  // Reads the whole file. Run once on a new file before trusting it.
  CardFileStatus verifyChecksum();
  void close();

  const CardFileHeader& header() const { return head; }
  uint16_t deckCount() const { return head.deckCount; }
  uint32_t cardCount() const { return head.cardCount; }
  // `index` must be below deckCount().
  const DeckRecord& deck(const uint16_t index) const { return decks[index]; }
  // The number of decks above this one. `index` must be below deckCount().
  uint16_t deckDepth(uint16_t index) const;

  // Reads `count` records from `first` on. False on a read error or any
  // invalid record.
  bool readCards(uint32_t first, uint32_t count, CardRecord* out);
  // The same for what follows a miss; all zero if the file does not tell.
  bool readRepeats(uint32_t first, uint32_t count, RepeatRecord* out);

  bool readDeckName(uint16_t index, CardText& out);
  bool readQuestion(const CardRecord& card, CardText& out);
  bool readAnswer(const CardRecord& card, CardText& out);
  bool readHint(const CardRecord& card, CardText& out);

 private:
  bool readAt(uint32_t offset, void* out, size_t len);
  bool readText(uint32_t offset, uint16_t len, CardText& out);
  CardFileStatus readHeaderAndDecks();

  HalFile file;
  CardFileHeader head{};
  std::unique_ptr<DeckRecord[]> decks;
};

}  // namespace flashcards
