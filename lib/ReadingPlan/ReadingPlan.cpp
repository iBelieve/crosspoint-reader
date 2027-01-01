#include "ReadingPlan.h"

#include <algorithm>
#include <cstring>

#include "PlanFields.h"

namespace readingplan {

namespace {
constexpr size_t MAX_FIELDS = 4 + MAX_PASSAGES;
constexpr size_t MAX_PARTS = 64;
constexpr char EN_DASH[] = "\xE2\x80\x93";

// Removes a number from the front of `text`. 0 unless it is from 1 to `max`, without a leading zero.
int takeNumber(std::string_view& text, const int max) {
  int value = 0;
  size_t used = 0;
  while (used < text.size() && text[used] >= '0' && text[used] <= '9') {
    value = value * 10 + (text[used++] - '0');
    if (value == 0 || value > max) return 0;
  }
  text.remove_prefix(used);
  return value;
}

int parseNumber(std::string_view text, const int max) {
  const int value = takeNumber(text, max);
  return text.empty() ? value : 0;
}

bool takeChar(std::string_view& text, const char wanted) {
  if (text.empty() || text.front() != wanted) return false;
  text.remove_prefix(1);
  return true;
}

bool isBookCode(const std::string_view code) {
  return std::all_of(code.begin(), code.end(),
                     [](const char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); });
}

// The id names the progress file, so it holds only characters that are safe there.
bool isId(const std::string_view id) {
  return !id.empty() && id.size() <= MAX_ID_BYTES && std::all_of(id.begin(), id.end(), [](const char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
  });
}
}  // namespace

bool parsePassage(std::string_view text, Passage& passage) {
  constexpr size_t CODE_SIZE = 3;
  if (text.size() <= CODE_SIZE || !isBookCode(text.substr(0, CODE_SIZE))) return false;
  Passage parsed;
  memcpy(parsed.book, text.data(), CODE_SIZE);
  text.remove_prefix(CODE_SIZE);
  if (!takeChar(text, ' ')) return false;

  const int firstChapter = takeNumber(text, bible::MAX_CHAPTERS);
  if (firstChapter == 0) return false;
  int firstVerse = 0;
  if (takeChar(text, ':')) {
    firstVerse = takeNumber(text, MAX_VERSE);
    if (firstVerse == 0) return false;
  }
  int lastChapter = firstChapter;
  int lastVerse = firstVerse;
  if (takeChar(text, '-')) {
    const int number = takeNumber(text, bible::MAX_CHAPTERS);
    if (number == 0) return false;
    if (firstVerse == 0) {
      lastChapter = number;
    } else if (takeChar(text, ':')) {
      lastChapter = number;
      lastVerse = takeNumber(text, MAX_VERSE);
      if (lastVerse == 0) return false;
    } else {
      lastVerse = number;
    }
    const bool forward = lastChapter == firstChapter ? lastVerse > firstVerse : lastChapter > firstChapter;
    if (!forward) return false;
  }
  if (!text.empty()) return false;
  parsed.firstChapter = static_cast<uint8_t>(firstChapter);
  parsed.firstVerse = static_cast<uint8_t>(firstVerse);
  parsed.lastChapter = static_cast<uint8_t>(lastChapter);
  parsed.lastVerse = static_cast<uint8_t>(lastVerse);
  passage = parsed;
  return true;
}

std::string passageLabel(const Passage& passage, const bible::Index& index) {
  const int book = index.findBook(passage.book);
  if (book < 0) return {};
  const bool oneChapter = passage.firstChapter == passage.lastChapter;
  if (passage.firstVerse == 0) {
    if (oneChapter) return index.chapters(book) == 1 ? index.name(book) : index.reference({book, passage.firstChapter});
    // Several chapters take the book's own name: "Psalms 1–2".
    return std::string(index.name(book)) + ' ' + std::to_string(passage.firstChapter) + EN_DASH +
           std::to_string(passage.lastChapter);
  }
  std::string label = index.reference({book, passage.firstChapter}) + ':' + std::to_string(passage.firstVerse);
  if (oneChapter && passage.firstVerse == passage.lastVerse) return label;
  label += EN_DASH;
  if (!oneChapter) label += std::to_string(passage.lastChapter) + ':';
  return label + std::to_string(passage.lastVerse);
}

bool resolvePassage(const Passage& passage, const bible::Index& index, Range& range) {
  const int book = index.findBook(passage.book);
  if (book < 0 || passage.firstChapter < 1 || passage.lastChapter > index.chapters(book)) return false;
  range = {index.spineIndex({book, passage.firstChapter}), passage.firstVerse,
           index.spineIndex({book, passage.lastChapter}), passage.lastVerse};
  return true;
}

