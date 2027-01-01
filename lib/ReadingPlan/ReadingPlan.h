#pragma once

#include <BibleIndex.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// A Bible reading plan and the passages in it. See docs/reading-plan-format.md.
namespace readingplan {

inline constexpr size_t MAX_FILE_BYTES = 65536;
inline constexpr size_t MAX_LINE_BYTES = 256;
inline constexpr size_t MAX_ID_BYTES = 12;
inline constexpr size_t MAX_TITLE_BYTES = 64;
inline constexpr size_t MAX_DATES_BYTES = 40;
inline constexpr int MAX_WEEKS = 104;
inline constexpr int DAYS_PER_WEEK = 5;
inline constexpr int MAX_MINUTES = 240;
inline constexpr size_t MAX_PASSAGES = 4;
inline constexpr int MAX_VERSE = 200;

// One unbroken range in one book. Verses are both 0 for whole chapters.
struct Passage {
  char book[4] = {};
  uint8_t firstChapter = 0;
  uint8_t firstVerse = 0;
  uint8_t lastChapter = 0;
  uint8_t lastVerse = 0;
  bool operator==(const Passage&) const = default;
};

// Reads "GEN 1", "GEN 1-3", "PSA 119:1-88", "JHN 3:16" or "GEN 1:1-2:3". False for anything else.
bool parsePassage(std::string_view text, Passage& passage);

// "Genesis 1–3", "Psalm 23" or "Luke 1:1–38", with the names in `index`. Empty when it lacks the book.
std::string passageLabel(const Passage& passage, const bible::Index& index);

// Where a passage lies in one Bible. Verse 0 means the start of the first chapter, or the end of the last one.
struct Range {
  int firstSpine = 0;
  int firstVerse = 0;
  int lastSpine = 0;
  int lastVerse = 0;
};
// False when the Bible lacks any of its chapters.
bool resolvePassage(const Passage& passage, const bible::Index& index, Range& range);

// Names a reading for good, so progress survives a change to its passages.
struct Key {
  uint8_t week = 0;
  uint8_t day = 0;
  auto operator<=>(const Key&) const = default;
};

struct Reading {
  Key key;
  uint8_t minutes = 0;
  uint8_t passageCount = 0;
  uint16_t firstPassage = 0;
  uint16_t part = 0;
};

enum class PlanStatus : uint8_t { Ok, NotAPlan, UnknownVersion, Malformed };

class Plan {
 public:
  // Takes the file one line at a time, without the line end, so that it is never whole in memory.
  // After a failure the plan ignores further lines and finish() returns the same status.
  PlanStatus addLine(std::string_view line);
  // Leaves the plan empty unless Ok is returned.
  PlanStatus finish();

  const std::string& id() const { return planId; }
  const std::string& title() const { return planTitle; }
  int count() const { return static_cast<int>(readings.size()); }
  const Reading& reading(int index) const { return readings[index]; }
  const Passage& passage(const Reading& reading, int index) const { return passages[reading.firstPassage + index]; }
  // The stretch of history a reading belongs to. Empty before the first part line.
  const std::string& partName(const Reading& reading) const { return parts[reading.part]; }
  // When a passage's events happened, such as "c. 970 BC". Empty when the plan does not say.
  const char* dates(const Reading& reading, int index) const {
    return dateText.data() + dateAt[reading.firstPassage + index];
  }
  // -1 when the plan has no such reading.
  int find(Key key) const;

 private:
  PlanStatus parseLine(std::string_view line);
  bool parseReading(const std::string_view* fields, size_t count);
  bool parseDates(const std::string_view* fields, size_t count);

  std::string planId;
  std::string planTitle;
  std::vector<std::string> parts = {std::string()};
  std::vector<Reading> readings;
  std::vector<Passage> passages;
  std::vector<uint16_t> dateAt;  // for each passage, its place in dateText
  std::string dateText = std::string(1, '\0');
  bool datesMayFollow = false;  // the last line was a reading
  PlanStatus status = PlanStatus::Ok;
  bool started = false;
};

}  // namespace readingplan
