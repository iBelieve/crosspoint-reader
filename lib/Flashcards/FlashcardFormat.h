#pragma once

// On-disk layout of the flashcard files, shared with the homelab service that
// writes the card file and reads the answer log. docs/flashcard-formats.md is
// the contract; change both sides and the version together.
//
// Free of HalStorage and Arduino so the layout is host-testable. All fields are
// little-endian.

#include <cstddef>
#include <cstdint>

namespace flashcards {

inline constexpr char CARD_FILE_MAGIC[4] = {'C', 'F', 'C', '1'};
inline constexpr uint16_t CARD_FILE_VERSION = 1;
inline constexpr char ANSWER_LOG_MAGIC[4] = {'C', 'F', 'A', '1'};
inline constexpr uint16_t ANSWER_LOG_VERSION = 1;

inline constexpr uint16_t MAX_DECKS = 64;
inline constexpr uint32_t MAX_CARDS = 4096;
inline constexpr uint16_t MAX_TEXT_BYTES = 16384;
inline constexpr uint8_t MAX_STEPS = 6;
inline constexpr uint16_t NO_DECK = 0xFFFF;
inline constexpr uint32_t SECONDS_PER_DAY = 86400;

enum class Rating : uint8_t { Again = 1, Hard = 2, Good = 3, Easy = 4 };
inline constexpr size_t RATING_COUNT = 4;
inline constexpr size_t REPEAT_MISSES = 4;

// What can be done with a card besides rating it. Burying lasts until the next
// study day, suspending until it is taken back in Anki.
enum class CardAction : uint8_t {
  BuryCard = 6,
  BuryNote = 7,
  SuspendCard = 8,
  SuspendNote = 9,
  FlagCard = 10,
  UnflagCard = 11,
  MarkNote = 12,
  UnmarkNote = 13,
};

enum class CardKind : uint8_t { New = 0, Learning = 1, Review = 2, Relearning = 3 };

enum CardFileFlags : uint8_t {
  // Anki's "New cards ignore review limit" option.
  FILE_NEW_IGNORES_REVIEW_LIMIT = 1 << 0,
};

enum CardFlags : uint8_t {
  // The part of the hint that is not shown at first can be asked for.
  CARD_HINT_ON_REQUEST = 1 << 0,
  // The answer replaces the question instead of going below it.
  CARD_ANSWER_REPLACES_QUESTION = 1 << 1,
  // Has a flag, of any color, in Anki.
  CARD_FLAGGED = 1 << 2,
  // The note has Anki's "marked" tag.
  CARD_MARKED = 1 << 3,
  // Again makes it a leech, and Anki suspends it.
  CARD_SUSPENDED_BY_AGAIN = 1 << 4,
};

// Which other cards of a note Anki hides for the day once one is answered.
enum DeckFlags : uint16_t {
  DECK_BURIES_NEW = 1 << 0,
  DECK_BURIES_REVIEWS = 1 << 1,
  DECK_BURIES_INTERDAY_LEARNING = 1 << 2,
};

#pragma pack(push, 1)

struct CardFileHeader {
  char magic[4];
  uint16_t version;
  uint16_t deckCount;
  uint32_t cardCount;
  uint32_t fileSize;
  uint32_t crc32;  // of the whole file, with this field as zero
  uint32_t setId;  // nonzero; ties each answer to the card file it was given on
  uint32_t createdAt;
  uint32_t firstDayStart;  // when Anki's day 0 began
  uint32_t learnAheadSecs;
  uint32_t textBytes;
  uint8_t dayCount;
  uint8_t flags;
  uint8_t reserved[2];
  uint32_t repeatsOffset;  // of the RepeatRecords in the text section, or 0 without them
  uint8_t reserved2[16];
};
static_assert(sizeof(CardFileHeader) == 64);

struct DeckRecord {
  uint32_t nameOffset;
  uint16_t nameLen;
  uint16_t parent;  // always an earlier deck, or NO_DECK
  uint16_t newPerDay;
  uint16_t reviewsPerDay;
  uint16_t newFirstDay;  // Anki can change the limits for today only
  uint16_t reviewsFirstDay;
  uint8_t learnStepCount;
  uint8_t relearnStepCount;
  uint16_t flags;
  uint32_t learnSteps[MAX_STEPS];  // seconds
  uint32_t relearnSteps[MAX_STEPS];
};
static_assert(sizeof(DeckRecord) == 68);

struct CardRecord {
  int64_t cardId;
  uint32_t textOffset;  // question, answer and hint follow each other
  uint16_t questionLen;
  uint16_t answerLen;
  uint16_t hintLen;
  uint16_t hintShown;  // leading hint bytes to show with the question
  uint16_t deck;
  uint8_t day;  // first study day the card may appear on
  uint8_t kind;
  uint32_t dueAt;  // set for learning cards due at a time of day, else zero
  uint8_t stepsLeft;
  uint8_t flags;
  uint16_t note;               // the same for cards of one note
  int32_t next[RATING_COUNT];  // per rating: days if positive, seconds if negative
  char labels[RATING_COUNT][12];
};
static_assert(sizeof(CardRecord) == 96);

// Days until a card returns once it leaves its steps, by how often it was
// answered Again before (0 to 3 times). 0 if unknown.
struct RepeatRecord {
  struct {
    uint16_t good;
    uint16_t easy;
  } days[REPEAT_MISSES];
};
static_assert(sizeof(RepeatRecord) == 16);

struct AnswerLogHeader {
  char magic[4];
  uint16_t version;
  uint16_t recordBytes;
  uint8_t reserved[8];
};
static_assert(sizeof(AnswerLogHeader) == 16);

// Takes back the answer with the same cardId, setId and answeredAtMs.
inline constexpr uint8_t ANSWER_UNDO = 0;
// The records before it may have reached the service and can no longer be undone.
inline constexpr uint8_t ANSWER_SENDING = 5;

struct AnswerRecord {
  int64_t cardId;
  int64_t answeredAtMs;
  uint32_t setId;
  uint32_t takenMs;
  uint8_t kind;  // a Rating, a CardAction, ANSWER_UNDO or ANSWER_SENDING
  uint8_t reserved[3];
  uint32_t crc32;  // of the bytes before it
};
static_assert(sizeof(AnswerRecord) == 32);

#pragma pack(pop)

// IEEE CRC-32. Start with 0 and pass the previous result to continue.
uint32_t crc32Update(uint32_t crc, const void* data, size_t len);

inline uint32_t deckOffset(const uint16_t deck) { return sizeof(CardFileHeader) + deck * sizeof(DeckRecord); }
inline uint32_t cardOffset(const CardFileHeader& h, const uint32_t card) {
  return deckOffset(h.deckCount) + card * sizeof(CardRecord);
}
inline uint32_t textStart(const CardFileHeader& h) { return cardOffset(h, h.cardCount); }

enum class CardFileStatus : uint8_t { Ok, Missing, Unreadable, NotACardFile, UnsupportedVersion, Damaged, OutOfMemory };
const char* cardFileStatusName(CardFileStatus status);

CardFileStatus validateHeader(const CardFileHeader& h, uint64_t actualFileSize);
bool validateDeck(const CardFileHeader& h, uint16_t index, const DeckRecord& deck);
bool validateCard(const CardFileHeader& h, const CardRecord& card);

}  // namespace flashcards