PlanStatus Plan::addLine(std::string_view line) {
  if (status != PlanStatus::Ok) return status;
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  status = parseLine(line);
  return status;
}

PlanStatus Plan::finish() {
  if (status == PlanStatus::Ok && !started) status = PlanStatus::NotAPlan;
  if (status == PlanStatus::Ok && (planId.empty() || planTitle.empty() || readings.empty())) {
    status = PlanStatus::Malformed;
  }
  if (status != PlanStatus::Ok) {
    const PlanStatus failed = status;
    *this = Plan();
    status = failed;
  }
  return status;
}

PlanStatus Plan::parseLine(const std::string_view line) {
  std::string_view fields[MAX_FIELDS];
  const size_t count = splitFields(line, fields);
  if (!started) {
    if (count != 2 || fields[0] != "crosspoint-plan") return PlanStatus::NotAPlan;
    if (fields[1] != "1") return PlanStatus::UnknownVersion;
    started = true;
    return PlanStatus::Ok;
  }
  if (line.empty()) return PlanStatus::Ok;
  if (line.size() > MAX_LINE_BYTES || count > MAX_FIELDS || hasControlByte(line)) return PlanStatus::Malformed;

  bool ok = false;
  const std::string_view kind = fields[0];
  if (kind == "reading") {
    ok = parseReading(fields, count);
  } else if (count == 3 && kind == "date") {
    ok = parseDate(fields[1], fields[2]);
  } else if (count == 2 && kind == "id") {
    ok = planId.empty() && isId(fields[1]);
    if (ok) planId = fields[1];
  } else if (count == 2 && kind == "title") {
    ok = planTitle.empty() && isName(fields[1]);
    if (ok) planTitle = fields[1];
  } else if (count == 2 && kind == "part") {
    ok = isName(fields[1]) && parts.size() <= MAX_PARTS;
    if (ok) parts.emplace_back(fields[1]);
  }
  return ok ? PlanStatus::Ok : PlanStatus::Malformed;
}

bool Plan::parseReading(const std::string_view* fields, const size_t count) {
  constexpr size_t FIRST_PASSAGE = 4;
  if (count <= FIRST_PASSAGE) return false;
  const int week = parseNumber(fields[1], MAX_WEEKS);
  const int day = parseNumber(fields[2], DAYS_PER_WEEK);
  const int minutes = parseNumber(fields[3], MAX_MINUTES);
  if (week == 0 || day == 0 || minutes == 0) return false;
  Reading reading;
  reading.key = {static_cast<uint8_t>(week), static_cast<uint8_t>(day)};
  // Ascending keys are also unique ones, and they bound the number of readings.
  if (!readings.empty() && reading.key <= readings.back().key) return false;
  reading.minutes = static_cast<uint8_t>(minutes);
  reading.passageCount = static_cast<uint8_t>(count - FIRST_PASSAGE);
  reading.firstPassage = static_cast<uint16_t>(passages.size());
  reading.part = static_cast<uint16_t>(parts.size() - 1);
  for (size_t i = FIRST_PASSAGE; i < count; ++i) {
    Passage passage;
    if (!parsePassage(fields[i], passage)) return false;
    passages.push_back(passage);
  }
  readings.push_back(reading);
  return true;
}

bool Plan::parseDate(const std::string_view chapters, const std::string_view text) {
  Date date;
  if (!parsePassage(chapters, date.chapters) || date.chapters.firstVerse != 0) return false;
  if (text.empty() || text.size() > MAX_DATE_BYTES || dates.size() >= MAX_DATES) return false;
  const bool repeated = std::any_of(dates.begin(), dates.end(), [&date](const Date& other) {
    return strcmp(other.chapters.book, date.chapters.book) == 0 &&
           other.chapters.firstChapter <= date.chapters.lastChapter &&
           date.chapters.firstChapter <= other.chapters.lastChapter;
  });
  if (repeated) return false;
  date.text = static_cast<uint16_t>(dateText.size());  // MAX_DATES * (MAX_DATE_BYTES + 1) fits
  dateText.append(text);
  dateText.push_back('\0');
  dates.push_back(date);
  return true;
}

const char* Plan::date(const char* book, const int chapter) const {
  for (const Date& date : dates) {
    if (strcmp(date.chapters.book, book) == 0 && chapter >= date.chapters.firstChapter &&
        chapter <= date.chapters.lastChapter) {
      return dateText.data() + date.text;
    }
  }
  return "";
}

int Plan::find(const Key key) const {
  const auto at = std::lower_bound(readings.begin(), readings.end(), key,
                                   [](const Reading& reading, const Key wanted) { return reading.key < wanted; });
  return at != readings.end() && at->key == key ? static_cast<int>(at - readings.begin()) : -1;
}

}  // namespace readingplan
